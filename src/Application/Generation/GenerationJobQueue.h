#pragma once

#include "IGenerationExecutor.h"
#include "../../Core/State/GenerationState.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>

namespace StarrySkies
{
    class GenerationJobQueue final
    {
    public:
        using CatalogListener = std::function<void(GenerationJobId, const Catalog&)>;

        explicit GenerationJobQueue(IGenerationExecutor& executor);
        ~GenerationJobQueue();

        GenerationJobQueue(const GenerationJobQueue&) = delete;
        GenerationJobQueue& operator=(const GenerationJobQueue&) = delete;
        GenerationJobQueue(GenerationJobQueue&&) = delete;
        GenerationJobQueue& operator=(GenerationJobQueue&&) = delete;

        Result<GenerationJobId> Submit(const GenerationRecipe& recipe);
        Result<Unit> CancelCurrent();
        Result<Unit> Pump();
        void Shutdown() noexcept;
        void SetCatalogListener(CatalogListener listener);

        GenerationState State() const noexcept;
        GenerationJobId ActiveJobId() const noexcept;
        std::optional<double> Progress() const noexcept;
        std::optional<Error> LastError() const noexcept;
        bool IsShutdown() const noexcept;

    private:
        IGenerationExecutor* Executor_;
        mutable std::mutex Mutex_;
        GenerationJobId LastIssuedId_{0};
        GenerationJobId ActiveJobId_{0};
        GenerationState State_{GenerationState::Idle};
        std::optional<double> Progress_{std::nullopt};
        std::optional<Error> LastError_{std::nullopt};
        std::optional<GenerationCompletion> Completion_{std::nullopt};
        bool CancellationRequested_{false};
        bool Shutdown_{false};
        CatalogListener Listener_;
    };
}
