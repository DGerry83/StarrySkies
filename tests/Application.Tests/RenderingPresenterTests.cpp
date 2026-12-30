#include "Application/Presentation/RenderingPresenter.h"
#include "Application/Presentation/IErrorPresenter.h"

#if defined(_WINDOWS_) || defined(_D3D11_H_) || defined(_F4SE_) || defined(DMUI_ABI_MAJOR)
#error "RenderingPresenter Application headers must not pull Windows, D3D, DMUI, or F4SE headers"
#endif

#include "Application/Persistence/IClock.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_abstract_v<IErrorPresenter>);
    static_assert(std::is_same_v<decltype(&IErrorPresenter::Notify),
        Unit (IErrorPresenter::*)(const Error&) noexcept>);
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetExposure(1.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetSizeMode(StarSizeMode::Legacy)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetAngularSigma(1.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetLegacyPixelSigma(1.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetBloomQuality(BloomQuality::Original)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetDiagnosticLogging(true)));
    static_assert(noexcept(std::declval<const RenderingPresenter&>().IsDiagnosticLoggingEnabled()));
    template <typename T>
    concept HasRemovedBloomUiSetters = requires(T& presenter) {
        presenter.SetBloomMode(BloomMode::Game);
        presenter.SetBloomPipeline(CustomBloomPipeline::Classic);
        presenter.SetBloomThresholdUi(1.0F);
        presenter.SetBloomIntensityUi(1.0F);
    };
    template <typename T>
    concept HasRemovedOtherUiSetters = requires(T& presenter) {
        presenter.SetExtinction(0.0F);
        presenter.SetDimming(0.0F);
        presenter.SetUiScale(100);
        presenter.SetDetailedGpuDiagnostics(false);
    };
    template <typename T>
    concept HasRemovedUiGetters = requires(T& presenter) {
        presenter.GetBloomMode();
        presenter.GetBloomPipeline();
        presenter.GetBloomThresholdUi();
        presenter.GetBloomIntensityUi();
        presenter.GetExtinction();
        presenter.GetDimming();
        presenter.GetUiScale();
        presenter.IsDetailedGpuDiagnosticsEnabled();
        presenter.CustomControlsEnabled();
    };
    static_assert(!HasRemovedBloomUiSetters<RenderingPresenter>);
    static_assert(!HasRemovedOtherUiSetters<RenderingPresenter>);
    static_assert(!HasRemovedUiGetters<RenderingPresenter>);
    static_assert(noexcept(std::declval<RenderingPresenter&>().ResetDefaults()));
    static_assert(noexcept(std::declval<const RenderingPresenter&>().GetSnapshot()));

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
        ++g_checks;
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

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override { return Now; }
        double Now{1000.0};
    };

    class MemoryRepository final : public ISettingsRepository
    {
    public:
        Result<SettingsSnapshot> Load(const std::filesystem::path&) const override
        {
            if (failLoad)
            {
                Error error{};
                error.Code = ErrorCode::WriteFailed;
                error.Message = "injected load warning";
                return Result<SettingsSnapshot>::Failure(error);
            }
            return Result<SettingsSnapshot>::Success(initial);
        }

        Result<SaveReceipt> Save(const std::filesystem::path&, const SettingsSnapshot& snapshot) const override
        {
            ++SaveCalls;
            LastSaved = snapshot;
            if (failSave)
            {
                Error error{};
                error.Code = ErrorCode::WriteFailed;
                error.Message = "injected save warning";
                return Result<SaveReceipt>::Failure(error);
            }
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }

        Result<BackupReceipt> Backup(const std::filesystem::path&) const override
        {
            return Result<BackupReceipt>::Failure(Error{});
        }

        SettingsSnapshot initial{};
        mutable SettingsSnapshot LastSaved{};
        mutable int SaveCalls{0};
        bool failLoad{false};
        bool failSave{false};
    };

    class RecordingErrors final : public IErrorPresenter
    {
    public:
        Unit Notify(const Error& error) noexcept override
        {
            try
            {
                Errors.push_back(error);
            }
            catch (...)
            {
            }
            return Unit{};
        }

        std::vector<Error> Errors;
    };

    struct PublishRecorder
    {
        bool failWithError{false};
        bool throwException{false};
        bool attemptReentrancy{false};
        bool mutateNewerDirectly{false};

        RenderingPresenter* presenter{nullptr};
        SettingsService* service{nullptr};
        std::vector<RenderSettings> Published;
        int ReentrantResults{0};
        int ReentrantCalls{0};

        Result<Unit> Invoke(const RenderSettings& settings)
        {
            Published.push_back(settings);
            if (attemptReentrancy && presenter != nullptr)
            {
                ++ReentrantCalls;
                if (!presenter->SetExposure(7.5F))
                {
                    ++ReentrantResults;
                }
                ++ReentrantCalls;
                if (!presenter->SetAngularSigma(1.75F))
                {
                    ++ReentrantResults;
                }
            }
            if (mutateNewerDirectly && service != nullptr)
            {
                RenderSettings newer = service->GetSnapshot().Render;
                newer.Exposure = 6.5F;
                (void)service->UpdateRenderSettings(newer);
            }
            if (throwException)
            {
                throw std::runtime_error("injected publish exception");
            }
            if (failWithError)
            {
                Error error{};
                error.Code = ErrorCode::InvalidArgument;
                error.Message = "injected publish failure";
                error.Field = std::string("thread");
                return Result<Unit>::Failure(error);
            }
            return Result<Unit>::Success(Unit{});
        }
    };

    struct Fixture
    {
        MemoryRepository repo;
        FakeClock clock;
        SettingsService service{repo, clock};
        PublishRecorder publisher;
        RecordingErrors errors;
        std::optional<RenderingPresenter> presenter;
        std::vector<bool> diagnosticPublished;

        explicit Fixture(bool withErrorPresenter = true)
        {
            (void)service.Load("settings.json");
            publisher.service = &service;
            presenter.emplace(
                service,
                [this](const RenderSettings& settings) -> Result<Unit> {
                    return publisher.Invoke(settings);
                },
                withErrorPresenter ? &errors : nullptr,
                RenderingPresenter::CaptureCallback{},
                [this](bool enabled) { diagnosticPublished.push_back(enabled); });
            publisher.presenter = presenter.operator->();
        }
    };

    bool IsNearly(float a, float b) noexcept
    {
        return std::fabs(a - b) < 1.0e-5F;
    }

    void CaseDefaultsAndGetters()
    {
        Fixture f;
        Expect(IsNearly(f.presenter->GetExposure(), 5.0F), "default exposure 5.0");
        Expect(f.presenter->GetSizeMode() == StarSizeMode::Legacy, "default size mode Legacy");
        Expect(IsNearly(f.presenter->GetAngularSigma(), 1.0F), "default angular sigma 1.0");
        Expect(IsNearly(f.presenter->GetLegacyPixelSigma(), 0.5F), "default legacy sigma 0.5");
        Expect(f.presenter->GetRenderSettings().BloomMode == BloomMode::Game, "default bloom Game");
        Expect(f.presenter->GetBloomQuality() == BloomQuality::SmoothQuarter, "default bloom quality SmoothQuarter");
        Expect(!f.presenter->IsDiagnosticLoggingEnabled(), "diagnostic logging disabled by default");
        Expect(!f.presenter->AngularSigmaEnabled(), "angular sigma disabled by default");
        Expect(f.presenter->LegacySigmaEnabled(), "legacy sigma enabled by default");
        Expect(f.presenter->LastError() == std::nullopt, "no initial last error");
        Expect(f.publisher.Published.empty(), "constructor does not publish");
    }

    void CaseExposureRangesAndPublication()
    {
        Fixture f;
        Expect(f.presenter->SetExposure(-2.0F), "exposure -2 accepted");
        Expect(f.presenter->SetExposure(8.0F), "exposure 8 accepted");
        Expect(f.presenter->SetExposure(0.25F), "exposure 0.25 accepted");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 0.25F), "service updated immediately");
        Expect(f.publisher.Published.size() == 3, "3 publications for 3 valid edits");
        Expect(IsNearly(f.publisher.Published.back().Exposure, 0.25F), "published candidate has new exposure");

        const RenderSettings before = f.service.GetSnapshot().Render;
        const float bad[] = {-2.01F, 8.01F, std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity()};
        for (float value : bad)
        {
            Expect(!f.presenter->SetExposure(value), "invalid exposure rejected");
            Expect(f.service.GetSnapshot().Render == before, "invalid exposure preserves last valid");
            Expect(f.publisher.Published.size() == 3, "invalid exposure not published");
        }
        Expect(f.presenter->LastError().has_value(), "LastError set on invalid exposure");
        Expect(f.presenter->LastError()->Code == ErrorCode::InvalidArgument, "LastError code InvalidArgument");
        Expect(f.presenter->LastError()->Field == std::optional<std::string>("render.exposure"), "LastError field exposure");
        Expect(!f.presenter->LastError()->Message.empty(), "LastError message non-empty");
        Expect(f.errors.Errors.size() == 5u, "error presenter received 5 notifications");

        Expect(f.presenter->SetExposure(1.0F), "valid edit after failures succeeds");
        Expect(f.presenter->LastError() == std::nullopt, "LastError cleared on success");
    }

    void CaseSizeModeAndSigmaRanges()
    {
        Fixture f;
        Expect(f.presenter->SetSizeMode(StarSizeMode::Angular), "Angular accepted");
        Expect(f.presenter->AngularSigmaEnabled() && !f.presenter->LegacySigmaEnabled(), "Angular enables angular sigma only");
        Expect(f.presenter->SetSizeMode(StarSizeMode::Legacy), "Legacy accepted");
        Expect(!f.presenter->AngularSigmaEnabled() && f.presenter->LegacySigmaEnabled(), "Legacy enables legacy sigma only");
        Expect(!f.presenter->SetSizeMode(static_cast<StarSizeMode>(99)), "invalid size mode rejected");

        Expect(f.presenter->SetAngularSigma(1.0F), "angular sigma lower bound");
        Expect(f.presenter->SetAngularSigma(2.0F), "angular sigma upper bound");
        Expect(!f.presenter->SetAngularSigma(0.999F), "angular sigma below min rejected");
        Expect(!f.presenter->SetAngularSigma(2.001F), "angular sigma above max rejected");
        Expect(!f.presenter->SetAngularSigma(std::numeric_limits<float>::quiet_NaN()), "angular NaN rejected");
        Expect(IsNearly(f.presenter->GetAngularSigma(), 2.0F), "angular sigma last valid preserved");

        Expect(f.presenter->SetLegacyPixelSigma(0.5F), "legacy sigma lower bound");
        Expect(f.presenter->SetLegacyPixelSigma(4.0F), "legacy sigma upper bound");
        Expect(!f.presenter->SetLegacyPixelSigma(0.499F), "legacy sigma below min rejected");
        Expect(!f.presenter->SetLegacyPixelSigma(4.001F), "legacy sigma above max rejected");
        Expect(!f.presenter->SetLegacyPixelSigma(std::numeric_limits<float>::infinity()), "legacy sigma inf rejected");
        Expect(IsNearly(f.presenter->GetLegacyPixelSigma(), 4.0F), "legacy sigma last valid preserved");
    }

    void CaseBloomQualitySelector()
    {
        Fixture f;
        for (BloomQuality quality : {BloomQuality::SmoothQuarter, BloomQuality::SmoothHalf, BloomQuality::Original})
        {
            Expect(f.presenter->SetBloomQuality(quality), "valid bloom quality accepted");
            Expect(f.presenter->GetBloomQuality() == quality, "selected bloom quality stored");
            Expect(f.publisher.Published.back().Quality == quality, "selected bloom quality published immediately");
        }
        Expect(f.publisher.Published.size() == 3u, "three bloom quality publications");
        const RenderSettings before = f.service.GetSnapshot().Render;
        Expect(!f.presenter->SetBloomQuality(static_cast<BloomQuality>(99)), "invalid bloom quality rejected");
        Expect(f.service.GetSnapshot().Render == before && f.publisher.Published.size() == 3u,
            "invalid bloom quality preserves last valid state");
    }

    void CaseRetainedEditsKeepGameBloomAndLegacyFields()
    {
        Fixture f;
        RenderSettings seeded = f.service.GetRenderSettings();
        seeded.BloomMode = BloomMode::Game;
        seeded.BloomPipeline = CustomBloomPipeline::Classic;
        seeded.BloomThreshold = 0.05F;
        seeded.BloomIntensity = 1.25F;
        seeded.Extinction = 0.75F;
        seeded.Dimming = 0.4F;
        Expect(f.service.UpdateRenderSettings(seeded), "seed Game bloom with legacy custom fields");
        f.publisher.Published.clear();

        Expect(f.presenter->SetExposure(4.25F), "retained exposure edit succeeds");
        Expect(f.presenter->SetSizeMode(StarSizeMode::Angular), "retained size mode edit succeeds");
        Expect(f.presenter->SetAngularSigma(1.6F), "retained angular sigma edit succeeds");
        Expect(f.presenter->SetLegacyPixelSigma(2.5F), "retained legacy sigma edit succeeds");

        const RenderSettings after = f.service.GetRenderSettings();
        Expect(after.BloomMode == BloomMode::Game, "retained edits keep Game bloom mode");
        Expect(after.BloomPipeline == CustomBloomPipeline::Classic
            && IsNearly(after.BloomThreshold, 0.05F)
            && IsNearly(after.BloomIntensity, 1.25F)
            && IsNearly(after.Extinction, 0.75F)
            && IsNearly(after.Dimming, 0.4F), "retained edits do not alter legacy custom fields");
        Expect(f.publisher.Published.size() == 4, "4 retained edits publish 4 times");
        for (const RenderSettings& published : f.publisher.Published)
        {
            Expect(published.BloomMode == BloomMode::Game, "every published candidate uses Game bloom");
        }
    }

    void CaseResetDefaultsScope()
    {
        Fixture f;
        SettingsSnapshot seed = f.service.GetSnapshot();
        seed.ActiveCatalogPath = std::filesystem::path("C:/custom/catalog.bin");
        seed.Ui.Scale = 150;
        seed.Ui.PreviewPanelWidth = 480;
        seed.Ui.CurrentPage = "page.diagnostics";
        seed.DetailedGpuDiagnostics = true;
        seed.DiagnosticLogging = true;
        seed.Recipe.Settings.Seed = 777;
        f.repo.initial = seed;
        Expect(f.service.Load("settings.json"), "load custom seed snapshot");

        RenderSettings custom = f.service.GetSnapshot().Render;
        custom.Exposure = -1.0F;
        custom.SizeMode = StarSizeMode::Angular;
        custom.BloomMode = BloomMode::Custom;
        custom.Extinction = 1.0F;
        Expect(f.service.UpdateRenderSettings(custom), "setup non-default render settings");
        f.publisher.Published.clear();

        Expect(f.presenter->ResetDefaults(), "ResetDefaults returns true");
        Expect(f.service.GetSnapshot().Render == RenderSettings{}, "Render reset to defaults");
        Expect(f.service.GetSnapshot().Ui == seed.Ui, "UI state preserved on reset");
        Expect(f.service.GetSnapshot().DetailedGpuDiagnostics == true, "DetailedGpuDiagnostics preserved on reset");
        Expect(f.service.GetSnapshot().DiagnosticLogging, "DiagnosticLogging preserved on reset");
        Expect(f.service.GetSnapshot().ActiveCatalogPath == seed.ActiveCatalogPath, "ActiveCatalogPath preserved on reset");
        Expect(f.service.GetSnapshot().Recipe.Settings.Seed == 777, "Recipe preserved on reset");
        Expect(f.publisher.Published.size() == 1, "reset publishes once");
        Expect(f.publisher.Published.back() == RenderSettings{}, "reset publishes default RenderSettings");
        Expect(f.service.GetSnapshot().SchemaVersion == 1, "schema version preserved");
    }

    void CaseImmediatePublishAndParentOwnedFlush()
    {
        Fixture f;
        f.clock.Now = 2000.0;
        Expect(f.presenter->SetExposure(4.5F), "exposure edit");
        Expect(f.presenter->SetLegacyPixelSigma(2.0F), "sigma edit");
        Expect(f.repo.SaveCalls == 0, "presenter never flushes to repository");
        Expect(f.publisher.Published.size() == 2, "two immediate publications");
        Expect(f.publisher.Published[0].Exposure == 4.5F && f.publisher.Published[0].LegacyPixelSigma == 0.5F,
            "first publish snapshot matches edit 1");
        Expect(f.publisher.Published[1].LegacyPixelSigma == 2.0F, "second publish snapshot matches edit 2");

        Expect(!f.service.Flush(false), "Flush(false) before 500ms debounce writes nothing");
        f.clock.Now += 500.0;
        Expect(f.service.Flush(false), "external periodic Flush(false) after debounce writes");
        Expect(f.repo.SaveCalls == 1, "one repository save from external Flush");
        Expect(f.repo.LastSaved.Render.Exposure == 4.5F && f.repo.LastSaved.Render.LegacyPixelSigma == 2.0F,
            "persisted snapshot carries edits");

        f.repo.failSave = true;
        Expect(f.presenter->SetAngularSigma(1.5F), "valid edit succeeds even when next save would fail");
        Expect(!f.service.Flush(true), "external Flush(true) reports save failure");
        Expect(f.presenter->LastWarning().has_value(), "LastWarning forwards SettingsService warning");
        Expect(f.presenter->LastWarning()->Message == "injected save warning", "LastWarning carries save error message");
        Expect(f.presenter->LastError() == std::nullopt, "save warning is separate from LastError");
        f.repo.failSave = false;
        Expect(f.service.Flush(true), "recovery save clears warning");
        Expect(f.presenter->LastWarning() == std::nullopt, "LastWarning cleared after successful save");
    }

    void CasePublicationFailureRestoration()
    {
        Fixture f;
        Expect(f.presenter->SetExposure(4.0F), "initial exposure 4.0");
        Expect(f.presenter->SetLegacyPixelSigma(2.5F), "initial legacy sigma 2.5");
        f.publisher.Published.clear();

        f.publisher.failWithError = true;
        Expect(!f.presenter->SetExposure(5.0F), "failed publication returns false");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 4.0F), "service Render restored to previous exposure");
        Expect(IsNearly(f.service.GetSnapshot().Render.LegacyPixelSigma, 2.5F), "other fields preserved on restore");
        Expect(f.publisher.Published.size() == 1, "compensating restore does not publish");
        Expect(f.presenter->LastError().has_value(), "LastError set on publish failure");
        Expect(f.presenter->LastError()->Message == "injected publish failure", "publish failure message retained");
        Expect(f.presenter->LastError()->Field == std::optional<std::string>("render.exposure"), "field mapped to edited setting");
        Expect(f.errors.Errors.size() == 1, "error presenter notified of publish failure");

        f.publisher.failWithError = false;
        Expect(f.presenter->SetExposure(4.25F), "subsequent valid edit succeeds");
        Expect(f.presenter->LastError() == std::nullopt, "LastError cleared after recovery edit");

        f.publisher.failWithError = true;
        Expect(!f.presenter->ResetDefaults(), "ResetDefaults publish failure returns false");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 4.25F), "ResetDefaults publish failure restores previous render");
        f.publisher.failWithError = false;
    }

    void CasePublicationExceptionContainment()
    {
        Fixture f;
        Expect(f.presenter->SetExposure(3.5F), "initial exposure 3.5");
        f.publisher.throwException = true;
        bool escaped = false;
        bool result = true;
        try
        {
            result = f.presenter->SetExposure(6.0F);
        }
        catch (...)
        {
            escaped = true;
        }
        Expect(!escaped, "no exception escapes presenter setter");
        Expect(!result, "throwing publish returns false");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 3.5F), "exception path restores previous exposure");
        Expect(f.presenter->LastError().has_value(), "LastError populated on exception");
        f.publisher.throwException = false;
    }

    void CaseReentrancyBlockedAndNewerStatePreserved()
    {
        Fixture f;
        f.publisher.attemptReentrancy = true;
        Expect(f.presenter->SetExposure(5.0F), "outer exposure edit succeeds");
        Expect(f.publisher.ReentrantCalls == 2, "reentrant setters attempted");
        Expect(f.publisher.ReentrantResults == 2, "both reentrant setters rejected");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 5.0F), "reentrant exposure edit blocked");
        Expect(IsNearly(f.presenter->GetAngularSigma(), 1.0F), "reentrant sigma edit blocked");
        Expect(f.publisher.Published.size() == 1, "reentrant setters did not publish");
        f.publisher.attemptReentrancy = false;

        f.publisher.failWithError = true;
        f.publisher.mutateNewerDirectly = true;
        Expect(!f.presenter->SetExposure(5.5F), "failed publish with concurrent newer state returns false");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 6.5F), "newer direct service state not overwritten by restore");
        f.publisher.failWithError = false;
        f.publisher.mutateNewerDirectly = false;
    }

    void CaseOptionalDependenciesAndLoadWarning()
    {
        MemoryRepository repo;
        FakeClock clock;
        SettingsService service(repo, clock);
        RenderingPresenter presenter(service, RenderingPresenter::PublishCallback{}, nullptr);
        Expect(presenter.SetExposure(5.0F), "empty publish callback allowed");
        Expect(IsNearly(service.GetSnapshot().Render.Exposure, 5.0F), "service updated with empty publish callback");
        Expect(!presenter.SetExposure(99.0F), "invalid edit with null error presenter returns false");
        Expect(presenter.LastError().has_value(), "LastError still recorded without IErrorPresenter");

        repo.failLoad = true;
        Expect(!service.Load("bad.json"), "failed load returns false");
        Expect(service.GetSnapshot().Render == RenderSettings{}, "failed non-notfound load uses defaults per C21");
        Expect(presenter.LastWarning().has_value(), "LastWarning exposes load warning");
        Expect(presenter.LastWarning()->Message == "injected load warning", "load warning message forwarded");
    }

    void CaseAlignmentCaptureCallback()
    {
        MemoryRepository repo;
        FakeClock clock;
        SettingsService service(repo, clock);
        int calls = 0;
        RenderingPresenter presenter(
            service,
            RenderingPresenter::PublishCallback{},
            nullptr,
            [&calls]() -> Result<std::filesystem::path> {
                ++calls;
                return Result<std::filesystem::path>::Success("alignment-reference.json");
            });
        Expect(presenter.CaptureAlignmentReference(), "alignment capture callback succeeds");
        Expect(calls == 1, "alignment capture callback invoked once");
        Expect(presenter.LastError() == std::nullopt, "successful alignment capture has no error");

        RenderingPresenter unavailable(service, RenderingPresenter::PublishCallback{}, nullptr);
        Expect(!unavailable.CaptureAlignmentReference(), "missing capture callback rejected");
        Expect(unavailable.LastError().has_value(), "missing capture callback records an error");
    }

    void CaseDiagnosticLoggingPublication()
    {
        Fixture f;
        Expect(f.presenter->SetDiagnosticLogging(true), "diagnostic logging enable accepted");
        Expect(f.presenter->IsDiagnosticLoggingEnabled(), "diagnostic logging getter reads enabled setting");
        Expect(f.presenter->SetDiagnosticLogging(false), "diagnostic logging disable accepted");
        Expect(!f.presenter->IsDiagnosticLoggingEnabled(), "diagnostic logging getter reads disabled setting");
        Expect(f.diagnosticPublished.size() == 2u && f.diagnosticPublished[0] && !f.diagnosticPublished[1],
            "diagnostic logging callback publishes both runtime transitions");
        Expect(f.publisher.Published.empty(), "diagnostic logging changes do not publish render settings");
    }

    void CaseAllInvalidSettersPreserveSnapshot()
    {
        Fixture f;
        Expect(f.presenter->SetExposure(2.5F), "seed exposure");
        const SettingsSnapshot before = f.service.GetSnapshot();
        const std::size_t publishCount = f.publisher.Published.size();

        int rejections = 0;
        rejections += !f.presenter->SetExposure(-3.0F);
        rejections += !f.presenter->SetSizeMode(static_cast<StarSizeMode>(3));
        rejections += !f.presenter->SetAngularSigma(0.0F);
        rejections += !f.presenter->SetLegacyPixelSigma(5.0F);

        Expect(rejections == 4, "all 4 remaining invalid setters returned false");
        Expect(f.service.GetSnapshot() == before, "snapshot unchanged across all invalid setters");
        Expect(f.publisher.Published.size() == publishCount, "no publication for invalid setters");
    }
}

