#include "core/position.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace xq {
namespace {

constexpr int kRays[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
constexpr int kHorseMoves[8][2] = {
    {2, 1}, {2, -1}, {-2, 1}, {-2, -1}, {1, 2}, {1, -2}, {-1, 2}, {-1, -2}};
constexpr int kElephantMoves[4][2] = {{2, 2}, {2, -2}, {-2, 2}, {-2, -2}};
constexpr int kAdvisorMoves[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

constexpr int absi(int x) {
    return x < 0 ? -x : x;
}

std::optional<Piece> piece_from_char(char c) {
    const bool upper = c >= 'A' && c <= 'Z';
    const bool lower = c >= 'a' && c <= 'z';
    if (!upper && !lower)
        return std::nullopt;
    const char up = upper ? c : static_cast<char>(c - 'a' + 'A');
    PieceType type = PieceType::None;
    switch (up) {
    case 'K': type = PieceType::King; break;
    case 'A': type = PieceType::Advisor; break;
    case 'B': type = PieceType::Bishop; break;
    case 'N': type = PieceType::Knight; break;
    case 'R': type = PieceType::Rook; break;
    case 'C': type = PieceType::Cannon; break;
    case 'P': type = PieceType::Pawn; break;
    default: return std::nullopt;
    }
    return Piece{type, upper ? Color::Red : Color::Black};
}

char piece_to_char(const Piece& piece) {
    if (piece.empty())
        return '?';
    char c = '?';
    switch (piece.type) {
    case PieceType::King: c = 'K'; break;
    case PieceType::Advisor: c = 'A'; break;
    case PieceType::Bishop: c = 'B'; break;
    case PieceType::Knight: c = 'N'; break;
    case PieceType::Rook: c = 'R'; break;
    case PieceType::Cannon: c = 'C'; break;
    case PieceType::Pawn: c = 'P'; break;
    case PieceType::None: return '?';
    }
    return piece.color == Color::Red ? c : static_cast<char>(c - 'A' + 'a');
}

bool parse_int(std::string_view text, int& out) {
    if (text.empty())
        return false;
    int value = 0;
    const auto [ptr, ec] =
        std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc() || ptr != text.data() + text.size())
        return false;
    out = value;
    return true;
}

bool leaves_king_safe(const Position& pos, Move move) {
    Position next = pos;
    next.board[move.to] = pos.board[move.from];
    next.board[move.from] = Piece{};
    next.stm = opponent(pos.stm);
    return !is_king_attacked(next, pos.stm);
}

void increment_saturating(std::uint8_t& value) {
    if (value != 255)
        ++value;
}

}  // namespace

std::optional<Position> parse_fen(std::string_view text, std::string* error) {
    auto fail = [&](std::string message) -> std::optional<Position> {
        if (error)
            *error = std::move(message);
        return std::nullopt;
    };

    std::istringstream iss{std::string(text)};
    std::string placement, side, castling, en_passant, halfmove, fullmove;
    if (!(iss >> placement >> side >> castling >> en_passant >> halfmove >> fullmove))
        return fail("FEN must have 6 fields");
    std::string extra;
    if (iss >> extra)
        return fail("FEN has extra fields");

    Position pos;
    int file = 0;
    int rank = 9;
    int red_kings = 0;
    int black_kings = 0;
    int piece_count = 0;

    for (char c : placement) {
        if (c == '/') {
            if (file != FILE_NB)
                return fail("FEN rank does not end at file i");
            --rank;
            file = 0;
            if (rank < 0)
                return fail("FEN has too many ranks");
            continue;
        }
        if (c >= '1' && c <= '9') {
            file += c - '0';
            if (file > FILE_NB)
                return fail("FEN rank is too long");
            continue;
        }
        const auto piece = piece_from_char(c);
        if (!piece)
            return fail(std::string("invalid FEN piece: ") + c);
        if (file >= FILE_NB)
            return fail("FEN rank is too long");
        pos.board[make_square(file, rank)] = *piece;
        ++file;
        ++piece_count;
        if (piece->type == PieceType::King)
            (piece->color == Color::Red ? red_kings : black_kings)++;
    }
    if (rank != 0 || file != FILE_NB)
        return fail("FEN placement does not cover 10 ranks of 9 files");
    if (red_kings != 1 || black_kings != 1)
        return fail("FEN must contain exactly one king per side");
    if (piece_count > 32)
        return fail("FEN has too many pieces");

    if (side == "w")
        pos.stm = Color::Red;
    else if (side == "b")
        pos.stm = Color::Black;
    else
        return fail("FEN side to move must be 'w' or 'b'");

    // The castling and en-passant placeholders are ignored, as in Pikafish.
    (void)castling;
    (void)en_passant;

    int rule60 = 0;
    if (!parse_int(halfmove, rule60))
        return fail("invalid FEN rule60 field");
    if (rule60 < 0 || rule60 > 119)
        return fail("FEN rule60 field must be in [0, 119]");
    int full_move = 0;
    if (!parse_int(fullmove, full_move))
        return fail("invalid FEN fullmove field");
    if (full_move < 0)
        return fail("FEN fullmove field must be >= 0");
    const int game_ply =
        std::max(2 * (full_move - 1), 0) + (pos.stm == Color::Black ? 1 : 0);
    if (game_ply > 100000)
        return fail("FEN fullmove field is too large");

    pos.rule60 = static_cast<std::uint16_t>(rule60);
    pos.check10 = {0, 0};
    pos.ply = static_cast<std::uint32_t>(game_ply);
    return pos;
}

std::string to_fen(const Position& pos) {
    std::string out;
    for (int rank = 9; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < FILE_NB; ++file) {
            const Piece& piece = pos.board[make_square(file, rank)];
            if (piece.empty()) {
                ++empty;
                continue;
            }
            if (empty)
                out += static_cast<char>('0' + empty);
            empty = 0;
            out += piece_to_char(piece);
        }
        if (empty)
            out += static_cast<char>('0' + empty);
        if (rank > 0)
            out += '/';
    }
    out += ' ';
    out += (pos.stm == Color::Red ? 'w' : 'b');
    out += " - - ";
    out += std::to_string(pos.rule60);
    out += ' ';
    const int full_move =
        1 + (static_cast<int>(pos.ply) - (pos.stm == Color::Black ? 1 : 0)) / 2;
    out += std::to_string(full_move);
    return out;
}

