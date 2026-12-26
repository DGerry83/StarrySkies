#include "../../src/Core/Catalog/Catalog.h"
#include "../../src/Core/Catalog/CatalogValidator.h"
#include "../../src/Core/Catalog/MathTypes.h"
#include "../../src/Core/Catalog/ValidationResult.h"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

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

    StarRecord MakeValidStar(std::uint64_t value, bool hero = false)
    {
        StarRecord star;
        star.Id = SourceRecordId{CatalogOrigin::Hyg, value};
        star.Direction = Vector3{1.0F, 0.0F, 0.0F};
        star.ApparentMagnitude = 4.5F;
        star.Color = Color3{0.8F, 0.9F, 1.0F};
        star.TemperatureK = 5800.0F;
        star.DistancePc = 12.5F;
        star.Spectral = 4;
        star.Hero = hero;
        return star;
    }

    Catalog MakeValidCatalog()
    {
        Catalog catalog;
        catalog.Id = CatalogId{0x0123456789ABCDEFULL, 0xFEDCBA9876543210ULL};
        catalog.Metadata.DisplayName = "Test Catalog";
        catalog.Metadata.Origin = CatalogOrigin::Hyg;
        catalog.Metadata.ReadOnly = true;
        catalog.Metadata.HasCustomName = true;
        catalog.Metadata.HeroCount = 1;
        catalog.Metadata.GenerationSeed = 42;
        catalog.Metadata.GenerationParams = {-1.0F, 10.0F, 0.25F, 0.5F, 0.1F, 0.8F, 0.2F, 0.3F};
        catalog.Metadata.Rotation = EulerDegrees{0.0F, 45.0F, 360.0F};
        catalog.Metadata.CreatedUtc = "2026-12-26T00:00:00Z";
        catalog.Metadata.SourceName = "HYG";
        catalog.Metadata.SourceVersion = "v42";
        catalog.Metadata.DataLicense = "CC BY-SA 4.0";
        catalog.SourcePath = std::filesystem::path("C:/catalogs/test.bin");

        StarRecord hero = MakeValidStar(100, true);
        StarRecord normal = MakeValidStar(200, false);
        normal.Direction = Vector3{0.0F, 1.0F, 0.0F};
        normal.DistancePc = 0.0F;
        normal.Spectral = 255;
        normal.Color = Color3{5.0F, 2.0F, 0.0F};
        catalog.Stars = {hero, normal};
        return catalog;
    }

    bool HasErrorAtStar(const ValidationResult& result, std::size_t index)
    {
        for (const ValidationError& error : result.Errors)
        {
            if (error.StarIndex == index)
            {
                return true;
            }
        }
        return false;
    }

    bool HasMetadataError(const ValidationResult& result, std::string_view fieldPrefix)
    {
        for (const ValidationError& error : result.Errors)
        {
            if (!error.StarIndex.has_value() && error.Field.rfind(std::string(fieldPrefix), 0) == 0)
            {
                return true;
            }
        }
        return false;
    }

    std::string Bytes(std::initializer_list<unsigned int> values)
    {
        std::string out;
        for (unsigned int value : values)
        {
            out.push_back(static_cast<char>(value));
        }
        return out;
    }

    void TestValidCatalog(TestRunner& t)
    {
        const Catalog catalog = MakeValidCatalog();
        const ValidationResult result = CatalogValidator::Validate(catalog);
        t.Check(result.IsValid(), "valid catalog IsValid");
        t.Check(!result.HasErrors(), "valid catalog !HasErrors");
        t.Check(result.ErrorCount() == 0, "valid catalog ErrorCount 0");
        t.Check(result.Errors.empty(), "valid catalog Errors empty");
        t.Check(result.AcceptedCount == 2, "valid catalog AcceptedCount");
        t.Check(result.RejectedCount == 0, "valid catalog RejectedCount");

        Catalog idZero = catalog;
        idZero.Id = CatalogId{0, 0};
        t.Check(CatalogValidator::Validate(idZero).IsValid(), "CatalogId {0,0} valid pre-publication");

        Catalog metadataOriginProcedural = catalog;
        metadataOriginProcedural.Metadata.Origin = CatalogOrigin::Procedural;
        t.Check(metadataOriginProcedural.Metadata.IsProcedural(), "CatalogMetadata IsProcedural true for Procedural");
        t.Check(IsProcedural(CatalogOrigin::Procedural), "free IsProcedural true for Procedural");
        metadataOriginProcedural.Metadata.Origin = CatalogOrigin::Hyg;
        t.Check(!metadataOriginProcedural.Metadata.IsProcedural(), "IsProcedural false for Hyg");
        metadataOriginProcedural.Metadata.Origin = CatalogOrigin::Synthetic;
        t.Check(!metadataOriginProcedural.Metadata.IsProcedural(), "IsProcedural false for Synthetic");
        t.Check(CatalogValidator::Validate(metadataOriginProcedural).IsValid(), "non-procedural origin metadata with mixed star origins valid");

        Catalog flags = MakeValidCatalog();
        flags.Metadata.HasCustomName = true;
        flags.Metadata.DisplayName.clear();
        t.Check(CatalogValidator::Validate(flags).IsValid(), "HasCustomName with empty DisplayName valid");
        flags.Metadata.HasCustomName = false;
        flags.Metadata.ReadOnly = false;
        flags.Metadata.GenerationSeed = std::numeric_limits<std::int32_t>::min();
        t.Check(CatalogValidator::Validate(flags).IsValid(), "INT32_MIN GenerationSeed valid");
        flags.Metadata.GenerationSeed = std::numeric_limits<std::int32_t>::max();
        t.Check(CatalogValidator::Validate(flags).IsValid(), "INT32_MAX GenerationSeed valid");
    }

    void TestEmptyCatalog(TestRunner& t)
    {
        Catalog empty;
        empty.Metadata.Origin = CatalogOrigin::Hyg;
        empty.Metadata.HeroCount = 0;
        const ValidationResult result = CatalogValidator::Validate(empty);
        t.Check(result.IsValid(), "empty catalog valid");
        t.Check(result.AcceptedCount == 0 && result.RejectedCount == 0, "empty catalog counts zero");
        t.Check(empty.SourcePath.empty(), "default SourcePath empty");

        Catalog oneHeroMissing = empty;
        oneHeroMissing.Metadata.HeroCount = 1;
        t.Check(!CatalogValidator::Validate(oneHeroMissing).IsValid(), "empty catalog with HeroCount 1 invalid");
    }

    void TestOriginAndRotationMetadata(TestRunner& t)
    {
        for (std::uint32_t raw = 0; raw <= 3; ++raw)
        {
            Catalog c = MakeValidCatalog();
            c.Metadata.Origin = static_cast<CatalogOrigin>(raw);
            t.Check(CatalogValidator::Validate(c).IsValid(), "metadata origin enum 0-3 valid");
        }

        Catalog badOrigin = MakeValidCatalog();
        badOrigin.Metadata.Origin = static_cast<CatalogOrigin>(4);
        ValidationResult r = CatalogValidator::Validate(badOrigin);
        t.Check(!r.IsValid() && HasMetadataError(r, "metadata.origin"), "metadata origin 4 rejected");
        t.Check(r.RejectedCount == 0 && r.AcceptedCount == badOrigin.Stars.size(), "metadata error does not reject stars");

        badOrigin.Metadata.Origin = static_cast<CatalogOrigin>(0xFFFFFFFFu);
        t.Check(!CatalogValidator::Validate(badOrigin).IsValid(), "metadata origin UINT32_MAX rejected");

        Catalog boundaries = MakeValidCatalog();
        boundaries.Metadata.Rotation = EulerDegrees{0.0F, 360.0F, 0.0F};
        t.Check(CatalogValidator::Validate(boundaries).IsValid(), "rotation 0 and 360 boundaries valid");
        boundaries.Metadata.Rotation = EulerDegrees{360.0F, 0.0F, 360.0F};
        t.Check(CatalogValidator::Validate(boundaries).IsValid(), "rotation all 360/0 valid");

        const float badValues[] = {
            -0.001F, -1.0F, 360.001F, 400.0F,
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity()};
        for (float value : badValues)
        {
            for (int axis = 0; axis < 3; ++axis)
            {
                Catalog c = MakeValidCatalog();
                if (axis == 0) c.Metadata.Rotation.X = value;
                if (axis == 1) c.Metadata.Rotation.Y = value;
                if (axis == 2) c.Metadata.Rotation.Z = value;
                t.Check(!CatalogValidator::Validate(c).IsValid(), "invalid rotation component rejected");
            }
        }
    }

    void TestMetadataStringsAndParams(TestRunner& t)
    {
        Catalog c = MakeValidCatalog();
        c.Metadata.DisplayName = std::string(63, 'a');
        t.Check(CatalogValidator::Validate(c).IsValid(), "63-byte DisplayName valid");
        c.Metadata.DisplayName = std::string(64, 'a');
        t.Check(!CatalogValidator::Validate(c).IsValid(), "64-byte DisplayName rejected");

        c = MakeValidCatalog();
        c.Metadata.DisplayName = Bytes({0xC3, 0xA9, 0xE2, 0x98, 0x85, 0xF0, 0x9F, 0x8C, 0x9F});
        t.Check(CatalogValidator::Validate(c).IsValid(), "valid multi-byte UTF-8 DisplayName accepted");

        c.Metadata.DisplayName = Bytes({0xC3, 0xA9});
        c.Metadata.DisplayName.resize(62, 'x');
        c.Metadata.DisplayName += Bytes({0xE2, 0x98, 0x85});
        t.Check(c.Metadata.DisplayName.size() == 65, "test setup multi-byte byte length");
        t.Check(!CatalogValidator::Validate(c).IsValid(), "multi-byte overflow DisplayName rejected");

        const std::string invalidUtf8Cases[] = {
            Bytes({0x80}),
            Bytes({0xC0, 0x80}),
            Bytes({0xC1, 0xBF}),
            Bytes({0xE0, 0x80, 0x80}),
            Bytes({0xED, 0xA0, 0x80}),
            Bytes({0xF0, 0x80, 0x80, 0x80}),
            Bytes({0xF4, 0x90, 0x80, 0x80}),
            Bytes({0xF5, 0x80, 0x80, 0x80}),
            Bytes({0xC3}),
            Bytes({0xE2, 0x82}),
            Bytes({0xC2, 0x20}),
            Bytes({0xFF})};
        for (const std::string& bad : invalidUtf8Cases)
        {
            Catalog nameCat = MakeValidCatalog();
            nameCat.Metadata.DisplayName = bad;
            t.Check(!CatalogValidator::Validate(nameCat).IsValid(), "invalid UTF-8 DisplayName rejected");

            Catalog dateCat = MakeValidCatalog();
            dateCat.Metadata.CreatedUtc = bad;
            t.Check(!CatalogValidator::Validate(dateCat).IsValid(), "invalid UTF-8 CreatedUtc rejected");
        }

        c = MakeValidCatalog();
        c.Metadata.DisplayName = std::string("abc\0def", 7);
        t.Check(!CatalogValidator::Validate(c).IsValid(), "embedded NUL DisplayName rejected");
        c = MakeValidCatalog();
        c.Metadata.CreatedUtc = std::string(31, 'd');
        t.Check(CatalogValidator::Validate(c).IsValid(), "31-byte CreatedUtc valid");
        c.Metadata.CreatedUtc = std::string(32, 'd');
        t.Check(!CatalogValidator::Validate(c).IsValid(), "32-byte CreatedUtc rejected");
        c = MakeValidCatalog();
        c.Metadata.CreatedUtc = std::string("2026\0bad", 9);
        t.Check(!CatalogValidator::Validate(c).IsValid(), "embedded NUL CreatedUtc rejected");

        for (int which = 0; which < 3; ++which)
        {
            Catalog nulCat = MakeValidCatalog();
            std::string* target = which == 0 ? &nulCat.Metadata.SourceName :
                                  which == 1 ? &nulCat.Metadata.SourceVersion : &nulCat.Metadata.DataLicense;
            *target = std::string("src\0tail", 8);
            t.Check(!CatalogValidator::Validate(nulCat).IsValid(), "embedded NUL source string rejected");

            Catalog utfCat = MakeValidCatalog();
            target = which == 0 ? &utfCat.Metadata.SourceName :
                     which == 1 ? &utfCat.Metadata.SourceVersion : &utfCat.Metadata.DataLicense;
            *target = Bytes({0xE2, 0x28, 0xA1});
            t.Check(!CatalogValidator::Validate(utfCat).IsValid(), "invalid UTF-8 source string rejected");

            Catalog longCat = MakeValidCatalog();
            target = which == 0 ? &longCat.Metadata.SourceName :
                     which == 1 ? &longCat.Metadata.SourceVersion : &longCat.Metadata.DataLicense;
            *target = std::string(200, 's');
            t.Check(CatalogValidator::Validate(longCat).IsValid(), "long non-STRC source string allowed");
        }

        for (std::size_t i = 0; i < 8; ++i)
        {
            Catalog nanParams = MakeValidCatalog();
            nanParams.Metadata.GenerationParams[i] = std::numeric_limits<float>::quiet_NaN();
            t.Check(!CatalogValidator::Validate(nanParams).IsValid(), "NaN GenerationParams slot rejected");
            Catalog infParams = MakeValidCatalog();
            infParams.Metadata.GenerationParams[i] = std::numeric_limits<float>::infinity();
            t.Check(!CatalogValidator::Validate(infParams).IsValid(), "inf GenerationParams slot rejected");
        }
    }

    Catalog MakeBadHeroCatalog()
    {
        Catalog c = MakeValidCatalog();
        c.Metadata.HeroCount = 0;
        return c;
    }

    void TestHeroCounts(TestRunner& t)
    {
        Catalog c = MakeValidCatalog();
        c.Stars[0].Hero = false;
        t.Check(!CatalogValidator::Validate(c).IsValid(), "HeroCount higher than flagged count rejected");
        c.Stars[0].Hero = true;
        c.Stars[1].Hero = true;
        t.Check(!CatalogValidator::Validate(c).IsValid(), "HeroCount lower than flagged count rejected");
        c.Metadata.HeroCount = 2;
        t.Check(CatalogValidator::Validate(c).IsValid(), "updated HeroCount 2 valid");
        t.Check(HasMetadataError(CatalogValidator::Validate(MakeBadHeroCatalog()), "metadata.heroCount"), "hero error reported on metadata");
    }

    void TestDuplicateIdsAndOrigin(TestRunner& t)
    {
        Catalog c = MakeValidCatalog();
        c.Stars[1].Id = c.Stars[0].Id;
        ValidationResult r = CatalogValidator::Validate(c);
        t.Check(!r.IsValid(), "duplicate origin-qualified ID rejected");
        t.Check(r.RejectedCount == 1 && r.AcceptedCount == 1, "duplicate ID rejects only later duplicate record");
        t.Check(HasErrorAtStar(r, 1) && !HasErrorAtStar(r, 0), "duplicate ID flagged on second star index");

        c = MakeValidCatalog();
        c.Stars[1].Id = SourceRecordId{CatalogOrigin::Procedural, c.Stars[0].Id.Value};
        t.Check(CatalogValidator::Validate(c).IsValid(), "same Value with different Origin valid");

        c = MakeValidCatalog();
        c.Stars[0].Id = SourceRecordId{CatalogOrigin::Hyg, 0};
        t.Check(CatalogValidator::Validate(c).IsValid(), "SourceRecordId Value 0 allowed");
        c.Stars[1].Id = SourceRecordId{CatalogOrigin::Hyg, 0};
        t.Check(!CatalogValidator::Validate(c).IsValid(), "duplicate Value 0 same Origin rejected");

        c = MakeValidCatalog();
        c.Stars[0].Id.Origin = static_cast<CatalogOrigin>(99);
        r = CatalogValidator::Validate(c);
        t.Check(!r.IsValid() && HasErrorAtStar(r, 0), "invalid star Id.Origin rejected with StarIndex");

        c = MakeValidCatalog();
        c.Stars[1].Id = c.Stars[0].Id;
        c.Stars[0].Direction = Vector3{0.0F, 0.0F, 0.0F};
        c.Stars[0].Color = Color3{-1.0F, 0.0F, 0.0F};
        c.Stars[0].TemperatureK = 0.0F;
        r = CatalogValidator::Validate(c);
        t.Check(!r.IsValid(), "multi-error catalog rejected");
        t.Check(r.RejectedCount == 2 && r.AcceptedCount == 0, "multi-error stars counted once in RejectedCount");
        t.Check(r.ErrorCount() == 4, "all star errors reported without short-circuiting");
    }

    void TestDirections(TestRunner& t)
    {
        Catalog c = MakeValidCatalog();
        c.Stars[0].Direction = Vector3{0.0F, -1.0F, 0.0F};
        c.Stars[1].Direction = Vector3{0.0F, 0.0F, 1.0F};
        t.Check(CatalogValidator::Validate(c).IsValid(), "unit axis directions valid");

        c.Stars[0].Direction = Vector3{1.00005F, 0.0F, 0.0F};
        t.Check(CatalogValidator::Validate(c).IsValid(), "direction within 1e-4 tolerance valid");

        const Vector3 badDirections[] = {
            Vector3{0.0F, 0.0F, 0.0F},
            Vector3{1.0F, 1.0F, 0.0F},
            Vector3{1.0005F, 0.0F, 0.0F},
            Vector3{0.99F, 0.0F, 0.0F},
            Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F},
            Vector3{0.0F, std::numeric_limits<float>::infinity(), 0.0F},
            Vector3{0.0F, 0.0F, -std::numeric_limits<float>::infinity()}};
        for (const Vector3& dir : badDirections)
        {
            Catalog bad = MakeValidCatalog();
            bad.Stars[0].Direction = dir;
            const ValidationResult r = CatalogValidator::Validate(bad);
            t.Check(!r.IsValid() && HasErrorAtStar(r, 0), "non-unit/non-finite direction rejected");
        }
    }

    void TestColorsAndNumericFields(TestRunner& t)
    {
        Catalog c = MakeValidCatalog();
        c.Stars[0].Color = Color3{0.0F, 0.0F, 0.0F};
        c.Stars[0].ApparentMagnitude = -20.0F;
        c.Stars[1].Color = Color3{1000.0F, 50.0F, 1.5F};
        c.Stars[1].ApparentMagnitude = 50.0F;
        t.Check(CatalogValidator::Validate(c).IsValid(), "HDR >1 and zero colors and unbounded finite magnitude valid");

        const float badFloats[] = {
            -0.01F, -1.0F,
            std::numeric_limits<float>::quiet_NaN(),
            std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity()};
        for (float value : badFloats)
        {
            Catalog colorCat = MakeValidCatalog();
            colorCat.Stars[0].Color = Color3{value, 1.0F, 1.0F};
            t.Check(!CatalogValidator::Validate(colorCat).IsValid(), "invalid R color rejected");
            colorCat.Stars[0].Color = Color3{1.0F, value, 1.0F};
            t.Check(!CatalogValidator::Validate(colorCat).IsValid(), "invalid G color rejected");
            colorCat.Stars[0].Color = Color3{1.0F, 1.0F, value};
            t.Check(!CatalogValidator::Validate(colorCat).IsValid(), "invalid B color rejected");
        }

        for (float value : {std::numeric_limits<float>::quiet_NaN(),
                            std::numeric_limits<float>::infinity(),
                            -std::numeric_limits<float>::infinity()})
        {
            Catalog magCat = MakeValidCatalog();
            magCat.Stars[0].ApparentMagnitude = value;
            t.Check(!CatalogValidator::Validate(magCat).IsValid(), "non-finite magnitude rejected");
        }

        for (float temp : {0.0F, -1.0F, -0.0001F,
                           std::numeric_limits<float>::quiet_NaN(),
                           std::numeric_limits<float>::infinity(),
                           -std::numeric_limits<float>::infinity()})
        {
            Catalog tempCat = MakeValidCatalog();
            tempCat.Stars[0].TemperatureK = temp;
            t.Check(!CatalogValidator::Validate(tempCat).IsValid(), "non-positive/non-finite temperature rejected");
        }
        Catalog tinyTemp = MakeValidCatalog();
        tinyTemp.Stars[0].TemperatureK = 0.001F;
        t.Check(CatalogValidator::Validate(tinyTemp).IsValid(), "small positive temperature valid");

        for (float dist : {-0.001F, -5.0F,
                           std::numeric_limits<float>::quiet_NaN(),
                           std::numeric_limits<float>::infinity(),
                           -std::numeric_limits<float>::infinity()})
        {
            Catalog distCat = MakeValidCatalog();
            distCat.Stars[0].DistancePc = dist;
            t.Check(!CatalogValidator::Validate(distCat).IsValid(), "negative/non-finite DistancePc rejected");
        }
        Catalog zeroDist = MakeValidCatalog();
        zeroDist.Stars[0].DistancePc = 0.0F;
        t.Check(CatalogValidator::Validate(zeroDist).IsValid(), "DistancePc 0 (unknown) valid");
    }

    void TestSpectralValues(TestRunner& t)
    {
        for (int spectral = 0; spectral <= 7; ++spectral)
        {
            Catalog c = MakeValidCatalog();
            c.Stars[0].Spectral = spectral;
            t.Check(CatalogValidator::Validate(c).IsValid(), "spectral 0-7 valid");
        }
        Catalog unknown = MakeValidCatalog();
        unknown.Stars[0].Spectral = 255;
        t.Check(CatalogValidator::Validate(unknown).IsValid(), "spectral 255 valid");

        for (int bad : {-100, -1, 8, 9, 254, 256, 1000})
        {
            Catalog c = MakeValidCatalog();
            c.Stars[0].Spectral = bad;
            t.Check(!CatalogValidator::Validate(c).IsValid(), "out-of-set spectral rejected");
        }
    }

    void TestNonMutation(TestRunner& t)
    {
        Catalog catalog = MakeValidCatalog();
        catalog.Stars[1].Id = catalog.Stars[0].Id;
        catalog.Stars[0].TemperatureK = -5.0F;
        catalog.Metadata.Rotation.X = -10.0F;
        const Catalog snapshot = catalog;
        const ValidationResult result = CatalogValidator::Validate(catalog);
        t.Check(!result.IsValid(), "non-mutation fixture invalid");
        t.Check(catalog == snapshot, "validation leaves catalog unchanged");
    }

    void TestMathTypes(TestRunner& t)
    {
        const Vector3 a{1.0F, 2.0F, 3.0F};
        const Vector3 b{4.0F, 5.0F, 6.0F};
        t.Check(a + b == Vector3{5.0F, 7.0F, 9.0F}, "Vector3 addition");
        t.Check(b - a == Vector3{3.0F, 3.0F, 3.0F}, "Vector3 subtraction");
        t.Check(-a == Vector3{-1.0F, -2.0F, -3.0F}, "Vector3 unary negation");
        t.Check(a * 2.0F == Vector3{2.0F, 4.0F, 6.0F}, "Vector3 scalar multiply");
        t.Check(2.0F * a == Vector3{2.0F, 4.0F, 6.0F}, "Vector3 scalar left multiply");
        t.Check(b / 2.0F == Vector3{2.0F, 2.5F, 3.0F}, "Vector3 scalar divide");
        t.Check(a.Dot(b) == 32.0F, "Vector3 Dot");
        t.Check(std::abs(Vector3{3.0F, 4.0F, 0.0F}.Length() - 5.0F) < 1e-6F, "Vector3 Length");
        Vector3 accum = a;
        accum += b;
        accum -= Vector3{1.0F, 1.0F, 1.0F};
        accum *= 2.0F;
        accum /= 2.0F;
        t.Check(accum == Vector3{4.0F, 6.0F, 8.0F}, "Vector3 compound operators");
        t.Check(a.IsFinite(), "Vector3 IsFinite true");
        t.Check(!Vector3{std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F}.IsFinite(), "Vector3 IsFinite false for NaN");
        t.Check(!Vector3{0.0F, std::numeric_limits<float>::infinity(), 0.0F}.IsFinite(), "Vector3 IsFinite false for inf");

        t.Check(Color3{1.0F, 2.0F, 3.0F}.IsFinite(), "Color3 IsFinite true");
        t.Check(!Color3{0.0F, std::numeric_limits<float>::infinity(), 0.0F}.IsFinite(), "Color3 IsFinite false");
        t.Check(EulerDegrees{0.0F, 180.0F, 360.0F}.IsFinite(), "EulerDegrees IsFinite true");
        t.Check(!EulerDegrees{0.0F, 0.0F, std::numeric_limits<float>::quiet_NaN()}.IsFinite(), "EulerDegrees IsFinite false");

        Mat4 identity{{1.0F, 0.0F, 0.0F, 0.0F,
                       0.0F, 1.0F, 0.0F, 0.0F,
                       0.0F, 0.0F, 1.0F, 0.0F,
                       0.0F, 0.0F, 0.0F, 1.0F}};
        t.Check(TransformPoint(Vector3{1.0F, 2.0F, 3.0F}, identity) == ClipPosition{1.0F, 2.0F, 3.0F, 1.0F}, "TransformPoint identity");

        Mat4 custom{};
        custom[0] = 2.0F; custom[1] = 0.0F; custom[2] = 0.0F; custom[3] = 10.0F;
        custom[4] = 0.0F; custom[5] = 3.0F; custom[6] = 0.0F; custom[7] = 20.0F;
        custom[8] = 0.0F; custom[9] = 0.0F; custom[10] = 4.0F; custom[11] = 30.0F;
        custom[12] = 0.0F; custom[13] = 0.0F; custom[14] = 0.0F; custom[15] = 2.0F;
        const ClipPosition clip = TransformPoint(Vector3{1.0F, 2.0F, 3.0F}, custom);
        t.Check(clip == ClipPosition{12.0F, 26.0F, 42.0F, 2.0F}, "TransformPoint row-major M * {v,1}");
    }
}

