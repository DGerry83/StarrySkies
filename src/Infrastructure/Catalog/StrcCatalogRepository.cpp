#include "StrcCatalogRepository.h"

#include "Core/Catalog/CatalogValidator.h"
#include "StrcConstants.h"
#include "StrcReader.h"
#include "StrcWriter.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <fstream>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace
{
    using StarrySkies::Catalog;
    using StarrySkies::CatalogMetadata;
    using StarrySkies::CatalogOrigin;
    using StarrySkies::Color3;
    using StarrySkies::Error;
    using StarrySkies::ErrorCode;
    using StarrySkies::EulerDegrees;
    using StarrySkies::Result;
    using StarrySkies::SourceRecordId;
    using StarrySkies::StarRecord;
    using StarrySkies::Vector3;

    Error MakeError(
        ErrorCode code,
        const std::string& message,
        const std::filesystem::path& path,
        std::optional<std::string> field = std::nullopt)
    {
        Error error;
        error.Code = code;
        error.Message = message;
        error.Path = path;
        error.Field = std::move(field);
        return error;
    }

    Error MapCodecError(const TheStars::Error& source, const std::filesystem::path& fallbackPath)
    {
        Error error;
        error.Code = ErrorCode::InvalidArgument;
        error.Message = source.Message;
        error.Path = source.Path.has_value() ? source.Path : std::optional<std::filesystem::path>(fallbackPath);
        error.Field = source.Field;
        if (source.SourceLine.has_value())
        {
            error.SourceLine = static_cast<std::size_t>(*source.SourceLine);
        }
        error.PlatformCode = source.PlatformCode;
        return error;
    }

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

    std::optional<std::uint16_t> ReadStrcHeaderFlags(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            return std::nullopt;
        }

        std::array<std::byte, 8> header{};
        stream.read(reinterpret_cast<char*>(header.data()), static_cast<std::streamsize>(header.size()));
        if (stream.gcount() != static_cast<std::streamsize>(header.size()))
        {
            return std::nullopt;
        }

        if (TheStars::Strc::detail::ReadU32(header, TheStars::Strc::MagicOffset) != TheStars::Strc::Magic)
        {
            return std::nullopt;
        }
        return TheStars::Strc::detail::ReadU16(header, TheStars::Strc::HeaderFlagsOffset);
    }

    bool HasReadOnlyHeaderFlag(const std::filesystem::path& path)
    {
        const auto flags = ReadStrcHeaderFlags(path);
        return flags.has_value() && (*flags & TheStars::Strc::HeaderFlagReadOnly) != 0u;
    }

    bool HasBinExtension(const std::filesystem::path& path)
    {
        std::wstring extension = path.extension().wstring();
        std::transform(
            extension.begin(),
            extension.end(),
            extension.begin(),
            [](wchar_t ch)
            {
                return static_cast<wchar_t>(std::towlower(ch));
            });
        return extension == L".bin";
    }
}

namespace StarrySkies
{
    StrcCatalogRepository::StrcCatalogRepository(IFileSystem& fileSystem, IAtomicFileWriter& writer) noexcept
        : fileSystem_(&fileSystem)
        , writer_(&writer)
    {
    }

