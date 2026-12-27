#include "GenerationJobQueue.h"
#include "../../Core/Generation/RecipeValidator.h"

#include <exception>
#include <limits>
#include <utility>

namespace
{
    StarrySkies::Error MakeQueueError(
        StarrySkies::ErrorCode code,
        std::string message,
        std::string field)
    {
        StarrySkies::Error error;
        error.Code = code;
        error.Message = std::move(message);
        error.Field = std::move(field);
        return error;
    }
}

namespace StarrySkies
{
    GenerationJobQueue::GenerationJobQueue(IGenerationExecutor& executor)
        : Executor_(&executor)
    {
    }

    GenerationJobQueue::~GenerationJobQueue()
    {
        Shutdown();
    }

    Result<GenerationJobId> GenerationJobQueue::Submit(const GenerationRecipe& recipe)
    {
        const ValidationResult validation = RecipeValidator::Validate(recipe);
        if (validation.HasErrors())
        {
            const ValidationError& first = validation.Errors.front();
            return Result<GenerationJobId>::Failure(MakeQueueError(
                ErrorCode::InvalidArgument, first.Message, first.Field));
        }

        GenerationJobId candidateId = 0;
        GenerationJobId priorActiveId = 0;
        GenerationState priorState = GenerationState::Idle;
        std::optional<double> priorProgress;
        std::optional<Error> priorError;
        std::optional<GenerationCompletion> priorCompletion;
        bool priorCancellationRequested = false;

        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (Shutdown_)
            {
                return Result<GenerationJobId>::Failure(MakeQueueError(
                    ErrorCode::InvalidArgument, "GenerationJobQueue is shut down", "shutdown"));
            }
            if (LastIssuedId_ == std::numeric_limits<GenerationJobId>::max())
            {
                return Result<GenerationJobId>::Failure(MakeQueueError(
                    ErrorCode::InvalidArgument, "GenerationJobId overflow guard reached", "jobId"));
            }

            candidateId = LastIssuedId_ + 1;
            LastIssuedId_ = candidateId;

            priorActiveId = ActiveJobId_;
            priorState = State_;
            priorProgress = Progress_;
            priorError = LastError_;
            priorCompletion = std::move(Completion_);
            priorCancellationRequested = CancellationRequested_;

            ActiveJobId_ = candidateId;
            State_ = GenerationState::Generating;
            Progress_.reset();
            LastError_.reset();
            Completion_.reset();
            CancellationRequested_ = false;
        }