Square find_king(const Position& pos, Color color) {
    for (int sq = 0; sq < SQUARE_NB; ++sq) {
        const Piece& piece = pos.board[sq];
        if (piece.type == PieceType::King && piece.color == color)
            return static_cast<Square>(sq);
    }
    return SQ_NONE;
}

bool is_attacked(const Position& pos, Square sq, Color by) {
    if (!is_square(sq))
        return false;
    const int tf = file_of(sq);
    const int tr = rank_of(sq);

    const auto has = [&](int f, int r, PieceType type, Color color) {
        if (!on_board(f, r))
            return false;
        const Piece& piece = pos.board[make_square(f, r)];
        return piece.type == type && piece.color == color;
    };

    // Pawns attack forward, and sideways after crossing the river.
    if (by == Color::Red) {
        if (has(tf, tr - 1, PieceType::Pawn, Color::Red))
            return true;
        if (tr >= 5 &&
            (has(tf - 1, tr, PieceType::Pawn, Color::Red) ||
             has(tf + 1, tr, PieceType::Pawn, Color::Red)))
            return true;
    } else {
        if (has(tf, tr + 1, PieceType::Pawn, Color::Black))
            return true;
        if (tr <= 4 &&
            (has(tf - 1, tr, PieceType::Pawn, Color::Black) ||
             has(tf + 1, tr, PieceType::Pawn, Color::Black)))
            return true;
    }

    // Horses.
    for (const auto& d : kHorseMoves) {
        const int of = tf - d[0];
        const int orank = tr - d[1];
        if (!on_board(of, orank))
            continue;
        const Piece& piece = pos.board[make_square(of, orank)];
        if (piece.type != PieceType::Knight || piece.color != by)
            continue;
        int lf, lr;
        if (absi(d[0]) == 2) {
            lf = of + d[0] / 2;
            lr = orank;
        } else {
            lf = of;
            lr = orank + d[1] / 2;
        }
        if (on_board(lf, lr) && pos.board[make_square(lf, lr)].empty())
            return true;
    }

    // Elephants: diagonal two, eye must be empty, cannot cross the river.
    for (const auto& d : kElephantMoves) {
        const int of = tf - d[0];
        const int orank = tr - d[1];
        if (!on_board(of, orank) || !own_half(by, tr) || !own_half(by, orank))
            continue;
        const Piece& piece = pos.board[make_square(of, orank)];
        if (piece.type != PieceType::Bishop || piece.color != by)
            continue;
        const int ef = of + d[0] / 2;
        const int er = orank + d[1] / 2;
        if (on_board(ef, er) && pos.board[make_square(ef, er)].empty())
            return true;
    }

    // Advisors: diagonal one, inside the palace.
    for (const auto& d : kAdvisorMoves) {
        const int of = tf - d[0];
        const int orank = tr - d[1];
        if (!on_board(of, orank))
            continue;
        if (!in_palace(by, of, orank) || !in_palace(by, tf, tr))
            continue;
        const Piece& piece = pos.board[make_square(of, orank)];
        if (piece.type == PieceType::Advisor && piece.color == by)
            return true;
    }

    // Rooks, cannons and the flying general.
    for (const auto& dir : kRays) {
        int count = 0;
        for (int f = tf + dir[0], r = tr + dir[1]; on_board(f, r);
             f += dir[0], r += dir[1]) {
            const Piece& piece = pos.board[make_square(f, r)];
            if (piece.empty())
                continue;
            ++count;
            if (count == 1) {
                if (piece.color == by &&
                    (piece.type == PieceType::Rook || piece.type == PieceType::King))
                    return true;
            } else {
                if (piece.color == by && piece.type == PieceType::Cannon)
                    return true;
                break;
            }
        }
    }
    return false;
}

