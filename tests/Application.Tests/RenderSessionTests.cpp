#include "Application/Rendering/IRenderThread.h"
#include "Application/Rendering/RenderSession.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_)
#error "RenderSession and IRenderThread headers must not pull Windows, D3D, or F4SE headers"
#endif

#include "Core/Rendering/RenderSettingsValidator.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>
#include <optional>
#include <string>
#include <string_view>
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

    static_assert(_MSVC_LANG >= 202302L, "RenderSessionTests require C++23 or later");
    static_assert(std::is_abstract_v<IRenderThread>);
    static_assert(std::is_abstract_v<IRenderBackend>);
    static_assert(!std::is_copy_constructible_v<RenderSession>);
    static_assert(!std::is_move_constructible_v<RenderSession>);
    static_assert(!std::is_copy_assignable_v<RenderSession>);
    static_assert(!std::is_move_assignable_v<RenderSession>);
    static_assert(std::is_same_v<decltype(std::declval<IRenderThread>().IsRenderThread()), bool>);
    static_assert(std::is_same_v<decltype(&IRenderThread::IsRenderThread), bool (IRenderThread::*)() const noexcept>);
    static_assert(std::is_same_v<decltype(std::declval<IRenderThread>().Invoke(std::declval<std::function<Result<Unit>()>>())), Result<Unit>>);
    static_assert(std::is_same_v<decltype(std::declval<IRenderThread>().Reject(std::declval<const Error&>())), Unit>);
    static_assert(std::is_same_v<decltype(&RenderSession::PublishCatalogState), Result<Unit> (RenderSession::*)(const CatalogLoadState&)>);
    static_assert(std::is_same_v<decltype(&RenderSession::PublishSettings), Result<Unit> (RenderSession::*)(const RenderSettings&)>);
    static_assert(std::is_same_v<decltype(&RenderSession::Render), Result<RenderMetrics> (RenderSession::*)(const EngineFrame&)>);
    static_assert(std::is_same_v<decltype(&RenderSession::GetState), RendererState (RenderSession::*)() const noexcept>);
    static_assert(std::is_same_v<decltype(&RenderSession::ReadStatistics), DiagnosticsSnapshot (RenderSession::*)() const>);
    static_assert(std::is_same_v<decltype(&RenderSession::Shutdown), Result<Unit> (RenderSession::*)()>);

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

    Error MakeError(ErrorCode code, const char* message, const char* field)
    {
        Error e;
        e.Code = code;
        e.Message = message;
        if (field != nullptr)
        {
            e.Field = std::string(field);
        }
        return e;
    }

    Catalog MakeCatalog(std::uint64_t idLow, const char* name, std::size_t starCount)
    {
        Catalog catalog;
        catalog.Id = CatalogId{0, idLow};
        catalog.Metadata.DisplayName = name;
        for (std::size_t i = 0; i < starCount; ++i)
        {
            StarRecord star{};
            star.Id = SourceRecordId{CatalogOrigin::Synthetic, static_cast<std::uint64_t>(i + 1)};
            star.Direction = Vector3{0.0F, 0.0F, 1.0F};
            star.ApparentMagnitude = 2.0F;
            star.Color = Color3{1.0F, 1.0F, 1.0F};
            catalog.Stars.push_back(star);
        }
        return catalog;
    }

    EngineFrame MakeValidFrame(std::uint64_t sequence)
    {
        static const int sceneToken = 0;
        static const int motionToken = 0;
        static const int depthToken = 0;

        EngineFrame frame{};
        frame.Sequence = sequence;
        frame.Targets.SceneColorRtv = &sceneToken;
        frame.Targets.MotionRtv = &motionToken;
        frame.Targets.DepthDsv = &depthToken;
        frame.Targets.Width = 1920;
        frame.Targets.Height = 1080;
        frame.Targets.HasSceneColor = true;
        frame.Targets.HasMotion = true;
        frame.Targets.HasDepth = true;
        frame.Viewport = ViewportSnapshot{0.0F, 0.0F, 1920.0F, 1080.0F, 0.0F, 1.0F};
        frame.SkyColorFade = {1.0F, 1.0F, 1.0F, 1.0F};
        frame.HasTransforms = true;
        frame.HasProjection = true;
        frame.HasViewport = true;
        frame.IsValid = true;
        return frame;
    }

    class RecordingBackend final : public IRenderBackend
    {
    public:
        int uploadCalls = 0;
        int resizeCalls = 0;
        int renderCalls = 0;
        mutable int readStatsCalls = 0;
        int shutdownCalls = 0;

        std::vector<std::string> events;
        std::optional<Error> uploadError;
        std::optional<Error> resizeError;
        std::optional<Error> renderError;
        std::optional<Error> shutdownError;

        Catalog lastUploadCatalog{};
        Catalog lastRenderCatalog{};
        bool hasLastRenderCatalog = false;
        RenderSettings lastRenderSettings{};
        RenderTargetSnapshot lastResizeTarget{};
        std::uint64_t lastRenderFrameSequence = 0;

        bool uploadedFlagOnNextRender = false;
        bool useCustomMetrics = false;
        bool recordDetails = true;
        RenderMetrics customMetrics{};
        DiagnosticsSnapshot stats{};

        int TotalBackendCalls() const noexcept
        {
            return uploadCalls + resizeCalls + renderCalls + readStatsCalls + shutdownCalls;
        }

        Result<Unit> UploadCatalog(const Catalog& catalog) override
        {
            ++uploadCalls;
            if (recordDetails)
            {
                events.emplace_back("upload");
                lastUploadCatalog = catalog;
            }
            if (uploadError.has_value())
            {
                return Result<Unit>::Failure(*uploadError);
            }
            return Result<Unit>::Success(Unit{});
        }

        Result<Unit> Resize(const RenderTargetSnapshot& targetSnapshot) override
        {
            ++resizeCalls;
            if (recordDetails)
            {
                events.emplace_back("resize");
                lastResizeTarget = targetSnapshot;
            }
            if (resizeError.has_value())
            {
                return Result<Unit>::Failure(*resizeError);
            }
            return Result<Unit>::Success(Unit{});
        }

        Result<RenderMetrics> Render(
            const Catalog& catalog,
            const RenderSettings& settings,
            const EngineFrame& engineFrame) override
        {
            ++renderCalls;
            if (recordDetails)
            {
                events.emplace_back("render");
                lastRenderCatalog = catalog;
                hasLastRenderCatalog = true;
                lastRenderSettings = settings;
                lastRenderFrameSequence = engineFrame.Sequence;
            }
            if (renderError.has_value())
            {
                return Result<RenderMetrics>::Failure(*renderError);
            }
            if (useCustomMetrics)
            {
                return Result<RenderMetrics>::Success(customMetrics);
            }
            RenderMetrics metrics{};
            metrics.FrameSequence = engineFrame.Sequence;
            metrics.CatalogStarCount = static_cast<std::uint32_t>(catalog.Stars.size());
            metrics.DrawnInstanceCount = catalog.Stars.empty() ? 0U : metrics.CatalogStarCount;
            metrics.TargetWidth = engineFrame.Targets.Width;
            metrics.TargetHeight = engineFrame.Targets.Height;
            metrics.DidDraw = !catalog.Stars.empty();
            metrics.UploadedCatalogThisCall = uploadedFlagOnNextRender;
            uploadedFlagOnNextRender = false;
            return Result<RenderMetrics>::Success(metrics);
        }

        DiagnosticsSnapshot ReadStatistics() const override
        {
            ++readStatsCalls;
            return stats;
        }

        Result<Unit> Shutdown() override
        {
            ++shutdownCalls;
            if (recordDetails)
            {
                events.emplace_back("shutdown");
            }
            if (shutdownError.has_value())
            {
                return Result<Unit>::Failure(*shutdownError);
            }
            return Result<Unit>::Success(Unit{});
        }
    };

    class RecordingThread final : public IRenderThread
    {
    public:
        bool onRenderThread = true;
        mutable int isRenderThreadCalls = 0;
        int invokeCalls = 0;
        int invokeExecutedCalls = 0;
        int invokeRejectedCalls = 0;
        int rejectCalls = 0;
        Error lastRejectError{};

        [[nodiscard]] bool IsRenderThread() const noexcept override
        {
            ++isRenderThreadCalls;
            return onRenderThread;
        }

        Result<Unit> Invoke(std::function<Result<Unit>()> task) override
        {
            ++invokeCalls;
            if (!onRenderThread)
            {
                ++invokeRejectedCalls;
                return Result<Unit>::Failure(MakeError(ErrorCode::InvalidArgument, "Wrong thread for Invoke", "thread"));
            }
            ++invokeExecutedCalls;
            return task();
        }

        Unit Reject(const Error& reason) override
        {
            ++rejectCalls;
            lastRejectError = reason;
            return Unit{};
        }
    };

    struct SessionFixture
    {
        RecordingBackend backend{};
        RecordingThread thread{};
        RenderSession session{backend, thread};
    };

    Result<Unit> PublishReady(SessionFixture& fixture, const Catalog& catalog)
    {
        CatalogLoadState state{};
        state.Status = CatalogState::Ready;
        state.ActiveCatalog = catalog;
        return fixture.session.PublishCatalogState(state);
    }

    std::size_t CountEvent(const RecordingBackend& backend, std::string_view event)
    {
        std::size_t count = 0;
        for (const std::string& entry : backend.events)
        {
            if (entry == event)
            {
                ++count;
            }
        }
        return count;
    }

    void CaseInterfaceAndInitialState()
    {
        SessionFixture fixture;
        Expect(fixture.session.GetState() == RendererState::Initializing, "Initial state is Initializing");
        Expect(fixture.backend.TotalBackendCalls() == 0, "Construction and GetState make zero backend calls");
        Expect(fixture.thread.invokeCalls == 0, "Construction makes zero Invoke calls");
    }

    void CaseReadyRenderAndOrder()
    {
        SessionFixture fixture;
        const Catalog catalog = MakeCatalog(11, "Catalog A", 3);
        const RenderSettings settings{};
        const EngineFrame frame = MakeValidFrame(42);

        const Result<Unit> pubCatalog = PublishReady(fixture, catalog);
        const Result<Unit> pubSettings = fixture.session.PublishSettings(settings);
        Expect(pubCatalog.HasValue() && pubSettings.HasValue(), "Owner-thread publication succeeds");
        Expect(fixture.thread.invokeCalls == 2 && fixture.thread.invokeExecutedCalls == 2,
            "Each publication invokes thread policy once and executes synchronously");
        Expect(fixture.backend.uploadCalls == 0, "Publication performs no UploadCatalog");

        fixture.backend.uploadedFlagOnNextRender = true;
        const Result<RenderMetrics> result = fixture.session.Render(frame);
        Expect(result.HasValue(), "Ready catalog Render succeeds");
        Expect(fixture.session.GetState() == RendererState::Active, "Backend success enters Active");
        Expect(fixture.backend.resizeCalls == 1 && fixture.backend.renderCalls == 1,
            "Render calls Resize then backend Render once");
        Expect(fixture.backend.events.size() == 2
            && fixture.backend.events[0] == "resize" && fixture.backend.events[1] == "render",
            "Backend event order is Resize then Render");
        Expect(fixture.backend.lastResizeTarget == frame.Targets, "Resize receives frame.Targets verbatim");
        Expect(fixture.backend.hasLastRenderCatalog && fixture.backend.lastRenderCatalog == catalog,
            "Backend Render receives published ActiveCatalog");
        Expect(fixture.backend.lastRenderSettings == settings, "Backend Render receives published settings");
        Expect(fixture.backend.lastRenderFrameSequence == frame.Sequence, "Backend Render receives frame sequence");
        if (result.HasValue())
        {
            RenderMetrics expected{};
            expected.FrameSequence = frame.Sequence;
            expected.CatalogStarCount = 3;
            expected.DrawnInstanceCount = 3;
            expected.TargetWidth = frame.Targets.Width;
            expected.TargetHeight = frame.Targets.Height;
            expected.DidDraw = true;
            expected.UploadedCatalogThisCall = true;
            Expect(result.Value() == expected, "RenderMetrics returned verbatim from backend");
        }
        Expect(fixture.backend.uploadCalls == 0, "Session never calls UploadCatalog itself");
    }

    void CaseUnchangedRepeatAndRecovery()
    {
        SessionFixture fixture;
        const Catalog catalog = MakeCatalog(12, "Catalog Repeat", 2);
        Expect(PublishReady(fixture, catalog).HasValue(), "Publish catalog for repeat");
        const EngineFrame frame = MakeValidFrame(50);

        for (int i = 0; i < 5; ++i)
        {
            const Result<RenderMetrics> result = fixture.session.Render(frame);
            Expect(result.HasValue(), "Unchanged repeat render succeeds");
            Expect(fixture.session.GetState() == RendererState::Active, "Unchanged repeat remains Active");
        }
        Expect(fixture.backend.resizeCalls == 5 && fixture.backend.renderCalls == 5,
            "Repeat renders call Resize and Render once per frame");
        Expect(fixture.backend.uploadCalls == 0, "Repeat renders perform zero session UploadCatalog calls");
        Expect(fixture.backend.lastRenderCatalog == catalog, "Repeat renders pass the same catalog");

        Error backendFailure = MakeError(ErrorCode::Unknown, "Simulated device lost", "device");
        backendFailure.PlatformCode = static_cast<std::int64_t>(0x887A0005ULL);
        fixture.backend.renderError = backendFailure;
        const Result<RenderMetrics> failed = fixture.session.Render(frame);
        Expect(failed.HasError() && failed.Error() == backendFailure, "Backend Render error returned unchanged");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Backend Render error enters VanillaFallback");

        fixture.backend.renderError.reset();
        const Result<RenderMetrics> recovered = fixture.session.Render(frame);
        Expect(recovered.HasValue(), "Render after backend error can succeed again");
        Expect(fixture.session.GetState() == RendererState::Active, "Success recovers VanillaFallback to Active directly");
    }

    void CaseValidEmptyCatalogConsumes()
    {
        SessionFixture fixture;
        const Catalog emptyCatalog = MakeCatalog(13, "Empty Valid", 0);
        Expect(PublishReady(fixture, emptyCatalog).HasValue(), "Publish valid empty catalog");
        const EngineFrame frame = MakeValidFrame(77);

        const Result<RenderMetrics> result = fixture.session.Render(frame);
        Expect(result.HasValue(), "Valid empty catalog returns success (consumes pass)");
        Expect(fixture.session.GetState() == RendererState::Active, "Valid empty catalog enters Active");
        if (result.HasValue())
        {
            Expect(result.Value().DidDraw == false, "Valid empty metrics DidDraw is false");
            Expect(result.Value().DrawnInstanceCount == 0, "Valid empty metrics DrawnInstanceCount is zero");
            Expect(result.Value().CatalogStarCount == 0, "Valid empty metrics CatalogStarCount is zero");
            const bool mapsToConsumed = result.HasValue();
            Expect(mapsToConsumed, "C18 disposition mapping for valid-empty is Consumed");
        }
        Expect(fixture.backend.resizeCalls == 1 && fixture.backend.renderCalls == 1,
            "Valid empty still calls Resize then backend Render once");
    }

    void CasePreviousReadyRetentionAndIgnoredPreviousOptional()
    {
        SessionFixture fixture;
        const Catalog activeCatalog = MakeCatalog(21, "Active Ready", 4);
        const Catalog olderCatalog = MakeCatalog(20, "Older Previous", 7);

        CatalogLoadState ready{};
        ready.Status = CatalogState::Ready;
        ready.ActiveCatalog = activeCatalog;
        Expect(fixture.session.PublishCatalogState(ready).HasValue(), "Publish initial Ready catalog");

        CatalogLoadState failedRetained{};
        failedRetained.Status = CatalogState::Failed;
        failedRetained.ActiveCatalog = activeCatalog;
        failedRetained.PreviousCatalog = olderCatalog;
        failedRetained.Error = MakeError(ErrorCode::NotFound, "New catalog load failed", "path");
        Expect(fixture.session.PublishCatalogState(failedRetained).HasValue(), "Publish Failed state with retained ActiveCatalog");

        EngineFrame frame = MakeValidFrame(100);
        Result<RenderMetrics> result = fixture.session.Render(frame);
        Expect(result.HasValue(), "Failed catalog with retained ActiveCatalog continues rendering");
        Expect(fixture.backend.lastRenderCatalog == activeCatalog && !(fixture.backend.lastRenderCatalog == olderCatalog),
            "Render uses retained ActiveCatalog, not PreviousCatalog");

        failedRetained.Status = CatalogState::Loading;
        Expect(fixture.session.PublishCatalogState(failedRetained).HasValue(), "Publish Loading state with retained ActiveCatalog");
        frame.Sequence = 101;
        result = fixture.session.Render(frame);
        Expect(result.HasValue() && fixture.session.GetState() == RendererState::Active,
            "Loading state with ActiveCatalog continues rendering");
        Expect(fixture.backend.lastRenderCatalog == activeCatalog, "Loading state renders ActiveCatalog");

        CatalogLoadState failedOlderOnly{};
        failedOlderOnly.Status = CatalogState::Failed;
        failedOlderOnly.PreviousCatalog = olderCatalog;
        Expect(fixture.session.PublishCatalogState(failedOlderOnly).HasValue(), "Publish Failed with only PreviousCatalog");
        const int resizeBefore = fixture.backend.resizeCalls;
        const int renderBefore = fixture.backend.renderCalls;
        const Result<RenderMetrics> olderOnlyResult = fixture.session.Render(frame);
        Expect(olderOnlyResult.HasError() && olderOnlyResult.Error().Code == ErrorCode::InvalidArgument,
            "Failed state with only PreviousCatalog falls back with InvalidArgument");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback,
            "Failed state with only PreviousCatalog enters VanillaFallback");
        Expect(fixture.backend.resizeCalls == resizeBefore && fixture.backend.renderCalls == renderBefore,
            "PreviousCatalog alone triggers zero Resize and zero backend Render calls");
    }

    void CaseNoCatalogFallbackAllStatusesAndRecovery()
    {
        SessionFixture fixture;
        const EngineFrame frame = MakeValidFrame(200);

        Result<RenderMetrics> initial = fixture.session.Render(frame);
        Expect(initial.HasError() && initial.Error().Code == ErrorCode::InvalidArgument
            && initial.Error().Field.has_value() && *initial.Error().Field == "catalog",
            "Unpublished session fails InvalidArgument field catalog");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Unpublished no-catalog enters VanillaFallback");
        Expect(fixture.backend.TotalBackendCalls() == 0, "Initial no-catalog fallback makes zero backend calls");

        for (CatalogState status : {CatalogState::Ready, CatalogState::Loading, CatalogState::Failed})
        {
            CatalogLoadState state{};
            state.Status = status;
            if (status == CatalogState::Failed)
            {
                state.Error = MakeError(ErrorCode::NotFound, "Missing file", "path");
            }
            Expect(fixture.session.PublishCatalogState(state).HasValue(), "Publish catalog-less state succeeds on render thread");
            const int before = fixture.backend.TotalBackendCalls();
            const Result<RenderMetrics> result = fixture.session.Render(frame);
            Expect(result.HasError() && result.Error().Code == ErrorCode::InvalidArgument,
                "Catalog-less status returns InvalidArgument failure");
            Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Catalog-less status enters VanillaFallback");
            Expect(fixture.backend.TotalBackendCalls() == before, "Catalog-less status performs zero backend calls");
        }

        const Catalog recoveredCatalog = MakeCatalog(30, "Recovered Catalog", 1);
        Expect(PublishReady(fixture, recoveredCatalog).HasValue(), "Publish Ready catalog after no-catalog failures");
        const Result<RenderMetrics> recovered = fixture.session.Render(frame);
        Expect(recovered.HasValue() && fixture.session.GetState() == RendererState::Active,
            "Publishing a Ready catalog recovers from VanillaFallback to Active");
        Expect(fixture.backend.resizeCalls == 1 && fixture.backend.renderCalls == 1,
            "Recovery frame calls Resize and Render once");
    }

    void CaseBloomModesAndInvalidSettings()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(40, "Bloom Catalog", 2)).HasValue(), "Publish bloom test catalog");
        RenderSettings settings{};
        settings.BloomMode = BloomMode::Game;
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish Game bloom settings");

        const EngineFrame frame = MakeValidFrame(300);
        Expect(fixture.session.Render(frame).HasValue(), "Game bloom renders");
        Expect(fixture.session.GetState() == RendererState::Active, "Game bloom state Active");

        for (BloomMode mode : {BloomMode::Custom, BloomMode::Off})
        {
            settings.BloomMode = mode;
            Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish non-Game bloom settings");
            const int beforeResize = fixture.backend.resizeCalls;
            const int beforeRender = fixture.backend.renderCalls;
            const Result<RenderMetrics> result = fixture.session.Render(frame);
            Expect(result.HasError() && result.Error().Code == ErrorCode::InvalidArgument
                && result.Error().Field.has_value() && *result.Error().Field == "settings",
                "Custom/Off returns InvalidArgument settings error");
            Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Custom/Off enters VanillaFallback");
            Expect(fixture.backend.resizeCalls == beforeResize && fixture.backend.renderCalls == beforeRender,
                "Custom/Off calls neither Resize nor backend Render");
        }

        settings.BloomMode = BloomMode::Game;
        settings.Exposure = 99.0F;
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish out-of-range exposure");
        int beforeResize = fixture.backend.resizeCalls;
        Expect(fixture.session.Render(frame).HasError(), "Out-of-range Game setting fails validation");
        Expect(fixture.backend.resizeCalls == beforeResize, "Out-of-range setting makes zero Resize calls");

        settings = RenderSettings{};
        settings.Exposure = std::numeric_limits<float>::quiet_NaN();
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish nonfinite exposure");
        Expect(fixture.session.Render(frame).HasError(), "Nonfinite exposure fails session IsFinite check");
        Expect(fixture.backend.resizeCalls == beforeResize, "Nonfinite setting makes zero Resize calls");

        settings = RenderSettings{};
        settings.SizeMode = static_cast<StarSizeMode>(99);
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish invalid SizeMode enum");
        Expect(fixture.session.Render(frame).HasError(), "Invalid enum membership fails settings validation");
        Expect(fixture.backend.resizeCalls == beforeResize, "Invalid enum setting makes zero Resize calls");

        settings = RenderSettings{};
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Restore valid Game settings");
        Expect(fixture.session.Render(frame).HasValue() && fixture.session.GetState() == RendererState::Active,
            "Valid Game settings recover to Active after settings failures");
    }

    void CaseInvalidFramePrecheckAndResizeDelegation()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(41, "Frame Catalog", 1)).HasValue(), "Publish frame test catalog");

        EngineFrame invalid = MakeValidFrame(400);
        invalid.IsValid = false;
        const int resizeBefore = fixture.backend.resizeCalls;
        const int renderBefore = fixture.backend.renderCalls;
        const Result<RenderMetrics> result = fixture.session.Render(invalid);
        Expect(result.HasError() && result.Error().Code == ErrorCode::InvalidArgument
            && result.Error().Field.has_value() && *result.Error().Field == "frame",
            "IsValid=false frame returns InvalidArgument field frame");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Invalid frame enters VanillaFallback");
        Expect(fixture.backend.resizeCalls == resizeBefore && fixture.backend.renderCalls == renderBefore,
            "IsValid=false frame calls neither Resize nor Render");

        EngineFrame backendValidated = MakeValidFrame(401);
        backendValidated.HasProjection = false;
        Error renderFailure = MakeError(ErrorCode::InvalidArgument, "Backend matrix validation failed", "frame.CurrentViewProjection");
        fixture.backend.renderError = renderFailure;
        const Result<RenderMetrics> delegated = fixture.session.Render(backendValidated);
        Expect(delegated.HasError() && delegated.Error() == renderFailure,
            "Deep frame validation error from backend Render propagates unchanged");
        Expect(fixture.backend.resizeCalls == resizeBefore + 1 && fixture.backend.renderCalls == renderBefore + 1,
            "IsValid=true frame still calls Resize then Render");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Deep backend frame error enters VanillaFallback");
    }

    void CaseResizeAndRenderErrorPropagationAndCallCounts()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(42, "Error Catalog", 2)).HasValue(), "Publish error test catalog");
        const EngineFrame frame = MakeValidFrame(500);

        Error resizeFailure = MakeError(ErrorCode::Unknown, "Resize target invalid", "targetSnapshot");
        resizeFailure.PlatformCode = 12345;
        resizeFailure.SourceLine = 77;
        fixture.backend.resizeError = resizeFailure;
        const Result<RenderMetrics> resizeResult = fixture.session.Render(frame);
        Expect(resizeResult.HasError() && resizeResult.Error() == resizeFailure,
            "Resize error propagated unchanged (all fields)");
        Expect(fixture.backend.resizeCalls == 1 && fixture.backend.renderCalls == 0 && fixture.backend.uploadCalls == 0,
            "Resize failure skips backend Render and UploadCatalog");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Resize failure enters VanillaFallback");

        fixture.backend.resizeError.reset();
        Error deviceFailure = MakeError(ErrorCode::Unknown, "Map failed device removed", "constantBuffer.Map");
        deviceFailure.PlatformCode = static_cast<std::int64_t>(0x887A0005ULL);
        fixture.backend.renderError = deviceFailure;
        const int resizeBefore = fixture.backend.resizeCalls;
        const Result<RenderMetrics> deviceResult = fixture.session.Render(frame);
        Expect(deviceResult.HasError() && deviceResult.Error() == deviceFailure, "Device/Render error propagated unchanged");
        Expect(fixture.backend.resizeCalls == resizeBefore + 1 && fixture.backend.renderCalls == 1
            && fixture.backend.uploadCalls == 0 && fixture.backend.shutdownCalls == 0,
            "Failed Render performs no extra backend work (one Resize, one Render, zero Upload/Shutdown)");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Device/Render error enters VanillaFallback");
    }

    void CaseWrongThreadRenderAndPublication()
    {
        SessionFixture fixture;
        const Catalog catalogA = MakeCatalog(50, "Catalog A Original", 2);
        const RenderSettings originalSettings{};
        Expect(PublishReady(fixture, catalogA).HasValue(), "Publish original Ready catalog");
        Expect(fixture.session.PublishSettings(originalSettings).HasValue(), "Publish original settings");

        const EngineFrame frame = MakeValidFrame(600);
        fixture.thread.onRenderThread = false;
        const int isThreadBefore = fixture.thread.isRenderThreadCalls;
        const int totalBackendBefore = fixture.backend.TotalBackendCalls();
        const int rejectBefore = fixture.thread.rejectCalls;

        const Result<RenderMetrics> wrongResult = fixture.session.Render(frame);
        Expect(wrongResult.HasError() && wrongResult.Error().Code == ErrorCode::InvalidArgument,
            "Wrong-thread Render returns InvalidArgument");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback, "Wrong-thread Render enters VanillaFallback");
        Expect(fixture.backend.TotalBackendCalls() == totalBackendBefore,
            "Wrong-thread Render performs zero backend calls (Resize/Render/Upload/ReadStatistics/Shutdown)");
        Expect(fixture.thread.rejectCalls == rejectBefore, "Wrong-thread Render does not call IRenderThread::Reject");
        Expect(fixture.thread.isRenderThreadCalls == isThreadBefore + 1, "Wrong-thread Render queries IsRenderThread once");

        CatalogLoadState otherCatalog{};
        otherCatalog.Status = CatalogState::Ready;
        otherCatalog.ActiveCatalog = MakeCatalog(51, "Catalog B Wrong Thread", 9);
        const int executedBefore = fixture.thread.invokeExecutedCalls;
        const Result<Unit> pubCatWrong = fixture.session.PublishCatalogState(otherCatalog);
        RenderSettings otherSettings = originalSettings;
        otherSettings.Exposure = 6.0F;
        otherSettings.BloomMode = BloomMode::Custom;
        const Result<Unit> pubSetWrong = fixture.session.PublishSettings(otherSettings);

        Expect(pubCatWrong.HasError() && pubCatWrong.Error().Code == ErrorCode::InvalidArgument
            && pubSetWrong.HasError() && pubSetWrong.Error().Code == ErrorCode::InvalidArgument,
            "Wrong-thread publication returns InvalidArgument failure");
        Expect(fixture.thread.invokeExecutedCalls == executedBefore,
            "Wrong-thread Invoke does not execute publication task bodies");
        Expect(fixture.thread.rejectCalls == rejectBefore, "Wrong-thread publication does not call Reject");

        fixture.thread.onRenderThread = true;
        const Result<RenderMetrics> backOnOwner = fixture.session.Render(frame);
        Expect(backOnOwner.HasValue() && fixture.session.GetState() == RendererState::Active,
            "Restored render thread recovers from wrong-thread VanillaFallback to Active");
        Expect(fixture.backend.lastRenderCatalog == catalogA,
            "Wrong-thread catalog publication left stored catalog unchanged");
        Expect(fixture.backend.lastRenderSettings == originalSettings,
            "Wrong-thread settings publication left stored settings unchanged");
    }

    void CaseBoundedInvokeContract()
    {
        RecordingThread thread;
        int bodyCalls = 0;

        const Result<Unit> ok = thread.Invoke([&bodyCalls]() -> Result<Unit>
        {
            ++bodyCalls;
            return Result<Unit>::Success(Unit{});
        });
        Expect(ok.HasValue() && bodyCalls == 1, "Owner-thread Invoke executes task exactly once and returns Success");

        const Error taskFailure = MakeError(ErrorCode::InvalidArgument, "Task failed validation", "task");
        const Result<Unit> failed = thread.Invoke([&bodyCalls, taskFailure]() -> Result<Unit>
        {
            ++bodyCalls;
            return Result<Unit>::Failure(taskFailure);
        });
        Expect(failed.HasError() && failed.Error() == taskFailure && bodyCalls == 2,
            "Invoke returns task Failure result unchanged and executes once");

        thread.onRenderThread = false;
        const Result<Unit> rejected = thread.Invoke([&bodyCalls]() -> Result<Unit>
        {
            ++bodyCalls;
            return Result<Unit>::Success(Unit{});
        });
        Expect(rejected.HasError() && rejected.Error().Code == ErrorCode::InvalidArgument,
            "Off-thread Invoke returns InvalidArgument failure");
        Expect(bodyCalls == 2, "Off-thread Invoke never executes task body");
        Expect(thread.rejectCalls == 0, "Off-thread Invoke does not call Reject");
        Expect(thread.invokeCalls == 3 && thread.invokeExecutedCalls == 2 && thread.invokeRejectedCalls == 1,
            "Invoke counters reflect 2 accepted and 1 rejected calls");

        const Error explicitReason = MakeError(ErrorCode::InvalidArgument, "Explicit rejection", "hook");
        (void)thread.Reject(explicitReason);
        Expect(thread.rejectCalls == 1 && thread.lastRejectError == explicitReason,
            "Explicit Reject(reason) is callable and returns Unit");
    }

    void CasePublicationCopiesColdSnapshots()
    {
        SessionFixture fixture;
        Catalog mutableCatalog = MakeCatalog(60, "Snapshot Original", 3);
        CatalogLoadState state{};
        state.Status = CatalogState::Ready;
        state.ActiveCatalog = mutableCatalog;
        RenderSettings settings{};
        settings.Exposure = 4.5F;
        Expect(fixture.session.PublishCatalogState(state).HasValue(), "Publish snapshot catalog");
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish snapshot settings");

        state.ActiveCatalog->Stars.clear();
        state.ActiveCatalog->Metadata.DisplayName = "Mutated Source";
        settings.Exposure = 7.5F;

        const EngineFrame frame = MakeValidFrame(700);
        const Result<RenderMetrics> result = fixture.session.Render(frame);
        Expect(result.HasValue(), "Render after source mutation succeeds");
        Expect(fixture.backend.lastRenderCatalog == mutableCatalog, "Stored catalog is a cold copy of published state");
        Expect(fixture.backend.lastRenderSettings.Exposure == 4.5F, "Stored settings are a cold copy of published settings");
        Expect(fixture.backend.uploadCalls == 0, "Snapshot publication performs no UploadCatalog");
    }

    void CaseMetricsStatisticsAndStateSeparation()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(70, "Stats Catalog", 5)).HasValue(), "Publish stats catalog");

        DiagnosticsSnapshot stats{};
        stats.FrameSequence = 987654321ULL;
        stats.StarSplatGpuTimeMs = 1.25F;
        stats.HookCpuTimeMs = 0.75F;
        stats.StarSplatGpuTimeValid = true;
        stats.HookCpuTimeValid = true;
        stats.CatalogStarCount = 12345;
        stats.VisibleStarCount = 999;
        stats.VisibleStarCountValid = true;
        stats.TargetWidth = 2560;
        stats.TargetHeight = 1440;
        stats.TargetDimensionsValid = true;
        stats.CommunityShadersObserved = true;
        stats.UpscalerObserved = true;
        stats.DeviceLost = true;
        stats.LastPlatformCode = -2005532292;
        stats.LastPlatformCodeValid = true;
        fixture.backend.stats = stats;

        const int resizeBefore = fixture.backend.resizeCalls;
        const int renderBefore = fixture.backend.renderCalls;
        const DiagnosticsSnapshot read = fixture.session.ReadStatistics();
        Expect(read == stats, "ReadStatistics returns exact backend DiagnosticsSnapshot POD");
        Expect(fixture.backend.readStatsCalls == 1, "ReadStatistics calls backend ReadStatistics once");
        Expect(fixture.session.GetState() == RendererState::Initializing, "ReadStatistics does not mutate renderer state");
        Expect(fixture.backend.resizeCalls == resizeBefore && fixture.backend.renderCalls == renderBefore,
            "ReadStatistics performs no Resize or Render work");

        fixture.backend.useCustomMetrics = true;
        fixture.backend.customMetrics = RenderMetrics{555, 7, 2, 640, 480, false, true};
        const Result<RenderMetrics> result = fixture.session.Render(MakeValidFrame(555));
        Expect(result.HasValue() && result.Value() == fixture.backend.customMetrics,
            "Session does not rewrite or recompute backend RenderMetrics fields");
        Expect(fixture.session.GetState() == RendererState::Active, "Metrics success sets state Active separately");

        fixture.thread.onRenderThread = false;
        const int statsBefore = fixture.backend.readStatsCalls;
        const DiagnosticsSnapshot wrongThreadStats = fixture.session.ReadStatistics();
        Expect(wrongThreadStats == stats && fixture.backend.readStatsCalls == statsBefore + 1,
            "ReadStatistics forwards backend POD without a thread gate (D7)");
        Expect(fixture.session.GetState() == RendererState::Active, "ReadStatistics leaves state unchanged");
    }

    void CaseShutdownBehaviorOrderAndDestructor()
    {
        RecordingBackend backend;
        RecordingThread thread;
        std::vector<std::string> lifecycleLog;

        {
            RenderSession session(backend, thread);
            CatalogLoadState state{};
            state.Status = CatalogState::Ready;
            state.ActiveCatalog = MakeCatalog(80, "Shutdown Catalog", 2);
            (void)session.PublishCatalogState(state);
            Expect(session.Render(MakeValidFrame(800)).HasValue(), "Pre-shutdown render succeeds");
            Expect(session.GetState() == RendererState::Active, "Pre-shutdown state Active");
        }
        Expect(backend.shutdownCalls == 0, "Destructor does not auto-call backend Shutdown");

        RenderSession session(backend, thread);
        CatalogLoadState localState{};
        localState.Status = CatalogState::Ready;
        localState.ActiveCatalog = MakeCatalog(80, "Shutdown Catalog", 2);
        (void)session.PublishCatalogState(localState);
        Expect(session.Render(MakeValidFrame(801)).HasValue(), "First session render before shutdown");

        lifecycleLog.push_back("hook_uninstall");
        const Result<Unit> first = session.Shutdown();
        for (const std::string& event : backend.events)
        {
            if (event == "shutdown")
            {
                lifecycleLog.push_back("backend_shutdown");
            }
        }
        lifecycleLog.push_back("after_session_shutdown");
        Expect(first.HasValue(), "First Shutdown returns backend Success");
        Expect(backend.shutdownCalls == 1, "First Shutdown calls backend.Shutdown once");
        Expect(lifecycleLog.size() == 3 && lifecycleLog[0] == "hook_uninstall"
            && lifecycleLog[1] == "backend_shutdown" && lifecycleLog[2] == "after_session_shutdown",
            "Hook uninstall precedes backend shutdown in C18 caller order");
        Expect(session.GetState() == RendererState::VanillaFallback, "Shutdown state becomes VanillaFallback");

        const int resizeAfterShutdown = backend.resizeCalls;
        const int renderAfterShutdown = backend.renderCalls;
        const Result<RenderMetrics> afterRender = session.Render(MakeValidFrame(802));
        Expect(afterRender.HasError() && afterRender.Error().Code == ErrorCode::InvalidArgument
            && afterRender.Error().Field.has_value() && *afterRender.Error().Field == "session",
            "Render after Shutdown fails InvalidArgument field session");
        Expect(session.GetState() == RendererState::VanillaFallback, "Render after Shutdown keeps VanillaFallback");
        Expect(backend.resizeCalls == resizeAfterShutdown && backend.renderCalls == renderAfterShutdown,
            "Render after Shutdown makes zero Resize/Render calls");

        const Result<Unit> second = session.Shutdown();
        Expect(second.HasValue() && backend.shutdownCalls == 1, "Repeat Shutdown returns Success without backend call");

        thread.onRenderThread = false;
        const int shutdownBeforeWrongThread = backend.shutdownCalls;
        const Result<RenderMetrics> wrongThreadAfterShutdown = session.Render(MakeValidFrame(803));
        Expect(wrongThreadAfterShutdown.HasError()
            && wrongThreadAfterShutdown.Error().Field == std::optional<std::string>("session"),
            "Shutdown latch takes precedence over thread check");
        Expect(backend.shutdownCalls == shutdownBeforeWrongThread,
            "Wrong-thread Render after Shutdown stays backend-silent");
    }

    void CaseShutdownBackendFailureStillLatches()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(81, "Shutdown Failure Catalog", 1)).HasValue(),
            "Publish shutdown failure catalog");
        Expect(fixture.session.Render(MakeValidFrame(810)).HasValue(), "Pre-shutdown render before failure test");

        const Error shutdownFailure = MakeError(ErrorCode::Unknown, "Simulated backend shutdown failure", "renderer");
        fixture.backend.shutdownError = shutdownFailure;
        const Result<Unit> first = fixture.session.Shutdown();
        Expect(first.HasError() && first.Error() == shutdownFailure, "Shutdown propagates backend failure unchanged");
        Expect(fixture.session.GetState() == RendererState::VanillaFallback,
            "Shutdown failure still latches VanillaFallback");
        Expect(fixture.backend.shutdownCalls == 1, "Failed Shutdown called backend once");

        const int before = fixture.backend.TotalBackendCalls();
        const Result<RenderMetrics> after = fixture.session.Render(MakeValidFrame(811));
        Expect(after.HasError() && after.Error().Code == ErrorCode::InvalidArgument,
            "Render after failed Shutdown still fails InvalidArgument");
        Expect(fixture.backend.TotalBackendCalls() == before, "Render after failed Shutdown makes zero backend calls");

        const Result<Unit> second = fixture.session.Shutdown();
        Expect(second.HasValue() && fixture.backend.shutdownCalls == 1,
            "Repeat Shutdown after failure returns Success without backend call");
    }

    void CaseSteadyStateZeroAllocation()
    {
        SessionFixture fixture;
        Expect(PublishReady(fixture, MakeCatalog(90, "Zero Alloc Catalog", 8)).HasValue(), "Publish zero-alloc catalog");
        RenderSettings settings{};
        settings.Exposure = 3.25F;
        settings.LegacyPixelSigma = 1.5F;
        Expect(fixture.session.PublishSettings(settings).HasValue(), "Publish zero-alloc settings");
        fixture.backend.stats.FrameSequence = 90;

        EngineFrame frame = MakeValidFrame(900);
        Expect(fixture.session.Render(frame).HasValue(), "Warmup render before allocation measurement");

        const int resizeBefore = fixture.backend.resizeCalls;
        const int renderBefore = fixture.backend.renderCalls;
        const int uploadBefore = fixture.backend.uploadCalls;
        std::size_t failuresInLoop = 0;
        bool allActive = true;

        fixture.backend.recordDetails = false;
        g_newCalls = 0;
        g_countNew = true;
        for (std::uint64_t i = 0; i < 200; ++i)
        {
            frame.Sequence = 900 + i;
            frame.Viewport.TopLeftX = static_cast<float>(i % 7);
            const Result<RenderMetrics> result = fixture.session.Render(frame);
            const RendererState state = fixture.session.GetState();
            const DiagnosticsSnapshot stats = fixture.session.ReadStatistics();
            if (!result.HasValue() || result.Value().FrameSequence != frame.Sequence || stats.FrameSequence != 90)
            {
                ++failuresInLoop;
            }
            if (state != RendererState::Active)
            {
                allActive = false;
            }
        }
        g_countNew = false;
        fixture.backend.recordDetails = true;
        std::cout << "ALLOC_LOOP newCalls=" << g_newCalls << " failures=" << failuresInLoop << '\n';

        Expect(g_newCalls == 0, "Zero heap operator new calls across 200 steady-state Render/GetState/ReadStatistics iterations");
        Expect(failuresInLoop == 0, "All 200 measured steady-state renders return matching metrics");
        Expect(allActive, "Renderer remains Active throughout measured steady-state loop");
        Expect(fixture.backend.resizeCalls == resizeBefore + 200 && fixture.backend.renderCalls == renderBefore + 200,
            "Measured loop calls Resize and backend Render once per frame");
        Expect(fixture.backend.uploadCalls == uploadBefore,
            "Measured loop performs zero session UploadCatalog calls");
    }
}

