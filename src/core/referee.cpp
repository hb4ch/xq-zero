#include "core/referee.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace xq {
namespace {

using IdBoard = std::array<int, SQUARE_NB>;

bool same_position(const Position& a, const Position& b) {
    return a.stm == b.stm && a.board == b.board;
}

// Legal capture moves for `side` as if it were that side's turn. This is the
// rule text's "attack" notion ("give the side one move immediately"), and it
// is used for both checks and chase relations in a cycle.
std::vector<Move> legal_captures_for(const Position& pos, Color side) {
    Position p = pos;
    p.stm = side;
    std::vector<Move> captures;
    for (const Move move : legal_moves(p)) {
        if (!p.board[move.to].empty())
            captures.push_back(move);
    }
    return captures;
}

bool recapture_exempt(PieceType attacker, PieceType victim) {
    if ((attacker == PieceType::Knight || attacker == PieceType::Cannon) &&
        victim == PieceType::Rook)
        return true;
    if ((attacker == PieceType::Advisor || attacker == PieceType::Bishop) &&
        (victim == PieceType::Knight || victim == PieceType::Cannon ||
         victim == PieceType::Rook))
        return true;
    return false;
}

bool has_legal_capture_positions(const Position& pos, Color side, Square from, Square to) {
    for (const Move capture : legal_captures_for(pos, side)) {
        if (capture.from == from && capture.to == to)
            return true;
    }
    return false;
}

// The "chase" definition from section 3.1 of the program rules, including all
// four exclusion categories.
bool is_chase_relation(const Position& pos, Move attack) {
    const Piece attacker = pos.board[attack.from];
    const Piece victim = pos.board[attack.to];
    if (attacker.empty() || victim.empty() || attacker.color == victim.color)
        return false;

    // Attacker is a king or pawn.
    if (attacker.type == PieceType::King || attacker.type == PieceType::Pawn)
        return false;
    // Attacking a king is a check, not a chase.
    if (victim.type == PieceType::King)
        return false;
    // Victim is an un-crossed pawn.
    if (victim.type == PieceType::Pawn &&
        own_half(victim.color, rank_of(attack.to)))
        return false;

    // Same-type mutual attack: the victim can legally capture the attacker.
    if (attacker.type == victim.type &&
        has_legal_capture_positions(pos, victim.color, attack.to, attack.from))
        return false;

    // After the capture, can the opponent legally capture the attacker?
    Position after = pos;
    after.board[attack.to] = attacker;
    after.board[attack.from] = Piece{};
    bool recapturable = false;
    for (const Move recapture : legal_captures_for(after, victim.color)) {
        if (recapture.to == attack.to) {
            recapturable = true;
            break;
        }
    }
    if (recapturable && !recapture_exempt(attacker.type, victim.type))
        return false;
    return true;
}

std::set<int> chase_victim_ids(const Position& pos, Color attacker_side,
                               const IdBoard& ids) {
    std::set<int> chased;
    for (const Move attack : legal_captures_for(pos, attacker_side)) {
        if (!is_chase_relation(pos, attack))
            continue;
        const int id = ids[attack.to];
        if (id >= 0)
            chased.insert(id);
    }
    return chased;
}

struct CycleIdentity {
    std::vector<IdBoard> boards;  // one entry per position in the cycle
    std::vector<Color> owner;     // owner of each piece id
};

// The cycle has no captures (otherwise the repeated position could not have
// the same material). Track one id per physical piece through the cycle.
bool build_cycle_identities(const std::vector<Position>& q,
                            const std::vector<Move>& moves,
                            CycleIdentity& out) {
    out.boards.clear();
    out.owner.clear();
    const int m = static_cast<int>(moves.size());
    if (static_cast<int>(q.size()) != m + 1)
        return false;
    out.boards.resize(static_cast<std::size_t>(m) + 1);
    out.boards[0].fill(-1);
    int next_id = 0;
    for (int sq = 0; sq < SQUARE_NB; ++sq) {
        const Piece& piece = q[0].board[sq];
        if (piece.empty())
            continue;
        out.boards[0][sq] = next_id++;
        out.owner.push_back(piece.color);
    }
    for (int k = 0; k < m; ++k) {
        const Move move = moves[k];
        if (!q[k].board[move.to].empty())
            return false;
        const int moved = out.boards[k][move.from];
        if (moved < 0)
            return false;
        out.boards[k + 1] = out.boards[k];
        out.boards[k + 1][move.to] = moved;
        out.boards[k + 1][move.from] = -1;
    }
    return true;
}

// A side is in long chase if some opposing piece is chased after every one of
// that side's moves and is not chased after every opposing move. Because the
// cycle is closed, this also captures the "escape" condition for every reply.
bool has_long_chase(const std::vector<Position>& q,
                    const std::vector<Move>& moves,
                    const CycleIdentity& ids, Color side) {
    const int m = static_cast<int>(moves.size());
    const Color other = opponent(side);
    std::vector<std::set<int>> chased(static_cast<std::size_t>(m) + 1);
    for (int j = 1; j <= m; ++j)
        chased[j] = chase_victim_ids(q[j], side, ids.boards[j]);

    for (int id = 0; id < static_cast<int>(ids.owner.size()); ++id) {
        if (ids.owner[id] != other)
            continue;
        bool ok = true;
        for (int k = 0; k < m && ok; ++k) {
            const bool is_chased = chased[k + 1].count(id) != 0;
            if (q[k].stm == side) {
                if (!is_chased)
                    ok = false;
            } else {
                if (is_chased)
                    ok = false;
            }
        }
        if (ok)
            return true;
    }
    return false;
}

std::optional<Outcome> repetition_outcome(const std::vector<Position>& positions,
                                          const std::vector<Move>& moves) {
    const int n = static_cast<int>(positions.size()) - 1;
    int previous[2] = {-1, -1};
    int found = 0;
    for (int i = n - 1; i >= 0 && found < 2; --i) {
        if (same_position(positions[i], positions.back()))
            previous[found++] = i;
    }
    if (found != 2)
        return std::nullopt;

    const int first = previous[1];
    const std::vector<Position> cycle_positions(positions.begin() + first, positions.end());
    const std::vector<Move> cycle_moves(moves.begin() + first, moves.begin() + n);
    if (cycle_moves.empty())
        return std::nullopt;

    bool any_check = false;
    std::array<bool, 2> all_check{true, true};
    std::array<bool, 2> has_move{false, false};
    for (int k = 0; k < static_cast<int>(cycle_moves.size()); ++k) {
        const Color mover = cycle_positions[k].stm;
        const bool check = is_king_attacked(cycle_positions[k + 1], opponent(mover));
        any_check |= check;
        has_move[static_cast<int>(mover)] = true;
        if (!check)
            all_check[static_cast<int>(mover)] = false;
    }

    std::array<int, 2> level{0, 0};
    if (any_check) {
        for (int c = 0; c < 2; ++c) {
            if (has_move[c] && all_check[c])
                level[c] = 2;
        }
    } else {
        CycleIdentity ids;
        if (build_cycle_identities(cycle_positions, cycle_moves, ids)) {
            for (int c = 0; c < 2; ++c) {
                if (has_long_chase(cycle_positions, cycle_moves, ids,
                                   static_cast<Color>(c)))
                    level[c] = 1;
            }
        }
    }

    const int red_level = level[0];
    const int black_level = level[1];
    if (red_level == black_level)
        return Outcome{Winner::Draw, EndReason::RepetitionDraw, std::nullopt};
    const Color offender = red_level > black_level ? Color::Red : Color::Black;
    const Winner winner = offender == Color::Red ? Winner::Black : Winner::Red;
    const EndReason reason = level[static_cast<int>(offender)] == 2
                                 ? EndReason::RepetitionPerpetualCheck
                                 : EndReason::RepetitionPerpetualChase;
    return Outcome{winner, reason, offender};
}

bool has_only_minor_material(const Position& pos) {
    for (const Piece& piece : pos.board) {
        if (piece.empty())
            continue;
        if (piece.type == PieceType::Rook || piece.type == PieceType::Cannon ||
            piece.type == PieceType::Knight || piece.type == PieceType::Pawn)
            return false;
    }
    return true;
}

}  // namespace

