#include "StandardGenerationExecutor.h"

#include "Infrastructure/Catalog/CatalogConverter.h"

#include <TheStars/Core/Error.h>
#include <TheStars/Core/ProceduralCatalogGenerator.h>

#include <condition_variable>
#include <exception>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace
{
    using StarrySkies::Error;
    using StarrySkies::ErrorCode;
    using StarrySkies::GenerationCompletion;
    using StarrySkies::GenerationCompletionCallback;
    using StarrySkies::GenerationJobId;
    using StarrySkies::GenerationRecipe;
    using StarrySkies::Result;
    using StarrySkies::Unit;

    Error MakeExecutorError(ErrorCode code, std::string message, std::string field)
    {
        Error error;
        error.Code = code;
        error.Message = std::move(message);
        error.Field = std::move(field);
        return error;
    }

    Error MakeCancelledWorkError()
    {
        return MakeExecutorError(ErrorCode::Cancelled, "Generation cancelled.", "generation");
    }

    Error MapTheStarsError(const TheStars::Error& source)
    {
        Error error;
        switch (source.Code)
        {
        case TheStars::ErrorCode::Cancelled:
            error.Code = ErrorCode::Cancelled;
            break;
        case TheStars::ErrorCode::InvalidInput:
        case TheStars::ErrorCode::InvalidField:
        case TheStars::ErrorCode::ValidationFailed:
        case TheStars::ErrorCode::UnsupportedVersion:
        case TheStars::ErrorCode::InvalidSettings:
            error.Code = ErrorCode::InvalidArgument;
            break;
        default:
            error.Code = ErrorCode::Unknown;
            break;
        }
        error.Message = source.Message;
        error.Path = source.Path;
        error.Field = source.Field;
        error.PlatformCode = source.PlatformCode;
        if (source.SourceLine.has_value())
        {
            error.SourceLine = static_cast<std::size_t>(*source.SourceLine);
        }
        return error;
    }

    StarrySkies::GenerationWorkFn MakeDefaultWorkFn()
    {
        return [](const GenerationRecipe& recipe, const std::atomic<bool>& cancelFlag) -> Result<StarrySkies::Catalog>
        {
            const TheStars::GenerationRecipe tsRecipe = StarrySkies::ToTheStarsRecipe(recipe);
            auto generated = TheStars::ProceduralCatalogGenerator::Generate(tsRecipe, &cancelFlag);
            if (generated.HasValue())
            {
                return Result<StarrySkies::Catalog>::Success(
                    StarrySkies::ConvertCatalog(generated.Value()));
            }
            return Result<StarrySkies::Catalog>::Failure(MapTheStarsError(generated.Error()));
        };
    }
}

namespace StarrySkies
{
    struct StandardGenerationExecutor::Impl
    {
        struct PendingJob
        {
            GenerationJobId JobId = 0;
            GenerationRecipe Recipe{};
            GenerationCompletionCallback Completion;
            std::shared_ptr<std::atomic<bool>> CancelFlag;
        };

        explicit Impl(GenerationWorkFn workFn)
            : Work_(workFn ? std::move(workFn) : MakeDefaultWorkFn())
        {
            Worker_ = std::thread([this] { RunLoop(); });
        }

        ~Impl()
        {
            ShutdownWorker();
        }

        Result<Unit> Start(
            GenerationJobId jobId,
            const GenerationRecipe& recipe,
            GenerationCompletionCallback completion)
        {
            if (jobId == 0)
            {
                return Result<Unit>::Failure(MakeExecutorError(
                    ErrorCode::InvalidArgument, "GenerationJobId must be nonzero", "jobId"));
            }
            if (!completion)
            {
                return Result<Unit>::Failure(MakeExecutorError(
                    ErrorCode::InvalidArgument, "Completion callback must not be empty", "completion"));
            }

            PendingJob newPending{jobId, recipe, std::move(completion), std::make_shared<std::atomic<bool>>(false)};
            std::shared_ptr<std::atomic<bool>> supersededRunningFlag;
            std::shared_ptr<std::atomic<bool>> supersededPendingFlag;
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                if (ShutdownRequested_ || Joined_)
                {
                    return Result<Unit>::Failure(MakeExecutorError(
                        ErrorCode::InvalidArgument, "StandardGenerationExecutor is shut down", "shutdown"));
                }
                if (RunningJobId_ == jobId || (Pending_.has_value() && Pending_->JobId == jobId))
                {
                    return Result<Unit>::Failure(MakeExecutorError(
                        ErrorCode::InvalidArgument, "GenerationJobId already active in executor", "jobId"));
                }
                if (Pending_.has_value() && Pending_->CancelFlag)
                {
                    supersededPendingFlag = Pending_->CancelFlag;
                    supersededPendingFlag->store(true, std::memory_order_release);
                }
                Pending_ = std::move(newPending);
                if (RunningJobId_ != 0 && RunningCancelFlag_)
                {
                    supersededRunningFlag = RunningCancelFlag_;
                }
            }
            if (supersededRunningFlag)
            {
                supersededRunningFlag->store(true, std::memory_order_release);
                supersededRunningFlag->notify_all();
            }
            Cv_.notify_all();
            return Result<Unit>::Success(Unit{});
        }

