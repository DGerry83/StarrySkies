#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IGenerationExecutor.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_abstract_v<IGenerationExecutor>);
    static_assert(!std::is_copy_constructible_v<GenerationJobQueue>);
    static_assert(std::is_same_v<
        decltype(&IGenerationExecutor::Start),
        Result<Unit> (IGenerationExecutor::*)(
            GenerationJobId, const GenerationRecipe&, GenerationCompletionCallback)>);
    static_assert(std::is_same_v<
        decltype(&IGenerationExecutor::Cancel),
        void (IGenerationExecutor::*)(GenerationJobId) noexcept>);
    static_assert(std::is_same_v<
        decltype(&IGenerationExecutor::Shutdown),
        void (IGenerationExecutor::*)() noexcept>);
    static_assert(std::is_same_v<
        decltype(&GenerationJobQueue::Submit),
        Result<GenerationJobId> (GenerationJobQueue::*)(const GenerationRecipe&)>);
    static_assert(std::is_same_v<
        decltype(&GenerationJobQueue::Pump),
        Result<Unit> (GenerationJobQueue::*)()>);
    static_assert(std::is_same_v<
        decltype(&GenerationJobQueue::Shutdown),
        void (GenerationJobQueue::*)() noexcept>);

    int g_checks = 0;
    int g_failures = 0;
    int g_casesPassed = 0;
    int g_casesRun = 0;

    void Expect(bool condition, std::string_view detail)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::cout << "FAIL_DETAIL: " << detail << '\n';
        }
    }

    void RunCase(const char* name, void (*fn)())
    {
        ++g_casesRun;
        const int failuresBefore = g_failures;
        fn();
        if (g_failures == failuresBefore)
        {
            ++g_casesPassed;
            std::cout << "PASS: " << name << '\n';
        }
        else
        {
            std::cout << "FAIL: " << name << '\n';
        }
    }

    Error MakeError(ErrorCode code, const std::string& message, const std::string& field)
    {
        Error error;
        error.Code = code;
        error.Message = message;
        error.Field = field;
        return error;
    }

    Catalog MakeCatalog(int seed)
    {
        Catalog catalog{};
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.DisplayName = "Generated-" + std::to_string(seed);
        catalog.Metadata.GenerationSeed = seed;
        StarRecord star{};
        star.ApparentMagnitude = 1.5F;
        catalog.Stars.push_back(star);
        return catalog;
    }

    class FakeExecutor final : public IGenerationExecutor
    {
    public:
        struct StartRecord
        {
            GenerationJobId JobId = 0;
            GenerationRecipe Recipe{};
            GenerationCompletionCallback Callback;
        };

        Result<Unit> Start(
            GenerationJobId jobId,
            const GenerationRecipe& recipe,
            GenerationCompletionCallback completion) override
        {
            std::optional<Error> error;
            bool throwNow = false;
            std::optional<Result<Catalog>> syncOutcome;
            GenerationCompletionCallback callbackCopy;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                ++startCalls_;
                if (failNextStart_.has_value())
                {
                    error = failNextStart_;
                    failNextStart_.reset();
                }
                if (throwNextStart_)
                {
                    throwNextStart_ = false;
                    throwNow = true;
                }
                if (!error.has_value() && !throwNow)
                {
                    records_.push_back(StartRecord{jobId, recipe, completion});
                    callbackCopy = completion;
                    syncOutcome = synchronousOutcome_;
                    synchronousOutcome_.reset();
                }
            }

            if (throwNow)
            {
                throw std::runtime_error("fake Start threw");
            }
            if (error.has_value())
            {
                return Result<Unit>::Failure(*error);
            }
            if (syncOutcome.has_value() && callbackCopy)
            {
                callbackCopy(GenerationCompletion{jobId, std::move(*syncOutcome)});
            }
            return Result<Unit>::Success(Unit{});
        }

        void Cancel(GenerationJobId jobId) noexcept override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            cancels_.push_back(jobId);
        }

        void Shutdown() noexcept override
        {
            std::lock_guard<std::mutex> lock(mutex_);
            ++shutdownCalls_;
        }

        void FailNextStart(Error error)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            failNextStart_ = std::move(error);
        }

        void ThrowNextStart()
        {
            std::lock_guard<std::mutex> lock(mutex_);
            throwNextStart_ = true;
        }

        void CompleteNextSynchronously(Result<Catalog> outcome)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            synchronousOutcome_ = std::move(outcome);
        }

        void Emit(GenerationJobId jobId, Result<Catalog> outcome)
        {
            EmitCompletion(GenerationCompletion{jobId, std::move(outcome)});
        }

        void EmitCompletion(GenerationCompletion completion)
        {
            GenerationCompletionCallback callback;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                for (auto it = records_.rbegin(); it != records_.rend(); ++it)
                {
                    if (it->JobId == completion.JobId)
                    {
                        callback = it->Callback;
                        break;
                    }
                }
            }
            if (callback)
            {
                callback(std::move(completion));
            }
        }

        void InvokeStoredCallbackRaw(std::size_t recordIndex, GenerationCompletion completion)
        {
            GenerationCompletionCallback callback;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (recordIndex < records_.size())
                {
                    callback = records_[recordIndex].Callback;
                }
            }
            if (callback)
            {
                callback(std::move(completion));
            }
        }

        int StartCalls() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return startCalls_;
        }

        int RecordCount() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return static_cast<int>(records_.size());
        }

        std::vector<GenerationJobId> Cancels() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return cancels_;
        }

        int ShutdownCalls() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return shutdownCalls_;
        }

    private:
        mutable std::mutex mutex_;
        std::vector<StartRecord> records_;
        std::vector<GenerationJobId> cancels_;
        std::optional<Error> failNextStart_;
        std::optional<Result<Catalog>> synchronousOutcome_;
        int startCalls_{0};
        int shutdownCalls_{0};
        bool throwNextStart_{false};
    };

    void CaseInterfaceAndInitialState()
    {
        Expect(static_cast<int>(ErrorCode::Unknown) == 0, "ErrorCode::Unknown ordinal unchanged");
        Expect(static_cast<int>(ErrorCode::CanonicalizeFailed) == 16, "CanonicalizeFailed ordinal unchanged");
        Expect(static_cast<int>(ErrorCode::Cancelled) == 17, "Cancelled appended at ordinal 17");

        FakeExecutor executor;
        GenerationJobQueue queue(executor);
        Expect(queue.State() == GenerationState::Idle, "initial state Idle");
        Expect(queue.ActiveJobId() == 0, "initial active ID 0");
        Expect(!queue.Progress().has_value(), "initial progress indeterminate");
        Expect(!queue.LastError().has_value(), "initial LastError empty");
        Expect(!queue.IsShutdown(), "initial IsShutdown false");
        Expect(queue.Pump().HasValue(), "initial Pump Success");
    }

    void CaseValidationRejectionPreservesPrior()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);

        GenerationRecipe invalid{};
        invalid.SchemaVersion = 2;
        auto bad = queue.Submit(invalid);
        Expect(bad.HasError() && bad.Error().Code == ErrorCode::InvalidArgument,
            "invalid recipe rejected with InvalidArgument");
        Expect(bad.Error().Field.has_value() && *bad.Error().Field == "recipe.schemaVersion",
            "invalid recipe reports first validation field");
        Expect(executor.RecordCount() == 0, "invalid recipe never reaches executor");
        Expect(queue.State() == GenerationState::Idle && queue.ActiveJobId() == 0,
            "invalid recipe on idle queue leaves Idle");

        auto good = queue.Submit(GenerationRecipe{});
        Expect(good.HasValue() && good.Value() == 1u, "valid recipe assigned ID 1");
        Expect(queue.State() == GenerationState::Generating && queue.ActiveJobId() == 1u,
            "accepted submit enters Generating with active ID");

        GenerationRecipe crossInvalid{};
        crossInvalid.Settings.MinMagnitude = 3.0F;
        crossInvalid.Settings.MaxMagnitude = 4.0F;
        auto badCross = queue.Submit(crossInvalid);
        Expect(badCross.HasError() && badCross.Error().Code == ErrorCode::InvalidArgument,
            "cross-field invalid recipe rejected");
        Expect(badCross.Error().Field.has_value() && *badCross.Error().Field == "generation.maxMagnitude",
            "cross-field error field is generation.maxMagnitude");
        Expect(executor.RecordCount() == 1 && executor.Cancels().empty(),
            "rejected submit does not cancel or replace prior executor job");
        Expect(queue.ActiveJobId() == 1u && queue.State() == GenerationState::Generating,
            "rejected submit preserves prior active job");

        const Error failure = MakeError(ErrorCode::Unknown, "generator failed", "generation");
        executor.Emit(1u, Result<Catalog>::Failure(failure));
        Expect(queue.Pump().HasValue(), "Pump handles failure with Success return");
        Expect(queue.State() == GenerationState::Error && queue.LastError().has_value() &&
            queue.LastError().value() == failure, "latest failure enters Error and stores LastError");

        auto badWhileError = queue.Submit(invalid);
        Expect(badWhileError.HasError() && queue.State() == GenerationState::Error &&
            queue.LastError().has_value() && queue.LastError().value() == failure,
            "invalid submit while Error preserves prior error state");
    }

    void CaseMonotonicIdsAcrossOutcomes()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);

        auto id1 = queue.Submit(GenerationRecipe{});
        Expect(id1.HasValue() && id1.Value() == 1u, "first ID is 1");
        Expect(queue.CancelCurrent().HasValue(), "CancelCurrent returns Success");
        Expect(queue.State() == GenerationState::Cancelling && queue.ActiveJobId() == 1u,
            "CancelCurrent enters Cancelling with active ID retained");

        GenerationRecipe recipeB{};
        recipeB.Settings.Seed = 77;
        auto id2 = queue.Submit(recipeB);
        Expect(id2.HasValue() && id2.Value() == 2u, "replacement from Cancelling gets ID 2");
        Expect(queue.State() == GenerationState::Generating && queue.ActiveJobId() == 2u,
            "replacement from Cancelling enters Generating");

        executor.Emit(1u, Result<Catalog>::Success(MakeCatalog(10)));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Generating &&
            queue.ActiveJobId() == 2u, "late stale completion from ID 1 does not publish");

        executor.Emit(2u, Result<Catalog>::Failure(MakeError(ErrorCode::Unknown, "fail2", "generation")));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Error,
            "ID 2 failure enters Error");

        auto id3 = queue.Submit(GenerationRecipe{});
        Expect(id3.HasValue() && id3.Value() == 3u, "submit from Error gets monotonic ID 3");
        Expect(queue.LastError().has_value() == false && !queue.Progress().has_value(),
            "new submit clears LastError and keeps progress indeterminate");

        Expect(queue.CancelCurrent().HasValue(), "cancel ID 3");
        executor.Emit(3u, Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "cancelled", "generation")));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Idle &&
            queue.ActiveJobId() == 0u, "latest Cancelled outcome returns queue to Idle");

        auto id4 = queue.Submit(GenerationRecipe{});
        Expect(id4.HasValue() && id4.Value() == 4u && queue.ActiveJobId() == 4u,
            "ID 4 assigned after cancellation");
    }

    void CaseNewestWinsStaleAndSynchronous()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);

        int emittedCount = 0;
        GenerationJobId emittedJobId = 0;
        Catalog emittedCatalog{};
        queue.SetCatalogListener([&](GenerationJobId id, const Catalog& catalog)
        {
            ++emittedCount;
            emittedJobId = id;
            emittedCatalog = catalog;
        });

        auto idA = queue.Submit(GenerationRecipe{});
        auto idB = queue.Submit(GenerationRecipe{});
        auto idC = queue.Submit(GenerationRecipe{});
        Expect(idA.Value() == 1u && idB.Value() == 2u && idC.Value() == 3u,
            "three overlapping submits get sequential IDs");

        executor.Emit(1u, Result<Catalog>::Success(MakeCatalog(1)));
        executor.Emit(2u, Result<Catalog>::Success(MakeCatalog(2)));
        Expect(queue.Pump().HasValue() && emittedCount == 0 && queue.State() == GenerationState::Generating,
            "completions for superseded IDs never emit while newest still running");

        executor.CompleteNextSynchronously(Result<Catalog>::Success(MakeCatalog(999)));
        auto idD = queue.Submit(GenerationRecipe{});
        Expect(idD.HasValue() && idD.Value() == 4u && emittedCount == 0 &&
            queue.State() == GenerationState::Generating && queue.ActiveJobId() == 4u,
            "synchronous completion inside Start is stored until Pump and does not emit early");
        Expect(queue.Pump().HasValue() && emittedCount == 1 && emittedJobId == 4u &&
            emittedCatalog.Metadata.GenerationSeed == 999 && queue.State() == GenerationState::Idle &&
            queue.ActiveJobId() == 0u && queue.Progress().has_value() && *queue.Progress() == 1.0,
            "Pump emits newest synchronous result once, sets Idle and progress 1.0");

        executor.InvokeStoredCallbackRaw(3, GenerationCompletion{4u, Result<Catalog>::Success(MakeCatalog(444))});
        Expect(queue.Pump().HasValue() && emittedCount == 1, "late duplicate/late stale callback after Idle ignored");

        auto idE = queue.Submit(GenerationRecipe{});
        Expect(idE.HasValue() && idE.Value() == 5u, "ID 5 accepted");
        GenerationCompletion wrongPayload;
        wrongPayload.JobId = 9999u;
        wrongPayload.Outcome = Result<Catalog>::Success(MakeCatalog(9999));
        executor.InvokeStoredCallbackRaw(4, std::move(wrongPayload));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Generating &&
            emittedCount == 1, "callback with mismatched completion JobId ignored");

        executor.Emit(5u, Result<Catalog>::Success(MakeCatalog(555)));
        executor.Emit(5u, Result<Catalog>::Success(MakeCatalog(556)));
        Expect(queue.Pump().HasValue() && emittedCount == 2 &&
            emittedCatalog.Metadata.GenerationSeed == 555, "only first completion per active job is stored");
    }

    void CaseCancellationBehaviors()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);
        int emitted = 0;
        queue.SetCatalogListener([&](GenerationJobId, const Catalog&) { ++emitted; });

        Expect(queue.CancelCurrent().HasValue(), "CancelCurrent on Idle is idempotent Success");
        Expect(executor.Cancels().empty(), "CancelCurrent on Idle does not call executor Cancel");

        auto idA = queue.Submit(GenerationRecipe{});
        Expect(idA.HasValue() && queue.CancelCurrent().HasValue(), "submit and cancel latest");
        Expect(queue.CancelCurrent().HasValue(), "repeated CancelCurrent idempotent");
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Cancelling,
            "Pump without completion leaves Cancelling");
        executor.Emit(idA.Value(), Result<Catalog>::Success(MakeCatalog(1)));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Idle &&
            queue.ActiveJobId() == 0u && !queue.Progress().has_value() &&
            !queue.LastError().has_value() && emitted == 0,
            "cancelled latest non-cooperative success discarded and returns Idle");

        auto idB = queue.Submit(GenerationRecipe{});
        Expect(idB.HasValue() && queue.CancelCurrent().HasValue(), "submit and cancel B");
        executor.Emit(idB.Value(), Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "cancelled", "generation")));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Idle &&
            !queue.LastError().has_value() && emitted == 0, "latest Cancelled error returns Idle without LastError");

        auto idC = queue.Submit(GenerationRecipe{});
        Expect(idC.HasValue(), "submit C");
        executor.Emit(idC.Value(), Result<Catalog>::Success(MakeCatalog(33)));
        Expect(queue.CancelCurrent().HasValue() && queue.State() == GenerationState::Idle &&
            queue.ActiveJobId() == 0u, "cancel after completion already queued returns Idle immediately");
        Expect(queue.Pump().HasValue() && emitted == 0, "queued result cancelled before Pump never emits");

        auto idD = queue.Submit(GenerationRecipe{});
        Expect(idD.HasValue() && queue.CancelCurrent().HasValue(), "cancel D before non-cancel failure");
        executor.Emit(idD.Value(), Result<Catalog>::Failure(MakeError(ErrorCode::Unknown, "late fail", "generation")));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Idle &&
            !queue.LastError().has_value(), "cancellation wins over non-cancel late failure");
    }

    void CaseStartFailureRestorationAndNonReuse()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);
        int emitted = 0;
        GenerationJobId emittedId = 0;
        Catalog emittedCatalog{};
        queue.SetCatalogListener([&](GenerationJobId id, const Catalog& catalog)
        {
            ++emitted;
            emittedId = id;
            emittedCatalog = catalog;
        });

        auto idA = queue.Submit(GenerationRecipe{});
        Expect(idA.HasValue() && idA.Value() == 1u, "initial A ID 1");

        const Error startFailure = MakeError(ErrorCode::PermissionDenied, "executor busy", "executor");
        executor.FailNextStart(startFailure);
        GenerationRecipe recipeB{};
        recipeB.Settings.Seed = 202;
        auto failedB = queue.Submit(recipeB);
        Expect(failedB.HasError() && failedB.Error() == startFailure,
            "failed Executor Start propagates exact structured error");
        Expect(queue.State() == GenerationState::Generating && queue.ActiveJobId() == 1u,
            "failed Start restores prior active job and Generating state");
        Expect(executor.Cancels().empty(), "failed Start does not cancel prior job");

        executor.Emit(1u, Result<Catalog>::Success(MakeCatalog(101)));
        Expect(queue.Pump().HasValue() && emitted == 1 && emittedId == 1u &&
            emittedCatalog.Metadata.GenerationSeed == 101,
            "prior job still completes and publishes after rejected replacement Start");

        auto idC = queue.Submit(GenerationRecipe{});
        Expect(idC.HasValue() && idC.Value() == 3u,
            "failed candidate ID 2 is not reused; next submit gets ID 3");

        executor.Emit(3u, Result<Catalog>::Success(MakeCatalog(303)));
        executor.ThrowNextStart();
        auto failedD = queue.Submit(GenerationRecipe{});
        Expect(failedD.HasError() && failedD.Error().Code == ErrorCode::Unknown,
            "throwing Executor Start contained as Unknown failure");
        Expect(queue.State() == GenerationState::Generating && queue.ActiveJobId() == 3u,
            "throwing Start restores prior active ID and Generating state");
        Expect(queue.Pump().HasValue() && emitted == 2 && emittedId == 3u &&
            emittedCatalog.Metadata.GenerationSeed == 303,
            "throwing Start restores prior queued completion so it still publishes");

        auto idE = queue.Submit(GenerationRecipe{});
        Expect(idE.HasValue() && idE.Value() == 5u, "next accepted ID after throwing Start is 5");
    }

    void CaseNonblockingPumpAndListenerReentrancy()
    {
        FakeExecutor executor;
        GenerationJobQueue queue(executor);

        std::vector<std::thread::id> callbackThreads;
        bool submittedFollowup = false;
        GenerationJobId followupId = 0;
        queue.SetCatalogListener([&](GenerationJobId, const Catalog&)
        {
            callbackThreads.push_back(std::this_thread::get_id());
            Expect(queue.State() == GenerationState::Idle, "listener observes Idle before running");
            Expect(!queue.ActiveJobId(), "listener observes active ID 0 for finished job");
            if (!submittedFollowup)
            {
                submittedFollowup = true;
                auto next = queue.Submit(GenerationRecipe{});
                followupId = next.HasValue() ? next.Value() : 0u;
            }
        });

        const auto firstId = queue.Submit(GenerationRecipe{});
        Expect(firstId.HasValue(), "first job accepted");
        executor.Emit(firstId.Value(), Result<Catalog>::Success(MakeCatalog(11)));
        Expect(queue.Pump().HasValue(), "first Pump succeeds");
        Expect(callbackThreads.size() == 1u && callbackThreads[0] == std::this_thread::get_id(),
            "listener runs synchronously on Pump caller thread outside mutex");
        Expect(followupId != 0u && queue.State() == GenerationState::Generating &&
            queue.ActiveJobId() == followupId,
            "listener reentrant Submit is not clobbered by outer Pump");

        const int startCallsBefore = executor.StartCalls();
        const int cancelCallsBefore = static_cast<int>(executor.Cancels().size());
        const auto begin = std::chrono::steady_clock::now();
        for (int i = 0; i < 1000; ++i)
        {
            (void)queue.Pump();
        }
        const double elapsedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - begin).count();
        Expect(elapsedMs < 1000.0, "1000 empty Pumps complete quickly without worker blocking");
        Expect(executor.StartCalls() == startCallsBefore &&
            static_cast<int>(executor.Cancels().size()) == cancelCallsBefore,
            "empty Pump calls no executor methods");

        queue.SetCatalogListener([](GenerationJobId, const Catalog&)
        {
            throw std::runtime_error("listener boom");
        });
        const auto second = queue.Submit(GenerationRecipe{});
        Expect(second.HasValue(), "job for throwing listener accepted");
        executor.Emit(second.Value(), Result<Catalog>::Success(MakeCatalog(22)));
        Expect(queue.Pump().HasValue() && queue.State() == GenerationState::Idle,
            "throwing listener is contained and Pump still returns Success");
    }

    void CaseShutdownIdempotenceAndPostShutdown()
    {
        FakeExecutor executor;
        {
            GenerationJobQueue queue(executor);
            const auto id = queue.Submit(GenerationRecipe{});
            Expect(id.HasValue(), "job before shutdown accepted");

            queue.Shutdown();
            Expect(queue.IsShutdown() && queue.State() == GenerationState::Idle &&
                queue.ActiveJobId() == 0u && !queue.Progress().has_value(),
                "Shutdown leaves Idle/unavailable state and IsShutdown true");
            Expect(executor.Cancels().size() == 1u && executor.Cancels()[0] == id.Value() &&
                executor.ShutdownCalls() == 1, "Shutdown cancels active job and shuts down executor once");

            executor.Emit(id.Value(), Result<Catalog>::Success(MakeCatalog(77)));
            Expect(queue.Pump().HasValue(), "Pump after shutdown returns Success");
            queue.Shutdown();
            Expect(executor.ShutdownCalls() == 1 && executor.Cancels().size() == 1u,
                "repeated Shutdown does not re-call executor Shutdown or Cancel");

            auto after = queue.Submit(GenerationRecipe{});
            Expect(after.HasError() && after.Error().Code == ErrorCode::InvalidArgument &&
                after.Error().Field.has_value() && *after.Error().Field == "shutdown",
                "Submit after Shutdown fails InvalidArgument field shutdown");
            Expect(queue.CancelCurrent().HasValue(), "CancelCurrent after Shutdown returns Success");
            Expect(executor.RecordCount() == 1, "no job started on executor after queue shutdown");
        }
        Expect(executor.ShutdownCalls() == 1, "queue destructor shutdown idempotent with explicit Shutdown");

        FakeExecutor idleExecutor;
        {
            GenerationJobQueue idleQueue(idleExecutor);
        }
        Expect(idleExecutor.ShutdownCalls() == 1, "queue destructor calls executor Shutdown on idle queue");
    }
}

int main()
{
    RunCase("interface_and_initial_state", &CaseInterfaceAndInitialState);
    RunCase("validation_rejection_preserves_prior", &CaseValidationRejectionPreservesPrior);
    RunCase("monotonic_ids_across_outcomes", &CaseMonotonicIdsAcrossOutcomes);
    RunCase("newest_wins_stale_and_synchronous", &CaseNewestWinsStaleAndSynchronous);
    RunCase("cancellation_behaviors", &CaseCancellationBehaviors);
    RunCase("start_failure_restoration_and_nonreuse", &CaseStartFailureRestorationAndNonReuse);
    RunCase("nonblocking_pump_and_listener_reentrancy", &CaseNonblockingPumpAndListenerReentrancy);
    RunCase("shutdown_idempotence_and_post_shutdown", &CaseShutdownIdempotenceAndPostShutdown);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
              << " checks " << (g_checks - g_failures) << "/" << g_checks
              << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