std::optional<Outcome> adjudicate(const std::vector<Position>& positions,
                                  const std::vector<Move>& moves) {
    if (positions.empty() || positions.size() != moves.size() + 1)
        return std::nullopt;

    const Position& current = positions.back();
    if (legal_moves(current).empty()) {
        const bool check = is_in_check(current, current.stm);
        return Outcome{current.stm == Color::Red ? Winner::Black : Winner::Red,
                       check ? EndReason::Checkmate : EndReason::Stalemate,
                       std::nullopt};
    }

    if (const auto repetition = repetition_outcome(positions, moves))
        return repetition;

    if (current.rule60 >= 120)
        return Outcome{Winner::Draw, EndReason::NaturalLimit, std::nullopt};

    // The rule text lists only "no rook/cannon/knight/pawn left" as material
    // draw. The reference implementation additionally treats some cannon
    // endgames as dead draws; that discrepancy is tracked in DESIGN.md.
    if (has_only_minor_material(current))
        return Outcome{Winner::Draw, EndReason::InsufficientMaterial, std::nullopt};

    return std::nullopt;
}

Referee::Referee(Position initial) {
    positions_.push_back(std::move(initial));
    update_outcome();
}

std::vector<Move> Referee::legal_moves() const {
    return xq::legal_moves(positions_.back());
}

bool Referee::play(Move move, std::string* error) {
    if (outcome_) {
        if (error)
            *error = "game is already over";
        return false;
    }
    const Position& current = positions_.back();
    if (!is_legal_move(current, move)) {
        if (error)
            *error = "illegal move";
        return false;
    }
    Position next = current;
    make_move(next, move);
    positions_.push_back(std::move(next));
    moves_.push_back(move);
    update_outcome();
    return true;
}

void Referee::update_outcome() {
    outcome_ = adjudicate(positions_, moves_);
}

}  // namespace xq
