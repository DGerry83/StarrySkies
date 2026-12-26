#include "Core/State/CatalogState.h"
#include "Core/State/GenerationState.h"
#include "Core/State/RendererState.h"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string_view>
#include <utility>

namespace
{
    using StarrySkies::CanPublishResult;
    using StarrySkies::CanTransition;
    using StarrySkies::CatalogState;
    using StarrySkies::GenerationState;
    using StarrySkies::RendererState;
    using StarrySkies::RetainsPreviousReadyCatalog;
    using StarrySkies::ShouldUseVanillaFallback;
    using StarrySkies::TryTransition;

    static_assert(noexcept(CanTransition(RendererState::Initializing, RendererState::Active)));
    static_assert(noexcept(CanTransition(CatalogState::Loading, CatalogState::Ready)));
    static_assert(noexcept(CanTransition(GenerationState::Idle, GenerationState::Generating)));
    static_assert(noexcept(TryTransition(RendererState::Initializing, RendererState::Active, std::declval<RendererState&>())));
    static_assert(noexcept(RetainsPreviousReadyCatalog(CatalogState::Loading)));
    static_assert(noexcept(ShouldUseVanillaFallback(CatalogState::Failed, false)));
    static_assert(noexcept(CanPublishResult(1, 1, GenerationState::Generating)));

    static_assert(CanTransition(RendererState::Initializing, RendererState::Active));
    static_assert(!CanTransition(RendererState::UnsupportedRuntime, RendererState::Active));
    static_assert(CanTransition(CatalogState::Loading, CatalogState::Ready));
    static_assert(!CanTransition(CatalogState::Ready, CatalogState::Failed));
    static_assert(RetainsPreviousReadyCatalog(CatalogState::Loading));
    static_assert(!ShouldUseVanillaFallback(CatalogState::Failed, true));
    static_assert(ShouldUseVanillaFallback(CatalogState::Failed, false));
    static_assert(CanPublishResult(7, 7, GenerationState::Generating));
    static_assert(CanPublishResult(7, 7, GenerationState::Saving));
    static_assert(!CanPublishResult(7, 8, GenerationState::Generating));
    static_assert(!CanPublishResult(0, 0, GenerationState::Saving));

    int g_failures = 0;

    void Expect(bool condition, std::string_view name)
    {
        if (condition)
        {
            std::cout << "PASS: " << name << '\n';
        }
        else
        {
            ++g_failures;
            std::cout << "FAIL: " << name << '\n';
        }
    }

    template <typename T, std::size_t N>
    void CheckTransitionMatrix(
        const T (&states)[N],
        const bool (&expected)[N][N],
        std::string_view label)
    {
        bool matrixOk = true;
        bool tryOk = true;
        for (std::size_t i = 0; i < N; ++i)
        {
            for (std::size_t j = 0; j < N; ++j)
            {
                if (CanTransition(states[i], states[j]) != expected[i][j])
                {
                    matrixOk = false;
                }
                T next = states[i];
                const bool accepted = TryTransition(states[i], states[j], next);
                if (accepted != expected[i][j])
                {
                    tryOk = false;
                }
                if (expected[i][j])
                {
                    if (!accepted || next != states[j])
                    {
                        tryOk = false;
                    }
                }
                else if (next != states[i])
                {
                    tryOk = false;
                }
            }
        }
        Expect(matrixOk, std::string(label) + " CanTransition full matrix");
        Expect(tryOk, std::string(label) + " TryTransition legal commit and illegal no-mutation");
    }

