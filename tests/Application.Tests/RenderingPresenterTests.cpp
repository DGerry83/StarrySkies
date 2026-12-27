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
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetBloomMode(BloomMode::Game)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetBloomPipeline(CustomBloomPipeline::Classic)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetBloomThresholdUi(1.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetBloomIntensityUi(1.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetExtinction(0.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetDimming(0.0F)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetUiScale(100)));
    static_assert(noexcept(std::declval<RenderingPresenter&>().SetDetailedGpuDiagnostics(false)));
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
                if (!presenter->SetUiScale(200))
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

        explicit Fixture(bool withErrorPresenter = true)
        {
            (void)service.Load("settings.json");
            publisher.service = &service;
            presenter.emplace(
                service,
                [this](const RenderSettings& settings) -> Result<Unit> {
                    return publisher.Invoke(settings);
                },
                withErrorPresenter ? &errors : nullptr);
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
        Expect(IsNearly(f.presenter->GetExposure(), 3.0F), "default exposure 3.0");
        Expect(f.presenter->GetSizeMode() == StarSizeMode::Legacy, "default size mode Legacy");
        Expect(IsNearly(f.presenter->GetAngularSigma(), 1.0F), "default angular sigma 1.0");
        Expect(IsNearly(f.presenter->GetLegacyPixelSigma(), 0.5F), "default legacy sigma 0.5");
        Expect(f.presenter->GetBloomMode() == BloomMode::Game, "default bloom Game");
        Expect(f.presenter->GetBloomPipeline() == CustomBloomPipeline::SoftHdr, "default pipeline SoftHdr");
        Expect(IsNearly(f.presenter->GetBloomThresholdUi(), 8.0F), "default threshold UI 8.0");
        Expect(IsNearly(f.presenter->GetBloomIntensityUi(), 1.0F), "default intensity UI 1.0");
        Expect(IsNearly(f.presenter->GetExtinction(), 0.0F), "default extinction 0");
        Expect(IsNearly(f.presenter->GetDimming(), 0.0F), "default dimming 0");
        Expect(f.presenter->GetUiScale() == 100, "default UI scale 100");
        Expect(!f.presenter->IsDetailedGpuDiagnosticsEnabled(), "default detailed GPU false");
        Expect(!f.presenter->CustomControlsEnabled(), "custom controls disabled by default");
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

    void CaseBloomConversionsAndRanges()
    {
        Fixture f;
        Expect(f.presenter->SetBloomMode(BloomMode::Custom), "BloomMode Custom accepted");
        Expect(f.presenter->CustomControlsEnabled(), "Custom enables custom controls");
        Expect(f.presenter->SetBloomMode(BloomMode::Off), "BloomMode Off accepted");
        Expect(!f.presenter->CustomControlsEnabled(), "Off disables custom controls");
        Expect(f.presenter->SetBloomMode(BloomMode::Game), "BloomMode Game accepted");
        Expect(!f.presenter->SetBloomMode(static_cast<BloomMode>(7)), "invalid bloom mode rejected");

        Expect(f.presenter->SetBloomPipeline(CustomBloomPipeline::Classic), "pipeline Classic accepted");
        Expect(f.presenter->GetBloomPipeline() == CustomBloomPipeline::Classic, "pipeline getter Classic");
        Expect(f.presenter->SetBloomPipeline(CustomBloomPipeline::SoftHdr), "pipeline SoftHdr accepted");
        Expect(!f.presenter->SetBloomPipeline(static_cast<CustomBloomPipeline>(5)), "invalid pipeline rejected");

        Expect(f.presenter->SetBloomThresholdUi(0.0F), "threshold UI 0");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomThreshold, 0.0F), "threshold linear 0");
        Expect(f.presenter->SetBloomThresholdUi(10.0F), "threshold UI 10");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomThreshold, BloomThresholdFromUi(10.0F)), "threshold linear 0.1");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomThreshold, 0.1F), "threshold float exact 0.1");
        Expect(f.presenter->SetBloomThresholdUi(4.25F), "threshold UI 4.25");
        Expect(IsNearly(f.presenter->GetBloomThresholdUi(), 4.25F), "threshold UI roundtrip 4.25");
        Expect(!f.presenter->SetBloomThresholdUi(-0.001F), "threshold UI negative rejected");
        Expect(!f.presenter->SetBloomThresholdUi(10.001F), "threshold UI >10 rejected");
        Expect(!f.presenter->SetBloomThresholdUi(std::numeric_limits<float>::quiet_NaN()), "threshold NaN rejected");

        Expect(f.presenter->SetBloomIntensityUi(0.0F), "intensity UI 0");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomIntensity, 0.0F), "intensity linear 0");
        Expect(f.presenter->SetBloomIntensityUi(2.0F), "intensity UI 2");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomIntensity, 2.0F), "intensity linear 2");
        Expect(f.presenter->SetBloomIntensityUi(1.0F), "intensity UI 1");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomIntensity, 0.5F), "intensity linear 0.5");
        Expect(f.presenter->SetBloomIntensityUi(0.5F), "intensity UI 0.5");
        Expect(IsNearly(f.service.GetSnapshot().Render.BloomIntensity, 0.125F), "intensity linear 0.125");
        Expect(IsNearly(f.presenter->GetBloomIntensityUi(), 0.5F), "intensity UI roundtrip 0.5");
        Expect(!f.presenter->SetBloomIntensityUi(-0.1F), "intensity UI negative rejected");
        Expect(!f.presenter->SetBloomIntensityUi(2.01F), "intensity UI >2 rejected");
    }

    void CaseExtinctionAndDimming()
    {
        Fixture f;
        Expect(f.presenter->SetExtinction(0.0F), "extinction 0");
        Expect(f.presenter->SetExtinction(2.0F), "extinction 2");
        Expect(!f.presenter->SetExtinction(-0.01F), "extinction below 0 rejected");
        Expect(!f.presenter->SetExtinction(2.01F), "extinction above 2 rejected");
        Expect(IsNearly(f.presenter->GetExtinction(), 2.0F), "extinction last valid 2");

        Expect(f.presenter->SetDimming(0.0F), "dimming 0");
        Expect(f.presenter->SetDimming(1.5F), "dimming 1.5");
        Expect(!f.presenter->SetDimming(-0.5F), "dimming below 0 rejected");
        Expect(!f.presenter->SetDimming(std::numeric_limits<float>::quiet_NaN()), "dimming NaN rejected");
        Expect(IsNearly(f.presenter->GetDimming(), 1.5F), "dimming last valid 1.5");
    }

    void CaseUiScaleAndDiagnosticsNoRenderPublish()
    {
        Fixture f;
        UiState ui = f.service.GetSnapshot().Ui;
        ui.PreviewPanelWidth = 450;
        ui.CurrentPage = "page.catalogs";
        ui.SelectedCatalog = std::filesystem::path("my_catalog.bin");
        Expect(f.service.UpdateUiState(ui), "setup custom UI state");
        const SettingsSnapshot beforeUiEdit = f.service.GetSnapshot();

        for (int scale : {100, 125, 150, 200})
        {
            Expect(f.presenter->SetUiScale(scale), "valid scale accepted");
            Expect(f.presenter->GetUiScale() == scale, "scale getter matches");
            Expect(f.service.GetSnapshot().Ui.PreviewPanelWidth == 450, "preview panel width preserved");
            Expect(f.service.GetSnapshot().Ui.CurrentPage == "page.catalogs", "current page preserved");
            Expect(f.service.GetSnapshot().Ui.SelectedCatalog == beforeUiEdit.Ui.SelectedCatalog, "selected catalog preserved");
            Expect(f.service.GetSnapshot().Render == beforeUiEdit.Render, "Render unchanged on scale edit");
        }
        Expect(!f.presenter->SetUiScale(99), "scale 99 rejected");
        Expect(!f.presenter->SetUiScale(110), "scale 110 rejected");
        Expect(!f.presenter->SetUiScale(300), "scale 300 rejected");
        Expect(f.presenter->GetUiScale() == 200, "scale last valid preserved");
        Expect(f.publisher.Published.empty(), "UI scale never publishes RenderSettings");

        Expect(f.presenter->SetDetailedGpuDiagnostics(true), "set detailed GPU true");
        Expect(f.presenter->IsDetailedGpuDiagnosticsEnabled(), "detailed GPU getter true");
        Expect(f.service.GetSnapshot().DetailedGpuDiagnostics, "service detailed GPU true");
        Expect(f.service.GetSnapshot().Ui.Scale == 200, "UI scale preserved on GPU toggle");
        Expect(f.presenter->SetDetailedGpuDiagnostics(false), "SetDetailedGpuDiagnostics returns true");
        Expect(!f.presenter->IsDetailedGpuDiagnosticsEnabled(), "detailed GPU toggled back to false");
        Expect(f.publisher.Published.empty(), "detailed GPU toggle never publishes RenderSettings");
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
        Expect(f.presenter->SetDimming(0.5F), "valid edit succeeds even when next save would fail");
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
        Expect(f.presenter->SetExtinction(0.75F), "initial extinction 0.75");
        f.publisher.Published.clear();

        f.publisher.failWithError = true;
        Expect(!f.presenter->SetExposure(5.0F), "failed publication returns false");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 4.0F), "service Render restored to previous exposure");
        Expect(IsNearly(f.service.GetSnapshot().Render.Extinction, 0.75F), "other fields preserved on restore");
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
        Expect(f.presenter->GetUiScale() == 100, "reentrant UI scale edit blocked");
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
        rejections += !f.presenter->SetBloomMode(static_cast<BloomMode>(-1));
        rejections += !f.presenter->SetBloomPipeline(static_cast<CustomBloomPipeline>(9));
        rejections += !f.presenter->SetBloomThresholdUi(11.0F);
        rejections += !f.presenter->SetBloomIntensityUi(2.5F);
        rejections += !f.presenter->SetExtinction(-1.0F);
        rejections += !f.presenter->SetDimming(3.0F);
        rejections += !f.presenter->SetUiScale(175);

        Expect(rejections == 11, "all 11 invalid setters returned false");
        Expect(f.service.GetSnapshot() == before, "snapshot unchanged across all invalid setters");
        Expect(f.publisher.Published.size() == publishCount, "no publication for invalid setters");
    }
}

