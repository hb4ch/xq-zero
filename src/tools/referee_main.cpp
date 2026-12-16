#include "core/notation.hpp"
#include "core/referee.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: xq-referee <FEN> [move...]\n";
        return 2;
    }
    std::string error;
    auto pos = xq::parse_fen(argv[1], &error);
    if (!pos) {
        std::cerr << "bad FEN: " << error << '\n';
        return 1;
    }
    xq::Referee referee(std::move(*pos));
    for (int i = 2; i < argc; ++i) {
        const auto move = xq::move_from_iccs(argv[i]);
        if (!move) {
            std::cerr << "bad move: " << argv[i] << '\n';
            return 1;
        }
        if (!referee.play(*move, &error)) {
            std::cerr << "play failed at " << argv[i] << ": " << error << '\n';
            return 1;
        }
    }
    if (const auto& outcome = referee.outcome()) {
        std::cout << "winner=" << xq::to_string(outcome->winner)
                  << " reason=" << xq::to_string(outcome->reason);
        if (outcome->offender) {
            std::cout << " offender="
                      << (*outcome->offender == xq::Color::Red ? "red" : "black");
        }
        std::cout << '\n';
    } else {
        std::cout << "winner=none\n";
    }
    return 0;
}