    void TestRendererStates()
    {
        constexpr RendererState states[] = {
            RendererState::Initializing,
            RendererState::Active,
            RendererState::VanillaFallback,
            RendererState::UnsupportedRuntime
        };
        // Row order: Initializing, Active, VanillaFallback, UnsupportedRuntime
        constexpr bool expected[4][4] = {
            { false, true,  true,  true  },
            { false, false, true,  true  },
            { true,  false, false, false },
            { false, false, false, false }
        };
        CheckTransitionMatrix(states, expected, "Renderer");

        RendererState state = RendererState::Initializing;
        RendererState next = state;
        const bool reachedActive = TryTransition(state, RendererState::Active, next);
        Expect(reachedActive && next == RendererState::Active, "Renderer success Initializing->Active");

        state = RendererState::Initializing;
        const bool initDeviceFailure = TryTransition(state, RendererState::VanillaFallback, next);
        Expect(initDeviceFailure && next == RendererState::VanillaFallback, "Renderer initialization device failure -> VanillaFallback");

        state = RendererState::Active;
        const bool activeDeviceLoss = TryTransition(state, RendererState::VanillaFallback, next);
        Expect(activeDeviceLoss && next == RendererState::VanillaFallback, "Renderer Active device failure -> VanillaFallback");

        bool recoverySkipsInit = CanTransition(RendererState::VanillaFallback, RendererState::Active);
        const bool recoveryToInit = CanTransition(RendererState::VanillaFallback, RendererState::Initializing);
        Expect(!recoverySkipsInit && recoveryToInit, "Renderer recovery requires VanillaFallback->Initializing before Active");

        bool unsupportedReachesActive = false;
        for (RendererState s : states)
        {
            if (CanTransition(s, RendererState::UnsupportedRuntime))
            {
                RendererState unsupported = RendererState::UnsupportedRuntime;
                for (RendererState target : states)
                {
                    unsupportedReachesActive = unsupportedReachesActive || CanTransition(unsupported, target);
                }
                unsupportedReachesActive = unsupportedReachesActive || CanTransition(RendererState::UnsupportedRuntime, RendererState::Active);
            }
        }
        unsupportedReachesActive = unsupportedReachesActive
            || CanTransition(RendererState::UnsupportedRuntime, RendererState::Active);
        Expect(!unsupportedReachesActive, "Renderer UnsupportedRuntime terminal and never reaches Active");
    }

    void TestCatalogStates()
    {
        constexpr CatalogState states[] = {
            CatalogState::Loading,
            CatalogState::Ready,
            CatalogState::Failed
        };
        // Row order: Loading, Ready, Failed
        constexpr bool expected[3][3] = {
            { false, true,  true  },
            { true,  false, false },
            { true,  false, false }
        };
        CheckTransitionMatrix(states, expected, "Catalog");

        Expect(RetainsPreviousReadyCatalog(CatalogState::Loading)
                && !RetainsPreviousReadyCatalog(CatalogState::Ready)
                && RetainsPreviousReadyCatalog(CatalogState::Failed),
            "Catalog RetainsPreviousReadyCatalog truth table");

        Expect(!ShouldUseVanillaFallback(CatalogState::Loading, false)
                && !ShouldUseVanillaFallback(CatalogState::Loading, true)
                && !ShouldUseVanillaFallback(CatalogState::Ready, false)
                && !ShouldUseVanillaFallback(CatalogState::Ready, true)
                && ShouldUseVanillaFallback(CatalogState::Failed, false)
                && !ShouldUseVanillaFallback(CatalogState::Failed, true),
            "Catalog ShouldUseVanillaFallback truth table (Failed && !hasPreviousReady only)");

        CatalogState state = CatalogState::Ready;
        CatalogState next = state;
        const bool beginReload = TryTransition(state, CatalogState::Loading, next);
        const bool retainedOnLoading = RetainsPreviousReadyCatalog(next)
            && !ShouldUseVanillaFallback(next, true);
        const bool failReload = TryTransition(next, CatalogState::Failed, next);
        const bool retainedOnFailure = RetainsPreviousReadyCatalog(next)
            && !ShouldUseVanillaFallback(next, true);
        const bool vanillaWithoutPrevious = ShouldUseVanillaFallback(CatalogState::Failed, false);
        Expect(beginReload && retainedOnLoading && failReload && retainedOnFailure && vanillaWithoutPrevious,
            "Catalog previous-catalog retention across reload failure vs no previous ready");
    }