int main()
{
    RunCase("defaults_and_getters", &CaseDefaultsAndGetters);
    RunCase("exposure_ranges_and_publication", &CaseExposureRangesAndPublication);
    RunCase("size_mode_and_sigma_ranges", &CaseSizeModeAndSigmaRanges);
    RunCase("bloom_conversions_and_ranges", &CaseBloomConversionsAndRanges);
    RunCase("extinction_and_dimming", &CaseExtinctionAndDimming);
    RunCase("ui_scale_and_diagnostics_no_render_publish", &CaseUiScaleAndDiagnosticsNoRenderPublish);
    RunCase("reset_defaults_scope", &CaseResetDefaultsScope);
    RunCase("immediate_publish_and_parent_owned_flush", &CaseImmediatePublishAndParentOwnedFlush);
    RunCase("publication_failure_restoration", &CasePublicationFailureRestoration);
    RunCase("publication_exception_containment", &CasePublicationExceptionContainment);
    RunCase("reentrancy_blocked_and_newer_state_preserved", &CaseReentrancyBlockedAndNewerStatePreserved);
    RunCase("optional_dependencies_and_load_warning", &CaseOptionalDependenciesAndLoadWarning);
    RunCase("all_invalid_setters_preserve_snapshot", &CaseAllInvalidSettersPreserveSnapshot);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
