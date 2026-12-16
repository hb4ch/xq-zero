#pragma once

#include "types.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace xq {

inline constexpr std::string_view START_FEN =
    "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1";

struct Position {
    std::array<Piece, SQUARE_NB> board{};
    Color stm = Color::Red;
    // Counted no-capture plies (the fifth FEN field). It is not a plain
    // counter: checks beyond the tenth by one side are not counted, and
    // neither are the replies to them. See make_move().
    std::uint16_t rule60 = 0;
    // Per-side count of checks inside the current no-capture segment.
    std::array<std::uint8_t, 2> check10{0, 0};
    std::uint32_t ply = 0;

    bool operator==(const Position&) const = default;
};

struct Undo {
    Move move;
    Piece moved;
    Piece captured;
    std::uint16_t rule60;
    std::array<std::uint8_t, 2> check10;
    std::uint32_t ply;
    Color stm;
};

// FEN follows Pikafish's six-field convention:
// placement, side to move, "-", "-", rule60 counter, fullmove number.
std::optional<Position> parse_fen(std::string_view fen, std::string* error = nullptr);
std::string to_fen(const Position& pos);

Square find_king(const Position& pos, Color color);

// True if `sq` is attacked by any piece of color `by`. Pins are ignored
// (a pinned piece still attacks for king-safety purposes), matching the
// usual interpretation used by move generators.
bool is_attacked(const Position& pos, Square sq, Color by);
bool is_king_attacked(const Position& pos, Color color);
bool is_in_check(const Position& pos, Color color);

std::vector<Move> generate_pseudo_legal(const Position& pos);
std::vector<Move> legal_moves(const Position& pos);
bool is_legal_move(const Position& pos, Move move);

// Applies a legal/pseudo-legal move and maintains all rule counters.
Undo make_move(Position& pos, Move move);
void unmake_move(Position& pos, const Undo& undo);

// Lightweight update for move generation / perft: board, side to move and
// ply only. It deliberately does not maintain rule60 or check10.
void apply_light(Position& pos, Move move);

std::uint64_t perft(const Position& pos, int depth);

}  // namespace xq