int main()
{
    RunCase("defaults_and_getters", &CaseDefaultsAndGetters);
    RunCase("exposure_ranges_and_publication", &CaseExposureRangesAndPublication);
    RunCase("size_mode_and_sigma_ranges", &CaseSizeModeAndSigmaRanges);
    RunCase("bloom_quality_selector", &CaseBloomQualitySelector);
    RunCase("retained_edits_keep_game_bloom_and_legacy_fields", &CaseRetainedEditsKeepGameBloomAndLegacyFields);
    RunCase("reset_defaults_scope", &CaseResetDefaultsScope);
    RunCase("immediate_publish_and_parent_owned_flush", &CaseImmediatePublishAndParentOwnedFlush);
    RunCase("publication_failure_restoration", &CasePublicationFailureRestoration);
    RunCase("publication_exception_containment", &CasePublicationExceptionContainment);
    RunCase("reentrancy_blocked_and_newer_state_preserved", &CaseReentrancyBlockedAndNewerStatePreserved);
    RunCase("optional_dependencies_and_load_warning", &CaseOptionalDependenciesAndLoadWarning);
    RunCase("alignment_capture_callback", &CaseAlignmentCaptureCallback);
    RunCase("diagnostic_logging_publication", &CaseDiagnosticLoggingPublication);
    RunCase("all_invalid_setters_preserve_snapshot", &CaseAllInvalidSettersPreserveSnapshot);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
