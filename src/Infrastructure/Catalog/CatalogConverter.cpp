#include "CatalogConverter.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace
{
    using StarrySkies::Catalog;
    using StarrySkies::CatalogOrigin;
    using StarrySkies::Color3;
    using StarrySkies::EulerDegrees;
    using StarrySkies::SourceRecordId;
    using StarrySkies::StarRecord;
    using StarrySkies::Vector3;

    CatalogOrigin ToStarryOrigin(TheStars::CatalogOrigin origin) noexcept
    {
        return static_cast<CatalogOrigin>(static_cast<std::uint32_t>(origin));
    }

    TheStars::CatalogOrigin ToTheStarsOrigin(CatalogOrigin origin) noexcept
    {
        return static_cast<TheStars::CatalogOrigin>(static_cast<std::uint32_t>(origin));
    }

    StarRecord ConvertStar(const TheStars::StarRecord& source)
    {
        StarRecord star;
        star.Id = SourceRecordId{ToStarryOrigin(source.Id.Origin), source.Id.Value};
        star.Direction = Vector3{source.Direction.X, source.Direction.Y, source.Direction.Z};
        star.ApparentMagnitude = source.ApparentMagnitude;
        star.Color = Color3{source.Color.R, source.Color.G, source.Color.B};
        star.TemperatureK = source.TemperatureK;
        star.DistancePc = source.DistancePc.value_or(0.0F);
        star.Spectral = static_cast<int>(source.SpectralType);
        star.Hero = source.IsHero();
        return star;
    }

    TheStars::StarRecord ConvertStar(const StarRecord& source)
    {
        TheStars::StarRecord star;
        star.Id = TheStars::SourceRecordId{ToTheStarsOrigin(source.Id.Origin), source.Id.Value};
        star.DistancePc = source.DistancePc == 0.0F
            ? std::nullopt
            : std::optional<float>(source.DistancePc);
        star.SpectralType = static_cast<TheStars::SpectralType>(source.Spectral);
        star.Flags = source.Hero ? TheStars::StarFlags::Hero : TheStars::StarFlags::None;
        star.Direction = TheStars::Vector3{source.Direction.X, source.Direction.Y, source.Direction.Z};
        star.ApparentMagnitude = source.ApparentMagnitude;
        star.Color = TheStars::Color3{source.Color.R, source.Color.G, source.Color.B};
        star.TemperatureK = source.TemperatureK;
        return star;
    }
}

namespace StarrySkies
{
    TheStars::GenerationRecipe ToTheStarsRecipe(const GenerationRecipe& recipe)
    {
        TheStars::GenerationRecipe target{};
        target.SchemaVersion = recipe.SchemaVersion;
        target.AlgorithmVersion = recipe.AlgorithmVersion;
        target.Settings.AlgorithmVersion = recipe.Settings.AlgorithmVersion;
        target.Settings.Seed = recipe.Settings.Seed;
        target.Settings.Count = recipe.Settings.Count;
        target.Settings.MinMagnitude = recipe.Settings.MinMagnitude;
        target.Settings.MaxMagnitude = recipe.Settings.MaxMagnitude;
        target.Settings.HeroCount = recipe.Settings.HeroCount;
        target.Settings.MainSequenceStrength = recipe.Settings.MainSequenceStrength;
        target.Settings.RedGiantFrequency = recipe.Settings.RedGiantFrequency;
        target.Settings.ColorSaturation = recipe.Settings.ColorSaturation;
        target.Settings.MagnitudeBias = recipe.Settings.MagnitudeBias;
        target.Settings.PopulationBias = recipe.Settings.PopulationBias;
        target.Settings.Clustering = recipe.Settings.Clustering;
        target.Settings.DiscFlatness = recipe.Settings.DiscFlatness;
        target.Settings.DiscFalloff = recipe.Settings.DiscFalloff;
        target.Settings.BandBoost = recipe.Settings.BandBoost;
        target.Settings.BandSharpness = recipe.Settings.BandSharpness;
        target.Settings.BulgeIntensity = recipe.Settings.BulgeIntensity;
        target.Settings.BulgeWidth = recipe.Settings.BulgeWidth;
        target.Settings.BulgeHeight = recipe.Settings.BulgeHeight;
        target.Settings.BulgeSoftness = recipe.Settings.BulgeSoftness;
        target.Settings.BulgeNoiseScale = recipe.Settings.BulgeNoiseScale;
        target.Settings.BulgeNoiseStrength = recipe.Settings.BulgeNoiseStrength;
        return target;
    }

    Catalog ConvertCatalog(const TheStars::Catalog& source, const std::filesystem::path& canonicalPath)
    {
        Catalog catalog;
        catalog.Id = StarrySkies::CatalogId{};
        catalog.Metadata.DisplayName = source.Metadata().DisplayName;
        catalog.Metadata.Origin = ToStarryOrigin(source.Metadata().Origin);
        catalog.Metadata.ReadOnly = source.Metadata().ReadOnly;
        catalog.Metadata.HasCustomName = source.Metadata().HasCustomName;
        catalog.Metadata.HeroCount = source.Metadata().HeroCount;
        catalog.Metadata.GenerationSeed = source.Metadata().GenerationSeed;
        catalog.Metadata.GenerationParams = source.Metadata().GenerationParams;
        catalog.Metadata.Rotation = EulerDegrees{
            source.Metadata().Rotation.X,
            source.Metadata().Rotation.Y,
            source.Metadata().Rotation.Z};
        catalog.Metadata.CreatedUtc = source.Metadata().CreatedUtc;
        catalog.Metadata.SourceName = source.Metadata().SourceName;
        catalog.Metadata.SourceVersion = source.Metadata().SourceVersion;
        catalog.Metadata.DataLicense = source.Metadata().DataLicense;

        const auto& sourceStars = source.Stars();
        catalog.Stars.reserve(sourceStars.size());
        for (const auto& star : sourceStars)
        {
            catalog.Stars.push_back(ConvertStar(star));
        }
        catalog.SourcePath = canonicalPath;
        return catalog;
    }

    TheStars::Catalog ConvertCatalog(const Catalog& source)
    {
        TheStars::CatalogMetadata metadata;
        metadata.DisplayName = source.Metadata.DisplayName;
        metadata.Origin = ToTheStarsOrigin(source.Metadata.Origin);
        metadata.ReadOnly = source.Metadata.ReadOnly;
        metadata.HeroCount = source.Metadata.HeroCount;
        metadata.Rotation = TheStars::EulerDegrees{
            source.Metadata.Rotation.X,
            source.Metadata.Rotation.Y,
            source.Metadata.Rotation.Z};
        metadata.CreatedUtc = source.Metadata.CreatedUtc;
        metadata.SourceName = source.Metadata.SourceName;
        metadata.SourceVersion = source.Metadata.SourceVersion;
        metadata.DataLicense = source.Metadata.DataLicense;
        metadata.GenerationSeed = source.Metadata.GenerationSeed;
        metadata.GenerationParams = source.Metadata.GenerationParams;
        metadata.HasCustomName = source.Metadata.HasCustomName;

        std::vector<TheStars::StarRecord> stars;
        stars.reserve(source.Stars.size());
        for (const auto& star : source.Stars)
        {
            stars.push_back(ConvertStar(star));
        }

        return TheStars::Catalog(TheStars::CatalogId{}, std::move(metadata), std::move(stars), std::nullopt);
    }
}
