#include "../../src/Core/Rendering/RenderSettings.h"
#include "../../src/Core/Rendering/RenderSettingsValidator.h"
#include "../../src/Core/Catalog/ValidationResult.h"

#include <cmath>
#include <climits>
#include <iostream>
#include <limits>
#include <string>

namespace
{
    using namespace StarrySkies;

    struct TestRunner
    {
        int Failures = 0;
        int Checks = 0;
        int CasesPassed = 0;

        void Check(bool condition, const std::string& label)
        {
            ++Checks;
            if (!condition)
            {
                ++Failures;
                std::cerr << "FAIL: " << label << '\n';
            }
        }

        void RunCase(const char* caseName, void (*body)(TestRunner&))
        {
            const int before = Failures;
            body(*this);
            if (Failures == before)
            {
                ++CasesPassed;
                std::cout << "PASS: " << caseName << '\n';
            }
        }
    };

    bool Near(float a, float b, float tolerance = 1e-5F)
    {
        return std::fabs(a - b) <= tolerance;
    }

    struct FloatFieldCase
    {
        const char* Name;
        float RenderSettings::* Member;
        float Min;
        float Max;
    };

    const FloatFieldCase FloatFields[] = {
        {"Exposure", &RenderSettings::Exposure, -2.0F, 8.0F},
        {"AngularSigma", &RenderSettings::AngularSigma, 1.0F, 2.0F},
        {"LegacyPixelSigma", &RenderSettings::LegacyPixelSigma, 0.5F, 4.0F},
        {"BloomThreshold", &RenderSettings::BloomThreshold, 0.0F, 0.1F},
        {"BloomIntensity", &RenderSettings::BloomIntensity, 0.0F, 2.0F},
        {"Extinction", &RenderSettings::Extinction, 0.0F, 2.0F},
        {"Dimming", &RenderSettings::Dimming, 0.0F, 2.0F},
    };

    void TestDefaults(TestRunner& t)
    {
        const RenderSettings s{};
        t.Check(s.Exposure == 5.0F, "default Exposure == 5");
        t.Check(s.SizeMode == StarSizeMode::Legacy, "default SizeMode == Legacy");
        t.Check(s.AngularSigma == 1.0F, "default AngularSigma == 1 arcmin");
        t.Check(s.LegacyPixelSigma == 0.5F, "default LegacyPixelSigma == 0.5 px");
        t.Check(s.BloomMode == BloomMode::Game, "default BloomMode == Game");
        t.Check(s.BloomPipeline == CustomBloomPipeline::SoftHdr, "default BloomPipeline == SoftHdr");
        t.Check(s.Quality == BloomQuality::SmoothQuarter, "default BloomQuality == SmoothQuarter");
        t.Check(s.BloomThreshold == 0.08F, "default BloomThreshold == 0.08 linear");
        t.Check(s.BloomIntensity == 0.5F, "default BloomIntensity == 0.5 linear");
        t.Check(s.Extinction == 0.0F, "default Extinction == 0");
        t.Check(s.Dimming == 0.0F, "default Dimming == 0");
        t.Check(s.IsFinite(), "defaults IsFinite");
        t.Check(s == RenderSettings{}, "default equality");

        const ValidationResult r = RenderSettingsValidator::Validate(s);
        t.Check(r.IsValid(), "defaults validation IsValid");
        t.Check(!r.HasErrors(), "defaults validation !HasErrors");
        t.Check(r.Errors.empty(), "defaults Errors.empty");
        t.Check(r.Errors.capacity() == 0, "valid result has no error-list heap allocation");
        t.Check(r.ErrorCount() == 0, "defaults ErrorCount == 0");
        t.Check(r.RejectedCount == 0 && r.AcceptedCount == 0, "defaults counts are zero");
    }