int main(int argc, char** argv)
{
    if (argc > 1 && std::string_view(argv[1]) == "--verify-failure-exit")
    {
        TestRunner runner;
        runner.Check(false, "intentional failure-path verification");
        std::cerr << "CatalogTests: FAIL (" << runner.Failures << " failures)\n";
        return 1;
    }

    TestRunner runner;
    runner.RunCase("ValidCatalog", TestValidCatalog);
    runner.RunCase("EmptyCatalog", TestEmptyCatalog);
    runner.RunCase("OriginAndRotationMetadata", TestOriginAndRotationMetadata);
    runner.RunCase("MetadataStringsAndParams", TestMetadataStringsAndParams);
    runner.RunCase("HeroCounts", TestHeroCounts);
    runner.RunCase("DuplicateIdsAndOrigin", TestDuplicateIdsAndOrigin);
    runner.RunCase("Directions", TestDirections);
    runner.RunCase("ColorsAndNumericFields", TestColorsAndNumericFields);
    runner.RunCase("SpectralValues", TestSpectralValues);
    runner.RunCase("NonMutation", TestNonMutation);
    runner.RunCase("MathTypes", TestMathTypes);

    if (runner.Failures != 0)
    {
        std::cerr << "CatalogTests: FAIL (" << runner.Failures << " of " << runner.Checks << " checks failed)\n";
        return 1;
    }

    std::cout << "CatalogTests: PASS (" << runner.CasesPassed << " cases, " << runner.Checks << " checks, 0 failures)\n";
    return 0;
}
