#pragma once

#include "core/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace xq {

struct PgnTag {
    std::string name;
    std::string value;
};

struct PgnGame {
    std::vector<PgnTag> tags;
    std::vector<std::string> moves;  // ICCS move tokens
    std::string result = "*";

    const std::string* tag(std::string_view name) const {
        for (const PgnTag& item : tags) {
            if (item.name == name)
                return &item.value;
        }
        return nullptr;
    }
};

std::string format_pgn(const PgnGame& game);
std::optional<PgnGame> parse_pgn(std::string_view text, std::string* error = nullptr);
std::vector<PgnGame> parse_pgn_games(std::string_view text,
                                     std::string* error = nullptr);

}  // namespace xq
