#include "arena/arena.hpp"

#include "core/referee.hpp"
#include "game/pgn.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace xq::arena {
namespace {

std::string trim(std::string text) {
    const auto not_space = [](unsigned char c) { return !std::isspace(c); };
    const auto begin = std::find_if(text.begin(), text.end(), not_space);
    const auto end = std::find_if(text.rbegin(), text.rend(), not_space).base();
    if (begin >= end)
        return {};
    return std::string(begin, end);
}

std::vector<std::string> split_ws(const std::string& text) {
    std::vector<std::string> parts;
    std::istringstream iss(text);
    std::string part;
    while (iss >> part)
        parts.push_back(part);
    return parts;
}

bool parse_i64(const std::string& text, std::int64_t& value) {
    try {
        std::size_t pos = 0;
        const long long parsed = std::stoll(text, &pos);
        if (pos != text.size())
            return false;
        value = static_cast<std::int64_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_u64(const std::string& text, std::uint64_t& value) {
    try {
        std::size_t pos = 0;
        const unsigned long long parsed = std::stoull(text, &pos);
        if (pos != text.size())
            return false;
        value = static_cast<std::uint64_t>(parsed);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_seconds_ms(const std::string& text, std::int64_t& ms) {
    try {
        std::size_t pos = 0;
        const double seconds = std::stod(text, &pos);
        if (pos != text.size() || !std::isfinite(seconds) || seconds < 0.0)
            return false;
        ms = static_cast<std::int64_t>(std::llround(seconds * 1000.0));
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_time_control(const std::string& text, TimeControl& tc, std::string& error) {
    const auto plus = text.find('+');
    const std::string base_text = plus == std::string::npos ? text : text.substr(0, plus);
    const std::string inc_text =
        plus == std::string::npos ? "0" : text.substr(plus + 1);
    std::int64_t base_ms = 0;
    std::int64_t inc_ms = 0;
    if (!parse_seconds_ms(base_text, base_ms) || !parse_seconds_ms(inc_text, inc_ms)) {
        error = "invalid time control (expected BASE+INC in seconds): " + text;
        return false;
    }
    tc.mode = TimeMode::Clock;
    tc.base_ms = base_ms;
    tc.inc_ms = inc_ms;
    tc.label = text;
    return true;
}

EngineConfig make_engine_config(const std::string& name, const std::string& command) {
    EngineConfig config;
    config.name = name;
    config.argv = split_ws(command);
    return config;
}

std::string current_date() {
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
    localtime_r(&now, &tm);
    char buffer[16] = {};
    std::strftime(buffer, sizeof(buffer), "%Y.%m.%d", &tm);
    return buffer;
}

std::string result_string(Winner winner) {
    switch (winner) {
    case Winner::Red: return "1-0";
    case Winner::Black: return "0-1";
    case Winner::Draw: return "1/2-1/2";
    }
    return "*";
}

std::string termination_string(EndReason reason) {
    switch (reason) {
    case EndReason::Timeout: return "time forfeit";
    case EndReason::IllegalMove: return "rules infraction";
    case EndReason::EngineCrash: return "abandoned";
    case EndReason::MaxPlies: return "abandoned";
    default: return "normal";
    }
}

std::string engine_log_path(const ArenaConfig& config, int game_index, bool red) {
    if (config.log_dir.empty())
        return {};
    return (std::filesystem::path(config.log_dir) /
            ("game_" + std::to_string(game_index + 1) + (red ? "_red.log" : "_black.log")))
        .string();
}

EngineSpec make_engine_spec(const EngineConfig& config, const std::string& log_path) {
    EngineSpec spec;
    spec.name = config.name;
    spec.argv = config.argv;
    spec.options = config.options;
    spec.log_path = log_path;
    return spec;
}

std::string make_pgn(const ArenaConfig& config, const PlayedGame& game) {
    PgnGame pgn;
    pgn.result = game.outcome ? result_string(game.outcome->winner) : "*";
    pgn.moves.reserve(game.moves.size());
    for (const Move move : game.moves)
        pgn.moves.push_back(move_to_iccs(move));
    pgn.tags.push_back({"Event", "xq-arena"});
    pgn.tags.push_back({"Site", "local"});
    pgn.tags.push_back({"Date", current_date()});
    pgn.tags.push_back({"Round", std::to_string(game.index + 1)});
    pgn.tags.push_back({"White", game.red_name});
    pgn.tags.push_back({"Black", game.black_name});
    pgn.tags.push_back({"Result", pgn.result});
    pgn.tags.push_back({"FEN", config.start_fen});
    pgn.tags.push_back({"SetUp", "1"});
    pgn.tags.push_back({"RuleSet", "pikafish-2023-11-22"});
    pgn.tags.push_back({"TimeControl", config.tc.label});
    if (game.outcome) {
        pgn.tags.push_back({"Termination", termination_string(game.outcome->reason)});
        pgn.tags.push_back({"Reason", to_string(game.outcome->reason)});
        if (game.outcome->offender) {
            pgn.tags.push_back(
                {"Offender", *game.outcome->offender == Color::Red ? "red" : "black"});
        }
    }
    pgn.tags.push_back({"EngineWhite", game.red_uci_name});
    pgn.tags.push_back({"EngineBlack", game.black_uci_name});
    pgn.tags.push_back({"Seed", std::to_string(game.seed)});
    return format_pgn(pgn);
}

Winner winner_for_side(Color loser) {
    return loser == Color::Red ? Winner::Black : Winner::Red;
}

struct Job {
    int index = 0;
    std::uint64_t seed = 0;
    bool a_red = true;
    std::vector<Move> opening;
};

std::vector<Job> build_jobs(const ArenaConfig& config) {
    std::vector<Job> jobs;
    jobs.reserve(static_cast<std::size_t>(config.games));
    for (int i = 0; i < config.games; ++i) {
        Job job;
        job.index = i;
        job.seed = config.seed + static_cast<std::uint64_t>(i);
        job.a_red = config.color_swap ? (i % 2 == 0) : true;
        if (!config.openings.empty()) {
            const std::size_t opening_index =
                static_cast<std::size_t>(i / 2) % config.openings.size();
            job.opening = config.openings[opening_index];
        }
        jobs.push_back(std::move(job));
    }
    return jobs;
}

PlayedGame play_game(const ArenaConfig& config, const Job& job, const Position& initial) {
    const auto game_start = std::chrono::steady_clock::now();
    PlayedGame result;
    result.index = job.index;
    result.seed = job.seed;
    result.a_red = job.a_red;

    const EngineConfig& red_config = job.a_red ? config.engine_a : config.engine_b;
    const EngineConfig& black_config = job.a_red ? config.engine_b : config.engine_a;
    result.red_name = red_config.name;
    result.black_name = black_config.name;
    result.red_uci_name = red_config.name;
    result.black_uci_name = black_config.name;

    Referee referee(initial);
    const auto finish = [&](std::optional<Outcome> outcome, std::string error) {
        if (!outcome) {
            outcome = Outcome{Winner::Draw, EndReason::MaxPlies, std::nullopt};
            if (error.empty())
                error = "game ended without an outcome";
        }
        result.outcome = outcome;
        result.error = std::move(error);
        result.moves = referee.moves();
        result.duration_ms =
            std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - game_start)
                .count();
        result.pgn = make_pgn(config, result);
        return result;
    };

    std::string error;
    for (const Move move : job.opening) {
        if (referee.outcome())
            return finish(std::nullopt, "opening continues after a terminal position");
        if (!referee.play(move, &error))
            return finish(std::nullopt, "illegal opening move: " + error);
    }
    if (referee.outcome())
        return finish(referee.outcome(), {});

    UciEngine red;
    UciEngine black;
    if (!red.start(make_engine_spec(red_config, engine_log_path(config, job.index, true)),
                   &error)) {
        return finish(Outcome{Winner::Black, EndReason::EngineCrash, Color::Red},
                      "red engine failed to start: " + error);
    }
    if (!black.start(
            make_engine_spec(black_config, engine_log_path(config, job.index, false)),
            &error)) {
        return finish(Outcome{Winner::Red, EndReason::EngineCrash, Color::Black},
                      "black engine failed to start: " + error);
    }
    if (!red.initialize(&error, config.init_timeout_ms)) {
        return finish(Outcome{Winner::Black, EndReason::EngineCrash, Color::Red},
                      "red engine failed to initialize: " + error);
    }
    if (!black.initialize(&error, config.init_timeout_ms)) {
        return finish(Outcome{Winner::Red, EndReason::EngineCrash, Color::Black},
                      "black engine failed to initialize: " + error);
    }
    if (!red.id_name().empty())
        result.red_uci_name = red.id_name();
    if (!black.id_name().empty())
        result.black_uci_name = black.id_name();
    if (!red.new_game(&error, config.init_timeout_ms)) {
        return finish(Outcome{Winner::Black, EndReason::EngineCrash, Color::Red},
                      "red engine failed at ucinewgame: " + error);
    }
    if (!black.new_game(&error, config.init_timeout_ms)) {
        return finish(Outcome{Winner::Red, EndReason::EngineCrash, Color::Black},
                      "black engine failed at ucinewgame: " + error);
    }

    std::int64_t remaining[2] = {config.tc.base_ms, config.tc.base_ms};
    const std::int64_t increment = config.tc.inc_ms;
    std::optional<Outcome> arena_outcome;

    while (!referee.outcome()) {
        const Color side = referee.position().stm;
        UciEngine& engine = side == Color::Red ? red : black;
        std::string go_command;
        std::int64_t wait_ms = 0;

        if (config.tc.mode == TimeMode::MoveTime) {
            go_command = "go movetime " + std::to_string(config.tc.movetime_ms);
            wait_ms = config.tc.movetime_ms + config.tc.grace_ms;
        } else {
            if (remaining[static_cast<int>(side)] <= 0) {
                arena_outcome = Outcome{winner_for_side(side), EndReason::Timeout, side};
                result.error = "clock already expired";
                break;
            }
            std::ostringstream go;
            go << "go wtime " << remaining[0] << " btime " << remaining[1]
               << " winc " << increment << " binc " << increment;
            go_command = go.str();
            wait_ms = remaining[static_cast<int>(side)] + config.tc.grace_ms;
        }

        MoveReply reply =
            engine.request_move(config.start_fen, referee.moves(), go_command, wait_ms);
        if (reply.status == MoveStatus::Timeout) {
            arena_outcome = Outcome{winner_for_side(side), EndReason::Timeout, side};
            result.error = reply.error;
            break;
        }
        if (reply.status == MoveStatus::Crashed || reply.status == MoveStatus::Error) {
            arena_outcome = Outcome{winner_for_side(side), EndReason::EngineCrash, side};
            result.error = reply.error;
            break;
        }
        if (reply.status == MoveStatus::InvalidOutput) {
            arena_outcome = Outcome{winner_for_side(side), EndReason::IllegalMove, side};
            result.error = reply.error;
            break;
        }

        if (config.tc.mode == TimeMode::Clock) {
            remaining[static_cast<int>(side)] -= reply.elapsed_ms;
            if (remaining[static_cast<int>(side)] <= 0) {
                arena_outcome = Outcome{winner_for_side(side), EndReason::Timeout, side};
                result.error = "move exceeded remaining time";
                break;
            }
        }

        std::string play_error;
        if (!referee.play(reply.move, &play_error)) {
            arena_outcome = Outcome{winner_for_side(side), EndReason::IllegalMove, side};
            result.error = play_error;
            break;
        }
        if (config.tc.mode == TimeMode::Clock)
            remaining[static_cast<int>(side)] += increment;
    }

    if (!arena_outcome)
        arena_outcome = referee.outcome();
    return finish(arena_outcome, result.error);
}

void print_game(const PlayedGame& game) {
    std::cout << "game " << (game.index + 1) << ": " << game.red_name
              << " (red) vs " << game.black_name << " (black): ";
    if (game.outcome) {
        if (game.outcome->winner == Winner::Draw) {
            std::cout << "draw";
        } else {
            const Color winner_color =
                game.outcome->winner == Winner::Red ? Color::Red : Color::Black;
            const bool a_won = (winner_color == Color::Red) == game.a_red;
            std::cout << (a_won ? game.red_name : game.black_name) << " wins";
        }
        std::cout << " (" << to_string(game.outcome->reason) << ", "
                  << game.moves.size() << " plies, " << static_cast<long long>(game.duration_ms)
                  << " ms)";
    } else {
        std::cout << "no outcome";
    }
    if (!game.error.empty())
        std::cout << " [" << game.error << "]";
    std::cout << '\n';
}

}  // namespace

void print_usage(std::ostream& out) {
    out << "usage: xq-arena --engine NAME=COMMAND --engine NAME=COMMAND [options]\n"
           "\n"
           "Required:\n"
           "  --engine NAME=COMMAND    Engine executable and arguments (give twice)\n"
           "\n"
           "Options:\n"
           "  --option NAME:OPT=VALUE  UCI option for engine NAME (repeatable); omit =VALUE for a button\n"
           "  --games N                Number of games (default 1)\n"
           "  --concurrency N          Parallel games (default 1)\n"
           "  --tc BASE+INC            Clock in seconds (default 60+0.6)\n"
           "  --movetime MS            Fixed thinking time per move instead of --tc\n"
           "  --grace MS               Extra wait before declaring a timeout (default 500)\n"
           "  --start-fen FEN          Initial position (6-field Pikafish FEN)\n"
           "  --openings FILE          One ICCS move sequence per line\n"
           "  --pgn FILE               Combined PGN output (default arena.pgn)\n"
           "  --log-dir DIR            Write engine stderr logs here\n"
           "  --seed N                 Base game seed recorded in PGN (default 1)\n"
           "  --no-color-swap          Keep the first engine on red in every game\n"
           "  -h, --help               Show this help\n";
}

std::optional<ArenaConfig> parse_args(int argc, char** argv, std::string& error) {
    struct RawEngine {
        std::string name;
        std::string command;
    };

    std::vector<RawEngine> raw_engines;
    std::vector<std::string> raw_options;
    std::string tc_text = "60+0.6";
    bool tc_given = false;
    std::string movetime_text;
    bool movetime_given = false;
    std::int64_t grace_ms = 500;
    std::int64_t games = 1;
    std::int64_t concurrency = 1;
    std::uint64_t seed = 1;
    std::string start_fen = std::string(START_FEN);
    std::string openings_path;
    std::string pgn_path = "arena.pgn";
    std::string log_dir;
    bool color_swap = true;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto take = [&](std::string& value) -> bool {
            if (i + 1 >= argc) {
                error = "missing value for " + arg;
                return false;
            }
            value = argv[++i];
            return true;
        };
        std::string value;
        if (arg == "--engine") {
            if (!take(value))
                return std::nullopt;
            const auto equal = value.find('=');
            if (equal == std::string::npos || equal == 0 || equal + 1 == value.size()) {
                error = "--engine expects NAME=COMMAND";
                return std::nullopt;
            }
            raw_engines.push_back(
                {trim(value.substr(0, equal)), trim(value.substr(equal + 1))});
        } else if (arg == "--option") {
            if (!take(value))
                return std::nullopt;
            raw_options.push_back(value);
        } else if (arg == "--games") {
            if (!take(value) || !parse_i64(value, games) || games < 1) {
                error = "--games expects a positive integer";
                return std::nullopt;
            }
        } else if (arg == "--concurrency") {
            if (!take(value) || !parse_i64(value, concurrency) || concurrency < 1) {
                error = "--concurrency expects a positive integer";
                return std::nullopt;
            }
        } else if (arg == "--tc") {
            if (!take(tc_text))
                return std::nullopt;
            tc_given = true;
        } else if (arg == "--movetime") {
            if (!take(movetime_text))
                return std::nullopt;
            movetime_given = true;
        } else if (arg == "--grace") {
            if (!take(value) || !parse_i64(value, grace_ms) || grace_ms < 0) {
                error = "--grace expects a non-negative integer";
                return std::nullopt;
            }
        } else if (arg == "--start-fen") {
            if (!take(start_fen))
                return std::nullopt;
        } else if (arg == "--openings") {
            if (!take(openings_path))
                return std::nullopt;
        } else if (arg == "--pgn") {
            if (!take(pgn_path) || pgn_path.empty()) {
                error = "--pgn expects a non-empty path";
                return std::nullopt;
            }
        } else if (arg == "--log-dir") {
            if (!take(log_dir))
                return std::nullopt;
        } else if (arg == "--seed") {
            if (!take(value) || !parse_u64(value, seed)) {
                error = "--seed expects an unsigned integer";
                return std::nullopt;
            }
        } else if (arg == "--no-color-swap") {
            color_swap = false;
        } else if (arg == "-h" || arg == "--help") {
            error = "help";
            return std::nullopt;
        } else {
            error = "unknown argument: " + arg;
            return std::nullopt;
        }
    }

    if (raw_engines.size() != 2) {
        error = "exactly two --engine arguments are required";
        return std::nullopt;
    }
    if (raw_engines[0].name.empty() || raw_engines[1].name.empty()) {
        error = "engine names must be non-empty";
        return std::nullopt;
    }
    if (raw_engines[0].name == raw_engines[1].name) {
        error = "engine names must be distinct";
        return std::nullopt;
    }

    ArenaConfig config;
    config.engine_a = make_engine_config(raw_engines[0].name, raw_engines[0].command);
    config.engine_b = make_engine_config(raw_engines[1].name, raw_engines[1].command);
    if (config.engine_a.argv.empty() || config.engine_b.argv.empty()) {
        error = "engine command must not be empty";
        return std::nullopt;
    }

    for (const std::string& raw : raw_options) {
        const auto colon = raw.find(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 == raw.size()) {
            error = "--option expects NAME:OPTION[=VALUE]";
            return std::nullopt;
        }
        const std::string engine_name = trim(raw.substr(0, colon));
        std::string option_text = raw.substr(colon + 1);
        EngineConfig* target = nullptr;
        if (engine_name == config.engine_a.name)
            target = &config.engine_a;
        else if (engine_name == config.engine_b.name)
            target = &config.engine_b;
        else {
            error = "option references unknown engine: " + engine_name;
            return std::nullopt;
        }
        EngineOption option;
        const auto equal = option_text.find('=');
        if (equal == std::string::npos) {
            option.name = trim(option_text);
        } else {
            option.name = trim(option_text.substr(0, equal));
            option.value = trim(option_text.substr(equal + 1));
        }
        if (option.name.empty()) {
            error = "empty UCI option name";
            return std::nullopt;
        }
        target->options.push_back(std::move(option));
    }

    if (tc_given && movetime_given) {
        error = "--tc and --movetime are mutually exclusive";
        return std::nullopt;
    }
    if (movetime_given) {
        std::int64_t movetime_ms = 0;
        if (!parse_i64(movetime_text, movetime_ms) || movetime_ms < 0) {
            error = "--movetime expects a non-negative integer (milliseconds)";
            return std::nullopt;
        }
        config.tc.mode = TimeMode::MoveTime;
        config.tc.movetime_ms = movetime_ms;
        config.tc.label = "movetime " + std::to_string(movetime_ms);
    } else if (!parse_time_control(tc_text, config.tc, error)) {
        return std::nullopt;
    }
    config.tc.grace_ms = grace_ms;
    config.games = static_cast<int>(games);
    config.concurrency = static_cast<int>(concurrency);
    config.seed = seed;
    config.pgn_path = pgn_path;
    config.log_dir = log_dir;
    config.color_swap = color_swap;

    if (start_fen == "startpos")
        start_fen = std::string(START_FEN);
    std::string fen_error;
    auto initial = parse_fen(start_fen, &fen_error);
    if (!initial) {
        error = "invalid --start-fen: " + fen_error;
        return std::nullopt;
    }
    config.start_fen = to_fen(*initial);

    if (!openings_path.empty()) {
        std::ifstream input(openings_path);
        if (!input) {
            error = "cannot open openings file: " + openings_path;
            return std::nullopt;
        }
        std::string line;
        int line_number = 0;
        while (std::getline(input, line)) {
            ++line_number;
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            std::string trimmed = trim(line);
            if (trimmed.empty() || trimmed.front() == '#')
                continue;
            const std::vector<std::string> tokens = split_ws(trimmed);
            std::vector<Move> opening;
            opening.reserve(tokens.size());
            for (const std::string& token : tokens) {
                const auto move = move_from_iccs(token);
                if (!move) {
                    error = "bad opening move '" + token + "' at line " +
                            std::to_string(line_number);
                    return std::nullopt;
                }
                opening.push_back(*move);
            }
            Referee referee(*initial);
            for (std::size_t k = 0; k < opening.size(); ++k) {
                if (referee.outcome()) {
                    error = "opening line " + std::to_string(line_number) +
                            " continues after the game ended";
                    return std::nullopt;
                }
                std::string play_error;
                if (!referee.play(opening[k], &play_error)) {
                    error = "illegal opening move '" + tokens[k] + "' at line " +
                            std::to_string(line_number) + ": " + play_error;
                    return std::nullopt;
                }
            }
            config.openings.push_back(std::move(opening));
        }
    }
    return config;
}

int run_arena(const ArenaConfig& config) {
    std::string error;
    auto initial = parse_fen(config.start_fen, &error);
    if (!initial) {
        std::cerr << "bad start FEN: " << error << '\n';
        return 1;
    }
    if (!config.log_dir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(config.log_dir, ec);
        if (ec) {
            std::cerr << "cannot create log directory: " << ec.message() << '\n';
            return 1;
        }
    }

    const std::vector<Job> jobs = build_jobs(config);
    std::vector<PlayedGame> results(jobs.size());
    std::atomic<std::size_t> next{0};
    std::mutex output_mutex;

    const auto worker = [&]() {
        for (;;) {
            const std::size_t index = next.fetch_add(1);
            if (index >= jobs.size())
                break;
            results[index] = play_game(config, jobs[index], *initial);
            std::lock_guard<std::mutex> lock(output_mutex);
            print_game(results[index]);
        }
    };

    const int worker_count = std::max(
        1, std::min(config.concurrency, static_cast<int>(jobs.size())));
    if (worker_count <= 1) {
        worker();
    } else {
        std::vector<std::thread> threads;
        threads.reserve(static_cast<std::size_t>(worker_count));
        for (int i = 0; i < worker_count; ++i)
            threads.emplace_back(worker);
        for (std::thread& thread : threads)
            thread.join();
    }

    if (!config.pgn_path.empty()) {
        const std::filesystem::path pgn_path(config.pgn_path);
        if (pgn_path.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(pgn_path.parent_path(), ec);
        }
        std::ofstream output(config.pgn_path, std::ios::trunc);
        if (!output) {
            std::cerr << "cannot write PGN file: " << config.pgn_path << '\n';
            return 1;
        }
        for (const PlayedGame& game : results)
            output << game.pgn << '\n';
        if (!output) {
            std::cerr << "failed while writing PGN file: " << config.pgn_path << '\n';
            return 1;
        }
    }

    int a_wins = 0;
    int b_wins = 0;
    int draws = 0;
    for (const PlayedGame& game : results) {
        if (!game.outcome) {
            ++draws;
            continue;
        }
        if (game.outcome->winner == Winner::Draw) {
            ++draws;
        } else {
            const Color winner_color =
                game.outcome->winner == Winner::Red ? Color::Red : Color::Black;
            const bool a_won = (winner_color == Color::Red) == game.a_red;
            if (a_won)
                ++a_wins;
            else
                ++b_wins;
        }
    }
    std::cout << "games: " << results.size() << ", " << config.engine_a.name
              << " wins: " << a_wins << ", " << config.engine_b.name
              << " wins: " << b_wins << ", draws: " << draws << '\n';
    if (!config.pgn_path.empty())
        std::cout << "pgn: " << config.pgn_path << '\n';
    return 0;
}

}  // namespace xq::arena