    void TestRangeBoundaries(TestRunner& t)
    {
        for (const FloatFieldCase& fc : FloatFields)
        {
            RenderSettings minS{};
            minS.*(fc.Member) = fc.Min;
            t.Check(RenderSettingsValidator::Validate(minS).IsValid(), std::string(fc.Name) + " minimum boundary valid");
            t.Check(minS.IsFinite(), std::string(fc.Name) + " minimum IsFinite");

            RenderSettings maxS{};
            maxS.*(fc.Member) = fc.Max;
            t.Check(RenderSettingsValidator::Validate(maxS).IsValid(), std::string(fc.Name) + " maximum boundary valid");
            t.Check(maxS.IsFinite(), std::string(fc.Name) + " maximum IsFinite");
        }

        RenderSettings allMin{};
        for (const FloatFieldCase& fc : FloatFields)
        {
            allMin.*(fc.Member) = fc.Min;
        }
        allMin.SizeMode = StarSizeMode::Angular;
        allMin.BloomMode = BloomMode::Off;
        t.Check(RenderSettingsValidator::Validate(allMin).IsValid(), "all minima simultaneously valid including inactive fields");

        RenderSettings allMax{};
        for (const FloatFieldCase& fc : FloatFields)
        {
            allMax.*(fc.Member) = fc.Max;
        }
        allMax.SizeMode = StarSizeMode::Legacy;
        allMax.BloomMode = BloomMode::Custom;
        t.Check(RenderSettingsValidator::Validate(allMax).IsValid(), "all maxima simultaneously valid including inactive fields");

        RenderSettings negZero{};
        negZero.Exposure = -0.0F;
        negZero.BloomThreshold = -0.0F;
        negZero.BloomIntensity = -0.0F;
        negZero.Extinction = -0.0F;
        negZero.Dimming = -0.0F;
        t.Check(RenderSettingsValidator::Validate(negZero).IsValid(), "-0.0F accepted for zero-minimum fields and EV");
    }

    void TestOutOfRangeValues(TestRunner& t)
    {
        for (const FloatFieldCase& fc : FloatFields)
        {
            const float lowValues[] = {
                std::nextafter(fc.Min, -std::numeric_limits<float>::infinity()),
                fc.Min - 0.001F,
                -1000.0F,
                -std::numeric_limits<float>::max()
            };
            for (float value : lowValues)
            {
                RenderSettings s{};
                s.*(fc.Member) = value;
                const ValidationResult r = RenderSettingsValidator::Validate(s);
                t.Check(!r.IsValid() && r.HasErrors(), std::string(fc.Name) + " below-min rejected: " + std::to_string(value));
                t.Check(r.ErrorCount() == 1 && r.Errors[0].Field == ("render." + std::string(
                    fc.Member == &RenderSettings::Exposure ? "exposure" :
                    fc.Member == &RenderSettings::AngularSigma ? "angularSigma" :
                    fc.Member == &RenderSettings::LegacyPixelSigma ? "legacyPixelSigma" :
                    fc.Member == &RenderSettings::BloomThreshold ? "bloomThreshold" :
                    fc.Member == &RenderSettings::BloomIntensity ? "bloomIntensity" :
                    fc.Member == &RenderSettings::Extinction ? "extinction" : "dimming")),
                    std::string(fc.Name) + " below-min reports specific field");
            }

            const float highValues[] = {
                std::nextafter(fc.Max, std::numeric_limits<float>::infinity()),
                fc.Max + 0.001F,
                1000.0F,
                std::numeric_limits<float>::max()
            };
            for (float value : highValues)
            {
                RenderSettings s{};
                s.*(fc.Member) = value;
                const ValidationResult r = RenderSettingsValidator::Validate(s);
                t.Check(!r.IsValid() && r.HasErrors(), std::string(fc.Name) + " above-max rejected: " + std::to_string(value));
                t.Check(r.ErrorCount() == 1 && !r.Errors[0].Field.empty() && !r.Errors[0].Message.empty(),
                    std::string(fc.Name) + " above-max reports field and message");
            }
        }
    }

    void TestNonFiniteValues(TestRunner& t)
    {
        const float nonFiniteValues[] = {
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity()
        };

        for (const FloatFieldCase& fc : FloatFields)
        {
            for (float value : nonFiniteValues)
            {
                RenderSettings s{};
                s.*(fc.Member) = value;
                t.Check(!s.IsFinite(), std::string(fc.Name) + " non-finite IsFinite() false");
                const ValidationResult r = RenderSettingsValidator::Validate(s);
                t.Check(!r.IsValid() && r.HasErrors(), std::string(fc.Name) + " non-finite rejected by validator");
                t.Check(r.ErrorCount() == 1 && !r.Errors[0].Field.empty(), std::string(fc.Name) + " non-finite single field error");
            }
        }
    }