        void Cancel(GenerationJobId jobId) noexcept
        {
            if (jobId == 0)
            {
                return;
            }
            try
            {
                std::shared_ptr<std::atomic<bool>> runningFlag;
                std::shared_ptr<std::atomic<bool>> pendingFlag;
                {
                    std::lock_guard<std::mutex> lock(Mutex_);
                    if (RunningJobId_ == jobId)
                    {
                        runningFlag = RunningCancelFlag_;
                    }
                    if (Pending_.has_value() && Pending_->JobId == jobId)
                    {
                        pendingFlag = Pending_->CancelFlag;
                    }
                }
                if (runningFlag)
                {
                    runningFlag->store(true, std::memory_order_release);
                    runningFlag->notify_all();
                }
                if (pendingFlag)
                {
                    pendingFlag->store(true, std::memory_order_release);
                    pendingFlag->notify_all();
                }
                Cv_.notify_all();
            }
            catch (...)
            {
            }
        }

        void ShutdownWorker() noexcept
        {
            try
            {
                if (Worker_.joinable() && Worker_.get_id() == std::this_thread::get_id())
                {
                    return;
                }

                std::lock_guard<std::mutex> shutdownGuard(ShutdownMutex_);
                {
                    std::lock_guard<std::mutex> lock(Mutex_);
                    if (Joined_)
                    {
                        return;
                    }
                    ShutdownRequested_ = true;
                }

                std::shared_ptr<std::atomic<bool>> runningFlag;
                std::shared_ptr<std::atomic<bool>> pendingFlag;
                {
                    std::lock_guard<std::mutex> lock(Mutex_);
                    runningFlag = RunningCancelFlag_;
                    if (Pending_.has_value() && Pending_->CancelFlag)
                    {
                        pendingFlag = Pending_->CancelFlag;
                    }
                }
                if (runningFlag)
                {
                    runningFlag->store(true, std::memory_order_release);
                    runningFlag->notify_all();
                }
                if (pendingFlag)
                {
                    pendingFlag->store(true, std::memory_order_release);
                    pendingFlag->notify_all();
                }
                Cv_.notify_all();

                if (Worker_.joinable())
                {
                    Worker_.join();
                }

                {
                    std::lock_guard<std::mutex> lock(Mutex_);
                    Joined_ = true;
                    Pending_.reset();
                    RunningJobId_ = 0;
                    RunningCancelFlag_.reset();
                }
            }
            catch (...)
            {
            }
        }

        void RunLoop() noexcept
        {
            while (true)
            {
                std::optional<PendingJob> localJob;
                {
                    std::unique_lock<std::mutex> lock(Mutex_);
                    Cv_.wait(lock, [this] { return ShutdownRequested_ || Pending_.has_value(); });
                    if (ShutdownRequested_)
                    {
                        Pending_.reset();
                        return;
                    }
                    localJob = std::move(Pending_);
                    Pending_.reset();
                    RunningJobId_ = localJob->JobId;
                    RunningCancelFlag_ = localJob->CancelFlag;
                }

                Result<Catalog> outcome = Result<Catalog>::Failure(MakeCancelledWorkError());
                try
                {
                    if (!localJob->CancelFlag->load(std::memory_order_acquire))
                    {
                        outcome = Work_(localJob->Recipe, *localJob->CancelFlag);
                    }
                }
                catch (const std::exception& ex)
                {
                    outcome = Result<Catalog>::Failure(MakeExecutorError(
                        ErrorCode::Unknown,
                        std::string("Generation work threw an exception: ") + ex.what(),
                        "generation"));
                }
                catch (...)
                {
                    outcome = Result<Catalog>::Failure(MakeExecutorError(
                        ErrorCode::Unknown,
                        "Generation work threw an unknown exception.",
                        "generation"));
                }

                bool deliverCallback = false;
                {
                    std::lock_guard<std::mutex> lock(Mutex_);
                    RunningJobId_ = 0;
                    RunningCancelFlag_.reset();
                    deliverCallback = !ShutdownRequested_;
                }
                if (!deliverCallback)
                {
                    return;
                }

                try
                {
                    GenerationCompletionCallback callback = std::move(localJob->Completion);
                    callback(GenerationCompletion{localJob->JobId, std::move(outcome)});
                }
                catch (...)
                {
                }
            }
        }

        GenerationWorkFn Work_;
        std::mutex Mutex_;
        std::mutex ShutdownMutex_;
        std::condition_variable Cv_;
        std::optional<PendingJob> Pending_;
        GenerationJobId RunningJobId_{0};
        std::shared_ptr<std::atomic<bool>> RunningCancelFlag_;
        bool ShutdownRequested_{false};
        bool Joined_{false};
        std::thread Worker_;
    };

    StandardGenerationExecutor::StandardGenerationExecutor()
        : Impl_(std::make_unique<Impl>(GenerationWorkFn{}))
    {
    }

    StandardGenerationExecutor::StandardGenerationExecutor(GenerationWorkFn workFn)
        : Impl_(std::make_unique<Impl>(std::move(workFn)))
    {
    }

    StandardGenerationExecutor::~StandardGenerationExecutor()
    {
        Shutdown();
    }

    Result<Unit> StandardGenerationExecutor::Start(
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        GenerationCompletionCallback completion)
    {
        return Impl_->Start(jobId, recipe, std::move(completion));
    }

    void StandardGenerationExecutor::Cancel(GenerationJobId jobId) noexcept
    {
        Impl_->Cancel(jobId);
    }

    void StandardGenerationExecutor::Shutdown() noexcept
    {
        Impl_->ShutdownWorker();
    }
}
