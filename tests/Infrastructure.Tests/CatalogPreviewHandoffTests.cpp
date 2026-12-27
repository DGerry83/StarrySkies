#include "Infrastructure/Rendering/CatalogPreviewHandoff.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_base_of_v<IUiPreview, CatalogPreviewHandoff>);
    static_assert(!std::is_copy_constructible_v<CatalogPreviewHandoff>);
    static_assert(noexcept(std::declval<CatalogPreviewHandoff&>().ConsumePending(
        std::declval<CatalogPreviewHandoff::PendingRequest&>())));
    static_assert(noexcept(std::declval<const CatalogPreviewHandoff&>().GetProgress()));
    static_assert(noexcept(std::declval<CatalogPreviewHandoff&>().Shutdown()));
    static_assert(noexcept(std::declval<const CatalogPreviewHandoff&>().IsShutdown()));

    int g_failures = 0;
    int g_checks = 0;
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
        const int before = g_failures;
        ++g_casesRun;
        fn();
        if (g_failures == before)
        {
            ++g_casesPassed;
            std::cout << "CASE_PASS: " << name << '\n';
        }
        else
        {
            std::cout << "CASE_FAIL: " << name << '\n';
        }
    }

    Catalog MakeCatalog(const char* name, int seed, std::size_t starCount = 0)
    {
        Catalog catalog{};
        catalog.Metadata.DisplayName = name;
        catalog.Metadata.GenerationSeed = seed;
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.Rotation = EulerDegrees{1.0F, 2.0F, 3.0F};
        catalog.Stars.resize(starCount);
        catalog.SourcePath = std::filesystem::path("catalogs") / (std::string(name) + ".bin");
        return catalog;
    }

    void CaseInitialEmptyAndShowConsumeOnce()
    {
        CatalogPreviewHandoff handoff;
        CatalogPreviewHandoff::PendingRequest out{};
        out.Sequence = 999;

        Expect(!handoff.ConsumePending(out), "initial slot empty");
        Expect(out.Sequence == 999u, "empty consume leaves output untouched");

        const Catalog input = MakeCatalog("Alpha", 101, 4);
        const Result<Unit> result = handoff.ShowPreview(input);
        Expect(result.HasValue(), "ShowPreview returns success Unit");
        Expect(!result.HasError(), "ShowPreview no error");

        CatalogPreviewHandoff::PendingRequest consumed{};
        Expect(handoff.ConsumePending(consumed), "first consume succeeds");
        Expect(consumed.RequestKind == CatalogPreviewHandoff::Kind::Show, "consumed kind Show");
        Expect(consumed.CatalogValue == input, "consumed catalog deep-equals input");
        Expect(consumed.Sequence == 1u, "first sequence is 1");
        Expect(!handoff.ConsumePending(consumed), "second consume returns false (single consumption)");

        const Catalog second = MakeCatalog("Beta", 202, 2);
        Expect(handoff.ShowPreview(second).HasValue(), "second ShowPreview succeeds");
        Expect(handoff.ConsumePending(consumed), "consume after new request succeeds");
        Expect(consumed.Sequence == 2u, "sequence increments monotonically after consume");
        Expect(consumed.CatalogValue == second, "second catalog delivered");
    }

    void CaseRevertKindAndDeepCopy()
    {
        CatalogPreviewHandoff handoff;
        Catalog input = MakeCatalog("RevertMe", 77, 3);
        const std::string originalName = input.Metadata.DisplayName;
        const std::size_t originalStars = input.Stars.size();

        Expect(handoff.RevertPreview(input).HasValue(), "RevertPreview returns success");
        input.Metadata.DisplayName = "MutatedAfterQueue";
        input.Stars.clear();

        CatalogPreviewHandoff::PendingRequest consumed{};
        Expect(handoff.ConsumePending(consumed), "consume queued revert");
        Expect(consumed.RequestKind == CatalogPreviewHandoff::Kind::Revert, "consumed kind Revert");
        Expect(consumed.CatalogValue.Metadata.DisplayName == originalName, "queued catalog is an independent copy");
        Expect(consumed.CatalogValue.Stars.size() == originalStars, "star vector copied");
        Expect(consumed.CatalogValue.SourcePath.filename() == std::filesystem::path("RevertMe.bin"),
            "source path preserved in copy");
    }

    void CaseLatestWinsAcrossShowAndRevert()
    {
        CatalogPreviewHandoff handoff;
        const Catalog a = MakeCatalog("A", 1, 1);
        const Catalog b = MakeCatalog("B", 2, 1);
        const Catalog c = MakeCatalog("C", 3, 1);
        const Catalog d = MakeCatalog("D", 4, 1);

        (void)handoff.ShowPreview(a);
        (void)handoff.ShowPreview(b);
        (void)handoff.RevertPreview(c);

        CatalogPreviewHandoff::PendingRequest consumed{};
        Expect(handoff.ConsumePending(consumed), "consume latest slot");
        Expect(consumed.RequestKind == CatalogPreviewHandoff::Kind::Revert, "latest Revert beats earlier Shows");
        Expect(consumed.CatalogValue.Metadata.DisplayName == "C", "latest Revert payload delivered");
        Expect(consumed.Sequence == 3u, "sequence reflects all three issued requests");
        Expect(!handoff.ConsumePending(consumed), "superseded requests not delivered");

        (void)handoff.RevertPreview(c);
        (void)handoff.ShowPreview(d);
        Expect(handoff.ConsumePending(consumed), "consume after cross-kind overwrite");
        Expect(consumed.RequestKind == CatalogPreviewHandoff::Kind::Show, "later Show beats earlier Revert");
        Expect(consumed.CatalogValue.Metadata.DisplayName == "D", "Show payload matches later request");
        Expect(consumed.Sequence == 5u, "sequence continues monotonically");
    }

    void CaseProgressTracking()
    {
        CatalogPreviewHandoff handoff;
        Expect(!handoff.GetProgress().has_value(), "initial progress empty");

        handoff.ShowProgress(0.25);
        Expect(handoff.GetProgress().has_value() && *handoff.GetProgress() == 0.25, "progress 0.25 stored");

        handoff.ShowProgress(std::nullopt);
        Expect(!handoff.GetProgress().has_value(), "nullopt progress stored as indeterminate");

        handoff.ShowProgress(1.0);
        Expect(handoff.GetProgress().has_value() && *handoff.GetProgress() == 1.0, "progress 1.0 stored");
    }

    void CaseShutdownSemanticsAndIdempotence()
    {
        CatalogPreviewHandoff handoff;
        const Catalog a = MakeCatalog("BeforeShutdown", 5, 2);
        (void)handoff.ShowPreview(a);
        handoff.ShowProgress(0.75);

        handoff.Shutdown();
        handoff.Shutdown();
        Expect(handoff.IsShutdown(), "IsShutdown true after Shutdown");
        CatalogPreviewHandoff::PendingRequest out{};
        Expect(!handoff.ConsumePending(out), "Shutdown clears pending slot and blocks consumption");
        Expect(!handoff.GetProgress().has_value(), "Shutdown clears progress");

        const Result<Unit> showResult = handoff.ShowPreview(a);
        const Result<Unit> revertResult = handoff.RevertPreview(a);
        Expect(showResult.HasError() && showResult.Error().Code == ErrorCode::Cancelled,
            "ShowPreview after shutdown fails with Cancelled");
        Expect(revertResult.HasError() && revertResult.Error().Code == ErrorCode::Cancelled,
            "RevertPreview after shutdown fails with Cancelled");
        handoff.ShowProgress(0.5);
        Expect(!handoff.GetProgress().has_value(), "ShowProgress after shutdown is no-op");
        Expect(!handoff.ConsumePending(out), "still nothing consumable after rejected requests");
    }

    void CaseConcurrentProducersConsumer()
    {
        CatalogPreviewHandoff handoff;
        constexpr int kProducerThreads = 4;
        constexpr int kPerProducer = 1500;

        std::atomic<int> producersRunning{kProducerThreads};
        std::atomic<bool> stopConsumer{false};
        std::vector<std::thread> producers;
        std::vector<std::uint64_t> consumedSequences;
        std::vector<bool> payloadConsistent;
        bool monotonicSoFar = true;

        std::thread consumer([&]() {
            CatalogPreviewHandoff::PendingRequest req{};
            std::uint64_t lastSeq = 0;
            while (!stopConsumer.load(std::memory_order_acquire))
            {
                if (handoff.ConsumePending(req))
                {
                    if (req.Sequence <= lastSeq)
                    {
                        monotonicSoFar = false;
                    }
                    lastSeq = req.Sequence;
                    consumedSequences.push_back(req.Sequence);
                    const std::string& name = req.CatalogValue.Metadata.DisplayName;
                    const bool consistent = name.rfind("show-", 0) == 0 || name.rfind("revert-", 0) == 0;
                    payloadConsistent.push_back(consistent && !req.CatalogValue.Stars.empty());
                }
                else
                {
                    std::this_thread::yield();
                }
            }
            while (handoff.ConsumePending(req))
            {
                consumedSequences.push_back(req.Sequence);
            }
        });

        for (int t = 0; t < kProducerThreads; ++t)
        {
            producers.emplace_back([&, t]() {
                const std::string prefix = (t % 2 == 0) ? "show-" : "revert-";
                for (int i = 0; i < kPerProducer; ++i)
                {
                    Catalog cat = MakeCatalog((prefix + std::to_string(t) + "-" + std::to_string(i)).c_str(), i, 1);
                    if (t % 2 == 0)
                    {
                        (void)handoff.ShowPreview(cat);
                    }
                    else
                    {
                        (void)handoff.RevertPreview(cat);
                    }
                    handoff.ShowProgress(static_cast<double>(i % 100) / 100.0);
                }
                producersRunning.fetch_sub(1, std::memory_order_acq_rel);
            });
        }

        for (auto& thread : producers)
        {
            thread.join();
        }
        stopConsumer.store(true, std::memory_order_release);
        consumer.join();

        Expect(producersRunning.load() == 0, "all producers completed");
        Expect(monotonicSoFar, "consumed sequences strictly increasing across consumes");
        bool strictlySorted = true;
        for (std::size_t i = 1; i < consumedSequences.size(); ++i)
        {
            if (consumedSequences[i] <= consumedSequences[i - 1])
            {
                strictlySorted = false;
            }
        }
        Expect(strictlySorted, "all consumed sequences strictly sorted");
        bool allPayloadsConsistent = true;
        for (bool ok : payloadConsistent)
        {
            allPayloadsConsistent = allPayloadsConsistent && ok;
        }
        Expect(allPayloadsConsistent, "every consumed catalog copy intact under contention");

        CatalogPreviewHandoff::PendingRequest leftover{};
        Expect(!handoff.ConsumePending(leftover), "slot drained after producers join");

        const std::uint64_t beforeSeq = consumedSequences.empty() ? 0 : consumedSequences.back();
        (void)handoff.ShowPreview(MakeCatalog("FinalAfterDrain", 9, 1));
        Expect(handoff.ConsumePending(leftover), "new request after contention accepted");
        Expect(leftover.Sequence > beforeSeq && leftover.Sequence <= static_cast<std::uint64_t>(kProducerThreads * kPerProducer + 1),
            "sequence monotonic and bounded by total issued count");
    }

    void CaseConcurrentShutdownStopsIntake()
    {
        CatalogPreviewHandoff handoff;
        std::atomic<bool> start{false};
        std::vector<std::thread> threads;
        for (int t = 0; t < 3; ++t)
        {
            threads.emplace_back([&]() {
                while (!start.load(std::memory_order_acquire))
                {
                    std::this_thread::yield();
                }
                for (int i = 0; i < 500; ++i)
                {
                    (void)handoff.ShowPreview(MakeCatalog("Race", i, 1));
                    (void)handoff.RevertPreview(MakeCatalog("RaceR", i, 1));
                    handoff.ShowProgress(0.3);
                }
            });
        }
        start.store(true, std::memory_order_release);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        handoff.Shutdown();
        for (auto& thread : threads)
        {
            thread.join();
        }

        Expect(handoff.IsShutdown(), "shutdown completed under concurrent writers");
        CatalogPreviewHandoff::PendingRequest out{};
        Expect(!handoff.ConsumePending(out), "no request consumable after shutdown joins");
        Expect(handoff.ShowPreview(MakeCatalog("Late", 1)).HasError(), "late Show rejected after concurrent shutdown");
    }
}

int main()
{
    RunCase("initial_empty_and_show_consume_once", &CaseInitialEmptyAndShowConsumeOnce);
    RunCase("revert_kind_and_deep_copy", &CaseRevertKindAndDeepCopy);
    RunCase("latest_wins_across_show_and_revert", &CaseLatestWinsAcrossShowAndRevert);
    RunCase("progress_tracking", &CaseProgressTracking);
    RunCase("shutdown_semantics_and_idempotence", &CaseShutdownSemanticsAndIdempotence);
    RunCase("concurrent_producers_consumer", &CaseConcurrentProducersConsumer);
    RunCase("concurrent_shutdown_stops_intake", &CaseConcurrentShutdownStopsIntake);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
