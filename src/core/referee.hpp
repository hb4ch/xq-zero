#pragma once

#include "outcome.hpp"
#include "position.hpp"

#include <optional>
#include <string>
#include <vector>

namespace xq {

// Pure adjudication over a complete game history. positions.size() must be
// moves.size() + 1, and positions[i + 1] must be the result of positions[i]
// plus moves[i]. Repetition history is therefore part of the input.
std::optional<Outcome> adjudicate(const std::vector<Position>& positions,
                                  const std::vector<Move>& moves);

class Referee {
public:
    explicit Referee(Position initial);

    const Position& position() const { return positions_.back(); }
    const Position& initial_position() const { return positions_.front(); }
    const std::vector<Position>& positions() const { return positions_; }
    const std::vector<Move>& moves() const { return moves_; }

    std::vector<Move> legal_moves() const;
    const std::optional<Outcome>& outcome() const { return outcome_; }

    // Rejects illegal moves and any move after the game has ended.
    bool play(Move move, std::string* error = nullptr);

    std::string fen() const { return to_fen(positions_.back()); }

private:
    void update_outcome();

    std::vector<Position> positions_;
    std::vector<Move> moves_;
    std::optional<Outcome> outcome_;
};

}  // namespace xq
