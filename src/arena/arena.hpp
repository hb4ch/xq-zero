#pragma once

#include "core/notation.hpp"
#include "core/outcome.hpp"
#include "core/position.hpp"
#include "uci/uci_engine.hpp"

#include <cstdint>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace xq::arena {

struct EngineConfig {
    std::string name;
    std::vector<std::string> argv;
    std::vector<EngineOption> options;
};

enum class TimeMode { Clock, MoveTime };

struct TimeControl {
    TimeMode mode = TimeMode::Clock;
    std::int64_t base_ms = 60000;
    std::int64_t inc_ms = 600;
    std::int64_t movetime_ms = 0;
    std::int64_t grace_ms = 500;
    std::string label = "60+0.6";
};

struct ArenaConfig {
    EngineConfig engine_a;
    EngineConfig engine_b;
    int games = 1;
    int concurrency = 1;
    TimeControl tc;
    std::string start_fen = std::string(START_FEN);
    std::vector<std::vector<Move>> openings;
    std::string pgn_path = "arena.pgn";
    std::string log_dir;
    std::uint64_t seed = 1;
    std::int64_t init_timeout_ms = 15000;
    bool color_swap = true;
};

struct PlayedGame {
    int index = 0;
    std::uint64_t seed = 0;
    bool a_red = true;
    std::string red_name;
    std::string black_name;
    std::string red_uci_name;
    std::string black_uci_name;
    std::vector<Move> moves;
    std::optional<Outcome> outcome;
    std::string pgn;
    std::string error;
    double duration_ms = 0.0;
};

void print_usage(std::ostream& out);
std::optional<ArenaConfig> parse_args(int argc, char** argv, std::string& error);
int run_arena(const ArenaConfig& config);

}  // namespace xq::arena