bool is_king_attacked(const Position& pos, Color color) {
    const Square king = find_king(pos, color);
    if (king == SQ_NONE)
        return true;
    return is_attacked(pos, king, opponent(color));
}

bool is_in_check(const Position& pos, Color color) {
    return is_king_attacked(pos, color);
}

std::vector<Move> generate_pseudo_legal(const Position& pos) {
    std::vector<Move> moves;
    moves.reserve(128);
    const Color us = pos.stm;

    const auto add = [&](Square from, int f, int r) {
        if (!on_board(f, r))
            return;
        const Square to = make_square(f, r);
        const Piece& target = pos.board[to];
        if (!target.empty() && target.color == us)
            return;
        moves.push_back(Move{from, to});
    };

    for (int s = 0; s < SQUARE_NB; ++s) {
        const Piece piece = pos.board[s];
        if (piece.empty() || piece.color != us)
            continue;
        const Square from = static_cast<Square>(s);
        const int f = file_of(from);
        const int r = rank_of(from);

        switch (piece.type) {
        case PieceType::Rook:
            for (const auto& d : kRays) {
                for (int f2 = f + d[0], r2 = r + d[1]; on_board(f2, r2);
                     f2 += d[0], r2 += d[1]) {
                    const Square to = make_square(f2, r2);
                    const Piece& q = pos.board[to];
                    if (q.empty()) {
                        moves.push_back(Move{from, to});
                        continue;
                    }
                    if (q.color != us)
                        moves.push_back(Move{from, to});
                    break;
                }
            }
            break;

        case PieceType::Cannon:
            for (const auto& d : kRays) {
                int f2 = f + d[0];
                int r2 = r + d[1];
                while (on_board(f2, r2) &&
                       pos.board[make_square(f2, r2)].empty()) {
                    moves.push_back(Move{from, make_square(f2, r2)});
                    f2 += d[0];
                    r2 += d[1];
                }
                if (!on_board(f2, r2))
                    continue;
                // The first piece is the screen; look for a capture beyond it.
                f2 += d[0];
                r2 += d[1];
                while (on_board(f2, r2)) {
                    const Square to = make_square(f2, r2);
                    const Piece& q = pos.board[to];
                    if (q.empty()) {
                        f2 += d[0];
                        r2 += d[1];
                        continue;
                    }
                    if (q.color != us)
                        moves.push_back(Move{from, to});
                    break;
                }
            }
            break;

        case PieceType::Knight:
            for (const auto& d : kHorseMoves) {
                const int f2 = f + d[0];
                const int r2 = r + d[1];
                if (!on_board(f2, r2))
                    continue;
                int lf, lr;
                if (absi(d[0]) == 2) {
                    lf = f + d[0] / 2;
                    lr = r;
                } else {
                    lf = f;
                    lr = r + d[1] / 2;
                }
                if (!on_board(lf, lr))
                    continue;
                if (!pos.board[make_square(lf, lr)].empty())
                    continue;
                add(from, f2, r2);
            }
            break;

        case PieceType::Bishop:
            for (const auto& d : kElephantMoves) {
                const int f2 = f + d[0];
                const int r2 = r + d[1];
                if (!on_board(f2, r2) || !own_half(us, r2))
                    continue;
                const int ef = f + d[0] / 2;
                const int er = r + d[1] / 2;
                if (!pos.board[make_square(ef, er)].empty())
                    continue;
                add(from, f2, r2);
            }
            break;

        case PieceType::Advisor:
            for (const auto& d : kAdvisorMoves) {
                const int f2 = f + d[0];
                const int r2 = r + d[1];
                if (!in_palace(us, f2, r2))
                    continue;
                add(from, f2, r2);
            }
            break;

        case PieceType::King:
            for (const auto& d : kRays) {
                const int f2 = f + d[0];
                const int r2 = r + d[1];
                if (!in_palace(us, f2, r2))
                    continue;
                add(from, f2, r2);
            }
            break;

        case PieceType::Pawn: {
            const int forward = us == Color::Red ? 1 : -1;
            add(from, f, r + forward);
            const bool crossed = us == Color::Red ? r >= 5 : r <= 4;
            if (crossed) {
                add(from, f - 1, r);
                add(from, f + 1, r);
            }
            break;
        }

        case PieceType::None:
            break;
        }
    }
    return moves;
}