    void TestEnumValuesAndRejection(TestRunner& t)
    {
        for (StarSizeMode mode : {StarSizeMode::Angular, StarSizeMode::Legacy})
        {
            RenderSettings s{};
            s.SizeMode = mode;
            t.Check(RenderSettingsValidator::Validate(s).IsValid(), "valid StarSizeMode accepted");
        }
        for (BloomMode mode : {BloomMode::Game, BloomMode::Custom, BloomMode::Off})
        {
            RenderSettings s{};
            s.BloomMode = mode;
            t.Check(RenderSettingsValidator::Validate(s).IsValid(), "valid BloomMode accepted");
        }
        for (CustomBloomPipeline pipeline : {CustomBloomPipeline::Classic, CustomBloomPipeline::SoftHdr})
        {
            RenderSettings s{};
            s.BloomPipeline = pipeline;
            t.Check(RenderSettingsValidator::Validate(s).IsValid(), "valid CustomBloomPipeline accepted");
        }

        for (BloomQuality quality : {BloomQuality::Original, BloomQuality::SmoothQuarter, BloomQuality::SmoothHalf})
        {
            RenderSettings s{};
            s.Quality = quality;
            t.Check(RenderSettingsValidator::Validate(s).IsValid(), "valid BloomQuality accepted");
        }
        for (int raw : {-1, 3, 4, 99, INT_MIN, INT_MAX})
        {
            RenderSettings s{};
            s.Quality = static_cast<BloomQuality>(raw);
            t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "invalid BloomQuality rejected: " + std::to_string(raw));
        }

