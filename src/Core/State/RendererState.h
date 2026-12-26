#pragma once

namespace StarrySkies
{
    enum class RendererState
    {
        Initializing,
        Active,
        VanillaFallback,
        UnsupportedRuntime
    };

    [[nodiscard]] constexpr bool CanTransition(RendererState from, RendererState to) noexcept
    {
        switch (from)
        {
        case RendererState::Initializing:
            return to == RendererState::Active
                || to == RendererState::VanillaFallback
                || to == RendererState::UnsupportedRuntime;
        case RendererState::Active:
            return to == RendererState::VanillaFallback
                || to == RendererState::UnsupportedRuntime;
        case RendererState::VanillaFallback:
            return to == RendererState::Initializing;
        case RendererState::UnsupportedRuntime:
            return false;
        }
        return false;
    }

    [[nodiscard]] constexpr bool TryTransition(
        RendererState from,
        RendererState to,
        RendererState& next) noexcept
    {
        if (!CanTransition(from, to))
        {
            return false;
        }
        next = to;
        return true;
    }
}
