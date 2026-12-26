#include "Application/Diagnostics/DiagnosticsService.h"
#include "Application/Diagnostics/IDiagnosticsSink.h"
#include "Application/Persistence/IClock.h"
#include "Core/State/CatalogState.h"
#include "Core/State/RendererState.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_)
#error "Diagnostics Application headers must not pull Windows, D3D, or F4SE headers"
#endif

#include "Infrastructure/Diagnostics/FileLogger.h"

#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <malloc.h>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    std::size_t g_newCalls = 0;
    bool g_countNew = false;
}

void* operator new(std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size)
{
    void* p = std::malloc(size == 0 ? 1 : size);
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new(std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void* operator new[](std::size_t size, std::align_val_t alignment)
{
    void* p = _aligned_malloc(size == 0 ? 1 : size, static_cast<std::size_t>(alignment));
    if (p == nullptr) throw std::bad_alloc();
    if (g_countNew) ++g_newCalls;
    return p;
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }

namespace
{
    using namespace StarrySkies;

    static_assert(_MSVC_LANG >= 202302L, "DiagnosticsServiceTests require C++23 or later");
    static_assert(std::is_abstract_v<IDiagnosticsSink>);
    static_assert(std::is_same_v<decltype(&IDiagnosticsSink::Publish), Unit (IDiagnosticsSink::*)(const DiagnosticsRecord&)>);
    static_assert(std::is_trivially_copyable_v<DiagnosticsRecord>);
    static_assert(std::is_standard_layout_v<DiagnosticsRecord>);
    static_assert(!std::is_copy_constructible_v<DiagnosticsService>);
    static_assert(!std::is_move_constructible_v<DiagnosticsService>);
    static_assert(!std::is_copy_constructible_v<FileLogger>);
    static_assert(!std::is_move_constructible_v<FileLogger>);
    static_assert(std::is_base_of_v<IDiagnosticsSink, FileLogger>);
    static_assert(std::is_same_v<decltype(&FileLogger::Publish), Unit (FileLogger::*)(const DiagnosticsRecord&) noexcept>);
    static_assert(noexcept(std::declval<DiagnosticsService&>().Publish(
        std::declval<RendererState>(),
        std::declval<CatalogState>(),
        std::declval<const DiagnosticsSnapshot&>())));
    static_assert(noexcept(std::declval<FileLogger&>().Publish(std::declval<const DiagnosticsRecord&>())));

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

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override
        {
            ++Calls;
            return Now;
        }

        mutable std::size_t Calls{0};
        double Now{0.0};
    };

    class RecordingSink final : public IDiagnosticsSink
    {
    public:
        explicit RecordingSink(std::size_t reserveCapacity = 0)
        {
            Records.reserve(reserveCapacity);
        }

        Unit Publish(const DiagnosticsRecord& record) override
        {
            Records.push_back(record);
            return Unit{};
        }

        std::vector<DiagnosticsRecord> Records;
    };

    class ThrowingSink final : public IDiagnosticsSink
    {
    public:
        Unit Publish(const DiagnosticsRecord& record) override
        {
            ++Attempts;
            LastAttempt = record;
            if (Mode == 1)
            {
                throw std::runtime_error("synthetic sink failure");
            }
            if (Mode == 2)
            {
                throw 42;
            }
            ++Accepted;
            return Unit{};
        }

        int Mode{0};
        int Attempts{0};
        int Accepted{0};
        DiagnosticsRecord LastAttempt{};
    };

    DiagnosticsSnapshot MakeSnapshot(std::uint64_t sequence)
    {
        DiagnosticsSnapshot snapshot{};
        snapshot.FrameSequence = sequence;
        snapshot.StarSplatGpuTimeMs = 1.25F;
        snapshot.HookCpuTimeMs = 0.75F;
        snapshot.StarSplatGpuTimeValid = false;
        snapshot.HookCpuTimeValid = true;
        snapshot.CatalogStarCount = 109400;
        snapshot.VisibleStarCount = 0;
        snapshot.VisibleStarCountValid = false;
        snapshot.TargetWidth = 1920;
        snapshot.TargetHeight = 1080;
        snapshot.TargetDimensionsValid = true;
        snapshot.CommunityShadersObserved = false;
        snapshot.UpscalerObserved = true;
        snapshot.DeviceLost = false;
        snapshot.LastPlatformCode = 0;
        snapshot.LastPlatformCodeValid = false;
        return snapshot;
    }

    std::string ExpectedLine(const DiagnosticsRecord& record)
    {
        std::string out;
        out.reserve(256);
        std::array<char, 64> num{};

        auto appendNum = [&](auto value)
        {
            const auto res = std::to_chars(num.data(), num.data() + num.size(), value);
            if (res.ec == std::errc{})
            {
                out.append(num.data(), res.ptr);
            }
        };
        auto appendText = [&](std::string_view text) { out.append(text); };
        auto rendererName = [](RendererState state) -> std::string_view
        {
            switch (state)
            {
            case RendererState::Initializing: return "Initializing";
            case RendererState::Active: return "Active";
            case RendererState::VanillaFallback: return "VanillaFallback";
            case RendererState::UnsupportedRuntime: return "UnsupportedRuntime";
            }
            return "Unknown";
        };
        auto catalogName = [](CatalogState state) -> std::string_view
        {
            switch (state)
            {
            case CatalogState::Loading: return "Loading";
            case CatalogState::Ready: return "Ready";
            case CatalogState::Failed: return "Failed";
            }
            return "Unknown";
        };

        appendText("ts_ms=");
        appendNum(record.TimestampMs);
        appendText(" seq=");
        appendNum(record.Snapshot.FrameSequence);
        appendText(" renderer=");
        appendText(rendererName(record.Renderer));
        appendText(" catalog=");
        appendText(catalogName(record.Catalog));
        appendText(" catalog_count=");
        appendNum(record.Snapshot.CatalogStarCount);
        appendText(" target=");
        appendNum(record.Snapshot.TargetWidth);
        appendText("x");
        appendNum(record.Snapshot.TargetHeight);
        appendText(" device_lost=");
        appendText(record.Snapshot.DeviceLost ? "1" : "0");
        if (record.Snapshot.LastPlatformCodeValid)
        {
            appendText(" platform=");
            appendNum(record.Snapshot.LastPlatformCode);
        }
        appendText(" gpu=not measured visible=not measured\n");
        return out;
    }

    std::string ReadWholeFile(const std::filesystem::path& path, bool& opened)
    {
        std::ifstream in(path, std::ios::binary);
        opened = in.is_open();
        if (!opened)
        {
            return {};
        }
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    std::filesystem::path TestRoot()
    {
#ifdef STARRYSKIES_SOURCE_DIR
        return std::filesystem::path(STARRYSKIES_SOURCE_DIR) / "build" / "chunks" / "c19" / "test-output";
#else
        return std::filesystem::current_path() / "c19-test-output";
#endif
    }

    std::filesystem::path FreshCaseDir(const char* name)
    {
        const std::filesystem::path dir = TestRoot() / name;
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        return dir;
    }

    std::size_t CountChar(const std::string& text, char c)
    {
        std::size_t count = 0;
        for (char ch : text)
        {
            if (ch == c) ++count;
        }
        return count;
    }

    void CaseFirstPublishImmediateAndClockTimestamp()
    {
        RecordingSink sink(4);
        FakeClock clock;
        clock.Now = 0.0;
        DiagnosticsService service(sink, clock);

        DiagnosticsSnapshot snapshot = MakeSnapshot(0);
        Expect(service.Publish(RendererState::Initializing, CatalogState::Loading, snapshot) == Unit{}, "First Publish returns Unit");
        Expect(sink.Records.size() == 1, "First record publishes immediately at clock 0 and sequence 0");
        Expect(clock.Calls == 1, "First Publish reads clock exactly once");
        Expect(sink.Records[0].Snapshot == snapshot, "First record preserves snapshot value");
        Expect(sink.Records[0].Renderer == RendererState::Initializing, "First record preserves RendererState");
        Expect(sink.Records[0].Catalog == CatalogState::Loading, "First record preserves CatalogState");
        Expect(sink.Records[0].TimestampMs == 0.0, "First record TimestampMs comes from clock");

        clock.Now = 123.456;
        snapshot.FrameSequence = 55;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Second record inside window throttled");
        Expect(clock.Calls == 2, "Throttled check also reads clock exactly once");
    }

    void CaseThrottleExact1000BoundariesAndFixedAnchor()
    {
        RecordingSink sink(8);
        FakeClock clock;
        DiagnosticsService service(sink, clock);
        DiagnosticsSnapshot snapshot = MakeSnapshot(1);

        clock.Now = 100.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Publish at t=100 accepted");

        clock.Now = 500.0;
        snapshot.FrameSequence = 2;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Throttled call at t=500 not published");

        clock.Now = 1099.999;
        snapshot.FrameSequence = 3;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "t=1099.999 (999.999 ms after publish) throttled");

        clock.Now = 1100.0;
        snapshot.FrameSequence = 4;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 2, "Exact 1000 ms boundary publishes (anchor stayed at t=100, not t=500 or t=1099.999)");
        Expect(sink.Records.back().TimestampMs == 1100.0, "Published record stamps its own clock time");
        Expect(sink.Records.back().Snapshot.FrameSequence == 4, "Published record carries latest sequence");

        clock.Now = 2099.999;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 2, "t=2099.999 throttled relative to t=1100 anchor");

        clock.Now = 2100.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 3, "Next exact 1000 ms boundary publishes");
    }

    void CaseBackwardsClockSuppression()
    {
        RecordingSink sink(8);
        FakeClock clock;
        DiagnosticsService service(sink, clock);
        const DiagnosticsSnapshot snapshot = MakeSnapshot(10);

        clock.Now = 1000.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Initial publish at t=1000");

        clock.Now = 500.0;
        service.Publish(RendererState::VanillaFallback, CatalogState::Failed, snapshot);
        Expect(sink.Records.size() == 1, "Backwards clock t=500 suppresses even on state change");

        clock.Now = 1999.99;
        service.Publish(RendererState::VanillaFallback, CatalogState::Failed, snapshot);
        Expect(sink.Records.size() == 1, "Backwards recovery still below anchor+1000 suppresses");

        clock.Now = 2000.0;
        service.Publish(RendererState::VanillaFallback, CatalogState::Failed, snapshot);
        Expect(sink.Records.size() == 2, "Clock reaching anchor+1000 after backwards jump publishes");
        Expect(sink.Records.back().Renderer == RendererState::VanillaFallback, "Suppressed intermediate state did not overwrite later state");
    }

    void CaseOptionBSequenceDedupeWithinWindowOnly()
    {
        RecordingSink sink(8);
        FakeClock clock;
        DiagnosticsService service(sink, clock);
        DiagnosticsSnapshot snapshot = MakeSnapshot(42);

        clock.Now = 0.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "First sequence 42 publishes");

        clock.Now = 200.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Repeat sequence 42 inside 1000 ms window suppressed");

        clock.Now = 400.0;
        snapshot.FrameSequence = 43;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 1, "Distinct sequence 43 inside throttle window also throttled");

        clock.Now = 1000.0;
        snapshot.FrameSequence = 42;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 2, "At exact >=1000 ms unchanged sequence 42 and unchanged states publish");
        Expect(sink.Records.back().Snapshot.FrameSequence == 42, "Unchanged sequence recorded at boundary publish");

        clock.Now = 1500.0;
        snapshot.FrameSequence = 99;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 2, "Throttled sequence 99 does not move anchor");

        clock.Now = 2000.0;
        snapshot.FrameSequence = 42;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Records.size() == 3, "Anchor stayed at t=1000 despite t=1500 throttle");
    }

    void CaseMultipleMetricsAndStatesPreserved()
    {
        RecordingSink sink(64);
        FakeClock clock;
        DiagnosticsService service(sink, clock);

        const std::array<RendererState, 4> renderers{
            RendererState::Initializing,
            RendererState::Active,
            RendererState::VanillaFallback,
            RendererState::UnsupportedRuntime};
        const std::array<CatalogState, 3> catalogs{
            CatalogState::Loading,
            CatalogState::Ready,
            CatalogState::Failed};

        std::size_t expectedCount = 0;
        for (std::size_t r = 0; r < renderers.size(); ++r)
        {
            for (std::size_t c = 0; c < catalogs.size(); ++c)
            {
                clock.Now = 1000.0 + static_cast<double>(expectedCount) * 1000.0;
                DiagnosticsSnapshot snapshot = MakeSnapshot(500 + expectedCount);
                snapshot.CatalogStarCount = static_cast<std::uint32_t>(109400 + expectedCount);
                snapshot.TargetWidth = static_cast<std::uint32_t>(1280 + r * 16);
                snapshot.TargetHeight = static_cast<std::uint32_t>(720 + c * 16);
                snapshot.DeviceLost = ((r + c) % 2) != 0;
                snapshot.LastPlatformCodeValid = (c != 0);
                snapshot.LastPlatformCode = -2147024809LL + static_cast<std::int64_t>(expectedCount);
                snapshot.StarSplatGpuTimeMs = 2.5F + static_cast<float>(expectedCount);
                snapshot.HookCpuTimeMs = 0.5F + static_cast<float>(c);

                service.Publish(renderers[r], catalogs[c], snapshot);
                ++expectedCount;
            }
        }

        Expect(sink.Records.size() == expectedCount, "All 12 spaced metric/state combinations published");
        for (std::size_t i = 0; i < expectedCount; ++i)
        {
            Expect(sink.Records[i].Renderer == renderers[i / 3], "Record preserves renderer enum");
            Expect(sink.Records[i].Catalog == catalogs[i % 3], "Record preserves catalog enum");
            Expect(sink.Records[i].TimestampMs == 1000.0 + static_cast<double>(i) * 1000.0, "Record timestamp matches exact clock ms");
        }
    }

    void CaseContainedSinkExceptionsAndRecovery()
    {
        ThrowingSink sink;
        FakeClock clock;
        DiagnosticsService service(sink, clock);
        const DiagnosticsSnapshot snapshot = MakeSnapshot(7);

        sink.Mode = 1;
        clock.Now = 0.0;
        Expect(service.Publish(RendererState::Active, CatalogState::Ready, snapshot) == Unit{},
            "Throwing std::runtime_error sink contained and returns Unit");
        Expect(sink.Attempts == 1 && sink.Accepted == 0, "First throwing attempt reached sink");

        clock.Now = 10.0;
        Expect(service.Publish(RendererState::Active, CatalogState::Ready, snapshot) == Unit{},
            "Repeated throwing sink call still noexcept-contained");
        Expect(sink.Attempts == 2 && sink.Accepted == 0, "Failed sink attempt did not advance time anchor");

        sink.Mode = 2;
        clock.Now = 20.0;
        service.Publish(RendererState::VanillaFallback, CatalogState::Failed, snapshot);
        Expect(sink.Attempts == 3 && sink.Accepted == 0, "Non-std int exception from sink contained");

        sink.Mode = 0;
        clock.Now = 30.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Attempts == 4 && sink.Accepted == 1, "Sink recovers on next call after contained exceptions");
        Expect(sink.LastAttempt.TimestampMs == 30.0, "Recovered record carries current clock timestamp");

        clock.Now = 1029.999;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Attempts == 4, "After recovery sink publish anchor throttles normally");

        clock.Now = 1030.0;
        service.Publish(RendererState::Active, CatalogState::Ready, snapshot);
        Expect(sink.Attempts == 5 && sink.Accepted == 2, "Service publishes again at exact 1000 ms after recovery");
    }

    void CaseFileLoggerCreatesParentFlushesAndExactFormat()
    {
        const std::filesystem::path dir = FreshCaseDir("exact_format") / "a" / "b" / "logs";
        const std::filesystem::path path = dir / "StarrySkiesDiagnostics.log";
        std::error_code ec;
        Expect(!std::filesystem::exists(dir, ec), "Parent directory absent before logger construction");

        DiagnosticsRecord recordA{};
        recordA.Snapshot = MakeSnapshot(123456789ULL);
        recordA.Renderer = RendererState::Active;
        recordA.Catalog = CatalogState::Ready;
        recordA.TimestampMs = 1234.5;

        DiagnosticsRecord recordB{};
        recordB.Snapshot = MakeSnapshot(42ULL);
        recordB.Snapshot.CatalogStarCount = 0;
        recordB.Snapshot.TargetWidth = 3440;
        recordB.Snapshot.TargetHeight = 1440;
        recordB.Snapshot.DeviceLost = true;
        recordB.Snapshot.LastPlatformCodeValid = true;
        recordB.Snapshot.LastPlatformCode = -2147024809LL;
        recordB.Renderer = RendererState::VanillaFallback;
        recordB.Catalog = CatalogState::Failed;
        recordB.TimestampMs = 9999.0;

        {
            FileLogger logger(path);
            Expect(!std::filesystem::exists(path, ec), "Constructor does not create file before first Publish");
            Expect(logger.Publish(recordA) == Unit{}, "First FileLogger Publish returns Unit");
            Expect(std::filesystem::is_directory(dir, ec), "First Publish created nested parent directories");
            Expect(std::filesystem::is_regular_file(path, ec), "First Publish created StarrySkiesDiagnostics.log");

            bool opened = false;
            const std::string afterFirst = ReadWholeFile(path, opened);
            Expect(opened, "File readable while FileLogger handle still open");
            Expect(afterFirst == ExpectedLine(recordA), "First line flushed and matches exact byte format");

            Expect(logger.Publish(recordB) == Unit{}, "Second FileLogger Publish returns Unit");
            const std::string afterSecond = ReadWholeFile(path, opened);
            const std::string expectedBoth = ExpectedLine(recordA) + ExpectedLine(recordB);
            Expect(opened && afterSecond == expectedBoth, "Two lines appended with exact tokens and single newline each");
            Expect(CountChar(afterSecond, '\n') == 2, "Exactly two line feeds for two accepted records");
            Expect(afterSecond.find('\r') == std::string::npos, "Lines use LF without CR");
            Expect(afterSecond.find("gpu=not measured visible=not measured\n") != std::string::npos,
                "Explicit not-measured GPU/visible tokens present");
            Expect(afterSecond.find("platform=") != std::string::npos
                && afterSecond.find("platform=") > afterSecond.find('\n'),
                "Optional platform token omitted on invalid record and present on valid record");
        }
        std::filesystem::remove_all(TestRoot() / "exact_format", ec);
    }

    void CaseFileLoggerAllEnumNames()
    {
        const std::filesystem::path path = FreshCaseDir("enum_names") / "StarrySkiesDiagnostics.log";
        const std::array<RendererState, 4> renderers{
            RendererState::Initializing,
            RendererState::Active,
            RendererState::VanillaFallback,
            RendererState::UnsupportedRuntime};
        const std::array<CatalogState, 3> catalogs{
            CatalogState::Loading,
            CatalogState::Ready,
            CatalogState::Failed};

        {
            FileLogger logger(path);
            for (std::size_t r = 0; r < renderers.size(); ++r)
            {
                for (std::size_t c = 0; c < catalogs.size(); ++c)
                {
                    DiagnosticsRecord rec{};
                    rec.Snapshot = MakeSnapshot(r * 10 + c);
                    rec.Renderer = renderers[r];
                    rec.Catalog = catalogs[c];
                    rec.TimestampMs = static_cast<double>(r * 3 + c);
                    logger.Publish(rec);
                }
            }
        }

        bool opened = false;
        const std::string content = ReadWholeFile(path, opened);
        std::string expected;
        for (std::size_t r = 0; r < renderers.size(); ++r)
        {
            for (std::size_t c = 0; c < catalogs.size(); ++c)
            {
                DiagnosticsRecord rec{};
                rec.Snapshot = MakeSnapshot(r * 10 + c);
                rec.Renderer = renderers[r];
                rec.Catalog = catalogs[c];
                rec.TimestampMs = static_cast<double>(r * 3 + c);
                expected += ExpectedLine(rec);
            }
        }
        Expect(opened && content == expected, "All 4 renderer and 3 catalog enum names serialize with exact spellings");
        Expect(content.find("VanillaFallback") != std::string::npos
            && content.find("UnsupportedRuntime") != std::string::npos,
            "Fallback and unsupported state names present");

        std::error_code ec;
        std::filesystem::remove_all(TestRoot() / "enum_names", ec);
    }

    void CaseFileLoggerReopenAppendsAndCloseSymmetry()
    {
        const std::filesystem::path dir = FreshCaseDir("reopen_close");
        const std::filesystem::path path = dir / "StarrySkiesDiagnostics.log";
        const std::filesystem::path renamedPath = dir / "renamed.log";

        DiagnosticsRecord rec1{};
        rec1.Snapshot = MakeSnapshot(11);
        rec1.Renderer = RendererState::Initializing;
        rec1.Catalog = CatalogState::Loading;
        rec1.TimestampMs = 1.0;

        DiagnosticsRecord rec2 = rec1;
        rec2.Snapshot.FrameSequence = 12;
        rec2.TimestampMs = 2.0;

        DiagnosticsRecord rec3 = rec1;
        rec3.Snapshot.FrameSequence = 13;
        rec3.TimestampMs = 1005.0;

        {
            FileLogger logger(path);
            logger.Publish(rec1);
            logger.Publish(rec2);

            std::error_code whileOpenEc;
            std::filesystem::rename(path, renamedPath, whileOpenEc);
            Expect(whileOpenEc.value() != 0, "Rename blocked while logger holds open handle (handle not leaked/closed early)");
        }

        std::error_code ec;
        Expect(!std::filesystem::exists(renamedPath, ec), "Blocked rename left original filename intact");
        std::filesystem::rename(path, renamedPath, ec);
        Expect(!ec && std::filesystem::exists(renamedPath, ec), "Destructor closed handle so file can be renamed");
        std::filesystem::rename(renamedPath, path, ec);
        Expect(!ec, "Renamed file restored for reopen test");

        {
            FileLogger reopened(path);
            reopened.Publish(rec3);
        }

        bool opened = false;
        const std::string content = ReadWholeFile(path, opened);
        const std::string expected = ExpectedLine(rec1) + ExpectedLine(rec2) + ExpectedLine(rec3);
        Expect(opened && content == expected, "Reopen with OPEN_ALWAYS appends line without truncating prior lines");

        std::filesystem::remove(path, ec);
        Expect(!ec && !std::filesystem::exists(path, ec), "Final destructor releases handle for clean delete");
        std::filesystem::remove_all(dir, ec);
    }

    void CaseFileLoggerContainedOpenFailuresAndRetry()
    {
        const std::filesystem::path root = FreshCaseDir("open_failures");
        std::error_code ec;
        std::filesystem::create_directories(root, ec);

        const std::filesystem::path blocker = root / "blocker";
        {
            std::ofstream out(blocker);
            out << "not a directory";
        }
        const std::filesystem::path blockedLog = blocker / "nested" / "StarrySkiesDiagnostics.log";

        DiagnosticsRecord rec{};
        rec.Snapshot = MakeSnapshot(77);
        rec.Renderer = RendererState::VanillaFallback;
        rec.Catalog = CatalogState::Loading;
        rec.TimestampMs = 50.0;

        {
            FileLogger blockedLogger(blockedLog);
            Expect(blockedLogger.Publish(rec) == Unit{}, "Open failure (parent path is regular file) returns Unit");
            Expect(blockedLogger.Publish(rec) == Unit{}, "Second failed open attempt also contained without throw");
            Expect(!std::filesystem::exists(blockedLog, ec), "Failed open creates no partial log file");
            Expect(std::filesystem::is_regular_file(blocker, ec), "Blocker file untouched by failed open");

            std::filesystem::remove(blocker, ec);
            Expect(!ec, "Blocker removed while failed logger alive (no leaked handle on blocker)");
            Expect(blockedLogger.Publish(rec) == Unit{}, "Retry open on next accepted Publish succeeds after blocker removal");
            Expect(std::filesystem::is_regular_file(blockedLog, ec), "Retry open created parent and log file");

            bool opened = false;
            Expect(ReadWholeFile(blockedLog, opened) == ExpectedLine(rec), "Only retry-accepted record line written on retry recovery");
        }

        const std::filesystem::path dirTarget = root / "existing_directory";
        std::filesystem::create_directories(dirTarget, ec);
        {
            FileLogger dirAsFileLogger(dirTarget);
            Expect(dirAsFileLogger.Publish(rec) == Unit{}, "CreateFile failure on directory-as-target contained");
            Expect(dirAsFileLogger.Publish(rec) == Unit{}, "Repeated CreateFile failure contained");
        }
        Expect(std::filesystem::is_directory(dirTarget, ec), "Existing directory still intact after failed open attempts");

        std::filesystem::remove_all(root, ec);
    }

    void CaseZeroAllocationSteadyState()
    {
        RecordingSink memorySink(1024);
        FakeClock clock;
        DiagnosticsService memoryService(memorySink, clock);
        DiagnosticsSnapshot snapshot = MakeSnapshot(1);

        clock.Now = 0.0;
        memoryService.Publish(RendererState::Initializing, CatalogState::Loading, snapshot);

        double expectedAnchorMs = 0.0;
        std::size_t expectedPublished = 1;
        g_newCalls = 0;
        g_countNew = true;
        for (std::size_t i = 1; i <= 1000; ++i)
        {
            clock.Now = static_cast<double>(i) * 137.0;
            snapshot.FrameSequence = i;
            memoryService.Publish(
                (i % 2 == 0) ? RendererState::Active : RendererState::VanillaFallback,
                (i % 3 == 0) ? CatalogState::Ready : CatalogState::Loading,
                snapshot);
            if (clock.Now - expectedAnchorMs >= 1000.0)
            {
                expectedAnchorMs = clock.Now;
                ++expectedPublished;
            }
        }
        g_countNew = false;
        std::cout << "ALLOC_LOOP service_memory newCalls=" << g_newCalls
            << " published=" << memorySink.Records.size() << '\n';
        Expect(g_newCalls == 0, "Zero operator new calls across 1000 service Publish/throttle calls with memory sink");
        Expect(memorySink.Records.size() == expectedPublished, "Expected count published throughout throttle loop");

        const std::filesystem::path path = FreshCaseDir("alloc_logger") / "StarrySkiesDiagnostics.log";
        {
            FileLogger logger(path);
            DiagnosticsRecord rec{};
            rec.Snapshot = MakeSnapshot(0);
            rec.TimestampMs = 0.0;
            logger.Publish(rec);

            std::size_t expectedLines = 1;
            g_newCalls = 0;
            g_countNew = true;
            for (std::size_t i = 1; i <= 300; ++i)
            {
                rec.TimestampMs = static_cast<double>(i) * 1.25;
                rec.Snapshot.FrameSequence = i * 3;
                rec.Snapshot.CatalogStarCount = static_cast<std::uint32_t>(109400 - i);
                rec.Snapshot.DeviceLost = (i % 2) == 0;
                rec.Snapshot.LastPlatformCodeValid = (i % 3) == 0;
                rec.Snapshot.LastPlatformCode = -static_cast<std::int64_t>(i);
                rec.Renderer = (i % 2 == 0) ? RendererState::Active : RendererState::Initializing;
                logger.Publish(rec);
                ++expectedLines;
            }

            FakeClock combinedClock;
            DiagnosticsService combinedService(logger, combinedClock);
            double combinedAnchorMs = 0.0;
            bool combinedHasPublished = false;
            for (std::size_t i = 0; i < 200; ++i)
            {
                combinedClock.Now = static_cast<double>(i) * 137.0;
                combinedService.Publish(RendererState::Active, CatalogState::Ready, snapshot);
                if (!combinedHasPublished || combinedClock.Now - combinedAnchorMs >= 1000.0)
                {
                    combinedHasPublished = true;
                    combinedAnchorMs = combinedClock.Now;
                    ++expectedLines;
                }
            }
            g_countNew = false;

            bool opened = false;
            const std::string content = ReadWholeFile(path, opened);
            const std::size_t actualLines = CountChar(content, '\n');
            std::cout << "ALLOC_LOOP file_and_service newCalls=" << g_newCalls
                << " expectedLines=" << expectedLines << " actualLines=" << actualLines << '\n';
            Expect(g_newCalls == 0, "Zero operator new calls across 300 FileLogger Publish and 200 service->FileLogger calls after cold open");
            Expect(opened && actualLines == expectedLines, "Every measured accepted Publish appended exactly one line");
        }

        std::error_code ec;
        std::filesystem::remove_all(TestRoot(), ec);
    }
}

