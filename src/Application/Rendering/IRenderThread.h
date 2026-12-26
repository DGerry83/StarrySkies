#pragma once

#include "Application/Persistence/Result.h"

#include <functional>

namespace StarrySkies
{
    // Synchronous bounded owner-thread execution for cold publication.
    // Implementations must not execute task or call Reject when IsRenderThread() is false;
    // they return Result<Unit>::Failure with ErrorCode::InvalidArgument instead.
    class IRenderThread
    {
    public:
        virtual ~IRenderThread() = default;

        [[nodiscard]] virtual bool IsRenderThread() const noexcept = 0;
        virtual Result<Unit> Invoke(std::function<Result<Unit>()> task) = 0;
        virtual Unit Reject(const Error& reason) = 0;
    };
}
