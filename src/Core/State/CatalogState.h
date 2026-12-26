#pragma once

namespace StarrySkies
{
    enum class CatalogState
    {
        Loading,
        Ready,
        Failed
    };

    [[nodiscard]] constexpr bool CanTransition(CatalogState from, CatalogState to) noexcept
    {
        switch (from)
        {
        case CatalogState::Loading:
            return to == CatalogState::Ready || to == CatalogState::Failed;
        case CatalogState::Ready:
            return to == CatalogState::Loading;
        case CatalogState::Failed:
            return to == CatalogState::Loading;
        }
        return false;
    }

    [[nodiscard]] constexpr bool TryTransition(
        CatalogState from,
        CatalogState to,
        CatalogState& next) noexcept
    {
        if (!CanTransition(from, to))
        {
            return false;
        }
        next = to;
        return true;
    }

    [[nodiscard]] constexpr bool RetainsPreviousReadyCatalog(CatalogState state) noexcept
    {
        return state == CatalogState::Loading || state == CatalogState::Failed;
    }

    [[nodiscard]] constexpr bool ShouldUseVanillaFallback(
        CatalogState state,
        bool hasPreviousReady) noexcept
    {
        return state == CatalogState::Failed && !hasPreviousReady;
    }
}