        GenerationCompletionCallback callback = [this](GenerationCompletion completion)
        {
            try
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                if (Shutdown_ || ActiveJobId_ == 0 || completion.JobId != ActiveJobId_ ||
                    (State_ != GenerationState::Generating && State_ != GenerationState::Cancelling) ||
                    Completion_.has_value())
                {
                    return;
                }
                Completion_ = std::move(completion);
            }
            catch (...)
            {
            }
        };

        Result<Unit> startResult = Result<Unit>::Failure(MakeQueueError(
            ErrorCode::Unknown, "Executor Start did not return", std::string("jobId")));
        try
        {
            startResult = Executor_->Start(candidateId, recipe, std::move(callback));
        }
        catch (const std::exception& ex)
        {
            startResult = Result<Unit>::Failure(MakeQueueError(
                ErrorCode::Unknown, std::string("Executor Start threw: ") + ex.what(), "jobId"));
        }
        catch (...)
        {
            startResult = Result<Unit>::Failure(MakeQueueError(
                ErrorCode::Unknown, "Executor Start threw an unknown exception.", "jobId"));
        }

        if (startResult.HasValue())
        {
            return Result<GenerationJobId>::Success(candidateId);
        }

        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (!Shutdown_ && ActiveJobId_ == candidateId)
            {
                ActiveJobId_ = priorActiveId;
                State_ = priorState;
                Progress_ = priorProgress;
                LastError_ = priorError;
                Completion_ = std::move(priorCompletion);
                CancellationRequested_ = priorCancellationRequested;
            }
        }
        return Result<GenerationJobId>::Failure(startResult.Error());
    }

    Result<Unit> GenerationJobQueue::CancelCurrent()
    {
        GenerationJobId cancelId = 0;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (Shutdown_ || ActiveJobId_ == 0)
            {
                return Result<Unit>::Success(Unit{});
            }
            cancelId = ActiveJobId_;
            Progress_.reset();
            if (Completion_.has_value())
            {
                Completion_.reset();
                ActiveJobId_ = 0;
                State_ = GenerationState::Idle;
                LastError_.reset();
                CancellationRequested_ = false;
            }
            else
            {
                CancellationRequested_ = true;
                State_ = GenerationState::Cancelling;
            }
        }

        Executor_->Cancel(cancelId);
        return Result<Unit>::Success(Unit{});
    }

    Result<Unit> GenerationJobQueue::Pump()
    {
        std::optional<GenerationCompletion> selected;
        CatalogListener listener;
        Catalog catalog{};

        GenerationJobId jobId = 0;
        {
            std::lock_guard<std::mutex> lock(Mutex_);
            if (!Completion_.has_value() || Shutdown_ || ActiveJobId_ == 0 ||
                Completion_->JobId != ActiveJobId_)
            {
                Completion_.reset();
                return Result<Unit>::Success(Unit{});
            }

            selected = std::move(Completion_);
            Completion_.reset();
            jobId = selected->JobId;

            const bool cancelled = CancellationRequested_ ||
                (selected->Outcome.HasError() && selected->Outcome.Error().Code == ErrorCode::Cancelled);
            if (cancelled)
            {
                ActiveJobId_ = 0;
                State_ = GenerationState::Idle;
                Progress_.reset();
                LastError_.reset();
                CancellationRequested_ = false;
                return Result<Unit>::Success(Unit{});
            }

            if (selected->Outcome.HasError())
            {
                LastError_ = selected->Outcome.Error();
                ActiveJobId_ = 0;
                State_ = GenerationState::Error;
                Progress_.reset();
                CancellationRequested_ = false;
                return Result<Unit>::Success(Unit{});
            }

            catalog = std::move(selected->Outcome.Value());
            ActiveJobId_ = 0;
            State_ = GenerationState::Idle;
            Progress_ = 1.0;
            LastError_.reset();
            CancellationRequested_ = false;
            listener = Listener_;
        }

        if (listener)
        {
            try
            {
                listener(jobId, catalog);
            }
            catch (...)
            {
            }
        }
        return Result<Unit>::Success(Unit{});
    }

    void GenerationJobQueue::Shutdown() noexcept
    {
        try
        {
            GenerationJobId cancelId = 0;
            {
                std::lock_guard<std::mutex> lock(Mutex_);
                if (Shutdown_)
                {
                    return;
                }
                Shutdown_ = true;
                cancelId = ActiveJobId_;
                ActiveJobId_ = 0;
                State_ = GenerationState::Idle;
                Progress_.reset();
                LastError_.reset();
                CancellationRequested_ = false;
                Completion_.reset();
                Listener_ = nullptr;
            }

            if (cancelId != 0)
            {
                Executor_->Cancel(cancelId);
            }
            Executor_->Shutdown();
        }
        catch (...)
        {
        }
    }

    void GenerationJobQueue::SetCatalogListener(CatalogListener listener)
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        Listener_ = std::move(listener);
    }

    GenerationState GenerationJobQueue::State() const noexcept
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        return State_;
    }

    GenerationJobId GenerationJobQueue::ActiveJobId() const noexcept
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        return ActiveJobId_;
    }

    std::optional<double> GenerationJobQueue::Progress() const noexcept
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        return Progress_;
    }

    std::optional<Error> GenerationJobQueue::LastError() const noexcept
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        return LastError_;
    }

    bool GenerationJobQueue::IsShutdown() const noexcept
    {
        std::lock_guard<std::mutex> lock(Mutex_);
        return Shutdown_;
    }
}
