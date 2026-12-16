#include "core/notation.hpp"
#include "core/position.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

int main(int argc, char** argv) {
    int depth = 1;
    bool divide = false;
    std::string fen(xq::START_FEN);

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "-d" || arg == "--depth") {
            if (++i >= argc) {
                std::cerr << "missing depth\n";
                return 2;
            }
            depth = std::atoi(argv[i]);
        } else if (arg == "--divide") {
            divide = true;
        } else if (arg == "-h" || arg == "--help") {
            std::cout << "usage: xq-perft [-d depth] [--divide] [FEN]\n";
            return 0;
        } else {
            fen = arg;
        }
    }
    if (depth < 1) {
        std::cerr << "depth must be >= 1\n";
        return 2;
    }

    std::string error;
    auto pos = xq::parse_fen(fen, &error);
    if (!pos) {
        std::cerr << "bad FEN: " << error << '\n';
        return 1;
    }

    if (divide) {
        std::vector<std::pair<std::string, std::uint64_t>> rows;
        for (const xq::Move move : xq::legal_moves(*pos)) {
            xq::Position next = *pos;
            xq::apply_light(next, move);
            const std::uint64_t nodes =
                depth == 1 ? 1 : xq::perft(next, depth - 1);
            rows.emplace_back(xq::move_to_iccs(move), nodes);
        }
        std::sort(rows.begin(), rows.end());
        std::uint64_t total = 0;
        for (const auto& [text, nodes] : rows) {
            std::cout << text << ": " << nodes << '\n';
            total += nodes;
        }
        std::cout << "total: " << total << '\n';
    } else {
        std::cout << xq::perft(*pos, depth) << '\n';
    }
    return 0;
}