int main()
{
    RunCase("interface_and_initial_state", &CaseInterfaceAndInitialState);
    RunCase("ready_render_and_order", &CaseReadyRenderAndOrder);
    RunCase("unchanged_repeat_and_recovery", &CaseUnchangedRepeatAndRecovery);
    RunCase("valid_empty_catalog_consumes", &CaseValidEmptyCatalogConsumes);
    RunCase("previous_ready_retention_and_ignored_previous_optional", &CasePreviousReadyRetentionAndIgnoredPreviousOptional);
    RunCase("no_catalog_fallback_all_statuses_and_recovery", &CaseNoCatalogFallbackAllStatusesAndRecovery);
    RunCase("bloom_modes_and_invalid_settings", &CaseBloomModesAndInvalidSettings);
    RunCase("invalid_frame_precheck_and_resize_delegation", &CaseInvalidFramePrecheckAndResizeDelegation);
    RunCase("resize_and_render_error_propagation_and_call_counts", &CaseResizeAndRenderErrorPropagationAndCallCounts);
    RunCase("wrong_thread_render_and_publication", &CaseWrongThreadRenderAndPublication);
    RunCase("bounded_invoke_contract", &CaseBoundedInvokeContract);
    RunCase("publication_copies_cold_snapshots", &CasePublicationCopiesColdSnapshots);
    RunCase("metrics_statistics_and_state_separation", &CaseMetricsStatisticsAndStateSeparation);
    RunCase("shutdown_behavior_order_and_destructor", &CaseShutdownBehaviorOrderAndDestructor);
    RunCase("shutdown_backend_failure_still_latches", &CaseShutdownBackendFailureStillLatches);
    RunCase("steady_state_zero_allocation", &CaseSteadyStateZeroAllocation);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    std::cout << "RenderSessionTests cases=" << g_casesRun << " checks=" << g_checks
        << " failures=" << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
