#include "core/notation.hpp"
#include "core/referee.hpp"
#include "test_util.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace xq;

namespace {

std::vector<std::string> split(const std::string& text, char delimiter) {
    std::vector<std::string> parts;
    std::string part;
    std::istringstream iss(text);
    while (std::getline(iss, part, delimiter))
        parts.push_back(part);
    return parts;
}

std::vector<std::string> split_ws(const std::string& text) {
    std::vector<std::string> parts;
    std::istringstream iss(text);
    std::string part;
    while (iss >> part)
        parts.push_back(part);
    return parts;
}

bool parse_winner(std::string_view text, Winner& winner) {
    if (text == "red")
        winner = Winner::Red;
    else if (text == "black")
        winner = Winner::Black;
    else if (text == "draw")
        winner = Winner::Draw;
    else
        return false;
    return true;
}

bool parse_reason(std::string_view text, EndReason& reason) {
    if (text == "repetition_draw")
        reason = EndReason::RepetitionDraw;
    else if (text == "repetition_perpetual_check")
        reason = EndReason::RepetitionPerpetualCheck;
    else if (text == "repetition_perpetual_chase")
        reason = EndReason::RepetitionPerpetualChase;
    else
        return false;
    return true;
}

bool play_sequence(Referee& referee, const std::vector<std::string>& moves,
                   bool require_terminal_only_at_end) {
    for (std::size_t i = 0; i < moves.size(); ++i) {
        if (require_terminal_only_at_end && referee.outcome()) {
            std::cerr << "terminal before last move at ply " << i << '\n';
            return false;
        }
        const auto move = move_from_iccs(moves[i]);
        if (!move) {
            std::cerr << "bad ICCS move: " << moves[i] << '\n';
            return false;
        }
        std::string error;
        if (!referee.play(*move, &error)) {
            std::cerr << "move " << (i + 1) << " (" << moves[i]
                      << ") rejected: " << error << '\n';
            return false;
        }
    }
    return true;
}

void test_rule_vectors(const std::string& path) {
    std::ifstream input(path);
    CHECK(input.good());
    if (!input)
        return;
    int vector_count = 0;
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line.front() == '#')
            continue;
        const std::vector<std::string> fields = split(line, '\t');
        if (fields.size() != 5) {
            CHECK(false);
            continue;
        }
        ++vector_count;
        const std::string& id = fields[0];
        std::string parse_error;
        auto pos = parse_fen(fields[1], &parse_error);
        if (!pos) {
            std::cerr << id << ": bad FEN: " << parse_error << '\n';
            CHECK(false);
            continue;
        }
        Referee referee(*pos);
        bool ok = true;
        if (referee.outcome()) {
            std::cerr << id << ": initial position is already terminal\n";
            ok = false;
        }
        if (ok) {
            ok = play_sequence(referee, split_ws(fields[2]), true);
        }
        Winner expected_winner = Winner::Draw;
        EndReason expected_reason = EndReason::RepetitionDraw;
        if (ok && !parse_winner(fields[3], expected_winner)) {
            std::cerr << id << ": bad expected winner\n";
            ok = false;
        }
        if (ok && !parse_reason(fields[4], expected_reason)) {
            std::cerr << id << ": bad expected reason\n";
            ok = false;
        }
        if (ok) {
            if (!referee.outcome()) {
                std::cerr << id << ": no outcome after the sequence\n";
                ok = false;
            } else {
                if (referee.outcome()->winner != expected_winner) {
                    std::cerr << id << ": winner "
                              << to_string(referee.outcome()->winner) << ", expected "
                              << to_string(expected_winner) << '\n';
                    ok = false;
                }
                if (referee.outcome()->reason != expected_reason) {
                    std::cerr << id << ": reason "
                              << to_string(referee.outcome()->reason) << ", expected "
                              << to_string(expected_reason) << '\n';
                    ok = false;
                }
            }
        }
        CHECK(ok);
    }
    CHECK_EQ(vector_count, 39);
    std::cout << "rule vectors: " << vector_count << '\n';
}

