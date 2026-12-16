#include "core/notation.hpp"

namespace xq {

std::string square_to_iccs(Square sq) {
    if (!is_square(sq))
        return {};
    std::string out;
    out += static_cast<char>('a' + file_of(sq));
    out += static_cast<char>('0' + rank_of(sq));
    return out;
}

std::optional<Square> square_from_iccs(std::string_view text) {
    if (text.size() != 2)
        return std::nullopt;
    if (text[0] < 'a' || text[0] > 'i')
        return std::nullopt;
    if (text[1] < '0' || text[1] > '9')
        return std::nullopt;
    return make_square(text[0] - 'a', text[1] - '0');
}

std::string move_to_iccs(Move move) {
    return square_to_iccs(move.from) + square_to_iccs(move.to);
}

std::optional<Move> move_from_iccs(std::string_view text) {
    if (text.size() != 4)
        return std::nullopt;
    const auto from = square_from_iccs(text.substr(0, 2));
    const auto to = square_from_iccs(text.substr(2, 2));
    if (!from || !to)
        return std::nullopt;
    return Move{*from, *to};
}

}  // namespace xq
