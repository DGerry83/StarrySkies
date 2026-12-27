#pragma once

#include "../../Core/Catalog/Catalog.h"
#include "../../Core/Generation/GenerationRecipe.h"
#include "../Persistence/Result.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

namespace StarrySkies
{
    using GenerationJobId = std::uint64_t;

    struct GenerationCompletion
    {
        GenerationJobId JobId = 0;
        Result<Catalog> Outcome = Result<Catalog>::Failure(
            Error{ErrorCode::Unknown, "Generation job has no result.", std::nullopt, std::string("job")});
    };

    using GenerationCompletionCallback = std::function<void(GenerationCompletion)>;

    class IGenerationExecutor
    {
    public:
        IGenerationExecutor() = default;
        virtual ~IGenerationExecutor() = default;

        IGenerationExecutor(const IGenerationExecutor&) = delete;
        IGenerationExecutor& operator=(const IGenerationExecutor&) = delete;
        IGenerationExecutor(IGenerationExecutor&&) = delete;
        IGenerationExecutor& operator=(IGenerationExecutor&&) = delete;

        virtual Result<Unit> Start(
            GenerationJobId jobId,
            const GenerationRecipe& recipe,
            GenerationCompletionCallback completion) = 0;

        virtual void Cancel(GenerationJobId jobId) noexcept = 0;

        // Precondition: caller is not the executor's worker thread. No callback runs after return.
        virtual void Shutdown() noexcept = 0;
    };
}