std::vector<Move> legal_moves(const Position& pos) {
    std::vector<Move> pseudo = generate_pseudo_legal(pos);
    std::vector<Move> legal;
    legal.reserve(pseudo.size());
    for (const Move move : pseudo) {
        if (leaves_king_safe(pos, move))
            legal.push_back(move);
    }
    return legal;
}

bool is_legal_move(const Position& pos, Move move) {
    if (!is_square(move.from) || !is_square(move.to))
        return false;
    const Piece& piece = pos.board[move.from];
    if (piece.empty() || piece.color != pos.stm)
        return false;
    const Piece& target = pos.board[move.to];
    if (!target.empty() && target.color == pos.stm)
        return false;
    const std::vector<Move> legal = legal_moves(pos);
    return std::find(legal.begin(), legal.end(), move) != legal.end();
}

Undo make_move(Position& pos, Move move) {
    const Color us = pos.stm;
    const Color them = opponent(us);
    const Piece moved = pos.board[move.from];
    const Piece captured = pos.board[move.to];
    const Undo undo{move, moved, captured, pos.rule60, pos.check10, pos.ply, pos.stm};

    const bool was_in_check = is_king_attacked(pos, us);

    pos.board[move.to] = moved;
    pos.board[move.from] = Piece{};
    pos.stm = them;
    ++pos.ply;

    const bool gives_check = is_king_attacked(pos, them);
    if (!captured.empty()) {
        pos.rule60 = 0;
        pos.check10 = {0, 0};
    } else {
        bool counts = true;
        if (gives_check) {
            increment_saturating(pos.check10[static_cast<int>(us)]);
            if (pos.check10[static_cast<int>(us)] > 10)
                counts = false;
        }
        if (counts) {
            // Replies to a check that exceeded the per-side limit are not
            // counted either.
            if (pos.check10[static_cast<int>(them)] > 10 && was_in_check)
                increment_saturating(pos.check10[static_cast<int>(them)]);
            else
                ++pos.rule60;
        }
    }
    return undo;
}

void unmake_move(Position& pos, const Undo& undo) {
    pos.board[undo.move.from] = undo.moved;
    pos.board[undo.move.to] = undo.captured;
    pos.stm = undo.stm;
    pos.rule60 = undo.rule60;
    pos.check10 = undo.check10;
    pos.ply = undo.ply;
}

void apply_light(Position& pos, Move move) {
    pos.board[move.to] = pos.board[move.from];
    pos.board[move.from] = Piece{};
    pos.stm = opponent(pos.stm);
    ++pos.ply;
}

std::uint64_t perft(const Position& pos, int depth) {
    if (depth <= 0)
        return 1;
    const std::vector<Move> moves = legal_moves(pos);
    if (depth == 1)
        return static_cast<std::uint64_t>(moves.size());
    std::uint64_t nodes = 0;
    for (const Move move : moves) {
        Position next = pos;
        apply_light(next, move);
        nodes += perft(next, depth - 1);
    }
    return nodes;
}

}  // namespace xq
