#include "core/notation.hpp"
#include "core/position.hpp"

#include <iostream>
#include <string>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: xq-apply <FEN> <move> [move...]\n";
        return 2;
    }
    std::string error;
    auto pos = xq::parse_fen(argv[1], &error);
    if (!pos) {
        std::cerr << "bad FEN: " << error << '\n';
        return 1;
    }
    for (int i = 2; i < argc; ++i) {
        const auto move = xq::move_from_iccs(argv[i]);
        if (!move) {
            std::cerr << "bad move: " << argv[i] << '\n';
            return 1;
        }
        if (!xq::is_legal_move(*pos, *move)) {
            std::cerr << "illegal move: " << argv[i] << '\n';
            return 1;
        }
        xq::make_move(*pos, *move);
    }
    std::cout << xq::to_fen(*pos) << '\n';
    return 0;
}
