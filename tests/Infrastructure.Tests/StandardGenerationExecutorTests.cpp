#include "Infrastructure/Generation/StandardGenerationExecutor.h"
#include "Infrastructure/Catalog/CatalogConverter.h"

#include <TheStars/Core/ProceduralCatalogGenerator.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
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

    static_assert(std::is_base_of_v<IGenerationExecutor, StandardGenerationExecutor>);
    static_assert(std::is_abstract_v<IGenerationExecutor>);
    static_assert(!std::is_copy_constructible_v<StandardGenerationExecutor>);
    static_assert(std::is_same_v<
        GenerationWorkFn,
        std::function<Result<Catalog>(const GenerationRecipe&, const std::atomic<bool>&)>>);

    using Clock = std::chrono::steady_clock;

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

    template <typename Predicate>
    bool WaitUntil(Predicate predicate, std::chrono::milliseconds timeout = std::chrono::milliseconds{5000})
    {
        const auto deadline = Clock::now() + timeout;
        while (Clock::now() < deadline)
        {
            if (predicate())
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return predicate();
    }

    Error MakeError(ErrorCode code, const std::string& message, const std::string& field)
    {
        Error error;
        error.Code = code;
        error.Message = message;
        error.Field = field;
        return error;
    }

    Catalog MakeTestCatalog(int seed)
    {
        Catalog catalog{};
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.DisplayName = "WorkCatalog";
        catalog.Metadata.GenerationSeed = seed;
        StarRecord star{};
        star.ApparentMagnitude = 2.0F;
        catalog.Stars.push_back(star);
        return catalog;
    }

    struct Collector
    {
        void Push(GenerationCompletion completion)
        {
            {
                std::lock_guard<std::mutex> lock(mutex);
                items.push_back(std::move(completion));
            }
            cv.notify_all();
        }

        bool WaitForSize(std::size_t count, std::chrono::milliseconds timeout = std::chrono::milliseconds{5000})
        {
            std::unique_lock<std::mutex> lock(mutex);
            return cv.wait_for(lock, timeout, [&] { return items.size() >= count; });
        }

        std::vector<GenerationCompletion> Snapshot() const
        {
            std::lock_guard<std::mutex> lock(mutex);
            return items;
        }

        std::size_t Size() const
        {
            std::lock_guard<std::mutex> lock(mutex);
            return items.size();
        }

        GenerationCompletionCallback Callback()
        {
            return [this](GenerationCompletion completion) { Push(std::move(completion)); };
        }

        mutable std::mutex mutex;
        std::condition_variable cv;
        std::vector<GenerationCompletion> items;
    };

    std::optional<GenerationCompletion> FindCompletion(const std::vector<GenerationCompletion>& items, GenerationJobId id)
    {
        for (const auto& item : items)
        {
            if (item.JobId == id)
            {
                return item;
            }
        }
        return std::nullopt;
    }

    bool RunOneSequential(
        StandardGenerationExecutor& executor,
        GenerationJobId jobId,
        const GenerationRecipe& recipe,
        Collector& collector)
    {
        const std::size_t before = collector.Size();
        auto started = executor.Start(jobId, recipe, collector.Callback());
        if (!started.HasValue())
        {
            return false;
        }
        return collector.WaitForSize(before + 1u);
    }

    void CaseInterfaceAndInputValidation()
    {
        std::atomic<int> workRuns{0};
        Collector collector;
        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            ++workRuns;
            return Result<Catalog>::Success(MakeTestCatalog(recipe.Settings.Seed));
        });

        auto zeroId = executor.Start(0, GenerationRecipe{}, collector.Callback());
        Expect(zeroId.HasError() && zeroId.Error().Code == ErrorCode::InvalidArgument &&
            zeroId.Error().Field.has_value() && *zeroId.Error().Field == "jobId",
            "jobId 0 rejected with InvalidArgument field jobId");

        auto emptyCallback = executor.Start(1, GenerationRecipe{}, GenerationCompletionCallback{});
        Expect(emptyCallback.HasError() && emptyCallback.Error().Code == ErrorCode::InvalidArgument &&
            emptyCallback.Error().Field.has_value() && *emptyCallback.Error().Field == "completion",
            "empty completion callback rejected with InvalidArgument field completion");

        executor.Cancel(0);
        executor.Cancel(9999);
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
        Expect(workRuns.load() == 0 && collector.Size() == 0,
            "rejected Start and unknown Cancel run no work and deliver no callbacks");
        executor.Shutdown();

        std::mutex gateMutex;
        std::condition_variable gateCv;
        bool releaseGate = false;
        std::atomic<int> gateWorkStarts{0};
        Collector dupCollector;
        StandardGenerationExecutor dupExecutor([&](const GenerationRecipe& recipe, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            ++gateWorkStarts;
            std::unique_lock<std::mutex> lock(gateMutex);
            gateCv.wait(lock, [&] { return releaseGate; });
            lock.unlock();
            return Result<Catalog>::Success(MakeTestCatalog(recipe.Settings.Seed));
        });

        GenerationRecipe recipeOne{};
        recipeOne.Settings.Seed = 11;
        GenerationRecipe recipeTwo{};
        recipeTwo.Settings.Seed = 22;

        Expect(dupExecutor.Start(7, recipeOne, dupCollector.Callback()).HasValue(), "job 7 accepted");
        Expect(WaitUntil([&] { return gateWorkStarts.load() == 1; }), "job 7 started work");

        GenerationRecipe duplicatePayload{};
        duplicatePayload.Settings.Seed = 99;
        auto dupRunning = dupExecutor.Start(7, duplicatePayload, dupCollector.Callback());
        Expect(dupRunning.HasError() && dupRunning.Error().Code == ErrorCode::InvalidArgument &&
            dupRunning.Error().Field.has_value() && *dupRunning.Error().Field == "jobId",
            "duplicate running jobId rejected");

        Expect(dupExecutor.Start(8, recipeTwo, dupCollector.Callback()).HasValue(), "pending job 8 accepted");
        auto dupPending = dupExecutor.Start(8, duplicatePayload, dupCollector.Callback());
        Expect(dupPending.HasError() && dupPending.Error().Code == ErrorCode::InvalidArgument &&
            dupPending.Error().Field.has_value() && *dupPending.Error().Field == "jobId",
            "duplicate pending jobId rejected");
        Expect(gateWorkStarts.load() == 1, "duplicate pending rejection leaves original pending work unrun so far");

        {
            std::lock_guard<std::mutex> lock(gateMutex);
            releaseGate = true;
        }
        gateCv.notify_all();

        Expect(dupCollector.WaitForSize(2u), "running and original pending jobs both complete");
        dupExecutor.Shutdown();

        const auto items = dupCollector.Snapshot();
        Expect(items.size() == 2u, "rejected duplicates deliver no extra callbacks");
        const auto done7 = FindCompletion(items, 7);
        const auto done8 = FindCompletion(items, 8);
        Expect(done7.has_value() && done7->Outcome.HasValue() &&
            done7->Outcome.Value().Metadata.GenerationSeed == 11, "job 7 kept original recipe");
        Expect(done8.has_value() && done8->Outcome.HasValue() &&
            done8->Outcome.Value().Metadata.GenerationSeed == 22, "job 8 kept original pending recipe");
        Expect(gateWorkStarts.load() == 2, "work executed exactly twice for two accepted jobs");
    }

    void CaseRunningAndPendingSupersession()
    {
        std::mutex mutex;
        std::condition_variable cv;
        bool jobAStarted = false;
        std::atomic<bool> releaseA{false};
        std::atomic<int> jobBWorkStarts{0};

        Collector collector;
        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>& cancelFlag)
            -> Result<Catalog>
        {
            if (recipe.Settings.Seed == 101)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    jobAStarted = true;
                }
                cv.notify_all();
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    cv.wait(lock, [&] { return releaseA.load(); });
                }
                if (cancelFlag.load(std::memory_order_acquire))
                {
                    return Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "cancelled A", "generation"));
                }
                return Result<Catalog>::Success(MakeTestCatalog(101));
            }
            if (recipe.Settings.Seed == 202)
            {
                ++jobBWorkStarts;
            }
            return Result<Catalog>::Success(MakeTestCatalog(recipe.Settings.Seed));
        });

        GenerationRecipe recipeA{};
        recipeA.Settings.Seed = 101;
        GenerationRecipe recipeB{};
        recipeB.Settings.Seed = 202;
        GenerationRecipe recipeC{};
        recipeC.Settings.Seed = 303;

        Expect(executor.Start(11, recipeA, collector.Callback()).HasValue(), "supersession job A started");
        Expect(WaitUntil([&] { return jobAStarted; }), "job A entered worker");

        Expect(executor.Start(12, recipeB, collector.Callback()).HasValue(),
            "job B accepted into pending slot while A running");
        Expect(executor.Start(13, recipeC, collector.Callback()).HasValue(),
            "job C replaces pending job B and supersedes A");

        std::this_thread::sleep_for(std::chrono::milliseconds{30});
        Expect(jobBWorkStarts.load() == 0, "superseded pending job B never started while A blocked");
        Expect(collector.Size() == 0u, "no callbacks delivered while A still blocked");

        releaseA.store(true);
        cv.notify_all();

        Expect(collector.WaitForSize(2u), "A cancellation and C completion delivered");
        std::this_thread::sleep_for(std::chrono::milliseconds{50});
        Expect(collector.Size() == 2u, "superseded pending job B produced no completion callback");

        const auto items = collector.Snapshot();
        const auto doneA = FindCompletion(items, 11);
        const auto doneB = FindCompletion(items, 12);
        const auto doneC = FindCompletion(items, 13);
        Expect(doneA.has_value() && doneA->Outcome.HasError() &&
            doneA->Outcome.Error().Code == ErrorCode::Cancelled,
            "running job A observed supersession cancel flag and returned Cancelled");
        Expect(!doneB.has_value(), "superseded pending job B callback dropped");
        Expect(doneC.has_value() && doneC->Outcome.HasValue() &&
            doneC->Outcome.Value().Metadata.GenerationSeed == 303,
            "newest pending job C ran and delivered its catalog");
        Expect(jobBWorkStarts.load() == 0, "job B work function never invoked");

        executor.Shutdown();
    }

    void CasePendingAndRunningCancel()
    {
        std::mutex mutex;
        std::condition_variable cv;
        bool firstStarted = false;
        bool releaseFirst = false;
        std::atomic<int> secondWorkRuns{0};

        Collector collector;
        StandardGenerationExecutor executor([&](const GenerationRecipe& recipe, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            if (recipe.Settings.Seed == 1)
            {
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    firstStarted = true;
                }
                cv.notify_all();
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [&] { return releaseFirst; });
                return Result<Catalog>::Success(MakeTestCatalog(1));
            }
            ++secondWorkRuns;
            return Result<Catalog>::Success(MakeTestCatalog(recipe.Settings.Seed));
        });

        GenerationRecipe recipeOne{};
        recipeOne.Settings.Seed = 1;
        GenerationRecipe recipeTwo{};
        recipeTwo.Settings.Seed = 2;

        Expect(executor.Start(21, recipeOne, collector.Callback()).HasValue(), "cancel test job 21 accepted");
        Expect(WaitUntil([&] { return firstStarted; }), "cancel test job 21 entered work");
        Expect(executor.Start(22, recipeTwo, collector.Callback()).HasValue(), "cancel test job 22 pending");

        executor.Cancel(22);
        executor.Cancel(0);
        executor.Cancel(123456);
        {
            std::lock_guard<std::mutex> lock(mutex);
            releaseFirst = true;
        }
        cv.notify_all();

        Expect(collector.WaitForSize(2u), "running and cancelled pending jobs both report");
        executor.Shutdown();

        const auto items = collector.Snapshot();
        const auto done21 = FindCompletion(items, 21);
        const auto done22 = FindCompletion(items, 22);
        Expect(done21.has_value() && done21->Outcome.HasValue() && done21->Outcome.Value().Metadata.GenerationSeed == 1,
            "uncancelled job 21 completed normally");
        Expect(done22.has_value() && done22->Outcome.HasError() &&
            done22->Outcome.Error().Code == ErrorCode::Cancelled,
            "cancelled pending job 22 reported Cancelled");
        Expect(secondWorkRuns.load() == 0, "cancelled pending job 22 did not invoke work function");

        std::atomic<bool> runningCancelSeen{false};
        Collector runningCollector;
        StandardGenerationExecutor runningExecutor([&](const GenerationRecipe&, const std::atomic<bool>& cancelFlag)
            -> Result<Catalog>
        {
            runningCancelSeen.store(true);
            while (!cancelFlag.load(std::memory_order_acquire))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            return Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "cancelled running", "generation"));
        });
        Expect(runningExecutor.Start(23, GenerationRecipe{}, runningCollector.Callback()).HasValue(),
            "running cancel job 23 accepted");
        Expect(WaitUntil([&] { return runningCancelSeen.load(); }), "job 23 work started");
        runningExecutor.Cancel(23);
        Expect(runningCollector.WaitForSize(1u), "running cancelled job 23 callback received");
        runningExecutor.Shutdown();
        const auto runItems = runningCollector.Snapshot();
        Expect(!runItems.empty() && runItems[0].Outcome.HasError() &&
            runItems[0].Outcome.Error().Code == ErrorCode::Cancelled,
            "running Cancel(23) propagated cancel flag to work");
    }

    void CaseExceptionAndCallbackContainment()
    {
        Collector collector;
        StandardGenerationExecutor executor([](const GenerationRecipe& recipe, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            if (recipe.Settings.Seed == 1)
            {
                throw std::runtime_error("std-boom-message");
            }
            if (recipe.Settings.Seed == 2)
            {
                throw 42;
            }
            return Result<Catalog>::Success(MakeTestCatalog(recipe.Settings.Seed));
        });

        GenerationRecipe throwStd{};
        throwStd.Settings.Seed = 1;
        Expect(RunOneSequential(executor, 31, throwStd, collector), "std exception job completed via callback");
        const auto items1 = collector.Snapshot();
        const auto fail1 = FindCompletion(items1, 31);
        Expect(fail1.has_value() && fail1->Outcome.HasError() &&
            fail1->Outcome.Error().Code == ErrorCode::Unknown &&
            fail1->Outcome.Error().Field.has_value() && *fail1->Outcome.Error().Field == "generation" &&
            fail1->Outcome.Error().Message.find("std-boom-message") != std::string::npos,
            "std::exception from work converted to Unknown Error with message and field generation");

        GenerationRecipe throwUnknown{};
        throwUnknown.Settings.Seed = 2;
        Expect(RunOneSequential(executor, 32, throwUnknown, collector), "unknown exception job completed via callback");
        const auto items2 = collector.Snapshot();
        const auto fail2 = FindCompletion(items2, 32);
        Expect(fail2.has_value() && fail2->Outcome.HasError() &&
            fail2->Outcome.Error().Code == ErrorCode::Unknown &&
            fail2->Outcome.Error().Field.has_value() && *fail2->Outcome.Error().Field == "generation",
            "non-std exception from work converted to Unknown Error");

        std::atomic<int> throwingCallbackCalls{0};
        Expect(executor.Start(33, throwStd, [&](GenerationCompletion)
        {
            ++throwingCallbackCalls;
            throw std::runtime_error("callback boom");
        }).HasValue(), "job with throwing callback accepted");
        Expect(WaitUntil([&] { return throwingCallbackCalls.load() == 1; }),
            "throwing callback entered");

        GenerationRecipe goodRecipe{};
        goodRecipe.Settings.Seed = 44;
        Expect(executor.Start(34, goodRecipe, collector.Callback()).HasValue(), "job after throwing callback accepted");
        Expect(collector.WaitForSize(3u), "worker survived throwing callback and processed next job");
        Expect(throwingCallbackCalls.load() == 1, "throwing callback invoked exactly once");
        const auto items3 = collector.Snapshot();
        const auto afterThrow = FindCompletion(items3, 34);
        Expect(afterThrow.has_value() && afterThrow->Outcome.HasValue() &&
            afterThrow->Outcome.Value().Metadata.GenerationSeed == 44,
            "job after throwing callback succeeded");

        executor.Shutdown();
    }

    void CasePersistentWorkerJoinAndLifetime()
    {
        std::mutex threadMutex;
        std::vector<std::thread::id> workerIds;
        Collector collector;
        StandardGenerationExecutor executor([&](const GenerationRecipe&, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            std::lock_guard<std::mutex> lock(threadMutex);
            workerIds.push_back(std::this_thread::get_id());
            return Result<Catalog>::Success(MakeTestCatalog(1));
        });

        for (GenerationJobId id = 1; id <= 3; ++id)
        {
            Expect(RunOneSequential(executor, id, GenerationRecipe{}, collector),
                "sequential job completed on persistent worker");
        }
        executor.Shutdown();
        Expect(workerIds.size() == 3u, "three work invocations recorded");
        if (workerIds.size() == 3u)
        {
            Expect(workerIds[0] == workerIds[1] && workerIds[1] == workerIds[2],
                "all sequential jobs ran on one persistent worker thread");
            Expect(workerIds[0] != std::this_thread::get_id(),
                "generation ran off caller thread");
        }

        std::atomic<bool> coopEntered{false};
        std::atomic<bool> coopExited{false};
        std::atomic<int> shutdownCallbacks{0};
        StandardGenerationExecutor coopExecutor([&](const GenerationRecipe&, const std::atomic<bool>& cancelFlag)
            -> Result<Catalog>
        {
            coopEntered.store(true);
            while (!cancelFlag.load(std::memory_order_acquire))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
            }
            coopExited.store(true);
            return Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "cancelled", "generation"));
        });
        Expect(coopExecutor.Start(41, GenerationRecipe{}, [&](GenerationCompletion)
        {
            ++shutdownCallbacks;
        }).HasValue(), "cooperative shutdown job accepted");
        Expect(WaitUntil([&] { return coopEntered.load(); }), "cooperative work entered");

        auto shutdownFuture = std::async(std::launch::async, [&] { coopExecutor.Shutdown(); });
        Expect(shutdownFuture.wait_for(std::chrono::seconds{5}) == std::future_status::ready,
            "Shutdown cancels cooperative work and joins within timeout");
        if (shutdownFuture.valid())
        {
            shutdownFuture.get();
        }
        Expect(coopExited.load(), "running work observed cancel flag and exited before Shutdown returned");
        Expect(shutdownCallbacks.load() == 0, "no callback delivered after shutdown requested");
        coopExecutor.Shutdown();

        auto afterShutdown = coopExecutor.Start(42, GenerationRecipe{}, [](GenerationCompletion) {});
        Expect(afterShutdown.HasError() && afterShutdown.Error().Code == ErrorCode::InvalidArgument &&
            afterShutdown.Error().Field.has_value() && *afterShutdown.Error().Field == "shutdown",
            "Start after Shutdown rejected with field shutdown");

        std::atomic<bool> selfShutdownReturned{false};
        Collector selfCollector;
        StandardGenerationExecutor* selfPtr = nullptr;
        StandardGenerationExecutor selfExecutor([&](const GenerationRecipe&, const std::atomic<bool>&)
            -> Result<Catalog>
        {
            selfPtr->Shutdown();
            selfShutdownReturned.store(true);
            return Result<Catalog>::Success(MakeTestCatalog(88));
        });
        selfPtr = &selfExecutor;
        Expect(selfExecutor.Start(43, GenerationRecipe{}, selfCollector.Callback()).HasValue(),
            "self-join guard test job accepted");
        Expect(selfCollector.WaitForSize(1u) && selfShutdownReturned.load(),
            "Shutdown called from worker thread returns without self-join deadlock");
        auto selfMainShutdown = std::async(std::launch::async, [&] { selfExecutor.Shutdown(); });
        Expect(selfMainShutdown.wait_for(std::chrono::seconds{5}) == std::future_status::ready,
            "off-worker Shutdown after worker self-call joins cleanly");
        if (selfMainShutdown.valid())
        {
            selfMainShutdown.get();
        }

        std::atomic<bool> dtorEntered{false};
        std::atomic<bool> dtorExited{false};
        {
            StandardGenerationExecutor dtorExecutor([&](const GenerationRecipe&, const std::atomic<bool>& cancelFlag)
                -> Result<Catalog>
            {
                dtorEntered.store(true);
                while (!cancelFlag.load(std::memory_order_acquire))
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
                dtorExited.store(true);
                return Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "dtor", "generation"));
            });
            Expect(dtorExecutor.Start(44, GenerationRecipe{}, [](GenerationCompletion) {}).HasValue(),
                "destructor test job accepted");
            Expect(WaitUntil([&] { return dtorEntered.load(); }), "destructor test work entered");
        }
        Expect(dtorExited.load(), "destructor joins worker and work exited cooperatively");

        std::atomic<int> concurrentExited{0};
        {
            StandardGenerationExecutor concurrentExecutor([&](const GenerationRecipe&, const std::atomic<bool>& cancelFlag)
                -> Result<Catalog>
            {
                while (!cancelFlag.load(std::memory_order_acquire))
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds{1});
                }
                ++concurrentExited;
                return Result<Catalog>::Failure(MakeError(ErrorCode::Cancelled, "concurrent", "generation"));
            });
            Expect(concurrentExecutor.Start(45, GenerationRecipe{}, [](GenerationCompletion) {}).HasValue(),
                "concurrent shutdown job accepted");
            std::this_thread::sleep_for(std::chrono::milliseconds{20});
            auto first = std::async(std::launch::async, [&] { concurrentExecutor.Shutdown(); });
            auto second = std::async(std::launch::async, [&] { concurrentExecutor.Shutdown(); });
            const bool bothReady = first.wait_for(std::chrono::seconds{5}) == std::future_status::ready &&
                second.wait_for(std::chrono::seconds{5}) == std::future_status::ready;
            Expect(bothReady, "concurrent Shutdown calls both return after join");
            if (first.valid())
            {
                first.get();
            }
            if (second.valid())
            {
                second.get();
            }
            Expect(concurrentExited.load() == 1, "concurrent Shutdown joined work once");
        }
    }

    template <typename T, typename SsPtr, typename TsPtr>
    void CheckFieldConversion(const char* name, SsPtr ssMember, TsPtr tsMember, T value)
    {
        GenerationRecipe modified{};
        (modified.Settings.*ssMember) = value;
        const TheStars::GenerationRecipe converted = ToTheStarsRecipe(modified);
        TheStars::GenerationSettings expected{};
        (expected.*tsMember) = value;
        Expect(converted.Settings == expected, name);
    }

    GenerationRecipe MakeNonDefaultRecipe(int count, int heroCount, int seed)
    {
        GenerationRecipe recipe{};
        recipe.Settings.Seed = seed;
        recipe.Settings.Count = count;
        recipe.Settings.HeroCount = heroCount;
        recipe.Settings.MinMagnitude = 0.5F;
        recipe.Settings.MaxMagnitude = 11.5F;
        recipe.Settings.MainSequenceStrength = 0.37F;
        recipe.Settings.RedGiantFrequency = 0.42F;
        recipe.Settings.ColorSaturation = 2.25F;
        recipe.Settings.MagnitudeBias = 0.41F;
        recipe.Settings.PopulationBias = -0.65F;
        recipe.Settings.Clustering = 0.91F;
        recipe.Settings.DiscFlatness = 0.33F;
        recipe.Settings.DiscFalloff = 7.25F;
        recipe.Settings.BandBoost = 4.5F;
        recipe.Settings.BandSharpness = 33.0F;
        recipe.Settings.BulgeIntensity = 12.5F;
        recipe.Settings.BulgeWidth = 1.1F;
        recipe.Settings.BulgeHeight = 0.77F;
        recipe.Settings.BulgeSoftness = 0.66F;
        recipe.Settings.BulgeNoiseScale = 64.0F;
        recipe.Settings.BulgeNoiseStrength = 0.44F;
        return recipe;
    }

    void CaseAllFieldRecipeConversion()
    {
        CheckFieldConversion("AlgorithmVersion member converted", &GenerationSettings::AlgorithmVersion,
            &TheStars::GenerationSettings::AlgorithmVersion, 1);
        CheckFieldConversion("Seed member converted", &GenerationSettings::Seed,
            &TheStars::GenerationSettings::Seed, 987654);
        CheckFieldConversion("Count member converted", &GenerationSettings::Count,
            &TheStars::GenerationSettings::Count, 12345);
        CheckFieldConversion("HeroCount member converted", &GenerationSettings::HeroCount,
            &TheStars::GenerationSettings::HeroCount, 321);
        CheckFieldConversion("MinMagnitude member converted", &GenerationSettings::MinMagnitude,
            &TheStars::GenerationSettings::MinMagnitude, 0.5F);
        CheckFieldConversion("MaxMagnitude member converted", &GenerationSettings::MaxMagnitude,
            &TheStars::GenerationSettings::MaxMagnitude, 11.5F);
        CheckFieldConversion("MainSequenceStrength member converted", &GenerationSettings::MainSequenceStrength,
            &TheStars::GenerationSettings::MainSequenceStrength, 0.37F);
        CheckFieldConversion("RedGiantFrequency member converted", &GenerationSettings::RedGiantFrequency,
            &TheStars::GenerationSettings::RedGiantFrequency, 0.42F);
        CheckFieldConversion("ColorSaturation member converted", &GenerationSettings::ColorSaturation,
            &TheStars::GenerationSettings::ColorSaturation, 2.25F);
        CheckFieldConversion("MagnitudeBias member converted", &GenerationSettings::MagnitudeBias,
            &TheStars::GenerationSettings::MagnitudeBias, 0.41F);
        CheckFieldConversion("PopulationBias member converted", &GenerationSettings::PopulationBias,
            &TheStars::GenerationSettings::PopulationBias, -0.65F);
        CheckFieldConversion("Clustering member converted", &GenerationSettings::Clustering,
            &TheStars::GenerationSettings::Clustering, 0.91F);
        CheckFieldConversion("DiscFlatness member converted", &GenerationSettings::DiscFlatness,
            &TheStars::GenerationSettings::DiscFlatness, 0.33F);
        CheckFieldConversion("DiscFalloff member converted", &GenerationSettings::DiscFalloff,
            &TheStars::GenerationSettings::DiscFalloff, 7.25F);
        CheckFieldConversion("BandBoost member converted", &GenerationSettings::BandBoost,
            &TheStars::GenerationSettings::BandBoost, 4.5F);
        CheckFieldConversion("BandSharpness member converted", &GenerationSettings::BandSharpness,
            &TheStars::GenerationSettings::BandSharpness, 33.0F);
        CheckFieldConversion("BulgeIntensity member converted", &GenerationSettings::BulgeIntensity,
            &TheStars::GenerationSettings::BulgeIntensity, 12.5F);
        CheckFieldConversion("BulgeWidth member converted", &GenerationSettings::BulgeWidth,
            &TheStars::GenerationSettings::BulgeWidth, 1.1F);
        CheckFieldConversion("BulgeHeight member converted", &GenerationSettings::BulgeHeight,
            &TheStars::GenerationSettings::BulgeHeight, 0.77F);
        CheckFieldConversion("BulgeSoftness member converted", &GenerationSettings::BulgeSoftness,
            &TheStars::GenerationSettings::BulgeSoftness, 0.66F);
        CheckFieldConversion("BulgeNoiseScale member converted", &GenerationSettings::BulgeNoiseScale,
            &TheStars::GenerationSettings::BulgeNoiseScale, 64.0F);
        CheckFieldConversion("BulgeNoiseStrength member converted", &GenerationSettings::BulgeNoiseStrength,
            &TheStars::GenerationSettings::BulgeNoiseStrength, 0.44F);

        const GenerationRecipe combined = MakeNonDefaultRecipe(12345, 321, 987654);
        const TheStars::GenerationRecipe combinedConverted = ToTheStarsRecipe(combined);
        TheStars::GenerationRecipe expectedCombined{};
        expectedCombined.SchemaVersion = combined.SchemaVersion;
        expectedCombined.AlgorithmVersion = combined.AlgorithmVersion;
        expectedCombined.Settings.AlgorithmVersion = combined.Settings.AlgorithmVersion;
        expectedCombined.Settings.Seed = combined.Settings.Seed;
        expectedCombined.Settings.Count = combined.Settings.Count;
        expectedCombined.Settings.HeroCount = combined.Settings.HeroCount;
        expectedCombined.Settings.MinMagnitude = combined.Settings.MinMagnitude;
        expectedCombined.Settings.MaxMagnitude = combined.Settings.MaxMagnitude;
        expectedCombined.Settings.MainSequenceStrength = combined.Settings.MainSequenceStrength;
        expectedCombined.Settings.RedGiantFrequency = combined.Settings.RedGiantFrequency;
        expectedCombined.Settings.ColorSaturation = combined.Settings.ColorSaturation;
        expectedCombined.Settings.MagnitudeBias = combined.Settings.MagnitudeBias;
        expectedCombined.Settings.PopulationBias = combined.Settings.PopulationBias;
        expectedCombined.Settings.Clustering = combined.Settings.Clustering;
        expectedCombined.Settings.DiscFlatness = combined.Settings.DiscFlatness;
        expectedCombined.Settings.DiscFalloff = combined.Settings.DiscFalloff;
        expectedCombined.Settings.BandBoost = combined.Settings.BandBoost;
        expectedCombined.Settings.BandSharpness = combined.Settings.BandSharpness;
        expectedCombined.Settings.BulgeIntensity = combined.Settings.BulgeIntensity;
        expectedCombined.Settings.BulgeWidth = combined.Settings.BulgeWidth;
        expectedCombined.Settings.BulgeHeight = combined.Settings.BulgeHeight;
        expectedCombined.Settings.BulgeSoftness = combined.Settings.BulgeSoftness;
        expectedCombined.Settings.BulgeNoiseScale = combined.Settings.BulgeNoiseScale;
        expectedCombined.Settings.BulgeNoiseStrength = combined.Settings.BulgeNoiseStrength;
        Expect(combinedConverted == expectedCombined, "all 22 Settings members and root versions converted together");

        GenerationRecipe metadataVersions{};
        metadataVersions.SchemaVersion = 9;
        metadataVersions.AlgorithmVersion = 8;
        metadataVersions.Settings.AlgorithmVersion = 7;
        const TheStars::GenerationRecipe convertedVersions = ToTheStarsRecipe(metadataVersions);
        TheStars::GenerationRecipe expectedVersions{};
        expectedVersions.SchemaVersion = 9;
        expectedVersions.AlgorithmVersion = 8;
        expectedVersions.Settings.AlgorithmVersion = 7;
        Expect(convertedVersions == expectedVersions,
            "recipe SchemaVersion, root AlgorithmVersion, and Settings.AlgorithmVersion copied independently");
    }

    void CaseCatalogConversionSemantics()
    {
        TheStars::CatalogMetadata metadata{};
        metadata.DisplayName = "Custom Sky";
        metadata.Origin = TheStars::CatalogOrigin::Legacy;
        metadata.ReadOnly = true;
        metadata.HeroCount = 42;
        metadata.Rotation = TheStars::EulerDegrees{1.25F, -2.5F, 359.75F};
        metadata.CreatedUtc = "2026-12-26T12:34:56Z";
        metadata.SourceName = "UnitTest";
        metadata.SourceVersion = "9.9";
        metadata.DataLicense = "CC0-test";
        metadata.GenerationSeed = -1234;
        metadata.GenerationParams = {1.5F, 2.5F, 3.5F, 4.5F, 5.5F, 6.5F, 7.5F, 8.5F};
        metadata.HasCustomName = true;

        TheStars::StarRecord starOne{};
        starOne.Id = TheStars::SourceRecordId{TheStars::CatalogOrigin::Procedural, 999888777ULL};
        starOne.DistancePc = 123.5F;
        starOne.SpectralType = TheStars::SpectralType::B;
        starOne.Flags = TheStars::StarFlags::Hero;
        starOne.Direction = TheStars::Vector3{0.1F, 0.2F, 0.974F};
        starOne.ApparentMagnitude = -2.5F;
        starOne.Color.R = 0.1F;
        starOne.Color.G = 0.2F;
        starOne.Color.B = 0.3F;
        starOne.TemperatureK = 12345.0F;

        TheStars::StarRecord starTwo{};
        starTwo.Id = TheStars::SourceRecordId{TheStars::CatalogOrigin::Hyg, 1234ULL};
        starTwo.DistancePc = std::nullopt;
        starTwo.SpectralType = TheStars::SpectralType::Unknown;
        starTwo.Flags = TheStars::StarFlags::None;
        starTwo.Direction = TheStars::Vector3{0.0F, -1.0F, 0.0F};
        starTwo.ApparentMagnitude = 8.25F;
        starTwo.TemperatureK = 3000.0F;

        const std::filesystem::path canonicalPath{"C:/canonical/unit_test.bin"};
        TheStars::Catalog tsCatalog(
            TheStars::CatalogId{11u, 22u}, metadata, std::vector<TheStars::StarRecord>{starOne, starTwo}, 7u);

        const Catalog converted = ConvertCatalog(tsCatalog, canonicalPath);
        Expect(converted.Id == CatalogId{}, "TheStars->StarrySkies catalog conversion zeroes CatalogId like STRC hoist");
        Expect(converted.SourcePath == canonicalPath, "TheStars->StarrySkies conversion sets canonical SourcePath");
        Expect(converted.Metadata.DisplayName == metadata.DisplayName &&
            converted.Metadata.Origin == CatalogOrigin::Legacy &&
            converted.Metadata.ReadOnly == metadata.ReadOnly &&
            converted.Metadata.HasCustomName == metadata.HasCustomName &&
            converted.Metadata.HeroCount == metadata.HeroCount &&
            converted.Metadata.GenerationSeed == metadata.GenerationSeed &&
            converted.Metadata.GenerationParams == metadata.GenerationParams &&
            converted.Metadata.Rotation.X == metadata.Rotation.X &&
            converted.Metadata.Rotation.Y == metadata.Rotation.Y &&
            converted.Metadata.Rotation.Z == metadata.Rotation.Z &&
            converted.Metadata.CreatedUtc == metadata.CreatedUtc &&
            converted.Metadata.SourceName == metadata.SourceName &&
            converted.Metadata.SourceVersion == metadata.SourceVersion &&
            converted.Metadata.DataLicense == metadata.DataLicense,
            "all CatalogMetadata fields preserved member-by-member");
        Expect(converted.Stars.size() == 2u, "both stars converted");
        if (converted.Stars.size() == 2u)
        {
            const StarRecord& s1 = converted.Stars[0];
            Expect(s1.Id.Origin == CatalogOrigin::Procedural && s1.Id.Value == 999888777ULL &&
                s1.Direction.X == 0.1F && s1.Direction.Y == 0.2F && s1.Direction.Z == 0.974F &&
                s1.ApparentMagnitude == -2.5F && s1.Color.R == 0.1F && s1.Color.G == 0.2F &&
                s1.Color.B == 0.3F && s1.TemperatureK == 12345.0F && s1.DistancePc == 123.5F &&
                s1.Spectral == static_cast<int>(TheStars::SpectralType::B) && s1.Hero,
                "star 1 all fields converted including non-null DistancePc and Hero");
            const StarRecord& s2 = converted.Stars[1];
            Expect(s2.DistancePc == 0.0F && !s2.Hero &&
                s2.Spectral == static_cast<int>(TheStars::SpectralType::Unknown) &&
                s2.Id.Origin == CatalogOrigin::Hyg && s2.Id.Value == 1234ULL,
                "star 2 nullopt DistancePc maps to 0.0F as in STRC semantics");
        }

        const TheStars::Catalog back = ConvertCatalog(converted);
        Expect(back.Id() == TheStars::CatalogId{} && !back.RecipeVersion().has_value(),
            "StarrySkies->TheStars conversion zeroes Id and RecipeVersion like STRC hoist");
        Expect(back.Metadata().DisplayName == metadata.DisplayName &&
            back.Metadata().Origin == metadata.Origin &&
            back.Metadata().ReadOnly == metadata.ReadOnly &&
            back.Metadata().HasCustomName == metadata.HasCustomName &&
            back.Metadata().HeroCount == metadata.HeroCount &&
            back.Metadata().GenerationSeed == metadata.GenerationSeed &&
            back.Metadata().GenerationParams == metadata.GenerationParams &&
            back.Metadata().Rotation.X == metadata.Rotation.X &&
            back.Metadata().Rotation.Y == metadata.Rotation.Y &&
            back.Metadata().Rotation.Z == metadata.Rotation.Z &&
            back.Metadata().CreatedUtc == metadata.CreatedUtc &&
            back.Metadata().SourceName == metadata.SourceName &&
            back.Metadata().SourceVersion == metadata.SourceVersion &&
            back.Metadata().DataLicense == metadata.DataLicense,
            "reverse conversion preserves all metadata fields");
        Expect(back.Stars().size() == 2u && back.Stars()[0].DistancePc.has_value() &&
            *back.Stars()[0].DistancePc == 123.5F && !back.Stars()[1].DistancePc.has_value() &&
            back.Stars()[0].Flags == TheStars::StarFlags::Hero && !back.Stars()[1].IsHero(),
            "reverse star conversion maps 0.0 DistancePc back to nullopt and preserves flags");

        TheStars::CatalogMetadata emptyDateMeta = metadata;
        emptyDateMeta.CreatedUtc.clear();
        TheStars::Catalog emptyDateCatalog(TheStars::CatalogId{}, emptyDateMeta, {}, std::nullopt);
        const Catalog convertedDefaultPath = ConvertCatalog(emptyDateCatalog);
        Expect(convertedDefaultPath.SourcePath.empty() && convertedDefaultPath.Metadata.CreatedUtc.empty(),
            "default SourcePath argument is empty and empty CreatedUtc preserved");
    }

    void CheckGeneratedParity(
        const char* label,
        const GenerationRecipe& recipe,
        StandardGenerationExecutor& executor,
        GenerationJobId& nextJobId,
        Collector& collector,
        bool repeatOnExecutor)
    {
        const auto startTime = Clock::now();
        const TheStars::GenerationRecipe tsRecipe = ToTheStarsRecipe(recipe);
        auto direct = TheStars::ProceduralCatalogGenerator::Generate(tsRecipe);
        Expect(direct.HasValue(), std::string(label) + " direct TheStars generation succeeds");
        if (!direct.HasValue())
        {
            std::cout << "DIRECT_ERROR: " << direct.Error().Message << '\n';
            return;
        }
        const Catalog expected = ConvertCatalog(direct.Value());
        Expect(expected.Metadata.CreatedUtc.empty(), std::string(label) + " direct converted CreatedUtc empty");
        Expect(expected.SourcePath.empty(), std::string(label) + " direct converted SourcePath empty");
        Expect(expected.Metadata.GenerationSeed == recipe.Settings.Seed,
            std::string(label) + " metadata GenerationSeed matches recipe seed");

        const GenerationJobId firstJob = nextJobId++;
        Expect(executor.Start(firstJob, recipe, collector.Callback()).HasValue(),
            std::string(label) + " executor accepted first job");
        const bool firstVisible = WaitUntil([&] { return FindCompletion(collector.Snapshot(), firstJob).has_value(); });
        Expect(firstVisible, std::string(label) + " first executor completion received");
        const auto firstCompletion = FindCompletion(collector.Snapshot(), firstJob);
        if (firstCompletion.has_value() && firstCompletion->Outcome.HasValue())
        {
            const Catalog& actual = firstCompletion->Outcome.Value();
            Expect(actual.Stars == expected.Stars, std::string(label) + " stars identical after conversion");
            Expect(actual.Metadata == expected.Metadata, std::string(label) + " metadata identical after conversion");
            Expect(actual.Id == expected.Id && actual.SourcePath == expected.SourcePath &&
                actual == expected, std::string(label) + " full Catalog equals converted direct generation");
        }
        else
        {
            Expect(false, std::string(label) + " executor returned catalog value");
        }

        if (repeatOnExecutor)
        {
            const GenerationJobId repeatJob = nextJobId++;
            Expect(executor.Start(repeatJob, recipe, collector.Callback()).HasValue(),
                std::string(label) + " executor accepted repeat job");
            Expect(WaitUntil([&] { return FindCompletion(collector.Snapshot(), repeatJob).has_value(); }),
                std::string(label) + " repeat completion received");
            const auto repeatCompletion = FindCompletion(collector.Snapshot(), repeatJob);
            Expect(repeatCompletion.has_value() && repeatCompletion->Outcome.HasValue() &&
                repeatCompletion->Outcome.Value() == expected,
                std::string(label) + " repeated recipe deterministic and matches direct parity");
        }

        const double elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - startTime).count();
        std::cout << "PARITY_METRIC: " << label << " stars=" << expected.Stars.size()
                  << " elapsed_ms=" << elapsedMs << '\n';
    }

    void CaseRealGeneratorParityAndDeterminism()
    {
        Collector collector;
        StandardGenerationExecutor executor;
        GenerationJobId nextJobId = 1000;

        CheckGeneratedParity("default_recipe", GenerationRecipe{}, executor, nextJobId, collector, true);

        const GenerationRecipe representativeA = MakeNonDefaultRecipe(4000, 200, 424242);
        CheckGeneratedParity("representative_all_fields_small", representativeA, executor, nextJobId, collector, true);

        GenerationRecipe representativeB{};
        representativeB.Settings.Seed = 7;
        representativeB.Settings.Count = 1200;
        representativeB.Settings.HeroCount = 16;
        representativeB.Settings.MinMagnitude = -2.0F;
        representativeB.Settings.MaxMagnitude = 12.0F;
        representativeB.Settings.DiscFlatness = 0.0F;
        representativeB.Settings.Clustering = 0.0F;
        representativeB.Settings.ColorSaturation = 4.0F;
        representativeB.Settings.BandBoost = 8.0F;
        CheckGeneratedParity("representative_edges_small", representativeB, executor, nextJobId, collector, false);

        GenerationRecipe invalidCount{};
        invalidCount.Settings.Count = 0;
        const GenerationJobId invalidJob = nextJobId++;
        Expect(executor.Start(invalidJob, invalidCount, collector.Callback()).HasValue(),
            "executor accepts structurally typed job and delegates validation to work");
        Expect(WaitUntil([&] { return FindCompletion(collector.Snapshot(), invalidJob).has_value(); }),
            "invalid generator recipe completion received");
        const auto invalidCompletion = FindCompletion(collector.Snapshot(), invalidJob);
        Expect(invalidCompletion.has_value() && invalidCompletion->Outcome.HasError() &&
            invalidCompletion->Outcome.Error().Code == ErrorCode::InvalidArgument &&
            invalidCompletion->Outcome.Error().Field.has_value() &&
            *invalidCompletion->Outcome.Error().Field == "generation.count",
            "TheStars InvalidSettings error mapped to StarrySkies InvalidArgument with field preserved");

        executor.Shutdown();
    }
}

int main()
{
    RunCase("interface_and_input_validation", &CaseInterfaceAndInputValidation);
    RunCase("running_and_pending_supersession", &CaseRunningAndPendingSupersession);
    RunCase("pending_and_running_cancel", &CasePendingAndRunningCancel);
    RunCase("exception_and_callback_containment", &CaseExceptionAndCallbackContainment);
    RunCase("persistent_worker_join_and_lifetime", &CasePersistentWorkerJoinAndLifetime);
    RunCase("all_field_recipe_conversion", &CaseAllFieldRecipeConversion);
    RunCase("catalog_conversion_semantics", &CaseCatalogConversionSemantics);
    RunCase("real_generator_parity_and_determinism", &CaseRealGeneratorParityAndDeterminism);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
              << " checks " << (g_checks - g_failures) << "/" << g_checks
              << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