void test_terminal_positions() {
    {
        auto pos = parse_fen("4k4/4R4/2N3N2/9/9/9/9/9/9/4K4 b - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            CHECK(referee.outcome().has_value());
            if (referee.outcome()) {
                CHECK(referee.outcome()->winner == Winner::Red);
                CHECK(referee.outcome()->reason == EndReason::Checkmate);
            }
            CHECK(referee.legal_moves().empty());
        }
    }
    {
        auto pos = parse_fen("4k4/9/2N3N2/9/4P4/9/9/9/9/4K4 b - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            CHECK(referee.outcome().has_value());
            if (referee.outcome()) {
                CHECK(referee.outcome()->winner == Winner::Red);
                CHECK(referee.outcome()->reason == EndReason::Stalemate);
            }
            CHECK(referee.legal_moves().empty());
        }
    }
}

void test_natural_limit() {
    {
        auto pos = parse_fen(
            "rnbakabnr/9/1c5c1/p1p1p1p1p/9/9/P1P1P1P1P/1C5C1/9/RNBAKABNR w - - 119 60");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            CHECK(!referee.outcome().has_value());
            const auto move = move_from_iccs("b0c2");
            CHECK(move.has_value());
            std::string error;
            if (move)
                CHECK(referee.play(*move, &error));
            CHECK(referee.outcome().has_value());
            if (referee.outcome()) {
                CHECK(referee.outcome()->winner == Winner::Draw);
                CHECK(referee.outcome()->reason == EndReason::NaturalLimit);
            }
        }
    }
    {
        // A capture at the limit resets the counter instead of ending the game.
        auto pos = parse_fen("4k4/9/9/9/9/4p4/9/9/4R4/4K4 w - - 119 60");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            const auto move = move_from_iccs("e1e4");
            CHECK(move.has_value());
            std::string error;
            if (move)
                CHECK(referee.play(*move, &error));
            CHECK(!referee.outcome().has_value());
            CHECK_EQ(referee.position().rule60, 0);
        }
    }
}

void test_repetition_priority() {
    const char* moves[8] = {"a0a1", "i9i8", "a1a0", "i8i9",
                            "a0a1", "i9i8", "a1a0", "i8i9"};
    {
        auto pos = parse_fen("3k4r/9/9/9/9/9/9/9/9/R3K4 w - - 0 1");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            bool ok = true;
            for (int i = 0; i < 8 && ok; ++i) {
                if (i < 7 && referee.outcome()) {
                    ok = false;
                    break;
                }
                const auto move = move_from_iccs(moves[i]);
                std::string error;
                if (!move || !referee.play(*move, &error))
                    ok = false;
            }
            CHECK(ok);
            CHECK(referee.outcome().has_value());
            if (referee.outcome()) {
                CHECK(referee.outcome()->winner == Winner::Draw);
                CHECK(referee.outcome()->reason == EndReason::RepetitionDraw);
            }
        }
    }
    {
        // At 120 uncaptured plies that also make a third repetition, the
        // repetition rule takes precedence over the natural limit.
        auto pos = parse_fen("3k4r/9/9/9/9/9/9/9/9/R3K4 w - - 112 57");
        CHECK(pos.has_value());
        if (pos) {
            Referee referee(*pos);
            bool ok = true;
            for (int i = 0; i < 8 && ok; ++i) {
                const auto move = move_from_iccs(moves[i]);
                std::string error;
                if (!move || !referee.play(*move, &error))
                    ok = false;
            }
            CHECK(ok);
            CHECK(referee.outcome().has_value());
            if (referee.outcome()) {
                CHECK(referee.outcome()->winner == Winner::Draw);
                CHECK(referee.outcome()->reason == EndReason::RepetitionDraw);
            }
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: test_referee <rules-vectors>\n";
        return 2;
    }
    test_rule_vectors(argv[1]);
    test_terminal_positions();
    test_natural_limit();
    test_repetition_priority();
    return xqtest::finish("referee");
}