    Result<Catalog> StrcCatalogRepository::Load(const std::filesystem::path& path) const
    {
        auto locationResult = fileSystem_->Canonical(path);
        if (!locationResult.HasValue())
        {
            return Result<Catalog>::Failure(locationResult.Error());
        }
        const std::filesystem::path canonicalPath = locationResult.Value().Path;

        if (fileSystem_->IsDirectory(canonicalPath))
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::Unknown, "Cannot read STRC catalog from a directory path.", canonicalPath));
        }
        if (!fileSystem_->Exists(canonicalPath))
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::NotFound, "Catalog file does not exist.", canonicalPath));
        }

        std::ifstream stream(canonicalPath, std::ios::binary | std::ios::ate);
        if (!stream)
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::Unknown, "Failed to open catalog file for reading.", canonicalPath));
        }
        const std::streamoff length = static_cast<std::streamoff>(stream.tellg());
        if (length < 0)
        {
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::Unknown, "Failed to determine catalog file size.", canonicalPath));
        }

        std::vector<std::byte> bytes(static_cast<std::size_t>(length));
        stream.seekg(0, std::ios::beg);
        if (!bytes.empty())
        {
            stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (stream.gcount() != static_cast<std::streamsize>(bytes.size()))
            {
                return Result<Catalog>::Failure(MakeError(
                    ErrorCode::Unknown, "Failed to read full catalog file contents.", canonicalPath));
            }
        }

        auto decoded = TheStars::StrcReader::Decode(std::span<const std::byte>(bytes), canonicalPath);
        if (!decoded.HasValue())
        {
            return Result<Catalog>::Failure(MapCodecError(decoded.Error(), canonicalPath));
        }

        Catalog catalog = ConvertCatalog(decoded.Value(), canonicalPath);
        const ValidationResult validation = CatalogValidator::Validate(catalog);
        if (!validation.IsValid())
        {
            const ValidationError& first = validation.Errors.front();
            return Result<Catalog>::Failure(MakeError(
                ErrorCode::InvalidArgument, first.Message, canonicalPath, first.Field));
        }

        return Result<Catalog>::Success(std::move(catalog));
    }

    Result<SaveReceipt> StrcCatalogRepository::Save(
        const std::filesystem::path& path,
        const Catalog& catalog,
        bool overwrite) const
    {
        auto locationResult = fileSystem_->Canonical(path);
        if (!locationResult.HasValue())
        {
            return Result<SaveReceipt>::Failure(locationResult.Error());
        }
        const std::filesystem::path targetPath = locationResult.Value().Path;

        const ValidationResult validation = CatalogValidator::Validate(catalog);
        if (!validation.IsValid())
        {
            const ValidationError& first = validation.Errors.front();
            return Result<SaveReceipt>::Failure(MakeError(
                ErrorCode::InvalidArgument, first.Message, targetPath, first.Field));
        }

        if (overwrite && fileSystem_->Exists(targetPath) && !fileSystem_->IsDirectory(targetPath) &&
            HasReadOnlyHeaderFlag(targetPath))
        {
            return Result<SaveReceipt>::Failure(MakeError(
                ErrorCode::PermissionDenied,
                "Target catalog is protected by its STRC ReadOnly flag.",
                targetPath,
                "header.flags"));
        }

        auto encoded = TheStars::StrcWriter::Encode(ConvertCatalog(catalog));
        if (!encoded.HasValue())
        {
            return Result<SaveReceipt>::Failure(MapCodecError(encoded.Error(), targetPath));
        }

        const std::vector<std::byte>& bytes = encoded.Value();
        return writer_->WriteAtomic(targetPath, std::span<const std::byte>(bytes), overwrite);
    }

    Result<CatalogSummaryList> StrcCatalogRepository::Enumerate(const std::filesystem::path& directory) const
    {
        auto locationResult = fileSystem_->Canonical(directory);
        if (!locationResult.HasValue())
        {
            return Result<CatalogSummaryList>::Failure(locationResult.Error());
        }
        const std::filesystem::path canonicalPath = locationResult.Value().Path;

        if (!fileSystem_->IsDirectory(canonicalPath))
        {
            const ErrorCode code = fileSystem_->Exists(canonicalPath)
                ? ErrorCode::NotDirectory
                : ErrorCode::NotFound;
            return Result<CatalogSummaryList>::Failure(MakeError(
                code, "Catalog enumeration target is not an existing directory.", canonicalPath));
        }

        std::error_code ec;
        std::vector<std::filesystem::path> candidates;
        std::filesystem::directory_iterator it(canonicalPath, ec);
        const std::filesystem::directory_iterator end;
        while (!ec && it != end)
        {
            std::error_code entryEc;
            if (it->is_regular_file(entryEc) && !entryEc && HasBinExtension(it->path()))
            {
                candidates.push_back(it->path());
            }
            it.increment(ec);
        }
        if (ec)
        {
            return Result<CatalogSummaryList>::Failure(MakeError(
                ErrorCode::Unknown, "Failed to enumerate catalog directory.", canonicalPath));
        }

        std::sort(
            candidates.begin(),
            candidates.end(),
            [](const std::filesystem::path& lhs, const std::filesystem::path& rhs)
            {
                return lhs.native() < rhs.native();
            });

        CatalogSummaryList entries;
        for (const auto& candidate : candidates)
        {
            auto loaded = Load(candidate);
            if (loaded.HasValue())
            {
                entries.push_back(CatalogMetadataEntry{
                    loaded.Value().SourcePath,
                    loaded.Value().Metadata});
            }
        }

        return Result<CatalogSummaryList>::Success(std::move(entries));
    }

    Result<Unit> StrcCatalogRepository::Delete(const std::filesystem::path& path)
    {
        auto locationResult = fileSystem_->Canonical(path);
        if (!locationResult.HasValue())
        {
            return Result<Unit>::Failure(locationResult.Error());
        }
        const std::filesystem::path canonicalPath = locationResult.Value().Path;

        if (fileSystem_->Exists(canonicalPath) && !fileSystem_->IsDirectory(canonicalPath) &&
            HasReadOnlyHeaderFlag(canonicalPath))
        {
            return Result<Unit>::Failure(MakeError(
                ErrorCode::PermissionDenied,
                "Cannot delete a catalog protected by its STRC ReadOnly flag.",
                canonicalPath,
                "header.flags"));
        }

        return fileSystem_->DeleteFile(canonicalPath);
    }
}