int main()
{
    std::error_code ec;
    std::filesystem::remove_all(TestRoot(), ec);

    RunCase("first_publish_immediate_and_clock_timestamp", &CaseFirstPublishImmediateAndClockTimestamp);
    RunCase("throttle_exact_1000_boundaries_and_fixed_anchor", &CaseThrottleExact1000BoundariesAndFixedAnchor);
    RunCase("backwards_clock_suppression", &CaseBackwardsClockSuppression);
    RunCase("option_b_sequence_dedupe_within_window_only", &CaseOptionBSequenceDedupeWithinWindowOnly);
    RunCase("multiple_metrics_and_states_preserved", &CaseMultipleMetricsAndStatesPreserved);
    RunCase("contained_sink_exceptions_and_recovery", &CaseContainedSinkExceptionsAndRecovery);
    RunCase("file_logger_creates_parent_flushes_and_exact_format", &CaseFileLoggerCreatesParentFlushesAndExactFormat);
    RunCase("file_logger_all_enum_names", &CaseFileLoggerAllEnumNames);
    RunCase("file_logger_reopen_appends_and_close_symmetry", &CaseFileLoggerReopenAppendsAndCloseSymmetry);
    RunCase("file_logger_contained_open_failures_and_retry", &CaseFileLoggerContainedOpenFailuresAndRetry);
    RunCase("zero_allocation_steady_state", &CaseZeroAllocationSteadyState);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    std::cout << "DiagnosticsServiceTests cases=" << g_casesRun << " checks=" << g_checks
        << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
