#pragma once

#include "types.hpp"

#include <optional>

namespace xq {

enum class Winner { Red, Black, Draw };

enum class EndReason {
    Checkmate,
    Stalemate,
    NaturalLimit,
    RepetitionPerpetualCheck,
    RepetitionPerpetualChase,
    RepetitionDraw,
    InsufficientMaterial,
    Timeout,
    IllegalMove,
    EngineCrash,
    Resign,
    MaxPlies
};

struct Outcome {
    Winner winner;
    EndReason reason;
    std::optional<Color> offender;

    bool operator==(const Outcome&) const = default;
};

inline const char* to_string(Winner winner) {
    switch (winner) {
    case Winner::Red: return "red";
    case Winner::Black: return "black";
    case Winner::Draw: return "draw";
    }
    return "unknown";
}

inline const char* to_string(EndReason reason) {
    switch (reason) {
    case EndReason::Checkmate: return "checkmate";
    case EndReason::Stalemate: return "stalemate";
    case EndReason::NaturalLimit: return "natural_limit";
    case EndReason::RepetitionPerpetualCheck: return "repetition_perpetual_check";
    case EndReason::RepetitionPerpetualChase: return "repetition_perpetual_chase";
    case EndReason::RepetitionDraw: return "repetition_draw";
    case EndReason::InsufficientMaterial: return "insufficient_material";
    case EndReason::Timeout: return "timeout";
    case EndReason::IllegalMove: return "illegal_move";
    case EndReason::EngineCrash: return "engine_crash";
    case EndReason::Resign: return "resign";
    case EndReason::MaxPlies: return "max_plies";
    }
    return "unknown";
}

}  // namespace xq
