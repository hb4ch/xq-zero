#include "core/notation.hpp"
#include "core/position.hpp"
#include "test_util.hpp"

#include <string>
#include <string_view>

using namespace xq;

int main() {
    {
        auto pos = parse_fen(START_FEN);
        CHECK(pos.has_value());
        if (pos) {
            CHECK_EQ(to_fen(*pos), std::string(START_FEN));
            CHECK(pos->stm == Color::Red);
            CHECK_EQ(pos->ply, 0u);
            CHECK_EQ(pos->rule60, 0);
        }
    }
    {
        const std::string fen =
            "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR b - - 17 23";
        std::string error;
        auto pos = parse_fen(fen, &error);
        CHECK(pos.has_value());
        if (pos) {
            CHECK(pos->stm == Color::Black);
            CHECK_EQ(pos->rule60, 17);
            CHECK_EQ(pos->ply, 45u);
            CHECK_EQ(to_fen(*pos), fen);
        }
    }

    const auto bad = [](std::string_view fen) {
        return !parse_fen(fen).has_value();
    };
    CHECK(bad("8/8 w - - 0 1"));
    CHECK(bad("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0"));
    CHECK(bad("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR x - - 0 1"));
    CHECK(bad("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 120 1"));
    CHECK(bad("rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1 extra"));
    CHECK(bad("9/9/9/9/9/9/9/9/9/9 w - - 0 1"));
    CHECK(bad("xnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1"));

    for (int s = 0; s < SQUARE_NB; ++s) {
        const auto sq = static_cast<Square>(s);
        const std::string text = square_to_iccs(sq);
        const auto back = square_from_iccs(text);
        CHECK(back.has_value());
        if (back)
            CHECK_EQ(*back, sq);
    }
    CHECK(!square_from_iccs("j0"));
    CHECK(!square_from_iccs("a10"));
    CHECK(!square_from_iccs("A0"));
    CHECK(!move_from_iccs("b0c"));
    CHECK(!move_from_iccs("b0c10"));

    {
        const auto move = move_from_iccs("b0c2");
        CHECK(move.has_value());
        if (move) {
            CHECK(*move == (Move{make_square(1, 0), make_square(2, 2)}));
            CHECK_EQ(move_to_iccs(*move), std::string("b0c2"));
        }
        const auto move2 = move_from_iccs("e5e6");
        CHECK(move2.has_value());
        if (move2)
            CHECK(*move2 == (Move{make_square(4, 5), make_square(4, 6)}));
    }

    return xqtest::finish("fen_notation");
}
