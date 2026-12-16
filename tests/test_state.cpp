#include "core/notation.hpp"
#include "core/position.hpp"
#include "test_util.hpp"

#include <algorithm>
#include <random>
#include <string>
#include <string_view>
#include <vector>

using namespace xq;

namespace {

Move need_move(std::string_view iccs) {
    const auto move = move_from_iccs(iccs);
    CHECK(move.has_value());
    return move.value_or(Move{});
}

void test_random_make_unmake() {
    std::mt19937 rng(12345);
    const auto start = parse_fen(START_FEN);
    CHECK(start.has_value());
    if (!start)
        return;
    for (int game = 0; game < 5; ++game) {
        Position pos = *start;
        const Position initial = pos;
        std::vector<Undo> stack;
        for (int step = 0; step < 80; ++step) {
            const auto moves = legal_moves(pos);
            if (moves.empty())
                break;
            const Move move = moves[rng() % moves.size()];
            stack.push_back(make_move(pos, move));
            if (pos.rule60 <= 119) {
                std::string error;
                const auto reparsed = parse_fen(to_fen(pos), &error);
                CHECK(reparsed.has_value());
                if (reparsed) {
                    // FEN carries the board, side, rule60 and ply, but not
                    // the per-side check counters.
                    CHECK(reparsed->board == pos.board);
                    CHECK(reparsed->stm == pos.stm);
                    CHECK_EQ(reparsed->rule60, pos.rule60);
                    CHECK_EQ(reparsed->ply, pos.ply);
                }
            }
        }
        while (!stack.empty()) {
            unmake_move(pos, stack.back());
            stack.pop_back();
        }
        CHECK(pos == initial);
    }
}

}  // namespace

int main() {
    // Basic counter updates from the initial position.
    {
        auto pos = parse_fen(START_FEN);
        CHECK(pos.has_value());
        if (pos) {
            const Position initial = *pos;
            Undo u1 = make_move(*pos, need_move("b0c2"));
            CHECK_EQ(pos->rule60, 1);
            CHECK_EQ(pos->ply, 1u);
            CHECK(pos->stm == Color::Black);
            CHECK_EQ(pos->check10[0], 0);
            Undo u2 = make_move(*pos, need_move("h9g7"));
            CHECK_EQ(pos->rule60, 2);
            CHECK_EQ(pos->ply, 2u);
            CHECK(pos->stm == Color::Red);
            unmake_move(*pos, u2);
            unmake_move(*pos, u1);
            CHECK(*pos == initial);
        }
    }

    // A capture resets rule60 and both check counters.
    {
        auto pos = parse_fen("4k4/9/9/9/9/4p4/9/9/4R4/4K4 w - - 7 5");
        CHECK(pos.has_value());
        if (pos) {
            const Position initial = *pos;
            const Undo u = make_move(*pos, need_move("e1e4"));
            CHECK_EQ(pos->rule60, 0);
            CHECK_EQ(pos->check10[0], 0);
            CHECK_EQ(pos->check10[1], 0);
            CHECK_EQ(pos->ply, 9u);
            CHECK(pos->stm == Color::Black);
            CHECK_EQ(to_fen(*pos), std::string("4k4/9/9/9/9/4R4/9/9/9/4K4 b - - 0 5"));
            unmake_move(*pos, u);
            CHECK(*pos == initial);
        }
    }

    // Checks beyond ten by one side are not counted towards rule60, and
    // neither are the replies. This mirrors the reference implementation.
    {
        auto pos = parse_fen("5k3/9/9/9/9/9/9/9/2p6/3KR1Bc1 w - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            const char* cycle[4] = {"e0f0", "f9e9", "f0e0", "e9f9"};
            for (int i = 0; i < 22; ++i) {
                const Move move = need_move(cycle[i % 4]);
                const auto legal = legal_moves(*pos);
                CHECK(std::find(legal.begin(), legal.end(), move) != legal.end());
                make_move(*pos, move);
                if (i == 19) {
                    CHECK_EQ(pos->rule60, 20);
                    CHECK_EQ(pos->check10[0], 10);
                }
                if (i == 21) {
                    CHECK_EQ(pos->rule60, 20);
                    CHECK_EQ(pos->check10[0], 12);
                }
            }
        }
    }

    test_random_make_unmake();
    return xqtest::finish("state");
}
