#pragma once

#include "Application/Generation/IGenerationExecutor.h"

#include <atomic>
#include <functional>
#include <memory>

namespace StarrySkies
{
    using GenerationWorkFn = std::function<Result<Catalog>(const GenerationRecipe&, const std::atomic<bool>&)>;

    class StandardGenerationExecutor final : public IGenerationExecutor
    {
    public:
        StandardGenerationExecutor();
        explicit StandardGenerationExecutor(GenerationWorkFn workFn);
        ~StandardGenerationExecutor() override;

        StandardGenerationExecutor(const StandardGenerationExecutor&) = delete;
        StandardGenerationExecutor& operator=(const StandardGenerationExecutor&) = delete;
        StandardGenerationExecutor(StandardGenerationExecutor&&) = delete;
        StandardGenerationExecutor& operator=(StandardGenerationExecutor&&) = delete;

        Result<Unit> Start(
            GenerationJobId jobId,
            const GenerationRecipe& recipe,
            GenerationCompletionCallback completion) override;
        void Cancel(GenerationJobId jobId) noexcept override;
        void Shutdown() noexcept override;

    private:
        struct Impl;
        std::unique_ptr<Impl> Impl_;
    };
}
