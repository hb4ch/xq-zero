#include "game/pgn.hpp"
#include "test_util.hpp"

#include <string>
#include <vector>

using namespace xq;

int main() {
    PgnGame game;
    game.moves = {"b0c2", "h9g7", "h2e2", "b7e7"};
    game.result = "1-0";
    game.tags = {
        {"Event", "xq-arena"},
        {"White", "A \"quoted\" \\ engine"},
        {"Black", "B"},
        {"Result", "1-0"},
        {"FEN", "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 0 1"},
    };

    const std::string text = format_pgn(game);
    std::string error;
    const auto parsed = parse_pgn(text, &error);
    CHECK(parsed.has_value());
    if (parsed) {
        CHECK(parsed->moves == game.moves);
        CHECK_EQ(parsed->result, std::string("1-0"));
        CHECK_EQ(parsed->tags.size(), game.tags.size());
        for (std::size_t i = 0; i < parsed->tags.size() && i < game.tags.size(); ++i) {
            CHECK_EQ(parsed->tags[i].name, game.tags[i].name);
            CHECK_EQ(parsed->tags[i].value, game.tags[i].value);
        }
    }

    PgnGame second = game;
    second.moves = {"a0a1"};
    second.result = "0-1";
    for (PgnTag& tag : second.tags) {
        if (tag.name == "Result")
            tag.value = "0-1";
    }
    const std::string combined = format_pgn(game) + "\n" + format_pgn(second);
    const auto games = parse_pgn_games(combined, &error);
    CHECK_EQ(games.size(), std::size_t{2});
    if (games.size() == 2) {
        CHECK(games[0].moves == game.moves);
        CHECK_EQ(games[0].result, std::string("1-0"));
        CHECK(games[1].moves == second.moves);
        CHECK_EQ(games[1].result, std::string("0-1"));
    }

    CHECK(!parse_pgn("[bad tag]\n\n1-0", &error).has_value());
    CHECK(!parse_pgn("[Result \"1-0\"]\n\n1. b0c2 zzzz 1-0", &error).has_value());

    return xqtest::finish("pgn");
}
