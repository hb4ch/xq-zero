#include "arena/arena.hpp"

#include <csignal>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    if (argc == 2) {
        const std::string arg = argv[1];
        if (arg == "-h" || arg == "--help") {
            xq::arena::print_usage(std::cout);
            return 0;
        }
    }
    std::string error;
    const auto config = xq::arena::parse_args(argc, argv, error);
    if (!config) {
        if (error == "help") {
            xq::arena::print_usage(std::cout);
            return 0;
        }
        std::cerr << "xq-arena: " << error << "\n\n";
        xq::arena::print_usage(std::cerr);
        return 2;
    }
    return xq::arena::run_arena(*config);
}
