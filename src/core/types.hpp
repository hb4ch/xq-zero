#pragma once

#include <cstdint>

namespace xq {

enum class Color : std::uint8_t { Red = 0, Black = 1 };

constexpr Color opponent(Color c) noexcept {
    return c == Color::Red ? Color::Black : Color::Red;
}

enum class PieceType : std::uint8_t {
    None = 0,
    Rook,
    Advisor,
    Cannon,
    Pawn,
    Knight,
    Bishop,
    King
};

struct Piece {
    PieceType type = PieceType::None;
    Color color = Color::Red;

    constexpr bool empty() const noexcept { return type == PieceType::None; }
    constexpr bool operator==(const Piece&) const = default;
};

using Square = std::uint8_t;

inline constexpr Square SQ_NONE = 255;
inline constexpr int FILE_NB = 9;
inline constexpr int RANK_NB = 10;
inline constexpr int SQUARE_NB = 90;

constexpr Square make_square(int file, int rank) noexcept {
    return static_cast<Square>(rank * FILE_NB + file);
}

constexpr int file_of(Square s) noexcept {
    return static_cast<int>(s) % FILE_NB;
}

constexpr int rank_of(Square s) noexcept {
    return static_cast<int>(s) / FILE_NB;
}

constexpr bool on_board(int file, int rank) noexcept {
    return file >= 0 && file < FILE_NB && rank >= 0 && rank < RANK_NB;
}

constexpr bool is_square(int s) noexcept {
    return s >= 0 && s < SQUARE_NB;
}

constexpr bool own_half(Color c, int rank) noexcept {
    return c == Color::Red ? rank <= 4 : rank >= 5;
}

constexpr bool in_palace(Color c, int file, int rank) noexcept {
    if (file < 3 || file > 5)
        return false;
    return c == Color::Red ? (rank >= 0 && rank <= 2) : (rank >= 7 && rank <= 9);
}

struct Move {
    Square from = SQ_NONE;
    Square to = SQ_NONE;

    constexpr bool operator==(const Move&) const = default;
};

}  // namespace xq
