#pragma once

#include <cstdint>

namespace StarrySkies
{
    enum class GenerationState
    {
        Idle,
        Generating,
        Cancelling,
        Saving,
        Error
    };

    [[nodiscard]] constexpr bool CanTransition(GenerationState from, GenerationState to) noexcept
    {
        switch (from)
        {
        case GenerationState::Idle:
            return to == GenerationState::Generating;
        case GenerationState::Generating:
            return to == GenerationState::Saving
                || to == GenerationState::Idle
                || to == GenerationState::Cancelling
                || to == GenerationState::Error;
        case GenerationState::Cancelling:
            return to == GenerationState::Idle
                || to == GenerationState::Generating
                || to == GenerationState::Error;
        case GenerationState::Saving:
            return to == GenerationState::Idle || to == GenerationState::Error;
        case GenerationState::Error:
            return to == GenerationState::Idle || to == GenerationState::Generating;
        }
        return false;
    }

    [[nodiscard]] constexpr bool TryTransition(
        GenerationState from,
        GenerationState to,
        GenerationState& next) noexcept
    {
        if (!CanTransition(from, to))
        {
            return false;
        }
        next = to;
        return true;
    }

    [[nodiscard]] constexpr bool CanPublishResult(
        std::uint64_t resultRequestId,
        std::uint64_t activeRequestId,
        GenerationState state) noexcept
    {
        return resultRequestId != 0
            && resultRequestId == activeRequestId
            && (state == GenerationState::Generating || state == GenerationState::Saving);
    }
}
