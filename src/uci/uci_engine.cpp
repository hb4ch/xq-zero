#include "uci/uci_engine.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sstream>
#include <spawn.h>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

extern char** environ;

namespace xq {
namespace {

using Clock = std::chrono::steady_clock;

std::string trim(std::string text) {
    const auto not_space = [](unsigned char c) { return !std::isspace(c); };
    auto begin = std::find_if(text.begin(), text.end(), not_space);
    auto end = std::find_if(text.rbegin(), text.rend(), not_space).base();
    if (begin >= end)
        return {};
    return std::string(begin, end);
}

std::int64_t elapsed_ms(Clock::time_point start) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start)
        .count();
}

std::int64_t remaining_ms(Clock::time_point deadline) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               deadline - Clock::now())
        .count();
}

}  // namespace

UciEngine::UciEngine() = default;

UciEngine::~UciEngine() {
    shutdown(200);
}

void UciEngine::close_fds() {
    if (in_fd_ >= 0) {
        ::close(in_fd_);
        in_fd_ = -1;
    }
    if (out_fd_ >= 0) {
        ::close(out_fd_);
        out_fd_ = -1;
    }
}

bool UciEngine::start(const EngineSpec& spec, std::string* error) {
    if (pid_ > 0)
        shutdown(100);
    if (spec.argv.empty()) {
        if (error)
            *error = "empty engine command";
        return false;
    }

    int stdin_pipe[2] = {-1, -1};
    int stdout_pipe[2] = {-1, -1};
    if (::pipe2(stdin_pipe, O_CLOEXEC) != 0) {
        if (error)
            *error = std::string("pipe2: ") + std::strerror(errno);
        return false;
    }
    if (::pipe2(stdout_pipe, O_CLOEXEC) != 0) {
        const int err = errno;
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        if (error)
            *error = std::string("pipe2: ") + std::strerror(err);
        return false;
    }

    int stderr_fd = -1;
    if (!spec.log_path.empty()) {
        stderr_fd = ::open(spec.log_path.c_str(),
                           O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    } else {
        stderr_fd = ::open("/dev/null", O_WRONLY | O_CLOEXEC);
    }
    if (stderr_fd < 0) {
        const int err = errno;
        ::close(stdin_pipe[0]);
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);
        ::close(stdout_pipe[1]);
        if (error)
            *error = std::string("open engine log: ") + std::strerror(err);
        return false;
    }

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, stdin_pipe[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, stdout_pipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_adddup2(&actions, stderr_fd, STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, stderr_fd);

    std::vector<std::string> args = spec.argv;
    std::vector<char*> argv;
    argv.reserve(args.size() + 1);
    for (auto& arg : args)
        argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t child = -1;
    const int spawn_error =
        posix_spawnp(&child, args[0].c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);

    ::close(stdin_pipe[0]);
    ::close(stdout_pipe[1]);
    ::close(stderr_fd);
    if (spawn_error != 0) {
        ::close(stdin_pipe[1]);
        ::close(stdout_pipe[0]);
        if (error)
            *error = std::string("spawn engine: ") + std::strerror(spawn_error);
        return false;
    }

    pid_ = static_cast<std::int64_t>(child);
    in_fd_ = stdin_pipe[1];
    out_fd_ = stdout_pipe[0];
    const int flags = ::fcntl(out_fd_, F_GETFL, 0);
    if (flags >= 0)
        ::fcntl(out_fd_, F_SETFL, flags | O_NONBLOCK);
    buffer_.clear();
    id_name_.clear();
    label_ = spec.name;
    options_ = spec.options;
    return true;
}

UciEngine::LineRead UciEngine::read_line(std::int64_t timeout_ms) {
    LineRead result;
    if (out_fd_ < 0) {
        result.status = LineStatus::Eof;
        result.error = "engine stdout is closed";
        return result;
    }
    const auto deadline =
        Clock::now() + std::chrono::milliseconds(std::max<std::int64_t>(0, timeout_ms));

    for (;;) {
        const auto newline = buffer_.find('\n');
        if (newline != std::string::npos) {
            result.status = LineStatus::Ok;
            result.line = buffer_.substr(0, newline);
            if (!result.line.empty() && result.line.back() == '\r')
                result.line.pop_back();
            buffer_.erase(0, newline + 1);
            return result;
        }

        const std::int64_t remaining = remaining_ms(deadline);
        if (remaining <= 0) {
            result.status = LineStatus::Timeout;
            return result;
        }

        pollfd pfd;
        pfd.fd = out_fd_;
        pfd.events = POLLIN;
        pfd.revents = 0;
        const int poll_timeout =
            static_cast<int>(std::min<std::int64_t>(remaining, 1000000));
        const int polled = ::poll(&pfd, 1, poll_timeout);
        if (polled < 0) {
            if (errno == EINTR)
                continue;
            result.status = LineStatus::Error;
            result.error = std::string("poll: ") + std::strerror(errno);
            return result;
        }
        if (polled == 0)
            continue;
        if (pfd.revents & (POLLERR | POLLNVAL)) {
            result.status = LineStatus::Error;
            result.error = "engine stdout error";
            return result;
        }

        char chunk[4096];
        const ssize_t n = ::read(out_fd_, chunk, sizeof(chunk));
        if (n > 0) {
            buffer_.append(chunk, static_cast<std::size_t>(n));
            continue;
        }
        if (n == 0) {
            if (!buffer_.empty()) {
                result.status = LineStatus::Ok;
                result.line = std::move(buffer_);
                buffer_.clear();
                if (!result.line.empty() && result.line.back() == '\r')
                    result.line.pop_back();
                return result;
            }
            result.status = LineStatus::Eof;
            result.error = "engine exited";
            return result;
        }
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            continue;
        result.status = LineStatus::Error;
        result.error = std::string("read: ") + std::strerror(errno);
        return result;
    }
}

bool UciEngine::write_line(const std::string& line, std::string* error) {
    if (in_fd_ < 0) {
        if (error)
            *error = "engine stdin is closed";
        return false;
    }
    const std::string data = line + "\n";
    std::size_t offset = 0;
    while (offset < data.size()) {
        const ssize_t n = ::write(in_fd_, data.data() + offset, data.size() - offset);
        if (n > 0) {
            offset += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR)
            continue;
        if (error)
            *error = std::string("write: ") + std::strerror(errno);
        return false;
    }
    return true;
}

bool UciEngine::initialize(std::string* error, std::int64_t timeout_ms) {
    if (pid_ <= 0) {
        if (error)
            *error = "engine is not running";
        return false;
    }
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);

    if (!write_line("uci", error))
        return false;

    bool uci_ok = false;
    while (!uci_ok) {
        const std::int64_t remaining = remaining_ms(deadline);
        if (remaining <= 0) {
            if (error)
                *error = "timeout waiting for uciok";
            return false;
        }
        LineRead read = read_line(remaining);
        if (read.status == LineStatus::Timeout) {
            if (error)
                *error = "timeout waiting for uciok";
            return false;
        }
        if (read.status == LineStatus::Eof) {
            if (error)
                *error = "engine exited during uci handshake";
            return false;
        }
        if (read.status == LineStatus::Error) {
            if (error)
                *error = read.error;
            return false;
        }
        const std::string line = trim(read.line);
        if (line.rfind("id name ", 0) == 0)
            id_name_ = trim(line.substr(8));
        else if (line == "uciok")
            uci_ok = true;
    }

    for (const EngineOption& option : options_) {
        std::string command = "setoption name " + option.name;
        if (option.value) {
            command += " value ";
            command += *option.value;
        }
        if (!write_line(command, error))
            return false;
    }

    if (!write_line("isready", error))
        return false;
    bool ready = false;
    while (!ready) {
        const std::int64_t remaining = remaining_ms(deadline);
        if (remaining <= 0) {
            if (error)
                *error = "timeout waiting for readyok";
            return false;
        }
        LineRead read = read_line(remaining);
        if (read.status != LineStatus::Ok) {
            if (error) {
                if (read.status == LineStatus::Timeout)
                    *error = "timeout waiting for readyok";
                else if (read.status == LineStatus::Eof)
                    *error = "engine exited before readyok";
                else
                    *error = read.error;
            }
            return false;
        }
        if (trim(read.line) == "readyok")
            ready = true;
    }
    return true;
}

