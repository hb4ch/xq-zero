#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    std::string name = "uci_fake";
    std::string moves_path;
    int delay_ms = 0;
    int crash_on_go = 0;
    int hang_on_go = 0;
    int garbage_on_go = 0;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "missing value for " << arg << '\n';
                std::exit(2);
            }
            return argv[++i];
        };
        try {
            if (arg == "--name")
                name = value();
            else if (arg == "--moves")
                moves_path = value();
            else if (arg == "--delay-ms")
                delay_ms = std::stoi(value());
            else if (arg == "--crash-on-go")
                crash_on_go = std::stoi(value());
            else if (arg == "--hang-on-go")
                hang_on_go = std::stoi(value());
            else if (arg == "--garbage-on-go")
                garbage_on_go = std::stoi(value());
            else {
                std::cerr << "unknown argument: " << arg << '\n';
                return 2;
            }
        } catch (...) {
            std::cerr << "invalid value for " << arg << '\n';
            return 2;
        }
    }

    std::vector<std::string> moves;
    if (!moves_path.empty()) {
        std::ifstream input(moves_path);
        if (!input) {
            std::cerr << "cannot open moves file: " << moves_path << '\n';
            return 2;
        }
        std::string line;
        while (std::getline(input, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            std::istringstream iss(line);
            std::string token;
            while (iss >> token) {
                if (!token.empty() && token.front() == '#')
                    break;
                moves.push_back(token);
            }
        }
    }

    int go_count = 0;
    std::size_t move_index = 0;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line == "uci") {
            std::cout << "id name " << name << '\n';
            std::cout << "id author xq\n";
            std::cout << "uciok\n" << std::flush;
        } else if (line == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (line == "ucinewgame") {
            go_count = 0;
            move_index = 0;
        } else if (line == "quit") {
            return 0;
        } else if (line.rfind("go", 0) == 0) {
            ++go_count;
            if (crash_on_go > 0 && go_count == crash_on_go)
                return 1;
            if (hang_on_go > 0 && go_count == hang_on_go) {
                for (;;)
                    std::this_thread::sleep_for(std::chrono::hours(1));
            }
            if (delay_ms > 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
            }
            if (garbage_on_go > 0 && go_count == garbage_on_go) {
                std::cout << "bestmove zzzz\n" << std::flush;
                continue;
            }
            if (move_index < moves.size()) {
                std::cout << "bestmove " << moves[move_index++] << '\n' << std::flush;
            } else {
                std::cout << "bestmove (none)\n" << std::flush;
            }
        }
        // position, setoption, stop, ponderhit, etc. are ignored.
    }
    return 0;
}
