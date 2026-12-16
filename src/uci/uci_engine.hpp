#pragma once

#include "core/notation.hpp"
#include "core/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace xq {

struct EngineOption {
    std::string name;
    std::optional<std::string> value;
};

struct EngineSpec {
    std::string name;
    std::vector<std::string> argv;
    std::vector<EngineOption> options;
    std::string log_path;
};

enum class MoveStatus {
    Ok,
    Timeout,
    Crashed,
    InvalidOutput,
    Error
};

struct MoveReply {
    MoveStatus status = MoveStatus::Error;
    Move move{};
    std::int64_t elapsed_ms = 0;
    std::string error;

    bool ok() const noexcept { return status == MoveStatus::Ok; }
};

class UciEngine {
public:
    UciEngine();
    ~UciEngine();

    UciEngine(const UciEngine&) = delete;
    UciEngine& operator=(const UciEngine&) = delete;
    UciEngine(UciEngine&&) = delete;
    UciEngine& operator=(UciEngine&&) = delete;

    bool start(const EngineSpec& spec, std::string* error = nullptr);
    bool initialize(std::string* error = nullptr, std::int64_t timeout_ms = 15000);
    bool new_game(std::string* error = nullptr, std::int64_t timeout_ms = 15000);

    MoveReply request_move(const std::string& initial_fen,
                           const std::vector<Move>& moves,
                           const std::string& go_command,
                           std::int64_t wait_timeout_ms);

    void shutdown(int grace_ms = 300);
    bool running() const noexcept { return pid_ > 0; }
    const std::string& id_name() const noexcept { return id_name_; }
    const std::string& label() const noexcept { return label_; }

private:
    enum class LineStatus { Ok, Timeout, Eof, Error };

    struct LineRead {
        LineStatus status = LineStatus::Error;
        std::string line;
        std::string error;
    };

    LineRead read_line(std::int64_t timeout_ms);
    bool write_line(const std::string& line, std::string* error = nullptr);
    void close_fds();

    std::int64_t pid_ = -1;
    int in_fd_ = -1;
    int out_fd_ = -1;
    std::string buffer_;
    std::string id_name_;
    std::string label_;
    std::vector<EngineOption> options_;
};

}  // namespace xq
