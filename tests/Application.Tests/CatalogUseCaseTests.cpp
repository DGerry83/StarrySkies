#include "Application/Catalog/CatalogLoader.h"
#include "Application/Catalog/CatalogSaver.h"
#include "Application/Catalog/ICatalogRepository.h"
#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Core/Catalog/Catalog.h"
#include "Core/Catalog/CatalogMetadata.h"
#include "Core/Catalog/CatalogValidator.h"
#include "Core/Catalog/StarRecord.h"
#include "Core/State/CatalogState.h"
#include "Infrastructure/Catalog/StrcCatalogRepository.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef DeleteFile
#undef DeleteFile
#endif

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(_MSVC_LANG >= 202302L, "CatalogUseCaseTests require C++23 or later");

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_same_v<decltype(&CatalogLoader::Load),
        CatalogLoadState (CatalogLoader::*)(const std::filesystem::path&)>);
    static_assert(std::is_same_v<decltype(&CatalogSaver::Save),
        Result<SaveReceipt> (CatalogSaver::*)(const std::filesystem::path&, const Catalog&, bool) const>);
    static_assert(std::is_same_v<decltype(CatalogLoadState{}.Status), CatalogState>);
    static_assert(std::is_same_v<decltype(CatalogLoadState{}.ActiveCatalog), std::optional<Catalog>>);
    static_assert(std::is_same_v<decltype(CatalogLoadState{}.PreviousCatalog), std::optional<Catalog>>);
    static_assert(std::is_same_v<decltype(CatalogLoadState{}.Error), std::optional<Error>>);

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

    struct TempTree
    {
        std::filesystem::path Path;

        TempTree()
        {
            static unsigned long long sequence = 0;
            const auto id = static_cast<unsigned long long>(::GetCurrentProcessId()) * 100000ULL +
                (++sequence % 100000ULL) + static_cast<unsigned long long>(
                    std::chrono::steady_clock::now().time_since_epoch().count() % 9973);
            Path = std::filesystem::temp_directory_path() / ("StarrySkiesC12_" + std::to_string(id));
            std::filesystem::create_directories(Path);
        }

        ~TempTree()
        {
            std::error_code ec;
            std::filesystem::remove_all(Path, ec);
        }

        TempTree(const TempTree&) = delete;
        TempTree& operator=(const TempTree&) = delete;
    };

    std::filesystem::path SourceRoot()
    {
#ifdef STARRYSKIES_SOURCE_DIR
        return std::filesystem::path(STARRYSKIES_SOURCE_DIR);
#else
        return std::filesystem::path(".");
#endif
    }

    std::vector<std::byte> ReadAllBytes(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary | std::ios::ate);
        if (!stream)
        {
            return {};
        }
        const std::streamoff size = static_cast<std::streamoff>(stream.tellg());
        if (size < 0)
        {
            return {};
        }
        std::vector<std::byte> bytes(static_cast<std::size_t>(size));
        stream.seekg(0, std::ios::beg);
        if (!bytes.empty())
        {
            stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            if (stream.gcount() != static_cast<std::streamsize>(bytes.size()))
            {
                return {};
            }
        }
        return bytes;
    }

    bool WriteRawBytes(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
    {
        std::ofstream stream(path, std::ios::binary | std::ios::trunc);
        if (!stream)
        {
            return false;
        }
        if (!bytes.empty())
        {
            stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }
        stream.flush();
        return stream.good();
    }

    std::size_t TempFileCount(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        {
            if (it->path().extension() == L".tmp")
            {
                ++count;
            }
        }
        return count;
    }

    std::size_t LeftoverC12TempDirectories()
    {
        std::size_t count = 0;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(std::filesystem::temp_directory_path(), ec), end;
            !ec && it != end;
            it.increment(ec))
        {
            if (it->path().filename().wstring().rfind(L"StarrySkiesC12_", 0) == 0)
            {
                ++count;
            }
        }
        return count;
    }

    bool IsNonzero(const CatalogId& id)
    {
        return id.High != 0 || id.Low != 0;
    }

    std::size_t CountHeroes(const Catalog& catalog)
    {
        std::size_t count = 0;
        for (const StarRecord& star : catalog.Stars)
        {
            if (star.Hero)
            {
                ++count;
            }
        }
        return count;
    }

    bool PersistedCatalogEquals(const Catalog& lhs, const Catalog& rhs)
    {
        const CatalogMetadata& a = lhs.Metadata;
        const CatalogMetadata& b = rhs.Metadata;
        return a.DisplayName == b.DisplayName &&
            a.Origin == b.Origin &&
            a.ReadOnly == b.ReadOnly &&
            a.HasCustomName == b.HasCustomName &&
            a.HeroCount == b.HeroCount &&
            a.GenerationSeed == b.GenerationSeed &&
            a.GenerationParams == b.GenerationParams &&
            a.Rotation == b.Rotation &&
            a.CreatedUtc == b.CreatedUtc &&
            lhs.Stars == rhs.Stars;
    }

    Catalog MakeSampleCatalog(CatalogOrigin origin = CatalogOrigin::Procedural)
    {
        Catalog catalog;
        catalog.Id = CatalogId{};
        catalog.Metadata.DisplayName = "Sample Sky";
        catalog.Metadata.Origin = origin;
        catalog.Metadata.ReadOnly = false;
        catalog.Metadata.HasCustomName = true;
        catalog.Metadata.HeroCount = 1;
        catalog.Metadata.GenerationSeed = 4242;
        catalog.Metadata.GenerationParams = {-2.0F, 12.0F, 0.3F, 0.4F, -0.2F, 0.9F, 0.1F, 0.8F};
        catalog.Metadata.Rotation = EulerDegrees{15.0F, 45.0F, 90.0F};
        catalog.Metadata.CreatedUtc = "2026-12-24T02:00:00Z";
        catalog.Metadata.SourceName = "Session Source";
        catalog.Metadata.SourceVersion = "v1";
        catalog.Metadata.DataLicense = "CC BY-SA 4.0";

        StarRecord s0;
        s0.Id = SourceRecordId{origin, 1001};
        s0.DistancePc = 12.5F;
        s0.Spectral = 4;
        s0.Hero = true;
        s0.Direction = Vector3{1.0F, 0.0F, 0.0F};
        s0.ApparentMagnitude = 0.5F;
        s0.Color = Color3{1.0F, 0.9F, 0.8F};
        s0.TemperatureK = 5800.0F;

        StarRecord s1;
        s1.Id = SourceRecordId{origin, 1002};
        s1.DistancePc = 0.0F;
        s1.Spectral = 5;
        s1.Hero = false;
        s1.Direction = Vector3{0.0F, 1.0F, 0.0F};
        s1.ApparentMagnitude = 3.25F;
        s1.Color = Color3{1.0F, 0.6F, 0.3F};
        s1.TemperatureK = 4100.0F;

        StarRecord s2;
        s2.Id = SourceRecordId{origin, 1003};
        s2.DistancePc = 42.0F;
        s2.Spectral = 255;
        s2.Hero = false;
        s2.Direction = Vector3{0.0F, 0.0F, 1.0F};
        s2.ApparentMagnitude = -1.0F;
        s2.Color = Color3{0.7F, 0.8F, 1.25F};
        s2.TemperatureK = 9000.0F;

        catalog.Stars = {s0, s1, s2};
        return catalog;
    }

    struct Environment
    {
        TempTree Tree;
        std::filesystem::path UserDir;
        std::filesystem::path UserRoDir;
        std::filesystem::path SettingsDir;
        std::filesystem::path LogDir;
        std::filesystem::path OutsideDir;
        std::filesystem::path BuiltInDir;
        std::filesystem::path RealSkyPath;
        std::vector<ApprovedRoot> Roots;
        WindowsFileSystem FileSystem;
        AtomicFileWriter Writer;
        StrcCatalogRepository Repo;
        CatalogSaver Saver;

        Environment()
            : UserDir(Tree.Path / "user")
            , UserRoDir(Tree.Path / "user_ro")
            , SettingsDir(Tree.Path / "settings")
            , LogDir(Tree.Path / "log")
            , OutsideDir(Tree.Path / "outside")
            , BuiltInDir(std::filesystem::canonical(SourceRoot() / "assets" / "catalogs"))
            , RealSkyPath(BuiltInDir / "RealSky.bin")
            , Roots{
                ApprovedRoot{UserDir, FileRootKind::UserCatalog, false},
                ApprovedRoot{UserRoDir, FileRootKind::UserCatalog, true},
                ApprovedRoot{SettingsDir, FileRootKind::Settings, false},
                ApprovedRoot{LogDir, FileRootKind::Log, false},
                ApprovedRoot{BuiltInDir, FileRootKind::BuiltIn, true}}
            , FileSystem(Roots)
            , Writer(Roots)
            , Repo(FileSystem, Writer)
            , Saver(Repo, FileSystem, Roots)
        {
            std::filesystem::create_directories(UserDir);
            std::filesystem::create_directories(UserRoDir);
            std::filesystem::create_directories(SettingsDir);
            std::filesystem::create_directories(LogDir);
            std::filesystem::create_directories(OutsideDir);
        }
    };

    class StubCatalogRepository final : public ICatalogRepository
    {
    public:
        explicit StubCatalogRepository(Result<Catalog> loadResult)
            : loadResult_(std::move(loadResult))
        {
        }

        void SetLoadResult(Result<Catalog> result)
        {
            loadResult_ = std::move(result);
        }

        Result<Catalog> Load(const std::filesystem::path&) const override
        {
            ++LoadCalls;
            return loadResult_;
        }

        Result<SaveReceipt> Save(
            const std::filesystem::path& path,
            const Catalog&,
            bool overwrite) const override
        {
            ++SaveCalls;
            LastSavePath = path;
            LastOverwrite = overwrite;
            if (NextSaveError.has_value())
            {
                return Result<SaveReceipt>::Failure(*NextSaveError);
            }
            SaveReceipt receipt;
            receipt.Path = path;
            receipt.BytesWritten = 256;
            receipt.Overwritten = overwrite;
            return Result<SaveReceipt>::Success(receipt);
        }

        Result<CatalogSummaryList> Enumerate(const std::filesystem::path&) const override
        {
            return Result<CatalogSummaryList>::Success(CatalogSummaryList{});
        }

        Result<Unit> Delete(const std::filesystem::path&) override
        {
            return Result<Unit>::Success(Unit{});
        }

        mutable int LoadCalls{0};
        mutable int SaveCalls{0};
        mutable std::filesystem::path LastSavePath;
        mutable bool LastOverwrite{false};
        std::optional<Error> NextSaveError;

    private:
        Result<Catalog> loadResult_;
    };

    struct FaultState
    {
        bool FailCreate{false};
        bool FailWrite{false};
        bool FailFlush{false};
        bool FailClose{false};
        bool FailMove{false};
    };

    FaultState g_faults;

    void ResetFaults()
    {
        g_faults = FaultState{};
    }

    HANDLE WINAPI FaultCreateFileW(
        LPCWSTR name,
        DWORD access,
        DWORD share,
        LPSECURITY_ATTRIBUTES security,
        DWORD disposition,
        DWORD flags,
        HANDLE templateFile)
    {
        if (g_faults.FailCreate && disposition == CREATE_NEW)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(name, access, share, security, disposition, flags, templateFile);
    }

    BOOL WINAPI FaultWriteFile(
        HANDLE file,
        LPCVOID buffer,
        DWORD toWrite,
        LPDWORD written,
        LPOVERLAPPED overlapped)
    {
        if (g_faults.FailWrite)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::WriteFile(file, buffer, toWrite, written, overlapped);
    }

    BOOL WINAPI FaultFlushFileBuffers(HANDLE file)
    {
        if (g_faults.FailFlush)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::FlushFileBuffers(file);
    }

    BOOL WINAPI FaultCloseHandle(HANDLE file)
    {
        if (g_faults.FailClose)
        {
            ::CloseHandle(file);
            ::SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        return ::CloseHandle(file);
    }

    BOOL WINAPI FaultMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
    {
        if (g_faults.FailMove)
        {
            ::SetLastError(ERROR_SHARING_VIOLATION);
            return FALSE;
        }
        return ::MoveFileExW(from, to, flags);
    }

    AtomicFileOps FaultyOps()
    {
        AtomicFileOps ops;
        ops.CreateFileW = &FaultCreateFileW;
        ops.WriteFile = &FaultWriteFile;
        ops.FlushFileBuffers = &FaultFlushFileBuffers;
        ops.CloseHandle = &FaultCloseHandle;
        ops.MoveFileExW = &FaultMoveFileExW;
        return ops;
    }

    void CaseInterfaceAndInitialState()
    {
        CatalogLoadState initial;
        Expect(initial.Status == CatalogState::Loading, "Default CatalogLoadState Status is Loading");
        Expect(!initial.ActiveCatalog.has_value(), "Default ActiveCatalog is empty");
        Expect(!initial.PreviousCatalog.has_value(), "Default PreviousCatalog is empty");
        Expect(!initial.Error.has_value(), "Default Error is empty");
        Expect(initial == CatalogLoadState{}, "CatalogLoadState default value equality");
        Expect(CanTransition(initial.Status, CatalogState::Ready) && CanTransition(initial.Status, CatalogState::Failed),
            "Initial Loading state has legal Ready/Failed transitions");
        Expect(RetainsPreviousReadyCatalog(CatalogState::Failed) && !RetainsPreviousReadyCatalog(CatalogState::Ready),
            "Core RetainsPreviousReadyCatalog contract preserved");
        Expect(ShouldUseVanillaFallback(CatalogState::Failed, false), "Failed without previous ready uses vanilla fallback");
        Expect(!ShouldUseVanillaFallback(CatalogState::Failed, true), "Failed with previous ready retains catalog instead of fallback");
    }

    void CaseRealSkyLoadAndRepeatIdentity()
    {
        Environment env;
        CatalogLoader loader(env.Repo);
        Expect(std::filesystem::exists(env.RealSkyPath), "RealSky asset exists at expected path");

        const CatalogLoadState first = loader.Load(env.RealSkyPath);
        Expect(first.Status == CatalogState::Ready && !first.Error.has_value(), "RealSky loads to Ready with no error");
        Expect(first.ActiveCatalog.has_value(), "First RealSky load publishes ActiveCatalog");
        Expect(!first.PreviousCatalog.has_value(), "First RealSky load has empty PreviousCatalog");
        if (!first.ActiveCatalog.has_value())
        {
            return;
        }
        Expect(first.ActiveCatalog->Stars.size() == 109400u, "RealSky loader ActiveCatalog has 109400 stars");
        Expect(first.ActiveCatalog->Metadata.HeroCount == 492u, "RealSky loader HeroCount is 492");
        Expect(CountHeroes(*first.ActiveCatalog) == 492u, "RealSky loader counts 492 hero flags");
        Expect(IsNonzero(first.ActiveCatalog->Id), "First published runtime CatalogId is nonzero");
        Expect(!ShouldUseVanillaFallback(first.Status, first.ActiveCatalog.has_value()), "Ready catalog does not use vanilla fallback");

        auto rawRepoLoad = env.Repo.Load(env.RealSkyPath);
        Expect(rawRepoLoad.HasValue() && rawRepoLoad.Value().Id == CatalogId{},
            "C09 repository itself leaves persisted runtime CatalogId as {0,0}");

        const CatalogLoadState second = loader.Load(env.RealSkyPath);
        Expect(second.Status == CatalogState::Ready && !second.Error.has_value(), "Repeat RealSky load succeeds");
        Expect(second.ActiveCatalog.has_value() && IsNonzero(second.ActiveCatalog->Id), "Repeat load runtime ID is nonzero");
        if (second.ActiveCatalog.has_value())
        {
            Expect(second.ActiveCatalog->Id != first.ActiveCatalog->Id, "Repeat loads get distinct runtime CatalogIds");
            Expect(second.ActiveCatalog->Stars.size() == 109400u, "Repeat RealSky load retains 109400 stars");
            Expect(second.PreviousCatalog.has_value() && second.PreviousCatalog.value() == *first.ActiveCatalog,
                "Repeat load PreviousCatalog equals prior published ActiveCatalog");
        }

        CatalogLoader independentLoader(env.Repo);
        const CatalogLoadState independent = independentLoader.Load(env.RealSkyPath);
        Expect(independent.Status == CatalogState::Ready && independent.ActiveCatalog.has_value() &&
            IsNonzero(independent.ActiveCatalog->Id), "Independent loader instance generates nonzero runtime ID");
        Expect(independent.PreviousCatalog.has_value() == false, "Independent loader keeps its own previous state");
    }

    void CaseLoadFailureRetentionAndFallback()
    {
        Environment env;
        CatalogLoader loader(env.Repo);

        const CatalogLoadState failedFirst = loader.Load(env.UserDir / "missing_initial.bin");
        Expect(failedFirst.Status == CatalogState::Failed && failedFirst.Error.has_value(),
            "Missing initial load returns Failed with structured Error");
        Expect(!failedFirst.ActiveCatalog.has_value() && !failedFirst.PreviousCatalog.has_value(),
            "Failed initial load has no Active/Previous catalogs");
        Expect(ShouldUseVanillaFallback(failedFirst.Status, failedFirst.ActiveCatalog.has_value()),
            "Initial failed load triggers vanilla fallback rule");
        if (failedFirst.Error.has_value())
        {
            Expect(failedFirst.Error->Code == ErrorCode::NotFound, "Missing initial load ErrorCode is NotFound");
            Expect(failedFirst.Error->Path.has_value(), "Missing initial load Error carries Path");
            Expect(!failedFirst.Error->Message.empty(), "Missing initial load Error carries Message");
        }

        const CatalogLoadState good = loader.Load(env.RealSkyPath);
        Expect(good.Status == CatalogState::Ready && good.ActiveCatalog.has_value(), "Recovery load after initial failure reaches Ready");

        const CatalogLoadState failedAfterGood = loader.Load(env.UserDir / "missing_after_success.bin");
        Expect(failedAfterGood.Status == CatalogState::Failed && failedAfterGood.Error.has_value(),
            "Load failure after success returns Failed and Error");
        Expect(failedAfterGood.ActiveCatalog.has_value() && failedAfterGood.ActiveCatalog.value() == *good.ActiveCatalog,
            "Failed load retains exact previous ActiveCatalog");
        Expect(failedAfterGood.PreviousCatalog.has_value() == good.PreviousCatalog.has_value() &&
            failedAfterGood.PreviousCatalog == good.PreviousCatalog, "Failed load keeps PreviousCatalog unchanged");
        Expect(!ShouldUseVanillaFallback(failedAfterGood.Status, failedAfterGood.ActiveCatalog.has_value()),
            "Failure after success does not trigger vanilla fallback");

        const std::filesystem::path corruptPath = env.UserDir / "corrupt.bin";
        const std::vector<std::byte> corruptBytes(512, std::byte{0xAB});
        Expect(WriteRawBytes(corruptPath, corruptBytes), "Corrupt STRC fixture written to user root");
        const CatalogLoadState failedCorrupt = loader.Load(corruptPath);
        Expect(failedCorrupt.Status == CatalogState::Failed && failedCorrupt.Error.has_value(),
            "Corrupt STRC load returns Failed with Error");
        if (failedCorrupt.Error.has_value())
        {
            Expect(failedCorrupt.Error->Code == ErrorCode::InvalidArgument, "Corrupt STRC load maps to InvalidArgument");
            Expect(failedCorrupt.Error->Path.has_value() && !failedCorrupt.Error->Message.empty(),
                "Corrupt STRC load Error has Path and Message");
        }
        Expect(failedCorrupt.ActiveCatalog.has_value() && failedCorrupt.ActiveCatalog.value() == *good.ActiveCatalog,
            "Corrupt STRC failure retains previous ready catalog");
        Expect(ReadAllBytes(corruptPath) == corruptBytes, "Failed corrupt load leaves source file bytes unchanged");

        const CatalogLoadState failedOutside = loader.Load(env.OutsideDir / "outside.bin");
        Expect(failedOutside.Status == CatalogState::Failed && failedOutside.Error.has_value() &&
            failedOutside.Error->Code == ErrorCode::OutsideRoot, "Outside-root load fails with OutsideRoot and keeps previous data");
        Expect(failedOutside.ActiveCatalog.has_value() && failedOutside.ActiveCatalog.value() == *good.ActiveCatalog,
            "Outside-root failure retains previous ready catalog");

        const CatalogLoadState recovered = loader.Load(env.RealSkyPath);
        Expect(recovered.Status == CatalogState::Ready && recovered.ActiveCatalog.has_value() && !recovered.Error.has_value(),
            "Subsequent valid load recovers from Failed to Ready");
        if (recovered.ActiveCatalog.has_value())
        {
            Expect(recovered.ActiveCatalog->Id != good.ActiveCatalog->Id, "Recovery load assigns fresh runtime ID");
            Expect(recovered.PreviousCatalog.has_value() && recovered.PreviousCatalog.value() == *good.ActiveCatalog,
                "Recovery load records prior ready catalog in PreviousCatalog");
        }
    }

    void CaseLoaderRevalidationWithRepositoryDouble()
    {
        Environment env;
        Catalog catalog = MakeSampleCatalog();
        catalog.Id = CatalogId{0, 999};
        StubCatalogRepository stub(Result<Catalog>::Success(catalog));
        CatalogLoader loader(stub);

        const CatalogLoadState first = loader.Load(env.UserDir / "double_a.bin");
        Expect(first.Status == CatalogState::Ready && first.ActiveCatalog.has_value(), "Double valid catalog publishes");
        if (!first.ActiveCatalog.has_value())
        {
            return;
        }
        const std::uint64_t firstSequence = first.ActiveCatalog->Id.Low;
        Expect(IsNonzero(first.ActiveCatalog->Id) && firstSequence == 1, "Loader overrides stub CatalogId with fresh sequence ID");

        Catalog badRotation = catalog;
        badRotation.Metadata.Rotation.X = 450.0F;
        stub.SetLoadResult(Result<Catalog>::Success(badRotation));
        const CatalogLoadState badRotState = loader.Load(env.UserDir / "double_bad_rot.bin");
        Expect(badRotState.Status == CatalogState::Failed && badRotState.Error.has_value(),
            "Loader revalidation catches out-of-range rotation from repository double");
        if (badRotState.Error.has_value())
        {
            Expect(badRotState.Error->Code == ErrorCode::InvalidArgument, "Revalidation failure maps to InvalidArgument");
            Expect(badRotState.Error->Field.has_value() && badRotState.Error->Field.value() == "metadata.rotationX",
                "Revalidation failure reports offending Field");
            Expect(badRotState.Error->Path.has_value() && !badRotState.Error->Message.empty(),
                "Revalidation failure carries Path and Message");
        }
        Expect(badRotState.ActiveCatalog.has_value() && badRotState.ActiveCatalog.value() == *first.ActiveCatalog,
            "Revalidation failure retains previous published catalog");

        Catalog duplicateIds = catalog;
        duplicateIds.Stars[1].Id = duplicateIds.Stars[0].Id;
        stub.SetLoadResult(Result<Catalog>::Success(duplicateIds));
        const CatalogLoadState dupState = loader.Load(env.UserDir / "double_dup.bin");
        Expect(dupState.Status == CatalogState::Failed && dupState.Error.has_value() &&
            dupState.Error->Field.has_value(), "Loader revalidation rejects duplicate star IDs with Field");
        Expect(dupState.ActiveCatalog.has_value() && dupState.ActiveCatalog.value() == *first.ActiveCatalog,
            "Duplicate-ID failure leaves ActiveCatalog unchanged");

        Error injectedError;
        injectedError.Code = ErrorCode::Unknown;
        injectedError.Message = "injected repository load failure";
        stub.SetLoadResult(Result<Catalog>::Failure(injectedError));
        const CatalogLoadState repoFail = loader.Load(env.UserDir / "double_repo_fail.bin");
        Expect(repoFail.Status == CatalogState::Failed && repoFail.Error.has_value(),
            "Injected repository error propagates as Failed state");
        if (repoFail.Error.has_value())
        {
            Expect(repoFail.Error->Code == ErrorCode::Unknown &&
                repoFail.Error->Message == "injected repository load failure", "Repository Error code/message preserved");
            Expect(repoFail.Error->Path.has_value() && repoFail.Error->Path.value() == env.UserDir / "double_repo_fail.bin",
                "Loader fills missing repository Error.Path with requested path");
        }
        Expect(repoFail.ActiveCatalog.has_value() && repoFail.ActiveCatalog.value() == *first.ActiveCatalog,
            "Repository failure retains prior ActiveCatalog");

        stub.SetLoadResult(Result<Catalog>::Success(catalog));
        const CatalogLoadState nextSuccess = loader.Load(env.UserDir / "double_ok_again.bin");
        Expect(nextSuccess.Status == CatalogState::Ready && nextSuccess.ActiveCatalog.has_value() &&
            nextSuccess.ActiveCatalog->Id.Low == firstSequence + 1, "Failed loads do not consume runtime ID sequence values");
        Expect(nextSuccess.PreviousCatalog.has_value() && nextSuccess.PreviousCatalog.value() == *first.ActiveCatalog,
            "Success after failures sets PreviousCatalog to prior retained ActiveCatalog");
    }

    void CaseSaveAndReloadRoundTrip()
    {
        Environment env;
        const Catalog sample = MakeSampleCatalog();
        const std::filesystem::path target = env.UserDir / "sample.bin";

        auto saved = env.Saver.Save(target, sample, false);
        Expect(saved.HasValue(), "Save to new writable UserCatalog path succeeds");
        if (!saved.HasValue())
        {
            return;
        }
        Expect(saved.Value().BytesWritten > 0 && !saved.Value().Overwritten, "New save receipt BytesWritten/Overwritten correct");
        Expect(std::filesystem::exists(target), "Saved STRC file exists on disk");

        auto reloaded = env.Repo.Load(target);
        Expect(reloaded.HasValue(), "Saved STRC reloads through C09 repository");
        if (reloaded.HasValue())
        {
            Expect(PersistedCatalogEquals(sample, reloaded.Value()),
                "Saved catalog round-trips persisted metadata (rotation/protection/name/params/date) and stars");
            Expect(reloaded.Value().Metadata.SourceName.empty() && reloaded.Value().Metadata.SourceVersion.empty() &&
                reloaded.Value().Metadata.DataLicense.empty(), "Non-STRC metadata fields follow C09 lossy rules");
            Expect(reloaded.Value().Id == CatalogId{}, "Saved STRC does not persist runtime CatalogId");
        }

        CatalogLoader loader(env.Repo);
        const CatalogLoadState loadedState = loader.Load(target);
        Expect(loadedState.Status == CatalogState::Ready && loadedState.ActiveCatalog.has_value() &&
            IsNonzero(loadedState.ActiveCatalog->Id), "Saved user catalog loads via CatalogLoader with nonzero runtime ID");

        Catalog modified = sample;
        modified.Metadata.DisplayName = "Modified Sky";
        modified.Metadata.Rotation = EulerDegrees{1.5F, 2.5F, 3.5F};
        modified.Stars[0].ApparentMagnitude = 1.75F;
        auto overwritten = env.Saver.Save(target, modified, true);
        Expect(overwritten.HasValue() && overwritten.Value().Overwritten, "Overwrite=true replaces existing unprotected catalog");
        auto reloadedModified = env.Repo.Load(target);
        Expect(reloadedModified.HasValue() && PersistedCatalogEquals(modified, reloadedModified.Value()),
            "Overwrite reload reflects updated rotation and star data");
    }

    void CaseSaveAsProtectionAndMetadata()
    {
        Environment env;
        CatalogLoader loader(env.Repo);
        const CatalogLoadState realSkyState = loader.Load(env.RealSkyPath);
        Expect(realSkyState.Status == CatalogState::Ready && realSkyState.ActiveCatalog.has_value(),
            "RealSky loaded for Save As test");
        if (!realSkyState.ActiveCatalog.has_value())
        {
            return;
        }
        const Catalog realSky = *realSkyState.ActiveCatalog;
        Expect(realSky.Metadata.ReadOnly, "Loaded RealSky carries ReadOnly protection metadata");

        const std::filesystem::path saveAsPath = env.UserDir / "RealSkySaveAs.bin";
        auto saveAs = env.Saver.Save(saveAsPath, realSky, false);
        Expect(saveAs.HasValue(), "Save As to new path of ReadOnly snapshot is allowed");
        if (!saveAs.HasValue())
        {
            return;
        }
        auto reloadedCopy = env.Repo.Load(saveAsPath);
        Expect(reloadedCopy.HasValue(), "Save As RealSky copy reloads");
        if (reloadedCopy.HasValue())
        {
            Expect(PersistedCatalogEquals(realSky, reloadedCopy.Value()), "Save As RealSky round-trips persisted metadata/rotation/stars");
            Expect(reloadedCopy.Value().Metadata.ReadOnly && reloadedCopy.Value().Metadata.HeroCount == 492u,
                "Saved copy persists ReadOnly flag and 492 heroes");
            Expect(reloadedCopy.Value().Stars.size() == 109400u, "Saved copy persists 109400 stars");
        }

        const std::vector<std::byte> copyBytesBefore = ReadAllBytes(saveAsPath);
        const Catalog attacker = MakeSampleCatalog(CatalogOrigin::Hyg);
        auto overwriteProtected = env.Saver.Save(saveAsPath, attacker, true);
        Expect(overwriteProtected.HasError() && overwriteProtected.Error().Code == ErrorCode::PermissionDenied,
            "Overwrite of on-disk STRC-protected target returns PermissionDenied");
        Expect(ReadAllBytes(saveAsPath) == copyBytesBefore, "Refused protected overwrite preserves original file bytes");

        CatalogLoader protectedLoader(env.Repo);
        const CatalogLoadState stillProtected = protectedLoader.Load(saveAsPath);
        Expect(stillProtected.Status == CatalogState::Ready && stillProtected.ActiveCatalog.has_value() &&
            stillProtected.ActiveCatalog->Metadata.ReadOnly, "Protected copy still loads intact after refused overwrite");

        auto roRootSave = env.Saver.Save(env.UserRoDir / "ro_save.bin", MakeSampleCatalog(), false);
        Expect(roRootSave.HasError() && roRootSave.Error().Code == ErrorCode::ReadOnlyRoot,
            "Save under read-only UserCatalog ApprovedRoot refused with ReadOnlyRoot");
        Expect(!std::filesystem::exists(env.UserRoDir / "ro_save.bin"), "ReadOnlyRoot refusal creates no file");
    }

    void CaseOverwriteFlagAndIncomingReadOnly()
    {
        Environment env;
        const Catalog sample = MakeSampleCatalog();
        const std::filesystem::path target = env.UserDir / "plain.bin";
        auto initial = env.Saver.Save(target, sample, true);
        Expect(initial.HasValue(), "Initial save of unprotected sample succeeds");

        Catalog modified = sample;
        modified.Metadata.DisplayName = "Should Not Replace";
        const std::vector<std::byte> originalBytes = ReadAllBytes(target);
        auto overwriteFalse = env.Saver.Save(target, modified, false);
        Expect(overwriteFalse.HasError() && overwriteFalse.Error().Code == ErrorCode::OverwriteRefused,
            "overwrite=false on existing target returns OverwriteRefused");
        Expect(ReadAllBytes(target) == originalBytes, "OverwriteRefused leaves original target bytes unchanged");

        Catalog protectedIncoming = sample;
        protectedIncoming.Metadata.ReadOnly = true;
        protectedIncoming.Metadata.Rotation = EulerDegrees{30.0F, 60.0F, 120.0F};
        auto allowIncomingRo = env.Saver.Save(target, protectedIncoming, true);
        Expect(allowIncomingRo.HasValue(), "Incoming ReadOnly=true metadata does not block overwrite of unprotected target");
        auto reloaded = env.Repo.Load(target);
        Expect(reloaded.HasValue() && reloaded.Value().Metadata.ReadOnly &&
            reloaded.Value().Metadata.Rotation == protectedIncoming.Metadata.Rotation,
            "Saved snapshot persists ReadOnly flag and rotation metadata");

        const std::vector<std::byte> nowProtectedBytes = ReadAllBytes(target);
        auto nextOverwrite = env.Saver.Save(target, modified, true);
        Expect(nextOverwrite.HasError() && nextOverwrite.Error().Code == ErrorCode::PermissionDenied,
            "Newly persisted STRC protection blocks subsequent overwrite");
        Expect(ReadAllBytes(target) == nowProtectedBytes, "Subsequent refused overwrite preserves protected file bytes");
    }

    void CaseSaveRootAndInvalidTargetPolicy()
    {
        Environment env;
        const Catalog sample = MakeSampleCatalog();

        const std::filesystem::path outsideTarget = env.OutsideDir / "outside_target.bin";
        const std::vector<std::byte> sentinel{std::byte{1}, std::byte{2}, std::byte{3}};
        Expect(WriteRawBytes(outsideTarget, sentinel), "Outside sentinel file created");
        auto outsideSave = env.Saver.Save(outsideTarget, sample, true);
        Expect(outsideSave.HasError() && outsideSave.Error().Code == ErrorCode::OutsideRoot,
            "Target outside approved roots refused with OutsideRoot");
        Expect(ReadAllBytes(outsideTarget) == sentinel, "Outside-root refusal leaves existing outside file bytes unchanged");

        auto traversal = env.Saver.Save(env.UserDir / ".." / "outside" / "traversal_new.bin", sample, true);
        Expect(traversal.HasError() && traversal.Error().Code == ErrorCode::OutsideRoot,
            "Traversal path escaping user root refused with OutsideRoot");
        Expect(!std::filesystem::exists(env.OutsideDir / "traversal_new.bin"), "Traversal refusal creates no outside file");

        auto settingsSave = env.Saver.Save(env.SettingsDir / "catalog.bin", sample, true);
        Expect(settingsSave.HasError() && settingsSave.Error().Code == ErrorCode::OutsideRoot,
            "Writable Settings root is not an approved catalog save root");
        Expect(!std::filesystem::exists(env.SettingsDir / "catalog.bin"), "Settings root refusal creates no file");

        auto logSave = env.Saver.Save(env.LogDir / "catalog.bin", sample, true);
        Expect(logSave.HasError() && logSave.Error().Code == ErrorCode::OutsideRoot,
            "Writable Log root is not an approved catalog save root");
        Expect(!std::filesystem::exists(env.LogDir / "catalog.bin"), "Log root refusal creates no file");

        const std::vector<std::byte> realSkyBefore = ReadAllBytes(env.RealSkyPath);
        auto builtInSave = env.Saver.Save(env.RealSkyPath, sample, true);
        Expect(builtInSave.HasError() && builtInSave.Error().Code == ErrorCode::OutsideRoot,
            "BuiltIn RealSky target refused by CatalogSaver policy");
        Expect(ReadAllBytes(env.RealSkyPath) == realSkyBefore, "BuiltIn RealSky bytes unchanged after refused save");

        const std::filesystem::path dirTarget = env.UserDir / "existing_directory";
        std::filesystem::create_directories(dirTarget);
        auto dirSave = env.Saver.Save(dirTarget, sample, true);
        Expect(dirSave.HasError() && dirSave.Error().Code == ErrorCode::IsDirectory,
            "Existing directory target refused with IsDirectory");
        Expect(std::filesystem::is_directory(dirTarget), "Directory target remains intact");

        const std::filesystem::path missingParent = env.UserDir / "missing_parent_dir";
        auto missingParentSave = env.Saver.Save(missingParent / "cat.bin", sample, true);
        Expect(missingParentSave.HasError() && missingParentSave.Error().Code == ErrorCode::TempCreateFailed,
            "Missing parent directory fails in atomic temp creation without auto-creation");
        Expect(!std::filesystem::exists(missingParent), "CatalogSaver did not auto-create missing parent directory");

        const std::filesystem::path innerRo = env.UserDir / "inner_ro";
        std::filesystem::create_directories(innerRo);
        std::vector<ApprovedRoot> nestedRoots = env.Roots;
        nestedRoots.push_back(ApprovedRoot{innerRo, FileRootKind::UserCatalog, true});
        WindowsFileSystem nestedFs(nestedRoots);
        AtomicFileWriter nestedWriter(nestedRoots);
        StrcCatalogRepository nestedRepo(nestedFs, nestedWriter);
        CatalogSaver nestedSaver(nestedRepo, nestedFs, nestedRoots);
        auto innerSave = nestedSaver.Save(innerRo / "nested.bin", sample, true);
        Expect(innerSave.HasError() && innerSave.Error().Code == ErrorCode::ReadOnlyRoot,
            "Longest-prefix match selects inner read-only root over outer writable root");
        Expect(!std::filesystem::exists(innerRo / "nested.bin"), "Nested read-only refusal creates no file");
    }

    void CaseInvalidCatalogSaveRejectedBeforeWrite()
    {
        Environment env;
        const Catalog valid = MakeSampleCatalog();
        const std::filesystem::path existingTarget = env.UserDir / "existing_valid.bin";
        Expect(env.Saver.Save(existingTarget, valid, true).HasValue(), "Precondition valid target saved");
        const std::vector<std::byte> originalBytes = ReadAllBytes(existingTarget);

        std::vector<Catalog> invalidCatalogs;
        Catalog badRotation = valid;
        badRotation.Metadata.Rotation.Y = 361.0F;
        invalidCatalogs.push_back(badRotation);
        Catalog badHeroCount = valid;
        badHeroCount.Metadata.HeroCount = 99;
        invalidCatalogs.push_back(badHeroCount);
        Catalog nanMagnitude = valid;
        nanMagnitude.Stars[0].ApparentMagnitude = std::numeric_limits<float>::quiet_NaN();
        invalidCatalogs.push_back(nanMagnitude);
        Catalog nonUnit = valid;
        nonUnit.Stars[0].Direction = Vector3{2.0F, 0.0F, 0.0F};
        invalidCatalogs.push_back(nonUnit);
        Catalog dupIds = valid;
        dupIds.Stars[1].Id = dupIds.Stars[0].Id;
        invalidCatalogs.push_back(dupIds);
        Catalog longName = valid;
        longName.Metadata.DisplayName.assign(64, 'a');
        invalidCatalogs.push_back(longName);
        Catalog nulDate = valid;
        nulDate.Metadata.CreatedUtc = std::string("2026\0abc", 7);
        invalidCatalogs.push_back(nulDate);

        for (std::size_t i = 0; i < invalidCatalogs.size(); ++i)
        {
            const std::string label = "invalid save case " + std::to_string(i);
            const std::filesystem::path newTarget = env.UserDir / ("invalid_new_" + std::to_string(i) + ".bin");
            auto overExisting = env.Saver.Save(existingTarget, invalidCatalogs[i], true);
            Expect(overExisting.HasError() && overExisting.Error().Code == ErrorCode::InvalidArgument,
                label + " returns InvalidArgument");
            if (overExisting.HasError())
            {
                Expect(overExisting.Error().Field.has_value() && !overExisting.Error().Field->empty(),
                    label + " carries offending Field");
                Expect(overExisting.Error().Path.has_value() && !overExisting.Error().Message.empty(),
                    label + " carries Path and Message");
            }
            auto overNew = env.Saver.Save(newTarget, invalidCatalogs[i], true);
            Expect(overNew.HasError() && overNew.Error().Code == ErrorCode::InvalidArgument,
                label + " fails for new target too");
            Expect(!std::filesystem::exists(newTarget), label + " creates no new target file");
        }
        Expect(ReadAllBytes(existingTarget) == originalBytes, "All invalid saves preserve existing target bytes");

        StubCatalogRepository stub(Result<Catalog>::Failure(Error{}));
        CatalogSaver stubSaver(stub, env.FileSystem, env.Roots);
        auto invalidViaStub = stubSaver.Save(env.UserDir / "stub_never_called.bin", badRotation, true);
        Expect(invalidViaStub.HasError() && stub.SaveCalls == 0,
            "CatalogSaver validates before invoking ICatalogRepository::Save");

        auto validViaStub = stubSaver.Save(env.UserDir / "stub_called.bin", valid, false);
        Expect(validViaStub.HasValue() && stub.SaveCalls == 1 && stub.LastSavePath == env.UserDir / "stub_called.bin" &&
            !stub.LastOverwrite, "Valid catalog delegates to ICatalogRepository::Save with canonical path and overwrite flag");
        stub.NextSaveError = Error{ErrorCode::OverwriteRefused, "stub overwrite refusal", env.UserDir / "stub_called.bin"};
        auto failedViaStub = stubSaver.Save(env.UserDir / "stub_called.bin", valid, false);
        Expect(failedViaStub.HasError() && failedViaStub.Error().Code == ErrorCode::OverwriteRefused &&
            failedViaStub.Error().Message == "stub overwrite refusal", "Repository Save failure propagated unchanged by CatalogSaver");
    }

    void CaseFailedWritesPreserveBytesAndActiveData()
    {
        Environment env;
        const Catalog originalCatalog = MakeSampleCatalog();
        const std::filesystem::path victim = env.UserDir / "victim.bin";
        Expect(env.Saver.Save(victim, originalCatalog, true).HasValue(), "Original victim catalog saved");

        CatalogLoader loader(env.Repo);
        const CatalogLoadState loadedVictim = loader.Load(victim);
        Expect(loadedVictim.Status == CatalogState::Ready && loadedVictim.ActiveCatalog.has_value(),
            "Loader active catalog published from victim file");
        const CatalogLoadState loaderSnapshotBefore = loadedVictim;

        Catalog replacement = MakeSampleCatalog(CatalogOrigin::Hyg);
        replacement.Metadata.DisplayName = "Replacement Candidate";
        replacement.Metadata.ReadOnly = false;
        replacement.Metadata.Rotation = EulerDegrees{200.0F, 100.0F, 50.0F};
        const Catalog replacementInputCopy = replacement;

        AtomicFileWriter faultWriter(env.Roots, FaultyOps());
        StrcCatalogRepository faultRepo(env.FileSystem, faultWriter);
        CatalogSaver faultSaver(faultRepo, env.FileSystem, env.Roots);

        struct FailureCase
        {
            const char* Name;
            void (*SetFlag)(bool);
            ErrorCode ExpectedCode;
        };
        const std::vector<FailureCase> failures = {
            {"create", [](bool v) { g_faults.FailCreate = v; }, ErrorCode::TempCreateFailed},
            {"write", [](bool v) { g_faults.FailWrite = v; }, ErrorCode::WriteFailed},
            {"flush", [](bool v) { g_faults.FailFlush = v; }, ErrorCode::FlushFailed},
            {"close", [](bool v) { g_faults.FailClose = v; }, ErrorCode::CloseFailed},
            {"move", [](bool v) { g_faults.FailMove = v; }, ErrorCode::ReplaceFailed}
        };

        const std::vector<std::byte> originalBytes = ReadAllBytes(victim);
        for (const FailureCase& fc : failures)
        {
            ResetFaults();
            fc.SetFlag(true);
            auto failedSave = faultSaver.Save(victim, replacement, true);
            fc.SetFlag(false);
            const std::string label = fc.Name;
            Expect(failedSave.HasError() && failedSave.Error().Code == fc.ExpectedCode,
                "Injected " + label + " failure returns expected ErrorCode");
            if (failedSave.HasError())
            {
                Expect(failedSave.Error().Path.has_value(), "Injected " + label + " error carries Path");
            }
            Expect(ReadAllBytes(victim) == originalBytes, "Injected " + label + " failure preserves original target bytes");
            Expect(TempFileCount(env.UserDir) == 0, "Injected " + label + " failure leaves zero temp files");
            Expect(replacement == replacementInputCopy, "Injected " + label + " failure leaves input catalog unchanged");

            auto reloaded = env.Repo.Load(victim);
            Expect(reloaded.HasValue() && PersistedCatalogEquals(originalCatalog, reloaded.Value()),
                "Injected " + label + " failure leaves persisted catalog data intact");
            Expect(loaderSnapshotBefore.Status == CatalogState::Ready &&
                loaderSnapshotBefore.ActiveCatalog == loadedVictim.ActiveCatalog,
                "Active loader catalog state unchanged by failed save");
        }

        auto newTargetInjectedFail = [&]() {
            ResetFaults();
            g_faults.FailWrite = true;
            const std::filesystem::path brandNew = env.UserDir / "never_created_new.bin";
            auto result = faultSaver.Save(brandNew, replacement, true);
            g_faults.FailWrite = false;
            Expect(result.HasError() && result.Error().Code == ErrorCode::WriteFailed,
                "Injected write failure on new path returns WriteFailed");
            Expect(!std::filesystem::exists(brandNew) && TempFileCount(env.UserDir) == 0,
                "Injected write failure on new path creates no target or temp leftovers");
        };
        newTargetInjectedFail();

        const HANDLE lockHandle = ::CreateFileW(
            victim.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Expect(lockHandle != INVALID_HANDLE_VALUE, "Acquired real OS lock handle without FILE_SHARE_DELETE");
        if (lockHandle != INVALID_HANDLE_VALUE)
        {
            auto realReplaceFail = env.Saver.Save(victim, replacement, true);
            Expect(realReplaceFail.HasError() && realReplaceFail.Error().Code == ErrorCode::ReplaceFailed,
                "Real sharing-locked target fails MoveFileExW with ReplaceFailed");
            if (realReplaceFail.HasError())
            {
                Expect(realReplaceFail.Error().PlatformCode.has_value(),
                    "Real ReplaceFailed carries Win32 PlatformCode");
            }
            ::CloseHandle(lockHandle);
            Expect(ReadAllBytes(victim) == originalBytes, "Real replace failure preserves original target bytes");
            Expect(TempFileCount(env.UserDir) == 0, "Real replace failure cleans up temp file");
            auto afterLockReload = env.Repo.Load(victim);
            Expect(afterLockReload.HasValue() && PersistedCatalogEquals(originalCatalog, afterLockReload.Value()),
                "Real replace failure preserves original persisted catalog data");
        }
        else
        {
            ::CloseHandle(lockHandle);
        }
    }

    void CaseBrowserSequenceIdentityAndRetention()
    {
        Environment env;
        CatalogLoader loader(env.Repo);
        const std::filesystem::path pathA = env.UserDir / "catalog_a.bin";
        const std::filesystem::path pathB = env.UserDir / "catalog_b.bin";

        Catalog catalogA = MakeSampleCatalog();
        catalogA.Metadata.DisplayName = "Catalog A";
        Catalog catalogB = MakeSampleCatalog();
        catalogB.Metadata.DisplayName = "Catalog B";
        catalogB.Metadata.Rotation = EulerDegrees{5.0F, 10.0F, 15.0F};
        Expect(env.Saver.Save(pathA, catalogA, true).HasValue(), "Saved catalog A");
        Expect(env.Saver.Save(pathB, catalogB, true).HasValue(), "Saved catalog B");

        const CatalogLoadState a1 = loader.Load(pathA);
        const CatalogLoadState b1 = loader.Load(pathB);
        const CatalogLoadState a2 = loader.Load(pathA);
        Expect(a1.ActiveCatalog.has_value() && b1.ActiveCatalog.has_value() && a2.ActiveCatalog.has_value(),
            "Sequential browser loads all publish ActiveCatalog");
        if (a1.ActiveCatalog.has_value() && b1.ActiveCatalog.has_value() && a2.ActiveCatalog.has_value())
        {
            Expect(a1.ActiveCatalog->Id != b1.ActiveCatalog->Id && b1.ActiveCatalog->Id != a2.ActiveCatalog->Id &&
                a1.ActiveCatalog->Id != a2.ActiveCatalog->Id, "Alternating loads all receive distinct runtime IDs");
            Expect(a2.ActiveCatalog->Metadata.DisplayName == "Catalog A" &&
                a2.PreviousCatalog.has_value() && a2.PreviousCatalog->Metadata.DisplayName == "Catalog B",
                "Latest load publishes new catalog and retains immediately prior catalog in PreviousCatalog");

            const CatalogLoadState badAfter = loader.Load(env.UserDir / "does_not_exist.bin");
            Expect(badAfter.Status == CatalogState::Failed &&
                badAfter.ActiveCatalog.has_value() && badAfter.ActiveCatalog.value() == *a2.ActiveCatalog &&
                badAfter.PreviousCatalog.has_value() && badAfter.PreviousCatalog.value() == *b1.ActiveCatalog,
                "Failure after browser sequence keeps both catalog optionals unchanged");
        }
    }
}

int main()
{
    RunCase("interface_and_initial_state", &CaseInterfaceAndInitialState);
    RunCase("realsky_load_and_repeat_identity", &CaseRealSkyLoadAndRepeatIdentity);
    RunCase("load_failure_retention_and_fallback", &CaseLoadFailureRetentionAndFallback);
    RunCase("loader_revalidation_with_double", &CaseLoaderRevalidationWithRepositoryDouble);
    RunCase("save_and_reload_roundtrip", &CaseSaveAndReloadRoundTrip);
    RunCase("save_as_protection_and_metadata", &CaseSaveAsProtectionAndMetadata);
    RunCase("overwrite_flag_and_incoming_readonly", &CaseOverwriteFlagAndIncomingReadOnly);
    RunCase("save_root_and_invalid_target_policy", &CaseSaveRootAndInvalidTargetPolicy);
    RunCase("invalid_catalog_save_rejected_before_write", &CaseInvalidCatalogSaveRejectedBeforeWrite);
    RunCase("failed_writes_preserve_bytes_and_active_data", &CaseFailedWritesPreserveBytesAndActiveData);
    RunCase("browser_sequence_identity_and_retention", &CaseBrowserSequenceIdentityAndRetention);

    const std::size_t leftovers = LeftoverC12TempDirectories();
    Expect(leftovers == 0, "Zero leftover StarrySkiesC12_ temp directories");

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