        for (int raw : {-1, 2, 3, 127, INT_MIN, INT_MAX})
        {
            RenderSettings s{};
            s.SizeMode = static_cast<StarSizeMode>(raw);
            t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "invalid StarSizeMode rejected: " + std::to_string(raw));
        }
        for (int raw : {-1, 3, 4, 99, INT_MIN, INT_MAX})
        {
            RenderSettings s{};
            s.BloomMode = static_cast<BloomMode>(raw);
            t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "invalid BloomMode rejected: " + std::to_string(raw));
        }
        for (int raw : {-1, 2, 5, INT_MIN, INT_MAX})
        {
            RenderSettings s{};
            s.BloomPipeline = static_cast<CustomBloomPipeline>(raw);
            t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "invalid CustomBloomPipeline rejected: " + std::to_string(raw));
        }

        t.Check(static_cast<int>(StarSizeMode::Angular) == 0 && static_cast<int>(StarSizeMode::Legacy) == 1, "StarSizeMode underlying values");
        t.Check(static_cast<int>(BloomMode::Game) == 0 && static_cast<int>(BloomMode::Custom) == 1 && static_cast<int>(BloomMode::Off) == 2, "BloomMode underlying values");
        t.Check(static_cast<int>(CustomBloomPipeline::Classic) == 0 && static_cast<int>(CustomBloomPipeline::SoftHdr) == 1, "CustomBloomPipeline underlying values");
    }

    void TestUnconditionalAndMultiError(TestRunner& t)
    {
        RenderSettings s{};
        s.SizeMode = StarSizeMode::Legacy;
        s.AngularSigma = 9.0F;
        t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "AngularSigma validated even in Legacy mode");

        s = RenderSettings{};
        s.SizeMode = StarSizeMode::Angular;
        s.LegacyPixelSigma = 0.1F;
        t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "LegacyPixelSigma validated even in Angular mode");

        for (BloomMode mode : {BloomMode::Game, BloomMode::Off, BloomMode::Custom})
        {
            s = RenderSettings{};
            s.BloomMode = mode;
            s.BloomThreshold = 0.5F;
            s.BloomIntensity = 5.0F;
            t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "bloom threshold/intensity validated in all bloom modes");
        }

        s = RenderSettings{};
        const float nan = std::numeric_limits<float>::quiet_NaN();
        s.Exposure = nan;
        s.AngularSigma = nan;
        s.LegacyPixelSigma = nan;
        s.BloomThreshold = nan;
        s.BloomIntensity = nan;
        s.Extinction = nan;
        s.Dimming = nan;
        s.SizeMode = static_cast<StarSizeMode>(-1);
        s.BloomMode = static_cast<BloomMode>(-1);
        s.BloomPipeline = static_cast<CustomBloomPipeline>(-1);
        s.Quality = static_cast<BloomQuality>(-1);

        const ValidationResult r = RenderSettingsValidator::Validate(s);
        t.Check(!r.IsValid() && r.HasErrors(), "all-fields-invalid result is invalid");
        t.Check(r.ErrorCount() == 11 && r.Errors.size() == 11, "all-fields-invalid accumulates all 11 field errors");
        bool allNamed = true;
        for (const ValidationError& e : r.Errors)
        {
            if (e.Field.empty() || e.Message.empty())
            {
                allNamed = false;
            }
        }
        t.Check(allNamed, "every accumulated error has non-empty Field and Message");
    }

    void TestBloomUiMappings(TestRunner& t)
    {
        t.Check(BloomThresholdToUi(0.08F) == 8.0F, "threshold default linear 0.08 -> UI 8.0");
        t.Check(BloomThresholdFromUi(8.0F) == 0.08F, "threshold default UI 8.0 -> linear 0.08");
        t.Check(BloomThresholdToUi(0.0F) == 0.0F && BloomThresholdFromUi(0.0F) == 0.0F, "threshold UI zero maps to linear zero");
        t.Check(BloomThresholdToUi(0.1F) == 10.0F && BloomThresholdFromUi(10.0F) == 0.1F, "threshold max linear 0.1 <-> UI 10");

        t.Check(BloomIntensityToUi(0.5F) == 1.0F, "intensity default linear 0.5 -> UI 1.0");
        t.Check(BloomIntensityFromUi(1.0F) == 0.5F, "intensity default UI 1.0 -> linear 0.5");
        t.Check(BloomIntensityToUi(0.0F) == 0.0F && BloomIntensityFromUi(0.0F) == 0.0F, "intensity zero maps to zero");
        t.Check(BloomIntensityToUi(2.0F) == 2.0F && BloomIntensityFromUi(2.0F) == 2.0F, "intensity max linear 2 -> UI 2");

        for (float ui : {0.0F, 0.5F, 2.25F, 5.0F, 8.75F, 10.0F})
        {
            t.Check(Near(BloomThresholdToUi(BloomThresholdFromUi(ui)), ui, 1e-5F), "threshold UI round-trip " + std::to_string(ui));
        }
        for (float linear : {0.0F, 0.01F, 0.05F, 0.08F, 0.1F})
        {
            t.Check(Near(BloomThresholdFromUi(BloomThresholdToUi(linear)), linear, 1e-6F), "threshold linear round-trip " + std::to_string(linear));
        }
        for (float ui : {0.0F, 0.25F, 1.0F, 1.5F, 2.0F})
        {
            t.Check(Near(BloomIntensityToUi(BloomIntensityFromUi(ui)), ui, 1e-5F), "intensity UI round-trip " + std::to_string(ui));
        }
        for (float linear : {0.0F, 0.125F, 0.5F, 1.0F, 2.0F})
        {
            t.Check(Near(BloomIntensityFromUi(BloomIntensityToUi(linear)), linear, 1e-5F), "intensity linear round-trip " + std::to_string(linear));
        }

        t.Check(BloomThresholdToUi(0.25F) == 25.0F, "BloomThresholdToUi unclamped above UI max");
        t.Check(BloomThresholdFromUi(25.0F) == 0.25F, "BloomThresholdFromUi unclamped above linear max");
        t.Check(BloomThresholdFromUi(-10.0F) == -0.1F, "BloomThresholdFromUi unclamped below zero");
        t.Check(BloomIntensityFromUi(4.0F) == 8.0F, "BloomIntensityFromUi unclamped above linear max");
        t.Check(BloomIntensityFromUi(10.0F) == 50.0F, "BloomIntensityFromUi unclamped large display");
        t.Check(BloomIntensityFromUi(-2.0F) == 2.0F, "BloomIntensityFromUi squares negative display without clamping");
        t.Check(BloomIntensityToUi(8.0F) == 4.0F, "BloomIntensityToUi unclamped above linear max");

        t.Check(std::isnan(BloomIntensityToUi(-0.5F)), "BloomIntensityToUi negative linear yields NaN (unclamped sqrt)");
        const float inf = std::numeric_limits<float>::infinity();
        const float nan = std::numeric_limits<float>::quiet_NaN();
        t.Check(BloomThresholdToUi(inf) == inf && std::isnan(BloomThresholdFromUi(nan)), "threshold UI conversions propagate non-finite inputs");
        t.Check(BloomIntensityToUi(inf) == inf && BloomIntensityFromUi(inf) == inf && std::isnan(BloomIntensityToUi(nan)), "intensity UI conversions propagate non-finite inputs");

        RenderSettings s{};
        s.BloomThreshold = BloomThresholdFromUi(11.0F);
        t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "validator rejects out-of-range linear threshold produced by unclamped FromUi");
        s = RenderSettings{};
        s.BloomIntensity = BloomIntensityFromUi(3.0F);
        t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "validator rejects out-of-range linear intensity produced by unclamped FromUi");
        s = RenderSettings{};
        s.BloomThreshold = BloomThresholdFromUi(5.0F);
        s.BloomIntensity = BloomIntensityFromUi(1.5F);
        t.Check(RenderSettingsValidator::Validate(s).IsValid(), "validator accepts in-range linear values produced by FromUi");
    }

    void TestResetSemantics(TestRunner& t)
    {
        RenderSettings s{};
        s.Exposure = -1.75F;
        s.SizeMode = StarSizeMode::Angular;
        s.AngularSigma = 1.8F;
        s.LegacyPixelSigma = 3.5F;
        s.BloomMode = BloomMode::Custom;
        s.BloomPipeline = CustomBloomPipeline::Classic;
        s.BloomThreshold = 0.09F;
        s.BloomIntensity = 1.75F;
        s.Extinction = 1.5F;
        s.Dimming = 1.25F;

        RenderSettingsValidator::Reset(s);
        t.Check(s == RenderSettings{}, "Reset restores defaults after non-default valid edits");
        t.Check(RenderSettingsValidator::Validate(s).IsValid(), "Reset result validates cleanly");

        s.Exposure = std::numeric_limits<float>::quiet_NaN();
        s.SizeMode = static_cast<StarSizeMode>(99);
        s.AngularSigma = -10.0F;
        s.LegacyPixelSigma = 100.0F;
        s.BloomMode = static_cast<BloomMode>(-5);
        s.BloomPipeline = static_cast<CustomBloomPipeline>(42);
        s.BloomThreshold = 50.0F;
        s.BloomIntensity = -3.0F;
        s.Extinction = 9.0F;
        s.Dimming = -1.0F;
        t.Check(!RenderSettingsValidator::Validate(s).IsValid(), "pre-reset invalid settings are invalid");

        RenderSettingsValidator::Reset(s);
        t.Check(s == RenderSettings{} && s.IsFinite(), "Reset restores defaults from NaN/out-of-range/invalid-enum state");

        RenderSettingsValidator::Reset(s);
        t.Check(s == RenderSettings{}, "Reset is idempotent");

        RenderSettings other{};
        other.Exposure = 7.0F;
        other.BloomMode = BloomMode::Off;
        RenderSettingsValidator::Reset(s);
        t.Check(other.Exposure == 7.0F && other.BloomMode == BloomMode::Off, "Reset mutates only target instance");
    }
}

int main()
{
    TestRunner runner;
    runner.RunCase("defaults", TestDefaults);
    runner.RunCase("range_boundaries", TestRangeBoundaries);
    runner.RunCase("out_of_range_values", TestOutOfRangeValues);
    runner.RunCase("non_finite_values", TestNonFiniteValues);
    runner.RunCase("enum_values_and_rejection", TestEnumValuesAndRejection);
    runner.RunCase("unconditional_and_multi_error", TestUnconditionalAndMultiError);
    runner.RunCase("bloom_ui_mappings", TestBloomUiMappings);
    runner.RunCase("reset_semantics", TestResetSemantics);

    std::cout << "RenderSettingsTests summary: cases_passed=" << runner.CasesPassed
              << " checks=" << runner.Checks << " failures=" << runner.Failures << '\n';

    if (runner.Failures != 0)
    {
        return 1;
    }

    std::cout << "PASS: RenderSettingsTests" << '\n';
    return 0;
}