bool UciEngine::new_game(std::string* error, std::int64_t timeout_ms) {
    if (pid_ <= 0) {
        if (error)
            *error = "engine is not running";
        return false;
    }
    if (!write_line("ucinewgame", error))
        return false;
    if (!write_line("isready", error))
        return false;
    const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
    for (;;) {
        const std::int64_t remaining = remaining_ms(deadline);
        if (remaining <= 0) {
            if (error)
                *error = "timeout waiting for readyok after ucinewgame";
            return false;
        }
        LineRead read = read_line(remaining);
        if (read.status == LineStatus::Timeout) {
            if (error)
                *error = "timeout waiting for readyok after ucinewgame";
            return false;
        }
        if (read.status == LineStatus::Eof) {
            if (error)
                *error = "engine exited during ucinewgame";
            return false;
        }
        if (read.status == LineStatus::Error) {
            if (error)
                *error = read.error;
            return false;
        }
        if (trim(read.line) == "readyok")
            return true;
    }
}

MoveReply UciEngine::request_move(const std::string& initial_fen,
                                  const std::vector<Move>& moves,
                                  const std::string& go_command,
                                  std::int64_t wait_timeout_ms) {
    MoveReply result;
    if (pid_ <= 0) {
        result.status = MoveStatus::Crashed;
        result.error = "engine is not running";
        return result;
    }

    std::string position = "position fen " + initial_fen;
    if (!moves.empty()) {
        position += " moves";
        for (const Move move : moves) {
            position += ' ';
            position += move_to_iccs(move);
        }
    }
    if (!write_line(position, &result.error)) {
        result.status = MoveStatus::Crashed;
        return result;
    }

    const auto start = Clock::now();
    if (!write_line(go_command, &result.error)) {
        result.status = MoveStatus::Crashed;
        result.elapsed_ms = elapsed_ms(start);
        return result;
    }

    const auto deadline =
        start + std::chrono::milliseconds(std::max<std::int64_t>(0, wait_timeout_ms));
    for (;;) {
        const std::int64_t remaining = remaining_ms(deadline);
        if (remaining <= 0) {
            result.status = MoveStatus::Timeout;
            result.elapsed_ms = elapsed_ms(start);
            result.error = "timeout waiting for bestmove";
            return result;
        }
        LineRead read = read_line(remaining);
        if (read.status == LineStatus::Timeout) {
            result.status = MoveStatus::Timeout;
            result.elapsed_ms = elapsed_ms(start);
            result.error = "timeout waiting for bestmove";
            return result;
        }
        if (read.status == LineStatus::Eof) {
            result.status = MoveStatus::Crashed;
            result.elapsed_ms = elapsed_ms(start);
            result.error = "engine exited while searching";
            return result;
        }
        if (read.status == LineStatus::Error) {
            result.status = MoveStatus::Error;
            result.elapsed_ms = elapsed_ms(start);
            result.error = read.error;
            return result;
        }

        std::istringstream iss(read.line);
        std::string token;
        iss >> token;
        if (token != "bestmove")
            continue;

        std::string move_text;
        iss >> move_text;
        result.elapsed_ms = elapsed_ms(start);
        if (move_text.empty() || move_text == "(none)" || move_text == "resign" ||
            move_text == "0000") {
            result.status = MoveStatus::InvalidOutput;
            result.error = "invalid bestmove token: " + move_text;
            return result;
        }
        const auto move = move_from_iccs(move_text);
        if (!move) {
            result.status = MoveStatus::InvalidOutput;
            result.error = "malformed bestmove: " + move_text;
            return result;
        }
        result.status = MoveStatus::Ok;
        result.move = *move;
        result.error.clear();
        return result;
    }
}

void UciEngine::shutdown(int grace_ms) {
    if (pid_ <= 0) {
        close_fds();
        return;
    }
    if (in_fd_ >= 0) {
        write_line("quit", nullptr);
        ::close(in_fd_);
        in_fd_ = -1;
    }

    const pid_t pid = static_cast<pid_t>(pid_);
    bool reaped = false;
    const auto deadline =
        Clock::now() + std::chrono::milliseconds(std::max(0, grace_ms));
    while (!reaped) {
        int status = 0;
        const pid_t waited = ::waitpid(pid, &status, WNOHANG);
        if (waited == pid) {
            reaped = true;
            break;
        }
        if (waited < 0) {
            if (errno == ECHILD)
                reaped = true;
            break;
        }
        if (Clock::now() >= deadline)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (!reaped) {
        ::kill(pid, SIGKILL);
        int status = 0;
        ::waitpid(pid, &status, 0);
    }
    close_fds();
    pid_ = -1;
    buffer_.clear();
    id_name_.clear();
    label_.clear();
    options_.clear();
}

}  // namespace xq
