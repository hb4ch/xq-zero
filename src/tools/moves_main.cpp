#include "core/notation.hpp"
#include "core/position.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty())
            continue;
        std::string error;
        auto pos = xq::parse_fen(line, &error);
        if (!pos) {
            std::cout << "ERROR\n";
            std::cerr << "bad FEN: " << error << '\n';
            continue;
        }
        std::vector<std::string> texts;
        for (const xq::Move move : xq::legal_moves(*pos))
            texts.push_back(xq::move_to_iccs(move));
        std::sort(texts.begin(), texts.end());
        for (std::size_t i = 0; i < texts.size(); ++i) {
            if (i)
                std::cout << ' ';
            std::cout << texts[i];
        }
        std::cout << '\n';
    }
    return 0;
}
