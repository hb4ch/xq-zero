#include "core/notation.hpp"
#include "core/position.hpp"
#include "test_util.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

using namespace xq;

namespace {

bool contains(const std::vector<Move>& moves, std::string_view iccs) {
    const auto move = move_from_iccs(iccs);
    if (!move)
        return false;
    return std::find(moves.begin(), moves.end(), *move) != moves.end();
}

}  // namespace

int main() {
    auto start = parse_fen(START_FEN);
    CHECK(start.has_value());
    if (start) {
        const auto moves = legal_moves(*start);
        CHECK_EQ(moves.size(), std::size_t{44});
        CHECK(contains(moves, "a0a1"));
        CHECK(contains(moves, "b0c2"));
        CHECK(contains(moves, "c0e2"));
        CHECK(contains(moves, "h2e2"));
        CHECK(contains(moves, "a3a4"));
    }

    // Moving the pawn sideways would expose the kings to each other.
    {
        auto pos = parse_fen("4k4/9/9/9/4P4/9/9/9/9/4K4 w - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            const auto legal = legal_moves(*pos);
            const auto pseudo = generate_pseudo_legal(*pos);
            CHECK_EQ(legal.size(), std::size_t{4});
            CHECK(contains(legal, "e5e6"));
            CHECK(!contains(legal, "e5d5"));
            CHECK(!contains(legal, "e5f5"));
            CHECK(contains(pseudo, "e5d5"));
            CHECK(contains(pseudo, "e5f5"));
        }
    }

    // Red is in check from the rook on e2 and must step off the e-file.
    {
        auto pos = parse_fen("4k4/9/9/9/9/9/9/4r4/9/4K4 w - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            const auto legal = legal_moves(*pos);
            CHECK_EQ(legal.size(), std::size_t{2});
            CHECK(contains(legal, "e0d0"));
            CHECK(contains(legal, "e0f0"));
            CHECK(!contains(legal, "e0e1"));
        }
    }

    if (start) {
        CHECK_EQ(perft(*start, 1), std::uint64_t{44});
        CHECK_EQ(perft(*start, 2), std::uint64_t{1920});
        CHECK_EQ(perft(*start, 3), std::uint64_t{79666});
        CHECK_EQ(perft(*start, 4), std::uint64_t{3290240});
    }

    return xqtest::finish("movegen");
}
