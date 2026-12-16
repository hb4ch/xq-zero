#include "game/pgn.hpp"

#include "core/notation.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace xq {
namespace {

std::string trim(std::string text) {
    const auto not_space = [](unsigned char c) { return !std::isspace(c); };
    const auto begin = std::find_if(text.begin(), text.end(), not_space);
    const auto end = std::find_if(text.rbegin(), text.rend(), not_space).base();
    if (begin >= end)
        return {};
    return std::string(begin, end);
}

std::string escape_tag(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '\\' || c == '"')
            out += '\\';
        out += c;
    }
    return out;
}

bool parse_tag_line(const std::string& line, PgnTag& tag) {
    std::string text = trim(line);
    if (text.size() < 3 || text.front() != '[' || text.back() != ']')
        return false;
    text = trim(text.substr(1, text.size() - 2));
    std::size_t i = 0;
    while (i < text.size() && !std::isspace(static_cast<unsigned char>(text[i])))
        ++i;
    if (i == 0)
        return false;
    tag.name = text.substr(0, i);
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
        ++i;
    if (i >= text.size() || text[i] != '"')
        return false;
    ++i;
    std::string value;
    bool closed = false;
    while (i < text.size()) {
        const char c = text[i++];
        if (c == '\\') {
            if (i >= text.size())
                return false;
            value += text[i++];
        } else if (c == '"') {
            closed = true;
            break;
        } else {
            value += c;
        }
    }
    if (!closed)
        return false;
    while (i < text.size() && std::isspace(static_cast<unsigned char>(text[i])))
        ++i;
    if (i != text.size())
        return false;
    tag.value = std::move(value);
    return true;
}

bool is_move_number(std::string_view token) {
    if (token.empty())
        return false;
    for (char c : token) {
        if (!(c == '.' || (c >= '0' && c <= '9')))
            return false;
    }
    return true;
}

bool is_result_token(std::string_view token) {
    return token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*";
}

}  // namespace

std::string format_pgn(const PgnGame& game) {
    std::string out;
    for (const PgnTag& tag : game.tags) {
        out += '[';
        out += tag.name;
        out += " \"";
        out += escape_tag(tag.value);
        out += "\"]\n";
    }
    out += '\n';

    std::string result = !game.result.empty() ? game.result : "*";
    if (const std::string* result_tag = game.tag("Result"))
        result = *result_tag;
    std::string movetext;
    for (std::size_t i = 0; i < game.moves.size(); ++i) {
        if (i % 2 == 0) {
            if (!movetext.empty())
                movetext += ' ';
            movetext += std::to_string(i / 2 + 1);
            movetext += '.';
        }
        movetext += ' ';
        movetext += game.moves[i];
        if ((i + 1) % 16 == 0)
            movetext += '\n';
    }
    if (!movetext.empty())
        movetext += ' ';
    movetext += result;
    movetext += '\n';
    out += movetext;
    return out;
}

std::optional<PgnGame> parse_pgn(std::string_view text, std::string* error) {
    PgnGame game;
    std::vector<std::string> lines;
    {
        std::string current;
        for (char c : text) {
            if (c == '\n') {
                if (!current.empty() && current.back() == '\r')
                    current.pop_back();
                lines.push_back(std::move(current));
                current.clear();
            } else {
                current += c;
            }
        }
        if (!current.empty()) {
            if (current.back() == '\r')
                current.pop_back();
            lines.push_back(std::move(current));
        }
    }

    std::size_t line_index = 0;
    for (; line_index < lines.size(); ++line_index) {
        const std::string line = trim(lines[line_index]);
        if (line.empty())
            break;
        PgnTag tag;
        if (!parse_tag_line(line, tag)) {
            if (error)
                *error = "invalid PGN tag line: " + line;
            return std::nullopt;
        }
        game.tags.push_back(std::move(tag));
    }

    std::string movetext;
    for (; line_index < lines.size(); ++line_index) {
        movetext += lines[line_index];
        movetext += '\n';
    }

    std::istringstream iss(movetext);
    std::string token;
    bool saw_result = false;
    while (iss >> token) {
        if (is_result_token(token)) {
            game.result = token;
            saw_result = true;
            continue;
        }
        if (is_move_number(token))
            continue;
        if (move_from_iccs(token)) {
            game.moves.push_back(token);
            continue;
        }
        if (error)
            *error = "unexpected PGN movetext token: " + token;
        return std::nullopt;
    }
    if (!saw_result) {
        const std::string* result_tag = game.tag("Result");
        if (result_tag)
            game.result = *result_tag;
    }
    return game;
}

std::vector<PgnGame> parse_pgn_games(std::string_view text, std::string* error) {
    std::vector<PgnGame> games;
    std::size_t start = 0;
    while (start < text.size()) {
        // Find a blank line followed by a line starting with '['. That is the
        // boundary between two of our PGN games.
        std::size_t boundary = std::string_view::npos;
        for (std::size_t i = start; i < text.size(); ++i) {
            if (text[i] != '\n')
                continue;
            std::size_t j = i + 1;
            while (j < text.size() &&
                   (text[j] == ' ' || text[j] == '\t' || text[j] == '\r'))
                ++j;
            if (j >= text.size() || text[j] != '\n')
                continue;
            std::size_t k = j + 1;
            while (k < text.size() &&
                   (text[k] == ' ' || text[k] == '\t' || text[k] == '\r' ||
                    text[k] == '\n'))
                ++k;
            if (k < text.size() && text[k] == '[') {
                boundary = k;
                break;
            }
        }
        const std::string_view part =
            text.substr(start, boundary == std::string_view::npos
                                   ? std::string_view::npos
                                   : boundary - start);
        if (!trim(std::string(part)).empty()) {
            auto game = parse_pgn(part, error);
            if (!game)
                return {};
            games.push_back(std::move(*game));
        }
        if (boundary == std::string_view::npos)
            break;
        start = boundary;
    }
    return games;
}

}  // namespace xq
