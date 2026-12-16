#pragma once

#include "types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace xq {

// ICCS notation: files a-i, ranks 0-9, red's back rank is rank 0.
// Examples: "b0c2", "h2e2".
std::string square_to_iccs(Square sq);
std::optional<Square> square_from_iccs(std::string_view text);
std::string move_to_iccs(Move move);
std::optional<Move> move_from_iccs(std::string_view text);

}  // namespace xq