    void TestGenerationStates()
    {
        constexpr GenerationState states[] = {
            GenerationState::Idle,
            GenerationState::Generating,
            GenerationState::Cancelling,
            GenerationState::Saving,
            GenerationState::Error
        };
        // Row order: Idle, Generating, Cancelling, Saving, Error
        constexpr bool expected[5][5] = {
            { false, true,  false, false, false },
            { true,  false, true,  true,  true  },
            { true,  true,  false, false, true  },
            { true,  false, false, false, true  },
            { true,  true,  false, false, false }
        };
        CheckTransitionMatrix(states, expected, "Generation");

        Expect(CanPublishResult(42, 42, GenerationState::Generating)
                && CanPublishResult(42, 42, GenerationState::Saving)
                && !CanPublishResult(42, 42, GenerationState::Idle)
                && !CanPublishResult(42, 42, GenerationState::Cancelling)
                && !CanPublishResult(42, 42, GenerationState::Error),
            "Generation CanPublishResult state gating for matching nonzero IDs");

        bool staleRejectedEverywhere = true;
        for (GenerationState s : states)
        {
            staleRejectedEverywhere = staleRejectedEverywhere
                && !CanPublishResult(41, 42, s)
                && !CanPublishResult(0, 0, s)
                && !CanPublishResult(0, 42, s)
                && !CanPublishResult(42, 0, s);
        }
        Expect(staleRejectedEverywhere, "Generation stale, zero, and mismatched request IDs rejected in all states");

        std::uint64_t activeRequestId = 100;
        GenerationState state = GenerationState::Idle;
        GenerationState next = state;
        const bool startedInitial = TryTransition(state, GenerationState::Generating, next);
        state = next;

        // Supersession: request 101 cancels/supersedes request 100 via Cancelling -> Generating.
        const bool toCancelling = TryTransition(state, GenerationState::Cancelling, next);
        state = next;
        activeRequestId = 101;
        const bool toNewGenerating = TryTransition(state, GenerationState::Generating, next);
        state = next;
        const bool lateOldRejected = !CanPublishResult(100, activeRequestId, state);
        const bool currentGeneratingPublishes = CanPublishResult(101, activeRequestId, state);
        Expect(startedInitial && toCancelling && toNewGenerating && lateOldRejected && currentGeneratingPublishes,
            "Generation supersession: Cancelling->Generating rejects late old result and accepts newest");

        const bool toSaving = TryTransition(state, GenerationState::Saving, next);
        state = next;
        const bool savingPublishesCurrent = CanPublishResult(101, activeRequestId, state);
        const bool lateOldRejectedInSaving = !CanPublishResult(100, activeRequestId, state);
        const bool savedToIdle = TryTransition(state, GenerationState::Idle, next);
        state = next;
        const bool idleDoesNotPublish = !CanPublishResult(101, activeRequestId, state);
        Expect(toSaving && savingPublishesCurrent && lateOldRejectedInSaving && savedToIdle && idleDoesNotPublish,
            "Generation Generating->Saving->Idle result publication lifecycle");

        // Cancelled late result never publishes even if cancellation completed to Idle.
        const bool cancelStart = TryTransition(GenerationState::Idle, GenerationState::Generating, next);
        state = next;
        const bool cancelToCancelling = TryTransition(state, GenerationState::Cancelling, next);
        state = next;
        const bool cancellingBlocks = !CanPublishResult(200, 200, state);
        const bool cancelToIdle = TryTransition(state, GenerationState::Idle, next);
        state = next;
        Expect(cancelStart && cancelToCancelling && cancelToIdle
                && cancellingBlocks && !CanPublishResult(200, 200, state),
            "Generation cancelled request late result never publishes");

        // Error path and retry.
        const bool errorStart = TryTransition(GenerationState::Idle, GenerationState::Generating, next);
        state = next;
        const bool toError = TryTransition(state, GenerationState::Error, next);
        state = next;
        const bool errorBlocksPublish = !CanPublishResult(300, 300, state);
        const bool retryFromError = TryTransition(state, GenerationState::Generating, next);
        Expect(errorStart && toError && errorBlocksPublish && retryFromError && next == GenerationState::Generating,
            "Generation Error transition blocks publication and allows retry");
    }
}

int main()
{
    TestRendererStates();
    TestCatalogStates();
    TestGenerationStates();

    if (g_failures != 0)
    {
        std::cout << "StateTests FAILED: " << g_failures << " failure(s)\n";
        return 1;
    }

    std::cout << "PASS: StateTests (all renderer, catalog, and generation state checks passed)\n";
    return 0;
}
