#include "Application/Persistence/IAtomicFileWriter.h"
#include "Application/Persistence/IClock.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Persistence/Result.h"
#include "Infrastructure/Persistence/AtomicFileWriter.h"
#include "Infrastructure/Persistence/MonotonicClock.h"
#include "Infrastructure/Persistence/WindowsFileSystem.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{
    static_assert(std::is_base_of_v<StarrySkies::IFileSystem, StarrySkies::WindowsFileSystem>);
    static_assert(std::is_base_of_v<StarrySkies::IAtomicFileWriter, StarrySkies::AtomicFileWriter>);
    static_assert(std::is_base_of_v<StarrySkies::IClock, StarrySkies::MonotonicClock>);

    using StarrySkies::ApprovedRoot;
    using StarrySkies::AtomicFileOps;
    using StarrySkies::AtomicFileWriter;
    using StarrySkies::Error;
    using StarrySkies::ErrorCode;
    using StarrySkies::FileRootKind;
    using StarrySkies::MonotonicClock;
    using StarrySkies::Result;
    using StarrySkies::SaveReceipt;
    using StarrySkies::Unit;
    using StarrySkies::WindowsFileSystem;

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
            const auto id = static_cast<unsigned long long>(::GetCurrentProcessId()) * 10000ULL +
                (++sequence % 10000ULL) + static_cast<unsigned long long>(
                    std::chrono::steady_clock::now().time_since_epoch().count() % 9973);
            Path = std::filesystem::temp_directory_path() /
                ("StarrySkiesC08_" + std::to_string(id));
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

    std::vector<std::byte> BytesFromString(std::string_view text)
    {
        std::vector<std::byte> out;
        out.reserve(text.size());
        for (unsigned char ch : text)
        {
            out.push_back(static_cast<std::byte>(ch));
        }
        return out;
    }

    std::vector<std::byte> BinaryPayload()
    {
        std::vector<std::byte> data;
        for (int i = 0; i < 1024; ++i)
        {
            data.push_back(static_cast<std::byte>((i * 37 + (i % 7) * 13) & 0xFF));
        }
        return data;
    }

    bool WriteRawFile(const std::filesystem::path& path, const std::vector<std::byte>& bytes)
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

    std::vector<std::byte> ReadFileBytes(const std::filesystem::path& path)
    {
        std::vector<std::byte> out;
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
        {
            return out;
        }
        char buffer[4096];
        while (stream)
        {
            stream.read(buffer, sizeof(buffer));
            const auto count = stream.gcount();
            for (std::streamsize i = 0; i < count; ++i)
            {
                out.push_back(static_cast<std::byte>(static_cast<unsigned char>(buffer[i])));
            }
        }
        return out;
    }

    std::size_t DirectoryEntryCount(const std::filesystem::path& dir)
    {
        std::size_t count = 0;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec))
        {
            (void)entry;
            ++count;
        }
        return count;
    }

    struct FaultState
    {
        bool FailCreateNew = false;
        bool FailWrite = false;
        bool FailFlush = false;
        bool FailClose = false;
        bool FailMove = false;
        int CloseCalls = 0;
        int DeleteCalls = 0;
        DWORD LastMoveFlags = 0;
        bool Reset()
        {
            *this = FaultState{};
            return true;
        }
    };

    FaultState g_faults;

    HANDLE WINAPI FakeCreateFileW(
        LPCWSTR name,
        DWORD access,
        DWORD share,
        LPSECURITY_ATTRIBUTES security,
        DWORD disposition,
        DWORD flags,
        HANDLE templateFile)
    {
        if (g_faults.FailCreateNew && disposition == CREATE_NEW)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return INVALID_HANDLE_VALUE;
        }
        return ::CreateFileW(name, access, share, security, disposition, flags, templateFile);
    }

    BOOL WINAPI FakeWriteFile(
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

    BOOL WINAPI FakeFlushFileBuffers(HANDLE file)
    {
        if (g_faults.FailFlush)
        {
            ::SetLastError(ERROR_DISK_FULL);
            return FALSE;
        }
        return ::FlushFileBuffers(file);
    }

    BOOL WINAPI FakeCloseHandle(HANDLE file)
    {
        ++g_faults.CloseCalls;
        if (g_faults.FailClose)
        {
            ::CloseHandle(file);
            ::SetLastError(ERROR_INVALID_HANDLE);
            return FALSE;
        }
        return ::CloseHandle(file);
    }

    BOOL WINAPI FakeMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
    {
        g_faults.LastMoveFlags = flags;
        if (g_faults.FailMove)
        {
            ::SetLastError(ERROR_ACCESS_DENIED);
            return FALSE;
        }
        return ::MoveFileExW(from, to, flags);
    }

    BOOL WINAPI FakeDeleteFileW(LPCWSTR path)
    {
        ++g_faults.DeleteCalls;
        return ::DeleteFileW(path);
    }

    AtomicFileOps FaultyOps()
    {
        AtomicFileOps ops;
        ops.CreateFileW = &FakeCreateFileW;
        ops.WriteFile = &FakeWriteFile;
        ops.FlushFileBuffers = &FakeFlushFileBuffers;
        ops.CloseHandle = &FakeCloseHandle;
        ops.MoveFileExW = &FakeMoveFileExW;
        ops.DeleteFileW = &FakeDeleteFileW;
        return ops;
    }

    bool CreateJunction(const std::filesystem::path& linkDir, const std::filesystem::path& targetDir)
    {
        if (!std::filesystem::create_directory(linkDir))
        {
            return false;
        }
        HANDLE dirHandle = ::CreateFileW(
            linkDir.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (dirHandle == INVALID_HANDLE_VALUE)
        {
            return false;
        }

        const std::wstring targetNative = targetDir.wstring();
        std::wstring substitute = L"\\??\\" + targetNative;
        const std::wstring extended = L"\\\\?\\";
        if (substitute.rfind(L"\\??\\\\\\?\\", 0) == 0)
        {
            substitute = L"\\??\\" + targetNative.substr(extended.size());
        }

        const USHORT subLen = static_cast<USHORT>(substitute.size() * sizeof(wchar_t));
        const USHORT printLen = static_cast<USHORT>(targetNative.size() * sizeof(wchar_t));
        const USHORT dataLength = static_cast<USHORT>(8 + subLen + sizeof(wchar_t) + printLen + sizeof(wchar_t));
        std::vector<unsigned char> buffer(8 + dataLength, 0);
        const ULONG tag = 0xA0000003UL;
        std::memcpy(buffer.data(), &tag, sizeof(tag));
        std::memcpy(buffer.data() + 4, &dataLength, sizeof(dataLength));

        const USHORT subOffset = 0;
        const USHORT printOffset = static_cast<USHORT>(subLen + sizeof(wchar_t));
        std::memcpy(buffer.data() + 8, &subOffset, sizeof(subOffset));
        std::memcpy(buffer.data() + 10, &subLen, sizeof(subLen));
        std::memcpy(buffer.data() + 12, &printOffset, sizeof(printOffset));
        std::memcpy(buffer.data() + 14, &printLen, sizeof(printLen));
        std::memcpy(buffer.data() + 16, substitute.data(), subLen);
        std::memcpy(buffer.data() + 16 + printOffset, targetNative.data(), printLen);

        DWORD returned = 0;
        const BOOL ok = ::DeviceIoControl(
            dirHandle, 0x900A4UL /* FSCTL_SET_REPARSE_POINT */, buffer.data(),
            static_cast<DWORD>(8 + dataLength), nullptr, 0, &returned, nullptr);
        ::CloseHandle(dirHandle);
        return ok != FALSE;
    }

    void TestResultAccess()
    {
        Result<int> ok = Result<int>::Success(42);
        Expect(ok.HasValue() && !ok.HasError(), "Result<int> success flags");
        Expect(ok.Value() == 42, "Result<int> Value()");
        ok.Value() = 43;
        const Result<int>& constOk = ok;
        Expect(constOk.Value() == 43, "Result<int> const/mutable Value()");

        Result<Unit> unitOk = Result<Unit>::Success(Unit{});
        Expect(unitOk.HasValue() && unitOk.Value() == Unit{}, "Result<Unit> Success");

        Error err;
        err.Code = ErrorCode::FlushFailed;
        err.Message = "flush failed";
        err.Path = L"C:\\temp\\a.bin";
        err.Field = std::string("generation.seed");
        err.PlatformCode = static_cast<std::int64_t>(112);
        err.SourceLine = static_cast<std::size_t>(321);

        Result<int> failed = Result<int>::Failure(err);
        Expect(failed.HasError() && !failed.HasValue(), "Result<int> failure flags");
        Expect(failed.Error() == err, "Result<int> Error() equality with all fields");
        Expect(failed.Error().Path == std::optional<std::filesystem::path>(std::filesystem::path(L"C:\\temp\\a.bin")),
            "Error optional Path");

        Result<Unit> unitFailed = Result<Unit>::Failure(err);
        Expect(unitFailed.HasError() && unitFailed.Error().Code == ErrorCode::FlushFailed,
            "Result<Unit> Failure/Error()");

        unitFailed.Error().Message = "changed";
        Expect(unitFailed.Error().Message == "changed", "Error() mutable reference");

        Error other;
        other.Code = ErrorCode::Unknown;
        Expect(err != other, "Error inequality");
        SaveReceipt receipt{L"C:\\temp\\a.bin", 7, true};
        Expect(receipt.BytesWritten == 7 && receipt.Overwritten, "SaveReceipt fields");
    }

    void TestCanonicalRoots()
    {
        TempTree tree;
        const auto userDir = tree.Path / "UserCatalogs";
        const auto builtinDir = tree.Path / "BuiltIn";
        const auto settingsDir = tree.Path / "Settings";
        const auto logDir = tree.Path / "Logs";
        std::filesystem::create_directories(userDir / "sub");
        std::filesystem::create_directories(builtinDir);
        std::filesystem::create_directories(settingsDir);
        std::filesystem::create_directories(logDir);
        WriteRawFile(userDir / "sub" / "cat.strc", BinaryPayload());
        WriteRawFile(builtinDir / "base.st", BinaryPayload());

        WindowsFileSystem fs({
            {userDir, FileRootKind::UserCatalog, false},
            {builtinDir, FileRootKind::BuiltIn, true},
            {settingsDir, FileRootKind::Settings, false},
            {logDir, FileRootKind::Log, false}
        });
        const StarrySkies::IFileSystem& iface = fs;

        auto cat = iface.Canonical(userDir / "sub" / "cat.strc");
        Expect(cat.HasValue(), "Canonical existing file succeeds");
        if (cat.HasValue())
        {
            Expect(cat.Value().Root == FileRootKind::UserCatalog, "FileLocation.Root UserCatalog");
            Expect(cat.Value().Extension == L".strc", "FileLocation.Extension .strc");
            Expect(cat.Value().Path.is_absolute(), "FileLocation.Path absolute");
            Expect(iface.IsDirectory(userDir / "sub"), "IsDirectory true for subdir");
        }

        auto noExt = iface.Canonical(userDir / "sub" / "noext");
        Expect(noExt.HasValue() && noExt.Value().Extension.empty(), "Extension empty for no extension");

        auto dottedExt = iface.Canonical(userDir / "sub" / "name.recipe.json");
        Expect(dottedExt.HasValue() && dottedExt.Value().Extension == L".json",
            "Extension derived from path.extension()");

        auto builtin = iface.Canonical(builtinDir / "base.st");
        Expect(builtin.HasValue() && builtin.Value().Root == FileRootKind::BuiltIn,
            "FileLocation.Root BuiltIn");

        auto lexicallyNormalized = iface.Canonical(userDir / "sub" / ".." / "sub" / "." / "cat.strc");
        Expect(lexicallyNormalized.HasValue() && lexicallyNormalized.Value().Path == cat.Value().Path,
            "Lexical .. normalization inside root");

        const auto outsideFile = tree.Path / "outside.txt";
        WriteRawFile(outsideFile, BinaryPayload());
        auto outside = iface.Canonical(outsideFile);
        Expect(outside.HasError() && outside.Error().Code == ErrorCode::OutsideRoot,
            "Canonical outside all roots returns OutsideRoot");
        Expect(!iface.Exists(outsideFile), "Exists false outside approved roots");
        Expect(!iface.IsDirectory(tree.Path), "IsDirectory false outside approved roots (temp parent)");

        const auto siblingDir = tree.Path / "UserCatalogs-sibling";
        std::filesystem::create_directories(siblingDir);
        const auto siblingFile = siblingDir / "sneak.st";
        WriteRawFile(siblingFile, BinaryPayload());
        auto sibling = iface.Canonical(siblingFile);
        Expect(sibling.HasError() && sibling.Error().Code == ErrorCode::OutsideRoot,
            "Sibling prefix directory is not inside root");
        Expect(!iface.Exists(siblingFile), "Exists false for sibling prefix file");

        const auto escapeUp = iface.Canonical(userDir / ".." / "outside.txt");
        Expect(escapeUp.HasError() && escapeUp.Error().Code == ErrorCode::OutsideRoot,
            ".. escape above approved root rejected");

        const auto symlinkPath = userDir / "escape_link.st";
        const BOOL linkCreated = ::CreateSymbolicLinkW(
            symlinkPath.c_str(), outsideFile.c_str(), 0);
        if (linkCreated)
        {
            auto viaLink = iface.Canonical(symlinkPath);
            Expect(viaLink.HasError() && viaLink.Error().Code == ErrorCode::OutsideRoot,
                "Symlink inside root pointing outside rejected by Canonical");
            Expect(!iface.Exists(symlinkPath), "Exists false for symlink escaping root");
            auto delLink = fs.DeleteFile(symlinkPath);
            Expect(delLink.HasError() && delLink.Error().Code == ErrorCode::OutsideRoot,
                "DeleteFile refuses symlink to outside target");
            Expect(std::filesystem::exists(outsideFile), "Outside target file preserved after refused delete");
        }
        else
        {
            std::cout << "INFO: symlink privilege unavailable, error=" << ::GetLastError()
                      << "; testing junction escape" << '\n';
        }

        const auto outsideDir = tree.Path / "outside_junc_target";
        std::filesystem::create_directories(outsideDir);
        WriteRawFile(outsideDir / "inner.st", BinaryPayload());
        const auto junctionPath = userDir / "escape_junc";
        const bool junctionCreated = CreateJunction(junctionPath, outsideDir);
        Expect(junctionCreated, "Create unprivileged NTFS junction for reparse escape test");
        if (junctionCreated)
        {
            const auto throughJunc = iface.Canonical(junctionPath / "inner.st");
            Expect(throughJunc.HasError() && throughJunc.Error().Code == ErrorCode::OutsideRoot,
                "Path through directory junction escaping root rejected by Canonical");
            Expect(!iface.Exists(junctionPath / "inner.st"),
                "Exists false for file reached through escaping junction");
            Expect(fs.DeleteFile(junctionPath / "inner.st").HasError(),
                "DeleteFile through escaping junction refused");
            Expect(std::filesystem::exists(outsideDir / "inner.st"), "Junction outside target preserved");
        }
    }

    void TestMissingAndExisting()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "data";
        std::filesystem::create_directories(rootDir);
        WindowsFileSystem fs({{rootDir, FileRootKind::UserCatalog, false}});
        const auto missing = rootDir / "missing.bin";
        Expect(!fs.Exists(missing), "Missing file Exists false");
        Expect(!fs.IsDirectory(missing), "Missing file IsDirectory false");

        const auto dirPath = rootDir / "adir";
        std::filesystem::create_directories(dirPath);
        Expect(fs.Exists(dirPath), "Existing directory Exists true");
        Expect(fs.IsDirectory(dirPath), "Existing directory IsDirectory true");

        const auto filePath = rootDir / "file.bin";
        WriteRawFile(filePath, BytesFromString("abc"));
        Expect(fs.Exists(filePath), "Existing file Exists true");
        Expect(!fs.IsDirectory(filePath), "Regular file IsDirectory false");
    }

    void TestNestedDirectoryCreation()
    {
        TempTree tree;
        const auto writableDir = tree.Path / "writable";
        const auto readOnlyDir = tree.Path / "readonly";
        std::filesystem::create_directories(writableDir);
        std::filesystem::create_directories(readOnlyDir);

        WindowsFileSystem fs({
            {writableDir, FileRootKind::UserCatalog, false},
            {readOnlyDir, FileRootKind::BuiltIn, true}
        });

        const auto nested = writableDir / "one" / "two" / "three";
        auto created = fs.CreateDirectories(nested);
        Expect(created.HasValue() && fs.IsDirectory(nested), "Nested directory creation");

        auto again = fs.CreateDirectories(nested);
        Expect(again.HasValue(), "CreateDirectories on existing directory is idempotent");

        auto roCreate = fs.CreateDirectories(readOnlyDir / "forbidden" / "child");
        Expect(roCreate.HasError() && roCreate.Error().Code == ErrorCode::ReadOnlyRoot,
            "CreateDirectories under BuiltIn read-only root refused");
        Expect(!fs.Exists(readOnlyDir / "forbidden"), "Read-only directory unchanged");

        auto outsideCreate = fs.CreateDirectories(tree.Path / "not_approved" / "sub");
        Expect(outsideCreate.HasError() && outsideCreate.Error().Code == ErrorCode::OutsideRoot,
            "CreateDirectories outside approved roots refused");

        const auto blockingFile = writableDir / "blocker.txt";
        WriteRawFile(blockingFile, BytesFromString("x"));
        auto blocked = fs.CreateDirectories(blockingFile / "child");
        Expect(blocked.HasError(), "CreateDirectories under regular file fails");
        Expect(fs.Exists(blockingFile) && !fs.IsDirectory(blockingFile), "Blocking file preserved");
    }

    void TestDeletionRules()
    {
        TempTree tree;
        const auto userDir = tree.Path / "user";
        const auto roDir = tree.Path / "ro";
        std::filesystem::create_directories(userDir);
        std::filesystem::create_directories(roDir);

        WindowsFileSystem fs({
            {userDir, FileRootKind::UserCatalog, false},
            {roDir, FileRootKind::BuiltIn, true}
        });

        const auto deletable = userDir / "deletable.st";
        WriteRawFile(deletable, BytesFromString("delete me"));
        auto del = fs.DeleteFile(deletable);
        Expect(del.HasValue() && !fs.Exists(deletable), "Allowed deletion removes regular file");

        auto missingDel = fs.DeleteFile(userDir / "missing.st");
        Expect(missingDel.HasError() && missingDel.Error().Code == ErrorCode::NotFound,
            "DeleteFile missing file fails with NotFound");

        const auto subDir = userDir / "subdir";
        std::filesystem::create_directories(subDir);
        auto dirDel = fs.DeleteFile(subDir);
        Expect(dirDel.HasError() && dirDel.Error().Code == ErrorCode::IsDirectory && fs.IsDirectory(subDir),
            "DeleteFile refuses directories");

        const auto roFile = roDir / "protected.st";
        WriteRawFile(roFile, BytesFromString("protected"));
        auto roDel = fs.DeleteFile(roFile);
        Expect(roDel.HasError() && roDel.Error().Code == ErrorCode::ReadOnlyRoot &&
                ReadFileBytes(roFile) == BytesFromString("protected"),
            "DeleteFile under read-only BuiltIn root refused and bytes preserved");

        const auto outsideFile = tree.Path / "outside_del.st";
        WriteRawFile(outsideFile, BytesFromString("outside"));
        auto outsideDel = fs.DeleteFile(outsideFile);
        Expect(outsideDel.HasError() && outsideDel.Error().Code == ErrorCode::OutsideRoot &&
                std::filesystem::exists(outsideFile),
            "DeleteFile outside approved roots refused");

        auto rootDel = fs.DeleteFile(userDir);
        Expect(rootDel.HasError() && fs.IsDirectory(userDir), "DeleteFile refuses approved root itself");
    }

    void TestNormalAtomicWrite()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        AtomicFileWriter writer({{rootDir, FileRootKind::UserCatalog, false}});
        StarrySkies::IAtomicFileWriter& iface = writer;

        const auto target = rootDir / "new.bin";
        const auto payload = BinaryPayload();
        auto res = iface.WriteAtomic(target, payload, false);
        Expect(res.HasValue(), "Normal atomic write succeeds");
        if (res.HasValue())
        {
            Expect(res.Value().BytesWritten == payload.size(), "SaveReceipt.BytesWritten matches payload");
            Expect(!res.Value().Overwritten, "SaveReceipt.Overwritten false for new file");
            Expect(res.Value().Path.is_absolute(), "SaveReceipt.Path absolute");
        }
        Expect(ReadFileBytes(target) == payload, "Written bytes match binary payload exactly");
        Expect(DirectoryEntryCount(rootDir) == 1, "No temp files left after normal write");

        const auto emptyTarget = rootDir / "empty.bin";
        const std::vector<std::byte> empty;
        auto emptyRes = iface.WriteAtomic(emptyTarget, empty, false);
        Expect(emptyRes.HasValue() && emptyRes.Value().BytesWritten == 0 && emptyTarget.has_filename(),
            "Empty byte span write succeeds");
        Expect(ReadFileBytes(emptyTarget).empty() && std::filesystem::exists(emptyTarget),
            "Empty target file exists with zero bytes");

        auto outsideRes = iface.WriteAtomic(tree.Path / "outside.bin", payload, false);
        Expect(outsideRes.HasError() && outsideRes.Error().Code == ErrorCode::OutsideRoot &&
                !std::filesystem::exists(tree.Path / "outside.bin"),
            "Atomic write outside approved roots refused");
    }

    void TestOverwriteRefusal()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        AtomicFileWriter writer({{rootDir, FileRootKind::UserCatalog, false}});

        const auto target = rootDir / "existing.bin";
        const auto original = BytesFromString("ORIGINAL-CONTENT-12345");
        Expect(WriteRawFile(target, original), "Seed original file");

        const auto replacement = BinaryPayload();
        auto res = writer.WriteAtomic(target, replacement, false);
        Expect(res.HasError() && res.Error().Code == ErrorCode::OverwriteRefused,
            "Existing target with overwrite=false fails with OverwriteRefused");
        Expect(ReadFileBytes(target) == original, "Original bytes unchanged after overwrite refusal");
        Expect(DirectoryEntryCount(rootDir) == 1, "No temp file left after overwrite refusal");

        AtomicFileOps ops = FaultyOps();
        AtomicFileWriter recordingWriter({{rootDir, FileRootKind::UserCatalog, false}}, ops);
        auto res2 = recordingWriter.WriteAtomic(target, replacement, false);
        Expect(res2.HasError() && res2.Error().Code == ErrorCode::OverwriteRefused, "Refusal before ops calls");
    }

    void TestAtomicReplacement()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        const auto target = rootDir / "replace.bin";
        const auto original = BytesFromString("OLD");
        WriteRawFile(target, original);

        g_faults.Reset();
        AtomicFileWriter writer({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
        const auto updated = BytesFromString("NEW-CONTENT-LONGER-THAN-OLD");
        auto res = writer.WriteAtomic(target, updated, true);
        Expect(res.HasValue(), "Replacement with overwrite=true succeeds");
        if (res.HasValue())
        {
            Expect(res.Value().Overwritten, "SaveReceipt.Overwritten true when replacing existing target");
            Expect(res.Value().BytesWritten == updated.size(), "Replacement receipt byte count");
        }
        Expect(ReadFileBytes(target) == updated, "Replaced bytes match new content");
        Expect(DirectoryEntryCount(rootDir) == 1, "No temp leftovers after replacement");
        Expect(g_faults.LastMoveFlags & MOVEFILE_WRITE_THROUGH, "MoveFileExW uses MOVEFILE_WRITE_THROUGH");
        Expect((g_faults.LastMoveFlags & MOVEFILE_REPLACE_EXISTING) != 0,
            "MoveFileExW uses MOVEFILE_REPLACE_EXISTING when overwrite=true");

        const auto freshTarget = rootDir / "fresh_with_flag.bin";
        g_faults.Reset();
        auto freshRes = writer.WriteAtomic(freshTarget, updated, false);
        Expect(freshRes.HasValue(), "New target write with overwrite=false succeeds");
        Expect((g_faults.LastMoveFlags & MOVEFILE_WRITE_THROUGH) != 0 &&
                (g_faults.LastMoveFlags & MOVEFILE_REPLACE_EXISTING) == 0,
            "MoveFileExW omits MOVEFILE_REPLACE_EXISTING when overwrite=false");
    }

    void TestFailedTempCreation()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        AtomicFileWriter writer({{rootDir, FileRootKind::UserCatalog, false}});
        const auto payload = BinaryPayload();

        const auto missingDirTarget = rootDir / "missing_parent" / "file.bin";
        auto realFail = writer.WriteAtomic(missingDirTarget, payload, false);
        Expect(realFail.HasError() && realFail.Error().Code == ErrorCode::TempCreateFailed,
            "Real CREATE_NEW failure (missing parent) returns TempCreateFailed");
        Expect(!std::filesystem::exists(missingDirTarget) && !std::filesystem::exists(missingDirTarget.parent_path()),
            "No target or partial parent created after failed temp creation");

        const auto target = rootDir / "protected_target.bin";
        const auto original = BytesFromString("KEEP-ORIGINAL-BYTES-AFTER-TEMP-FAIL");
        WriteRawFile(target, original);

        g_faults.Reset();
        g_faults.FailCreateNew = true;
        AtomicFileWriter faulty({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
        auto injected = faulty.WriteAtomic(target, payload, true);
        Expect(injected.HasError() && injected.Error().Code == ErrorCode::TempCreateFailed,
            "Injected temp CreateFileW failure returns TempCreateFailed");
        Expect(ReadFileBytes(target) == original, "Original bytes preserved after failed temporary creation");
        Expect(DirectoryEntryCount(rootDir) == 1, "No leftover temp files after temp creation failure");
    }

    void TestFailedWriteFlushClose()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        const auto target = rootDir / "guarded.bin";
        const auto original = BytesFromString("ORIGINAL-UNTOUCHED");
        WriteRawFile(target, original);
        const auto payload = BinaryPayload();

        {
            g_faults.Reset();
            g_faults.FailWrite = true;
            AtomicFileWriter w({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
            auto r = w.WriteAtomic(target, payload, true);
            Expect(r.HasError() && r.Error().Code == ErrorCode::WriteFailed,
                "Injected WriteFile failure returns WriteFailed");
            Expect(ReadFileBytes(target) == original, "Original preserved on write failure");
            Expect(DirectoryEntryCount(rootDir) == 1, "Temp cleaned up on write failure");
            Expect(g_faults.CloseCalls == 1 && g_faults.DeleteCalls == 1,
                "Handle closed once and DeleteFileW called on write failure");
        }

        {
            g_faults.Reset();
            g_faults.FailFlush = true;
            AtomicFileWriter w({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
            auto r = w.WriteAtomic(target, payload, true);
            Expect(r.HasError() && r.Error().Code == ErrorCode::FlushFailed,
                "Injected FlushFileBuffers failure returns FlushFailed");
            Expect(ReadFileBytes(target) == original, "Original preserved on flush failure");
            Expect(DirectoryEntryCount(rootDir) == 1, "Temp cleaned up on flush failure");
            Expect(g_faults.CloseCalls == 1 && g_faults.DeleteCalls == 1,
                "Handle closed once and temp deleted on flush failure");
        }

        {
            g_faults.Reset();
            g_faults.FailClose = true;
            AtomicFileWriter w({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
            auto r = w.WriteAtomic(target, payload, true);
            Expect(r.HasError() && r.Error().Code == ErrorCode::CloseFailed,
                "Injected CloseHandle failure returns CloseFailed");
            Expect(ReadFileBytes(target) == original, "Original preserved on close failure");
            Expect(DirectoryEntryCount(rootDir) == 1, "Temp cleaned up on close failure");
            Expect(g_faults.CloseCalls == 1 && g_faults.DeleteCalls == 1,
                "Close attempted once and temp deleted on close failure");
        }

        {
            const auto newTarget = rootDir / "never_created.bin";
            g_faults.Reset();
            g_faults.FailFlush = true;
            AtomicFileWriter w({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
            auto r = w.WriteAtomic(newTarget, payload, true);
            Expect(r.HasError() && !std::filesystem::exists(newTarget) && DirectoryEntryCount(rootDir) == 1,
                "Failed flush on new target leaves neither target nor temp");
        }

        g_faults.Reset();
    }

    void TestFailedReplacementPreservesOriginal()
    {
        TempTree tree;
        const auto rootDir = tree.Path / "out";
        std::filesystem::create_directories(rootDir);
        const auto target = rootDir / "locked.bin";
        const auto original = BytesFromString("ORIGINAL-BYTES-MUST-SURVIVE-REPLACEMENT-FAILURE");
        WriteRawFile(target, original);
        const auto payload = BinaryPayload();

        HANDLE lock = ::CreateFileW(
            target.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        Expect(lock != INVALID_HANDLE_VALUE, "Acquire target lock handle without share-delete");
        if (lock != INVALID_HANDLE_VALUE)
        {
            AtomicFileWriter writer({{rootDir, FileRootKind::UserCatalog, false}});
            auto res = writer.WriteAtomic(target, payload, true);
            Expect(res.HasError() && res.Error().Code == ErrorCode::ReplaceFailed,
                "Real MoveFileExW failure on locked target returns ReplaceFailed");
            if (res.HasError())
            {
                Expect(res.Error().PlatformCode.has_value(), "ReplaceFailed carries platform error code");
            }
            ::CloseHandle(lock);
            Expect(ReadFileBytes(target) == original, "Original bytes preserved after failed replacement");
            Expect(DirectoryEntryCount(rootDir) == 1, "Temp cleaned up after failed replacement");
        }

        g_faults.Reset();
        g_faults.FailMove = true;
        AtomicFileWriter injectedWriter({{rootDir, FileRootKind::UserCatalog, false}}, FaultyOps());
        auto injected = injectedWriter.WriteAtomic(target, payload, true);
        Expect(injected.HasError() && injected.Error().Code == ErrorCode::ReplaceFailed,
            "Injected MoveFileExW failure returns ReplaceFailed");
        Expect(ReadFileBytes(target) == original, "Original bytes preserved after injected replace failure");
        Expect(DirectoryEntryCount(rootDir) == 1 && g_faults.DeleteCalls == 1,
            "Temp cleaned via ops.DeleteFileW after injected replace failure");
        g_faults.Reset();
    }

    void TestMonotonicClock()
    {
        MonotonicClock clock;
        const StarrySkies::IClock& iface = clock;
        double previous = iface.NowMilliseconds();
        bool allFinite = std::isfinite(previous) && previous >= 0.0;
        bool allNondecreasing = true;
        for (int i = 0; i < 1000; ++i)
        {
            const double current = iface.NowMilliseconds();
            if (!std::isfinite(current))
            {
                allFinite = false;
            }
            if (current < previous)
            {
                allNondecreasing = false;
            }
            previous = current;
        }
        Expect(allFinite, "Clock values finite and nonnegative");
        Expect(allNondecreasing, "Clock nondecreasing across 1000 rapid reads");

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const double afterSleep = iface.NowMilliseconds();
        Expect(std::isfinite(afterSleep) && afterSleep > previous, "Clock advances after sleep");
    }
}

int main()
{
    RunCase("result_success_and_error_access", &TestResultAccess);
    RunCase("canonical_roots_extensions_and_confinement", &TestCanonicalRoots);
    RunCase("missing_and_existing_files_and_directories", &TestMissingAndExisting);
    RunCase("nested_directory_creation", &TestNestedDirectoryCreation);
    RunCase("allowed_and_refused_deletion", &TestDeletionRules);
    RunCase("normal_atomic_write", &TestNormalAtomicWrite);
    RunCase("overwrite_refusal_preserves_bytes", &TestOverwriteRefusal);
    RunCase("atomic_replacement", &TestAtomicReplacement);
    RunCase("failed_temporary_creation_preserves_bytes", &TestFailedTempCreation);
    RunCase("failed_write_flush_close_preserves_bytes", &TestFailedWriteFlushClose);
    RunCase("failed_replacement_preserves_original_bytes", &TestFailedReplacementPreservesOriginal);
    RunCase("monotonic_clock_finite_nondecreasing", &TestMonotonicClock);

    std::cout << "CASES: " << g_casesPassed << "/" << g_casesRun
              << " CHECKS: " << g_checks
              << " FAILURES: " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
