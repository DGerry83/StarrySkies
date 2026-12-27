#include "Infrastructure/UI/DmuiGeneratorView.h"

#include "Application/Catalog/CatalogSaver.h"
#include "Application/Generation/GenerationJobQueue.h"
#include "Application/Generation/IGenerationExecutor.h"
#include "Application/Persistence/IFileSystem.h"
#include "Application/Settings/ISettingsRepository.h"
#include "Infrastructure/UI/DmuiStrings.h"

#include <DearModdingUI/CUIAPI.h>
#include <TheStars/Core/SettingDescriptor.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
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

    static_assert(noexcept(std::declval<DmuiGeneratorView&>().DrawFromBridge()));
    static_assert(noexcept(std::declval<DmuiGeneratorView&>().DrawOverlayFromBridge()));
    static_assert(noexcept(std::declval<DmuiGeneratorView&>().CancelDialogs()));
    static_assert(noexcept(DmuiGeneratorView::PageDrawThunk(nullptr)));
    static_assert(noexcept(DmuiGeneratorView::OverlayPageDrawThunk(nullptr)));
    static_assert(noexcept(DmuiGeneratorView::OpenActionThunk(nullptr)));
    static_assert(noexcept(DmuiGeneratorView::TogglePreviewActionThunk(nullptr)));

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
        try
        {
            fn();
        }
        catch (const std::exception& e)
        {
            ++g_failures;
            std::cout << "FAIL_EXCEPTION: " << name << " : " << e.what() << '\n';
        }
        catch (...)
        {
            ++g_failures;
            std::cout << "FAIL_EXCEPTION: " << name << " unknown\n";
        }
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

    void CopyStr(char* dst, std::size_t cap, const char* src) noexcept
    {
        if (cap == 0)
        {
            return;
        }
        std::size_t n = 0;
        if (src != nullptr)
        {
            n = std::strlen(src);
            if (n >= cap)
            {
                n = cap - 1;
            }
            if (n > 0)
            {
                std::memcpy(dst, src, n);
            }
        }
        dst[n] = '\0';
    }

    bool IsNearly(double a, double b, double tol = 1e-4) noexcept
    {
        return std::fabs(a - b) <= tol;
    }

    std::filesystem::path UserRootPath()
    {
        return std::filesystem::absolute(
            std::filesystem::path("build") / "chunks" / "generator-ux" / "fixture_user").lexically_normal();
    }

    std::filesystem::path GameRootPath()
    {
        return std::filesystem::absolute(
            std::filesystem::path("build") / "chunks" / "generator-ux" / "fixture_game").lexically_normal();
    }

    bool PathInside(const std::filesystem::path& path, const std::filesystem::path& root)
    {
        const auto p = std::filesystem::absolute(path).lexically_normal().wstring();
        const auto r = std::filesystem::absolute(root).lexically_normal().wstring();
        return p.size() >= r.size() && p.compare(0, r.size(), r) == 0;
    }

    Catalog MakeTestCatalog(const char* name, bool readOnly, bool inGameRoot, std::size_t starCount = 4)
    {
        Catalog catalog{};
        catalog.Metadata.DisplayName = name;
        catalog.Metadata.Origin = CatalogOrigin::Procedural;
        catalog.Metadata.ReadOnly = readOnly;
        catalog.Metadata.Rotation = EulerDegrees{10.0F, 20.0F, 30.0F};
        catalog.Metadata.HeroCount = 0;
        catalog.Stars.resize(starCount);
        for (std::size_t i = 0; i < starCount; ++i)
        {
            StarRecord& s = catalog.Stars[i];
            s.Id.Origin = CatalogOrigin::Hyg;
            s.Id.Value = i + 1;
            s.Direction = Vector3{1.0F, 0.0F, 0.0F};
            s.ApparentMagnitude = 2.5F;
            s.Color = Color3{1.0F, 1.0F, 1.0F};
            s.TemperatureK = 5778.0F;
            s.DistancePc = 10.0F;
            s.Spectral = 2;
            s.Hero = false;
        }
        catalog.SourcePath = (inGameRoot ? GameRootPath() : UserRootPath()) / (std::string(name) + ".bin");
        return catalog;
    }

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override { return Now; }
        double Now{1000.0};
    };

    class MemorySettingsRepo final : public ISettingsRepository
    {
    public:
        Result<SettingsSnapshot> Load(const std::filesystem::path&) const override
        {
            return Result<SettingsSnapshot>::Success(stored);
        }
        Result<SaveReceipt> Save(const std::filesystem::path& path, const SettingsSnapshot& snapshot) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            saved = snapshot;
            lastSavePath = path;
            ++saveCalls;
            return Result<SaveReceipt>::Success(SaveReceipt{path, 512u, saveCalls > 1});
        }
        Result<BackupReceipt> Backup(const std::filesystem::path& path) const override
        {
            return Result<BackupReceipt>::Success(BackupReceipt{path, path, 512u, false});
        }

        SettingsSnapshot stored{};
        mutable std::mutex mutex;
        mutable SettingsSnapshot saved{};
        mutable std::filesystem::path lastSavePath{};
        mutable int saveCalls{0};
    };

    class MemoryFileSystem final : public IFileSystem
    {
    public:
        bool Exists(const std::filesystem::path& path) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            return existing.count(path.lexically_normal()) > 0u;
        }
        bool IsDirectory(const std::filesystem::path&) const override { return false; }
        Result<Unit> CreateDirectories(const std::filesystem::path& path) override
        {
            std::lock_guard<std::mutex> lock(mutex);
            dirsCreated.push_back(path);
            return Result<Unit>::Success(Unit{});
        }
        Result<FileLocation> Canonical(const std::filesystem::path& path) const override
        {
            const auto abs = std::filesystem::absolute(path).lexically_normal();
            const FileRootKind kind = PathInside(abs, UserRootPath()) ? FileRootKind::UserCatalog : FileRootKind::BuiltIn;
            return Result<FileLocation>::Success(FileLocation{kind, abs, abs.extension().wstring()});
        }
        Result<Unit> DeleteFile(const std::filesystem::path&) override
        {
            return Result<Unit>::Success(Unit{});
        }

        mutable std::mutex mutex;
        std::map<std::filesystem::path, bool> existing;
        std::vector<std::filesystem::path> dirsCreated;
    };

    class MemoryCatalogRepo final : public ICatalogRepository
    {
    public:
        Result<Catalog> Load(const std::filesystem::path& path) const override
        {
            {
                std::unique_lock<std::mutex> blockLock(blockMutex);
                if (blockNextLoad)
                {
                    loadBlockedEntered = true;
                    blockCv.notify_all();
                    blockCv.wait(blockLock, [this]() { return !blockNextLoad; });
                }
            }
            std::lock_guard<std::mutex> lock(mutex);
            ++loadCalls;
            lastLoadedPath = path;
            if (!loadOk)
            {
                return Result<Catalog>::Failure(Error{ErrorCode::NotFound, "missing test catalog", path, std::nullopt, std::nullopt, std::nullopt});
            }
            Catalog copy = nextLoadCatalog;
            copy.SourcePath = path;
            return Result<Catalog>::Success(std::move(copy));
        }
        Result<SaveReceipt> Save(const std::filesystem::path& path, const Catalog& catalog, bool overwrite) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++saveCalls;
            savedPaths.push_back(path);
            lastSavedCatalog = catalog;
            lastSaveOverwrite = overwrite;
            return Result<SaveReceipt>::Success(SaveReceipt{path, 2048u, overwrite});
        }
        Result<CatalogSummaryList> Enumerate(const std::filesystem::path& directory) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            CatalogSummaryList list;
            if (PathInside(directory, UserRootPath()) && directory.lexically_normal() != UserRootPath())
            {
                return Result<CatalogSummaryList>::Failure(Error{ErrorCode::NotFound, "not dir", directory, std::nullopt, std::nullopt, std::nullopt});
            }
            CatalogMetadataEntry entry{};
            entry.Path = UserRootPath() / "Existing.bin";
            entry.Metadata.DisplayName = "Existing";
            list.push_back(entry);
            return Result<CatalogSummaryList>::Success(std::move(list));
        }
        Result<Unit> Delete(const std::filesystem::path&) override
        {
            return Result<Unit>::Success(Unit{});
        }

        mutable std::mutex mutex;
        mutable int loadCalls{0};
        mutable int saveCalls{0};
        mutable bool loadOk{true};
        Catalog nextLoadCatalog{};
        mutable std::filesystem::path lastLoadedPath{};
        mutable std::filesystem::path lastLoadedAnyPath{};
        mutable std::vector<std::filesystem::path> savedPaths;
        mutable Catalog lastSavedCatalog{};
        mutable bool lastSaveOverwrite{false};
        mutable std::mutex blockMutex;
        mutable std::condition_variable blockCv;
        bool blockNextLoad{false};
        mutable bool loadBlockedEntered{false};
    };

    class MemoryRecipeRepo final : public IRecipeRepository
    {
    public:
        Result<GenerationRecipe> Load(const std::filesystem::path& path) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++loadCalls;
            loadedPaths.push_back(path);
            if (!loadOk)
            {
                return Result<GenerationRecipe>::Failure(Error{ErrorCode::InvalidArgument, "bad recipe", path, std::nullopt, std::nullopt, std::nullopt});
            }
            return Result<GenerationRecipe>::Success(loadedRecipe);
        }
        Result<SaveReceipt> Save(const std::filesystem::path& path, const GenerationRecipe& recipe, bool overwrite) const override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++saveCalls;
            savedPaths.push_back(path);
            savedRecipes.push_back(recipe);
            savedOverwrites.push_back(overwrite);
            return Result<SaveReceipt>::Success(SaveReceipt{path, 300u, overwrite});
        }

        mutable std::mutex mutex;
        GenerationRecipe loadedRecipe{};
        bool loadOk{true};
        mutable int loadCalls{0};
        mutable int saveCalls{0};
        mutable std::vector<std::filesystem::path> loadedPaths;
        mutable std::vector<std::filesystem::path> savedPaths;
        mutable std::vector<GenerationRecipe> savedRecipes;
        mutable std::vector<bool> savedOverwrites;
    };

    class FakeExecutor final : public IGenerationExecutor
    {
    public:
        Result<Unit> Start(GenerationJobId jobId, const GenerationRecipe& recipe, GenerationCompletionCallback completion) override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++startCalls;
            lastJobId = jobId;
            lastRecipe = recipe;
            callback = std::move(completion);
            return Result<Unit>::Success(Unit{});
        }
        void Cancel(GenerationJobId jobId) noexcept override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++cancelCalls;
            lastCancelledJobId = jobId;
        }
        void Shutdown() noexcept override
        {
            std::lock_guard<std::mutex> lock(mutex);
            ++shutdownCalls;
        }

        void CompleteSuccess(const Catalog& catalog)
        {
            GenerationCompletionCallback cb;
            GenerationJobId id = 0;
            {
                std::lock_guard<std::mutex> lock(mutex);
                cb = callback;
                id = lastJobId;
                callback = nullptr;
            }
            if (cb)
            {
                cb(GenerationCompletion{id, Result<Catalog>::Success(catalog)});
            }
        }

        void CompleteCancelled()
        {
            GenerationCompletionCallback cb;
            GenerationJobId id = 0;
            {
                std::lock_guard<std::mutex> lock(mutex);
                cb = callback;
                id = lastJobId;
                callback = nullptr;
            }
            if (cb)
            {
                cb(GenerationCompletion{id, Result<Catalog>::Failure(
                    Error{ErrorCode::Cancelled, "cancelled", std::nullopt, std::nullopt, std::nullopt, std::nullopt})});
            }
        }

        std::mutex mutex;
        int startCalls{0};
        int cancelCalls{0};
        int shutdownCalls{0};
        GenerationJobId lastJobId{0};
        GenerationJobId lastCancelledJobId{0};
        GenerationRecipe lastRecipe{};
        GenerationCompletionCallback callback{};
    };

    class RecordingUiPreview final : public IUiPreview
    {
    public:
        Result<Unit> ShowPreview(const Catalog& catalog) override
        {
            ++showCalls;
            lastShown = catalog.Metadata.DisplayName;
            return Result<Unit>::Success(Unit{});
        }
        Result<Unit> RevertPreview(const Catalog& previousCatalog) override
        {
            ++revertCalls;
            lastReverted = previousCatalog.Metadata.DisplayName;
            return Result<Unit>::Success(Unit{});
        }
        Unit ShowProgress(std::optional<double> progress) noexcept override
        {
            lastProgress = progress;
            return Unit{};
        }

        int showCalls{0};
        int revertCalls{0};
        std::string lastShown{};
        std::string lastReverted{};
        std::optional<double> lastProgress{};
    };

    struct FieldRec
    {
        char id[64]{};
        char label[256]{};
        char description[512]{};
        bool hasDescription{false};
        uint32_t visible{0};
        DMUI_Result result{DMUI_RESULT_OK};
        int serial{0};
    };

    struct ScalarRec
    {
        char fieldId[64]{};
        char widgetId[64]{};
        uint32_t dataType{0};
        double value{0};
        double minValue{0};
        double maxValue{0};
        bool disabled{false};
        bool stepPresent{false};
        int stepInt{0};
    };

    struct InputTextRec
    {
        char fieldId[64]{};
        char label[64]{};
        char value[256]{};
        bool disabled{false};
    };

    struct ButtonRec
    {
        char label[256]{};
        bool disabled{false};
        bool pressedReturned{false};
    };

    struct CheckboxRec
    {
        char label[64]{};
        uint32_t value{0};
        bool disabled{false};
    };

    enum class DialogScript : uint32_t
    {
        Pending = 0,
        SubmitOnce,
        CancelOnce,
        PollError
    };

    struct UiHostRt
    {
        DMUI_HostAPI api{};
        DMUI_UIAPI ui{};

        uint32_t maxSupportedMinor{2};
        bool modulePresent{true};
        bool registrationOpen{true};
        DMUI_ClientDescriptor clientDesc{};
        DMUI_ClientHandle clientHandle{0x101};
        DMUI_PageHandle nextPageHandle{0x201};
        DMUI_ActionHandle nextActionHandle{0x301};

        struct RegPage { DMUI_PageDescriptor desc; DMUI_PageHandle handle; } regPages[16]{};
        int regPageCount{0};
        struct RegAction { DMUI_ActionDescriptor desc; DMUI_ActionHandle handle; } regActions[16]{};
        int regActionCount{0};
        std::vector<std::string> eventLog;

        FieldRec fields[128]{};
        int fieldCount{0};
        int fieldDepth{0};
        int beginFieldCalls{0};
        int endFieldCalls{0};
        int unbalancedEndFields{0};
        int visibleFieldBegins{0};
        bool forceFieldInvisible{false};
        DMUI_Result beginFieldResult{DMUI_RESULT_OK};
        char activeFieldId[64]{};

        int disabledDepth{0};
        uint32_t disabledStack[64]{};
        int disabledStackTop{0};
        int beginDisabledCalls{0};
        int endDisabledCalls{0};
        int unbalancedEndDisabled{0};
        int pushIdCalls{0};
        int popIdCalls{0};
        int idDepth{0};
        int unbalancedPopId{0};
        char pushedIds[8][64]{};

        ScalarRec sliders[64]{};
        int sliderCount{0};
        ScalarRec inputs[16]{};
        int inputCount{0};
        InputTextRec inputTexts[16]{};
        int inputTextCount{0};
        ButtonRec buttons[40]{};
        int buttonCount{0};
        CheckboxRec checkboxes[8]{};
        int checkboxCount{0};
        char textLines[256][1200]{};
        int textCount{0};
        char sectionHeaders[16][256]{};
        int headerSerial[16]{};
        int sectionHeaderCount{0};
        int drawSerial{0};
        char feedbackFields[32][64]{};
        char feedbackMessages[32][1024]{};
        int feedbackCount{0};

        int progressBarCalls{0};
        float lastProgressFraction{0.0F};
        char lastProgressOverlay[256]{};

        char editFieldId[64]{};
        bool editHasInt{false};
        bool editHasFloat{false};
        int editIntValue{0};
        float editFloatValue{0.0F};
        bool editApplied{false};

        char inputTextLabel[64]{};
        char inputTextValue[256]{};
        bool inputTextApplied{false};

        char buttonLabel[256]{};
        bool buttonClicked{false};

        char checkboxLabel[64]{};
        uint32_t checkboxNewValue{0};
        bool checkboxToggled{false};

        bool forceDisabledEditChange{false};

        int resolveTextCalls{0};
        bool resolveHostNotReady{false};
        bool resolveMissingKey{false};
        bool customResolvePrefix{false};
        bool failResolveAll{false};

        DMUI_Result dialogRequestResult{DMUI_RESULT_OK};
        DMUI_DialogHandle nextDialogHandle{0x901};
        DMUI_DialogHandle openDialogHandle{DMUI_INVALID_DIALOG_HANDLE};
        DMUI_DialogKind lastDialogKind{DMUI_DIALOG_KIND_CONFIRM};
        char lastDialogTitle[512]{};
        char lastDialogBody[1024]{};
        char lastAcceptLabel[256]{};
        char lastCancelLabel[256]{};
        int requestDialogCalls{0};
        int pollDialogCalls{0};
        int pollDialogInvalidBufferCalls{0};
        bool lastPollTextNonNull{false};
        uint32_t lastPollTextCapacity{0};
        uint32_t requiredDialogTextBytes{0};
        int resolveDialogCalls{0};
        int cancelDialogCalls{0};
        uint64_t lastResolveSubmission{0};
        uint32_t lastResolveAccepted{0};
        bool lastResolveErrorNull{true};
        DialogScript dialogScript{DialogScript::Pending};
        bool submittedAwaitingCompleted{false};

        int selectPageCalls{0};
        DMUI_PageHandle lastSelectedPage{DMUI_INVALID_PAGE_HANDLE};
        int configureOverlayCalls{0};
        DMUI_Result configureOverlayResult{DMUI_RESULT_OK};
        DMUI_ManagedOverlayOptions lastOverlayOptions{};
        DMUI_PageHandle lastConfiguredOverlay{DMUI_INVALID_PAGE_HANDLE};
        int requestFrameCalls{0};
        int releaseFrameCalls{0};
        DMUI_Result requestFrameResult{DMUI_RESULT_OK};
        DMUI_PageHandle lastFramePage{DMUI_INVALID_PAGE_HANDLE};
        int requestFocusCalls{0};
        int releaseFocusCalls{0};
        int queryFocusCalls{0};
        DMUI_Result requestFocusResult{DMUI_RESULT_OK};
        DMUI_PageHandle lastFocusPage{DMUI_INVALID_PAGE_HANDLE};
        uint32_t focusQueryFocused{0};
        DMUI_OverlayFocusEndReason focusQueryEndReason{DMUI_OVERLAY_FOCUS_END_NONE};

        void ResetFrame() noexcept
        {
            fieldCount = 0;
            beginFieldCalls = 0;
            endFieldCalls = 0;
            unbalancedEndFields = 0;
            visibleFieldBegins = 0;
            disabledDepth = 0;
            disabledStackTop = 0;
            beginDisabledCalls = 0;
            endDisabledCalls = 0;
            unbalancedEndDisabled = 0;
            pushIdCalls = 0;
            popIdCalls = 0;
            idDepth = 0;
            unbalancedPopId = 0;
            sliderCount = 0;
            inputCount = 0;
            inputTextCount = 0;
            buttonCount = 0;
            checkboxCount = 0;
            textCount = 0;
            sectionHeaderCount = 0;
            drawSerial = 0;
            feedbackCount = 0;
            progressBarCalls = 0;
            editApplied = false;
            inputTextApplied = false;
            buttonClicked = false;
            checkboxToggled = false;
            activeFieldId[0] = '\0';
        }

        void ClearPendingActions() noexcept
        {
            editFieldId[0] = '\0';
            editHasInt = false;
            editHasFloat = false;
            inputTextLabel[0] = '\0';
            buttonLabel[0] = '\0';
            checkboxLabel[0] = '\0';
            forceDisabledEditChange = false;
        }

        int CountFieldOccurrences(const char* id) const noexcept
        {
            int count = 0;
            for (int i = 0; i < fieldCount; ++i)
            {
                if (std::strcmp(fields[i].id, id) == 0)
                {
                    ++count;
                }
            }
            return count;
        }

        const FieldRec* FindField(const char* id) const noexcept
        {
            for (int i = 0; i < fieldCount; ++i)
            {
                if (std::strcmp(fields[i].id, id) == 0)
                {
                    return &fields[i];
                }
            }
            return nullptr;
        }

        const ScalarRec* FindSlider(const char* fieldId) const noexcept
        {
            for (int i = 0; i < sliderCount; ++i)
            {
                if (std::strcmp(sliders[i].fieldId, fieldId) == 0)
                {
                    return &sliders[i];
                }
            }
            return nullptr;
        }

        const ScalarRec* FindInput(const char* fieldId) const noexcept
        {
            for (int i = 0; i < inputCount; ++i)
            {
                if (std::strcmp(inputs[i].fieldId, fieldId) == 0)
                {
                    return &inputs[i];
                }
            }
            return nullptr;
        }

        int FindButton(const char* label) const noexcept
        {
            for (int i = 0; i < buttonCount; ++i)
            {
                if (std::strcmp(buttons[i].label, label) == 0)
                {
                    return i;
                }
            }
            return -1;
        }

        bool HasTextContaining(const char* needle) const noexcept
        {
            for (int i = 0; i < textCount; ++i)
            {
                if (std::strstr(textLines[i], needle) != nullptr)
                {
                    return true;
                }
            }
            return false;
        }
    };

    UiHostRt* g_rt = nullptr;

    bool ReadScalarVal(uint32_t dataType, const void* p, double& out)
    {
        if (dataType == DMUI_UI_DATA_TYPE_FLOAT)
        {
            out = static_cast<double>(*static_cast<const float*>(p));
            return true;
        }
        if (dataType == DMUI_UI_DATA_TYPE_S32)
        {
            out = static_cast<double>(*static_cast<const int*>(p));
            return true;
        }
        return false;
    }

    void WriteScalarVal(uint32_t dataType, void* p, double v)
    {
        if (dataType == DMUI_UI_DATA_TYPE_FLOAT)
        {
            *static_cast<float*>(p) = static_cast<float>(v);
        }
        else if (dataType == DMUI_UI_DATA_TYPE_S32)
        {
            *static_cast<int*>(p) = static_cast<int>(v);
        }
    }
}

namespace
{
    HMODULE WINAPI ViewFakeGetModuleHandleW(const wchar_t* name)
    {
        if (g_rt == nullptr || !g_rt->modulePresent || name == nullptr
            || std::wcscmp(name, L"DearModdingUI.dll") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x66660000));
    }

    const DMUI_HostAPI* DMUI_CALL ViewFakeGetApi(uint32_t requestedAbi) noexcept
    {
        if (g_rt == nullptr)
        {
            return nullptr;
        }
        if (DMUI_ABI_VERSION_MAJOR(requestedAbi) != DMUI_ABI_MAJOR
            || DMUI_ABI_VERSION_MINOR(requestedAbi) > g_rt->maxSupportedMinor)
        {
            return nullptr;
        }
        g_rt->api.abiMajor = DMUI_ABI_MAJOR;
        return &g_rt->api;
    }

    FARPROC WINAPI ViewFakeGetProcAddress(HMODULE, const char* symbol)
    {
        if (g_rt == nullptr || symbol == nullptr || std::strcmp(symbol, "DMUI_GetAPI") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<FARPROC>(&ViewFakeGetApi);
    }

    DMUI_Result DMUI_CALL VFRegisterClient(const DMUI_ClientDescriptor* desc, DMUI_ClientHandle* out) noexcept
    {
        if (g_rt == nullptr || desc == nullptr || out == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (!g_rt->registrationOpen)
        {
            return DMUI_RESULT_REGISTRATION_CLOSED;
        }
        g_rt->clientDesc = *desc;
        *out = g_rt->clientHandle;
        g_rt->eventLog.push_back("client");
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFRegisterCategory(DMUI_ClientHandle, const DMUI_CategoryDescriptor*) noexcept
    {
        if (g_rt == nullptr || !g_rt->registrationOpen)
        {
            return DMUI_RESULT_REGISTRATION_CLOSED;
        }
        g_rt->eventLog.push_back("category");
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFRegisterPage(DMUI_ClientHandle, const DMUI_PageDescriptor* desc, DMUI_PageHandle* out) noexcept
    {
        if (g_rt == nullptr || desc == nullptr || out == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (!g_rt->registrationOpen)
        {
            return DMUI_RESULT_REGISTRATION_CLOSED;
        }
        if (g_rt->regPageCount < 16)
        {
            DMUI_PageHandle h = g_rt->nextPageHandle++;
            g_rt->regPages[g_rt->regPageCount].desc = *desc;
            g_rt->regPages[g_rt->regPageCount].handle = h;
            *out = h;
            ++g_rt->regPageCount;
        }
        g_rt->eventLog.push_back(std::string("page:") + desc->id);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFRegisterAction(DMUI_ClientHandle, const DMUI_ActionDescriptor* desc, DMUI_ActionHandle* out) noexcept
    {
        if (g_rt == nullptr || desc == nullptr || out == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (!g_rt->registrationOpen)
        {
            return DMUI_RESULT_REGISTRATION_CLOSED;
        }
        if (g_rt->regActionCount < 16)
        {
            DMUI_ActionHandle h = g_rt->nextActionHandle++;
            g_rt->regActions[g_rt->regActionCount].desc = *desc;
            g_rt->regActions[g_rt->regActionCount].handle = h;
            *out = h;
            ++g_rt->regActionCount;
        }
        g_rt->eventLog.push_back(std::string("action:") + desc->id);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFQueryState(DMUI_HostStateInfo* state) noexcept
    {
        if (g_rt == nullptr || state == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *state = DMUI_HostStateInfo{};
        state->state = DMUI_HOST_STATE_READY;
        state->registrationOpen = g_rt->registrationOpen ? 1u : 0u;
        state->clientCount = 1u;
        state->pageCount = static_cast<uint32_t>(g_rt->regPageCount);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFReportDiagnostic(DMUI_ClientHandle, const DMUI_DiagnosticDescriptor*) noexcept
    {
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFResolveText(const char* owner, const char* key, char* buffer, uint32_t capacity, uint32_t* required) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        ++g_rt->resolveTextCalls;
        if (owner == nullptr || std::strcmp(owner, "StarrySkies") != 0)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (g_rt->resolveHostNotReady)
        {
            return DMUI_RESULT_HOST_NOT_READY;
        }

        char built[512]{};
        const char* text = nullptr;
        if (g_rt->customResolvePrefix)
        {
            std::snprintf(built, sizeof(built), "T:%s", key != nullptr ? key : "");
            text = built;
        }
        else if (!g_rt->failResolveAll && !g_rt->resolveMissingKey)
        {
            text = DmuiStrings::EnglishCStr(key != nullptr ? key : "");
            if (text[0] == '\0')
            {
                return DMUI_RESULT_TEXT_NOT_FOUND;
            }
        }
        else
        {
            return DMUI_RESULT_TEXT_NOT_FOUND;
        }

        const uint32_t needed = static_cast<uint32_t>(std::strlen(text) + 1);
        if (required != nullptr)
        {
            *required = needed;
        }
        if (buffer == nullptr || capacity < needed)
        {
            return DMUI_RESULT_BUFFER_TOO_SMALL;
        }
        std::memcpy(buffer, text, needed);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFBeginField(DMUI_ClientHandle, const char* id, const char* label, const char* desc, const DMUI_FieldBeginOptions*, uint32_t* outVisible) noexcept
    {
        if (g_rt == nullptr || outVisible == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->beginFieldCalls;
        if (g_rt->beginFieldResult != DMUI_RESULT_OK)
        {
            *outVisible = 0u;
            return g_rt->beginFieldResult;
        }
        uint32_t visible = g_rt->forceFieldInvisible ? 0u : 1u;
        const int serial = ++g_rt->drawSerial;
        if (g_rt->fieldCount < 128)
        {
            auto& rec = g_rt->fields[g_rt->fieldCount];
            CopyStr(rec.id, sizeof(rec.id), id);
            CopyStr(rec.label, sizeof(rec.label), label);
            rec.hasDescription = desc != nullptr;
            CopyStr(rec.description, sizeof(rec.description), desc);
            rec.visible = visible;
            rec.result = g_rt->beginFieldResult;
            rec.serial = serial;
            ++g_rt->fieldCount;
        }
        if (visible != 0u)
        {
            ++g_rt->visibleFieldBegins;
            ++g_rt->fieldDepth;
            CopyStr(g_rt->activeFieldId, sizeof(g_rt->activeFieldId), id);
        }
        *outVisible = visible;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFEndField(DMUI_ClientHandle, const DMUI_FieldEndOptions*, uint32_t* resetPressed) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->endFieldCalls;
        if (g_rt->fieldDepth <= 0)
        {
            ++g_rt->unbalancedEndFields;
        }
        else
        {
            --g_rt->fieldDepth;
        }
        g_rt->activeFieldId[0] = '\0';
        if (resetPressed != nullptr)
        {
            *resetPressed = 0u;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFBeginDisabled(DMUI_ClientHandle, uint32_t disabled) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->beginDisabledCalls;
        if (g_rt->disabledStackTop < 64)
        {
            g_rt->disabledStack[g_rt->disabledStackTop++] = disabled;
        }
        if (disabled != 0u)
        {
            ++g_rt->disabledDepth;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFEndDisabled(DMUI_ClientHandle) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->endDisabledCalls;
        if (g_rt->disabledStackTop <= 0)
        {
            ++g_rt->unbalancedEndDisabled;
            return DMUI_RESULT_OK;
        }
        const uint32_t popped = g_rt->disabledStack[--g_rt->disabledStackTop];
        if (popped != 0u && g_rt->disabledDepth > 0)
        {
            --g_rt->disabledDepth;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFPushID(DMUI_ClientHandle, const char* id) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const int slot = g_rt->pushIdCalls % 8;
        CopyStr(g_rt->pushedIds[slot], sizeof(g_rt->pushedIds[slot]), id);
        ++g_rt->pushIdCalls;
        ++g_rt->idDepth;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFPopID(DMUI_ClientHandle) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->popIdCalls;
        if (g_rt->idDepth <= 0)
        {
            ++g_rt->unbalancedPopId;
        }
        else
        {
            --g_rt->idDepth;
        }
        return DMUI_RESULT_OK;
    }

    bool DisabledActive(const UiHostRt& rt) noexcept
    {
        return rt.disabledDepth > 0;
    }

    DMUI_Result DMUI_CALL VFSliderScalar(DMUI_ClientHandle, const char* label, uint32_t dataType, void* data, uint32_t dataSize, const void* minP, uint32_t minSize, const void* maxP, uint32_t maxSize, const char*, DMUI_UISliderFlags, uint32_t* changed) noexcept
    {
        if (g_rt == nullptr || data == nullptr || changed == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *changed = 0u;
        const bool disabled = DisabledActive(*g_rt);
        if (g_rt->sliderCount < 64)
        {
            auto& rec = g_rt->sliders[g_rt->sliderCount];
            CopyStr(rec.fieldId, sizeof(rec.fieldId), g_rt->activeFieldId);
            CopyStr(rec.widgetId, sizeof(rec.widgetId), label);
            rec.dataType = dataType;
            ReadScalarVal(dataType, data, rec.value);
            double mn = 0, mx = 0;
            ReadScalarVal(dataType, minP, mn);
            ReadScalarVal(dataType, maxP, mx);
            rec.minValue = mn;
            rec.maxValue = mx;
            rec.disabled = disabled;
            rec.stepPresent = false;
            ++g_rt->sliderCount;
        }
        (void)dataSize; (void)minSize; (void)maxSize;

        if (g_rt->editFieldId[0] != '\0' && !g_rt->editApplied
            && std::strcmp(g_rt->activeFieldId, g_rt->editFieldId) == 0
            && (!disabled || g_rt->forceDisabledEditChange))
        {
            const double v = g_rt->editHasInt
                ? static_cast<double>(g_rt->editIntValue)
                : static_cast<double>(g_rt->editFloatValue);
            WriteScalarVal(dataType, data, v);
            *changed = 1u;
            g_rt->editApplied = true;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFInputScalar(DMUI_ClientHandle, const char* label, uint32_t dataType, void* data, uint32_t dataSize, const void* step, uint32_t stepSize, const void* fastStep, uint32_t, const char*, DMUI_UIInputTextFlags, uint32_t* changed) noexcept
    {
        if (g_rt == nullptr || data == nullptr || changed == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *changed = 0u;
        const bool disabled = DisabledActive(*g_rt);
        if (g_rt->inputCount < 16)
        {
            auto& rec = g_rt->inputs[g_rt->inputCount];
            CopyStr(rec.fieldId, sizeof(rec.fieldId), g_rt->activeFieldId);
            CopyStr(rec.widgetId, sizeof(rec.widgetId), label);
            rec.dataType = dataType;
            ReadScalarVal(dataType, data, rec.value);
            rec.minValue = 0.0;
            rec.maxValue = 0.0;
            rec.disabled = disabled;
            rec.stepPresent = step != nullptr && stepSize >= sizeof(int);
            rec.stepInt = step != nullptr ? *static_cast<const int*>(step) : 0;
            ++g_rt->inputCount;
        }
        (void)dataSize; (void)fastStep;

        if (g_rt->editFieldId[0] != '\0' && !g_rt->editApplied
            && std::strcmp(g_rt->activeFieldId, g_rt->editFieldId) == 0
            && (!disabled || g_rt->forceDisabledEditChange))
        {
            const double v = g_rt->editHasInt
                ? static_cast<double>(g_rt->editIntValue)
                : static_cast<double>(g_rt->editFloatValue);
            WriteScalarVal(dataType, data, v);
            *changed = 1u;
            g_rt->editApplied = true;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFInputText(DMUI_ClientHandle, const char* label, char* buffer, uint32_t capacity, DMUI_UIInputTextFlags, uint32_t* changed) noexcept
    {
        if (g_rt == nullptr || buffer == nullptr || changed == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *changed = 0u;
        const bool disabled = DisabledActive(*g_rt);
        if (g_rt->inputTextLabel[0] != '\0' && !g_rt->inputTextApplied
            && std::strcmp(label, g_rt->inputTextLabel) == 0 && !disabled)
        {
            CopyStr(buffer, capacity, g_rt->inputTextValue);
            *changed = 1u;
            g_rt->inputTextApplied = true;
        }
        if (g_rt->inputTextCount < 16)
        {
            auto& rec = g_rt->inputTexts[g_rt->inputTextCount];
            CopyStr(rec.fieldId, sizeof(rec.fieldId), g_rt->activeFieldId);
            CopyStr(rec.label, sizeof(rec.label), label);
            CopyStr(rec.value, sizeof(rec.value), buffer);
            rec.disabled = disabled;
            ++g_rt->inputTextCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFButton(DMUI_ClientHandle, const char* label, DMUI_Vec2, uint32_t* pressed) noexcept
    {
        if (g_rt == nullptr || pressed == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *pressed = 0u;
        const bool disabled = DisabledActive(*g_rt);
        if (g_rt->buttonCount < 40)
        {
            auto& rec = g_rt->buttons[g_rt->buttonCount];
            CopyStr(rec.label, sizeof(rec.label), label);
            rec.disabled = disabled;
            rec.pressedReturned = false;
            ++g_rt->buttonCount;
        }
        if (g_rt->buttonLabel[0] != '\0' && !g_rt->buttonClicked
            && std::strcmp(label, g_rt->buttonLabel) == 0)
        {
            g_rt->buttonClicked = true;
            if (!disabled)
            {
                *pressed = 1u;
                if (g_rt->buttonCount > 0)
                {
                    g_rt->buttons[g_rt->buttonCount - 1].pressedReturned = true;
                }
            }
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFCheckbox(DMUI_ClientHandle, const char* label, uint32_t* value, uint32_t* changed) noexcept
    {
        if (g_rt == nullptr || value == nullptr || changed == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *changed = 0u;
        const bool disabled = DisabledActive(*g_rt);
        if (g_rt->checkboxCount < 8)
        {
            auto& rec = g_rt->checkboxes[g_rt->checkboxCount];
            CopyStr(rec.label, sizeof(rec.label), label);
            rec.value = *value;
            rec.disabled = disabled;
            ++g_rt->checkboxCount;
        }
        if (g_rt->checkboxLabel[0] != '\0' && !g_rt->checkboxToggled
            && std::strcmp(label, g_rt->checkboxLabel) == 0 && !disabled)
        {
            *value = g_rt->checkboxNewValue;
            *changed = 1u;
            g_rt->checkboxToggled = true;
            if (g_rt->checkboxCount > 0)
            {
                g_rt->checkboxes[g_rt->checkboxCount - 1].value = *value;
            }
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFText(DMUI_ClientHandle, const char* text, size_t textLength) noexcept
    {
        if (g_rt == nullptr || text == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (g_rt->textCount < 256)
        {
            char temp[1200]{};
            const std::size_t cap = sizeof(temp) - 1;
            const std::size_t n = textLength < cap ? textLength : cap;
            std::memcpy(temp, text, n);
            temp[n] = '\0';
            CopyStr(g_rt->textLines[g_rt->textCount], 1200, temp);
            ++g_rt->textCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFDrawSectionHeader(DMUI_ClientHandle, const char* label, uint32_t) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (g_rt->sectionHeaderCount < 16)
        {
            CopyStr(g_rt->sectionHeaders[g_rt->sectionHeaderCount], 256, label);
            g_rt->headerSerial[g_rt->sectionHeaderCount] = ++g_rt->drawSerial;
            ++g_rt->sectionHeaderCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFSetFieldFeedback(DMUI_ClientHandle, const DMUI_FieldFeedback* feedback) noexcept
    {
        if (g_rt == nullptr || feedback == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (g_rt->feedbackCount < 32)
        {
            CopyStr(g_rt->feedbackFields[g_rt->feedbackCount], 64, g_rt->activeFieldId);
            CopyStr(g_rt->feedbackMessages[g_rt->feedbackCount], 1024, feedback->message);
            ++g_rt->feedbackCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFProgressBar(DMUI_ClientHandle, float fraction, DMUI_Vec2, const char* overlay, size_t overlayLength) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->progressBarCalls;
        g_rt->lastProgressFraction = fraction;
        const std::size_t n = overlayLength < 255u ? overlayLength : 255u;
        if (overlay != nullptr && n > 0)
        {
            std::memcpy(g_rt->lastProgressOverlay, overlay, n);
            g_rt->lastProgressOverlay[n] = '\0';
        }
        else
        {
            g_rt->lastProgressOverlay[0] = '\0';
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFRequestDialog(DMUI_ClientHandle, const DMUI_DialogDescriptor* desc, DMUI_DialogHandle* out) noexcept
    {
        if (g_rt == nullptr || desc == nullptr || out == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->requestDialogCalls;
        *out = DMUI_INVALID_DIALOG_HANDLE;
        if (g_rt->dialogRequestResult != DMUI_RESULT_OK)
        {
            return g_rt->dialogRequestResult;
        }
        if (g_rt->openDialogHandle != DMUI_INVALID_DIALOG_HANDLE)
        {
            return DMUI_RESULT_BUSY;
        }
        g_rt->openDialogHandle = g_rt->nextDialogHandle++;
        *out = g_rt->openDialogHandle;
        g_rt->lastDialogKind = desc->kind;
        CopyStr(g_rt->lastDialogTitle, sizeof(g_rt->lastDialogTitle), desc->title);
        CopyStr(g_rt->lastDialogBody, sizeof(g_rt->lastDialogBody), desc->body);
        CopyStr(g_rt->lastAcceptLabel, sizeof(g_rt->lastAcceptLabel), desc->acceptLabel);
        CopyStr(g_rt->lastCancelLabel, sizeof(g_rt->lastCancelLabel), desc->cancelLabel);
        g_rt->submittedAwaitingCompleted = false;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFPollDialogEvent(DMUI_ClientHandle, DMUI_DialogHandle handle, DMUI_DialogEvent* event, char* textBuffer, uint32_t textCapacity) noexcept
    {
        if (g_rt == nullptr || event == nullptr || handle != g_rt->openDialogHandle)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->pollDialogCalls;
        *event = DMUI_DialogEvent{};
        g_rt->lastPollTextNonNull = textBuffer != nullptr;
        g_rt->lastPollTextCapacity = textCapacity;
        if (textBuffer == nullptr || textCapacity == 0)
        {
            ++g_rt->pollDialogInvalidBufferCalls;
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        textBuffer[0] = '\0';
        if (g_rt->requiredDialogTextBytes > textCapacity)
        {
            event->kind = DMUI_DIALOG_EVENT_PENDING;
            event->requiredTextCapacity = g_rt->requiredDialogTextBytes;
            return DMUI_RESULT_BUFFER_TOO_SMALL;
        }
        if (g_rt->dialogScript == DialogScript::PollError)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
        if (g_rt->dialogScript == DialogScript::CancelOnce)
        {
            event->kind = DMUI_DIALOG_EVENT_CANCELLED;
            g_rt->dialogScript = DialogScript::Pending;
            g_rt->openDialogHandle = DMUI_INVALID_DIALOG_HANDLE;
            g_rt->submittedAwaitingCompleted = false;
            return DMUI_RESULT_OK;
        }
        if (g_rt->dialogScript == DialogScript::SubmitOnce)
        {
            if (g_rt->submittedAwaitingCompleted)
            {
                event->kind = DMUI_DIALOG_EVENT_COMPLETED;
                g_rt->dialogScript = DialogScript::Pending;
                g_rt->submittedAwaitingCompleted = false;
                g_rt->openDialogHandle = DMUI_INVALID_DIALOG_HANDLE;
            }
            else
            {
                event->kind = DMUI_DIALOG_EVENT_SUBMITTED;
                event->submissionId = 77u;
            }
            return DMUI_RESULT_OK;
        }
        event->kind = DMUI_DIALOG_EVENT_PENDING;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFResolveDialogSubmission(DMUI_ClientHandle, DMUI_DialogHandle handle, uint64_t submissionId, uint32_t accepted, const char* error) noexcept
    {
        if (g_rt == nullptr || handle != g_rt->openDialogHandle)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->resolveDialogCalls;
        g_rt->lastResolveSubmission = submissionId;
        g_rt->lastResolveAccepted = accepted;
        g_rt->lastResolveErrorNull = error == nullptr;
        g_rt->submittedAwaitingCompleted = true;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFCancelDialog(DMUI_ClientHandle, DMUI_DialogHandle handle) noexcept
    {
        if (g_rt == nullptr || handle != g_rt->openDialogHandle)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->cancelDialogCalls;
        g_rt->openDialogHandle = DMUI_INVALID_DIALOG_HANDLE;
        g_rt->dialogScript = DialogScript::Pending;
        g_rt->submittedAwaitingCompleted = false;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFSelectPage(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->selectPageCalls;
        g_rt->lastSelectedPage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFConfigureOverlay(DMUI_ClientHandle, DMUI_PageHandle page, const DMUI_ManagedOverlayOptions* options) noexcept
    {
        if (g_rt == nullptr || options == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->configureOverlayCalls;
        g_rt->lastConfiguredOverlay = page;
        g_rt->lastOverlayOptions = *options;
        return g_rt->configureOverlayResult;
    }

    DMUI_Result DMUI_CALL VFRequestFrame(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->requestFrameCalls;
        g_rt->lastFramePage = page;
        return g_rt->requestFrameResult;
    }

    DMUI_Result DMUI_CALL VFReleaseFrame(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->releaseFrameCalls;
        g_rt->lastFramePage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFRequestOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->requestFocusCalls;
        g_rt->lastFocusPage = page;
        return g_rt->requestFocusResult;
    }

    DMUI_Result DMUI_CALL VFReleaseOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_rt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->releaseFocusCalls;
        g_rt->lastFocusPage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL VFQueryOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle, DMUI_OverlayFocusInfo* info) noexcept
    {
        if (g_rt == nullptr || info == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->queryFocusCalls;
        info->focused = g_rt->focusQueryFocused;
        info->endReason = g_rt->focusQueryEndReason;
        info->generation = 1u;
        return DMUI_RESULT_OK;
    }

    void InitRtSlots(UiHostRt& rt) noexcept
    {
        rt.api.registerClient = &VFRegisterClient;
        rt.api.registerCategory = &VFRegisterCategory;
        rt.api.registerPage = &VFRegisterPage;
        rt.api.registerAction = &VFRegisterAction;
        rt.api.queryState = &VFQueryState;
        rt.api.reportDiagnostic = &VFReportDiagnostic;
        rt.api.resolveText = &VFResolveText;
        rt.api.beginField = &VFBeginField;
        rt.api.endField = &VFEndField;
        rt.api.drawSectionHeader = &VFDrawSectionHeader;
        rt.api.setFieldFeedback = &VFSetFieldFeedback;

        rt.api.ui = &rt.ui;
        rt.ui.beginDisabled = &VFBeginDisabled;
        rt.ui.endDisabled = &VFEndDisabled;
        rt.ui.sliderScalar = &VFSliderScalar;
        rt.ui.inputScalar = &VFInputScalar;
        rt.ui.inputText = &VFInputText;
        rt.ui.button = &VFButton;
        rt.ui.checkbox = &VFCheckbox;
        rt.ui.text = &VFText;
        rt.ui.textWrapped = &VFText;
        rt.ui.progressBar = &VFProgressBar;
        rt.ui.pushIDString = &VFPushID;
        rt.ui.popID = &VFPopID;

        rt.api.selectPage = &VFSelectPage;
        rt.api.configureOverlay = &VFConfigureOverlay;
        rt.api.requestFrame = &VFRequestFrame;
        rt.api.releaseFrame = &VFReleaseFrame;
        rt.api.requestOverlayFocus = &VFRequestOverlayFocus;
        rt.api.releaseOverlayFocus = &VFReleaseOverlayFocus;
        rt.api.queryOverlayFocus = &VFQueryOverlayFocus;

        rt.api.requestDialog = &VFRequestDialog;
        rt.api.pollDialogEvent = &VFPollDialogEvent;
        rt.api.resolveDialogSubmission = &VFResolveDialogSubmission;
        rt.api.cancelDialog = &VFCancelDialog;
    }

    DmuiDiscoveryHooks MakeViewHooks() noexcept
    {
        DmuiDiscoveryHooks hooks{};
        hooks.getModuleHandleW = &ViewFakeGetModuleHandleW;
        hooks.getProcAddress = &ViewFakeGetProcAddress;
        return hooks;
    }

    struct Fixture
    {
        UiHostRt rt{};
        MemorySettingsRepo settingsRepo{};
        FakeClock clock{};
        SettingsService settings{settingsRepo, clock};
        FakeExecutor executor{};
        GenerationJobQueue queue{executor};
        MemoryFileSystem fs{};
        MemoryCatalogRepo catalogRepo{};
        CatalogSaver catalogSaver{catalogRepo, fs, {ApprovedRoot{UserRootPath(), FileRootKind::UserCatalog, false}}};
        MemoryRecipeRepo recipeRepo{};
        RecordingUiPreview preview{};
        GeneratorPresenter presenter{settings, queue, catalogRepo, catalogSaver, recipeRepo, fs,
            preview, UserRootPath(), GameRootPath(), nullptr};
        DmuiHostBridge bridge{MakeViewHooks()};
        DmuiGeneratorView view{presenter, bridge, UserRootPath()};

        Fixture()
        {
            g_rt = &rt;
            InitRtSlots(rt);
            catalogRepo.nextLoadCatalog = MakeTestCatalog("DefaultCatalog", false, false);
            settings.Load(UserRootPath() / "settings.json");
        }

        ~Fixture()
        {
            presenter.Shutdown();
            g_rt = nullptr;
        }

        DMUI_ClientHandle Client() const noexcept
        {
            return bridge.GetClientHandle() != DMUI_INVALID_CLIENT_HANDLE ? bridge.GetClientHandle() : 0x101u;
        }

        DMUI_Result DrawView(uint32_t minor = 2u)
        {
            rt.ResetFrame();
            const DMUI_Result r = view.Draw(rt.api, minor, Client());
            rt.ClearPendingActions();
            return r;
        }

        DMUI_Result DrawBridgeSettings()
        {
            rt.ResetFrame();
            const DMUI_Result r = view.DrawFromBridge();
            rt.ClearPendingActions();
            return r;
        }

        DMUI_Result DrawBridgeOverlay()
        {
            rt.ResetFrame();
            const DMUI_Result r = view.DrawOverlayFromBridge();
            rt.ClearPendingActions();
            return r;
        }

        bool PumpUntilIdle(int maxIterations = 500)
        {
            for (int i = 0; i < maxIterations; ++i)
            {
                (void)presenter.Pump();
                if (!presenter.GetSnapshot().Busy)
                {
                    (void)presenter.Pump();
                    return true;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            return false;
        }

        bool LoadCatalogForTest(const char* name, bool readOnly, bool inGameRoot = false)
        {
            catalogRepo.nextLoadCatalog = MakeTestCatalog(name, readOnly, inGameRoot);
            const std::filesystem::path path =
                (inGameRoot ? GameRootPath() : UserRootPath()) / (std::string(name) + ".bin");
            if (!presenter.LoadCatalog(path))
            {
                return false;
            }
            if (!PumpUntilIdle())
            {
                return false;
            }
            return presenter.GetSnapshot().HasActiveCatalog;
        }

        bool RegisterAndReady(uint32_t maxMinor = 2)
        {
            rt.maxSupportedMinor = maxMinor;
            const auto pages = view.GetPageRegistrations();
            const auto actions = view.GetActionRegistrations();
            if (!bridge.PostPostLoad(pages, actions))
            {
                return false;
            }
            if (rt.clientDesc.onHostReady != nullptr)
            {
                DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
                rt.clientDesc.onHostReady(&info, rt.clientDesc.userData);
            }
            return bridge.IsReady();
        }

        bool ClickButton(const char* label)
        {
            CopyStr(rt.buttonLabel, sizeof(rt.buttonLabel), label);
            (void)DrawView();
            return true;
        }

        void OpenDialogAndSetScript(const char* button, DialogScript script)
        {
            rt.dialogScript = script;
            ClickButton(button);
        }
    };

    constexpr const char* kExpectedFieldIds[21] = {
        "generation.seed",
        "generation.count",
        "generation.minMagnitude",
        "generation.maxMagnitude",
        "generation.heroCount",
        "generation.mainSequenceStrength",
        "generation.redGiantFrequency",
        "generation.colorSaturation",
        "generation.magnitudeBias",
        "generation.populationBias",
        "generation.clustering",
        "generation.discFlatness",
        "generation.discFalloff",
        "generation.bandBoost",
        "generation.bandSharpness",
        "generation.bulgeIntensity",
        "generation.bulgeWidth",
        "generation.bulgeHeight",
        "generation.bulgeSoftness",
        "generation.bulgeNoiseScale",
        "generation.bulgeNoiseStrength"
    };

    int GenerationControlOrderIndex(const UiHostRt& rt, const char* fieldId) noexcept
    {
        int order = 0;
        // Fields are drawn interleaved; reconstruct global field draw sequence from recorded fields.
        // Control order within generation fields matches the order of their field brackets.
        for (int i = 0; i < rt.fieldCount; ++i)
        {
            if (std::strcmp(rt.fields[i].id, "generation.algorithmVersion") == 0)
            {
                return -999;
            }
            bool isGen = false;
            for (int f = 0; f < 21; ++f)
            {
                if (std::strcmp(rt.fields[i].id, kExpectedFieldIds[f]) == 0)
                {
                    isGen = true;
                    break;
                }
            }
            if (!isGen)
            {
                continue;
            }
            if (std::strcmp(rt.fields[i].id, fieldId) == 0)
            {
                return order;
            }
            ++order;
        }
        return -1;
    }
}

namespace
{
    const char* kExpectedLabelKeys[21] = {
        "generation.seed", "generation.size", "generation.minMagnitude",
        "generation.maxMagnitude", "generation.heroCount", "generation.mainSequence",
        "generation.redGiant", "generation.colorSaturation", "generation.magnitudeBias",
        "generation.populationBias", "generation.clustering", "generation.discFlatness",
        "generation.discFalloff", "generation.bandBoost", "generation.bandSharpness",
        "generation.bulgeIntensity", "generation.bulgeWidth", "generation.bulgeHeight",
        "generation.bulgeSoftness", "generation.bulgeNoiseScale", "generation.bulgeNoiseStrength"
    };

    const char* kExpectedTipKeys[21] = {
        "generation.seedTip", "generation.sizeTip", "generation.magnitudeTip",
        "generation.magnitudeTip", "generation.heroCountTip", "generation.mainSequenceTip",
        "generation.redGiantTip", "generation.colorSaturationTip", "generation.magnitudeBiasTip",
        "generation.populationBiasTip", "generation.clusteringTip", "generation.galacticTip",
        "generation.galacticTip", "generation.galacticTip", "generation.galacticTip",
        "generation.galacticTip", "generation.galacticTip", "generation.galacticTip",
        "generation.galacticTip", "generation.galacticTip", "generation.galacticTip"
    };

    void CaseRegistrationsAndOneShotBridge()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        const auto settingsReg = fx.view.GetPageRegistration();
        Expect(std::strcmp(settingsReg.id, "generator") == 0, "settings page id generator");
        Expect(std::strcmp(settingsReg.displayName, "$page.generator") == 0, "settings display $page.generator");
        Expect(settingsReg.sortKey == 2 && settingsReg.kind == DMUI_PAGE_KIND_SETTINGS, "settings sortKey 2 kind SETTINGS");
        Expect(settingsReg.draw == &DmuiGeneratorView::PageDrawThunk, "settings draw thunk");

        const auto overlayReg = fx.view.GetOverlayPageRegistration();
        Expect(std::strcmp(overlayReg.id, "generator_preview") == 0, "overlay distinct page id generator_preview");
        Expect(std::strcmp(overlayReg.id, settingsReg.id) != 0, "overlay id differs from settings id");
        Expect(overlayReg.kind == DMUI_PAGE_KIND_OVERLAY, "overlay kind DMUI_PAGE_KIND_OVERLAY");
        Expect(overlayReg.draw == &DmuiGeneratorView::OverlayPageDrawThunk, "overlay draw thunk");

        Expect(fx.RegisterAndReady(), "bridge registers generator pages and actions and reaches Ready");
        Expect(fx.bridge.GetPageCount() == 2u, "two pages registered (settings + overlay)");
        Expect(fx.bridge.GetActionCount() == 2u, "two actions registered (app.open + app.togglePreview)");
        Expect(fx.rt.regPages[0].desc.kind == DMUI_PAGE_KIND_SETTINGS
            && fx.rt.regPages[1].desc.kind == DMUI_PAGE_KIND_OVERLAY, "host received settings and overlay kinds");
        Expect(fx.rt.regPages[0].desc.sortKey == 2 && std::strcmp(fx.rt.regPages[0].desc.displayName, "$page.generator") == 0,
            "settings descriptor sortKey/displayName");
        Expect(fx.rt.eventLog.size() == 5u, "client, 2 pages, 2 actions all logged (5 events, no category)");
        Expect(fx.rt.eventLog.size() == 5u
            && fx.rt.eventLog[0] == "client"
            && fx.rt.eventLog[1] == "page:generator"
            && fx.rt.eventLog[2] == "page:generator_preview"
            && fx.rt.eventLog[3] == "action:app.open"
            && fx.rt.eventLog[4] == "action:app.togglePreview",
            "uncategorized order client -> 2 pages -> 2 actions");
        Expect(fx.rt.regPages[0].desc.categoryId == nullptr && fx.rt.regPages[1].desc.categoryId == nullptr,
            "both generator page descriptors have null categoryId");
        Expect(fx.bridge.FindPageHandle("generator") == fx.rt.regPages[0].handle
            && fx.bridge.FindPageHandle("generator_preview") == fx.rt.regPages[1].handle, "page handles discoverable by id");
    }

    void CaseAll21FieldsInventoryRangesAndSections()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.DrawView() == DMUI_RESULT_OK, "initial draw OK");

        Expect(fx.rt.inputCount == 1, "seed is sole inputScalar field (1 input)");
        Expect(fx.rt.sliderCount == 23, "20 generation sliders + 3 rotation sliders = 23");
        Expect(fx.rt.HasTextContaining(DmuiStrings::EnglishCStr("catalog.none")), "active catalog none placeholder drawn");
        Expect(fx.rt.HasTextContaining(DmuiStrings::EnglishCStr("status.ready")), "Ready status text drawn");
        Expect(fx.rt.inputCount == 1 && std::strcmp(fx.rt.inputs[0].fieldId, "generation.seed") == 0,
            "seed drawn via inputScalar");

        for (int i = 0; i < 21; ++i)
        {
            Expect(fx.rt.CountFieldOccurrences(kExpectedFieldIds[i]) == 1, "each field appears in beginField exactly once");
            const FieldRec* f = fx.rt.FindField(kExpectedFieldIds[i]);
            Expect(f != nullptr, "field record found");
            if (f != nullptr)
            {
                const std::string expectedLabel = std::string(DmuiStrings::EnglishCStr(kExpectedLabelKeys[i]));
                const std::string expectedTip = std::string(DmuiStrings::EnglishCStr(kExpectedTipKeys[i]));
                Expect(expectedLabel == f->label, "field label matches UiStringId translation");
                Expect(expectedTip == f->description, "field description matches approved tip translation");
            }
            Expect(GenerationControlOrderIndex(fx.rt, kExpectedFieldIds[i]) == i,
                "field draw order matches approved group/descriptor order");
        }

        Expect(fx.rt.FindField("generation.algorithmVersion") == nullptr, "algorithmVersion not an editable field");

        for (int i = 1; i < 21; ++i)
        {
            const ScalarRec* s = fx.rt.FindSlider(kExpectedFieldIds[i]);
            const TheStars::SettingDescriptor* d = TheStars::FindSettingDescriptor(kExpectedFieldIds[i]);
            Expect(s != nullptr && d != nullptr, "non-seed field has slider and descriptor");
            if (s != nullptr && d != nullptr)
            {
                Expect(IsNearly(s->minValue, d->UiMinimum) && IsNearly(s->maxValue, d->UiMaximum),
                    "slider min/max match TheStars UiMinimum/UiMaximum");
            }
        }
        const ScalarRec* countS = fx.rt.FindSlider("generation.count");
        const ScalarRec* heroS = fx.rt.FindSlider("generation.heroCount");
        const ScalarRec* msS = fx.rt.FindSlider("generation.mainSequenceStrength");
        Expect(countS != nullptr && countS->dataType == DMUI_UI_DATA_TYPE_S32, "count integer slider");
        Expect(heroS != nullptr && heroS->dataType == DMUI_UI_DATA_TYPE_S32, "heroCount integer slider");
        Expect(msS != nullptr && msS->dataType == DMUI_UI_DATA_TYPE_FLOAT, "float slider type FLOAT");
        Expect(fx.rt.inputs[0].stepPresent && fx.rt.inputs[0].stepInt == 1, "seed inputScalar step 1");

        Expect(fx.rt.sectionHeaderCount == 5, "5 section headers drawn (catalog, rotation, main, advanced, galactic)");
        Expect(fx.rt.sectionHeaderCount == 5
            && std::strcmp(fx.rt.sectionHeaders[0], DmuiStrings::EnglishCStr("catalog.section")) == 0
            && std::strcmp(fx.rt.sectionHeaders[1], DmuiStrings::EnglishCStr("render.rotationSection")) == 0
            && std::strcmp(fx.rt.sectionHeaders[2], DmuiStrings::EnglishCStr("section.mainGeneration")) == 0
            && std::strcmp(fx.rt.sectionHeaders[3], DmuiStrings::EnglishCStr("section.advancedGeneration")) == 0
            && std::strcmp(fx.rt.sectionHeaders[4], DmuiStrings::EnglishCStr("section.galacticStructure")) == 0,
            "section headers in approved order");

        if (fx.rt.sectionHeaderCount == 5)
        {
            const int mainSerial = fx.rt.headerSerial[2];
            const int advSerial = fx.rt.headerSerial[3];
            const int galSerial = fx.rt.headerSerial[4];
            for (int i = 0; i < 21; ++i)
            {
                const FieldRec* f = fx.rt.FindField(kExpectedFieldIds[i]);
                Expect(f != nullptr, "field present for serial check");
                if (f == nullptr)
                {
                    continue;
                }
                if (i < 8)
                {
                    Expect(f->serial > mainSerial && f->serial < advSerial, "field inside Main Generation section");
                }
                else if (i < 11)
                {
                    Expect(f->serial > advSerial && f->serial < galSerial, "field inside Advanced Generation section");
                }
                else
                {
                    Expect(f->serial > galSerial, "field inside Galactic Structure section");
                }
            }
        }
    }

    void CaseSeedFullRangeAndAlgorithmFixed()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        fx.rt.editFieldId[0] = '\0';
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "generation.seed");
        fx.rt.editHasInt = true;
        fx.rt.editIntValue = 200000;
        fx.DrawView();
        Expect(fx.presenter.GetDraftRecipe().Settings.Seed == 200000, "seed accepts value above UI 99999 via inputScalar");

        fx.rt.editHasInt = true;
        fx.rt.editIntValue = 2147483647;
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "generation.seed");
        fx.DrawView();
        Expect(fx.presenter.GetDraftRecipe().Settings.Seed == 2147483647, "seed accepts full API max 2147483647");

        fx.rt.editHasInt = true;
        fx.rt.editIntValue = -5;
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "generation.seed");
        fx.DrawView();
        Expect(fx.presenter.GetDraftRecipe().Settings.Seed == 2147483647, "negative seed rejected preserving last-valid");
        Expect(!fx.presenter.GetSnapshot().ValidationErrors.empty(), "invalid seed records validation errors");
        Expect(fx.presenter.GetDraftRecipe().AlgorithmVersion == 1
            && fx.presenter.GetDraftRecipe().Settings.AlgorithmVersion == 1, "AlgorithmVersion stays fixed at 1");
    }

    void CaseAll21FieldsEditDispatch()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        for (int i = 0; i < 21; ++i)
        {
            const GenerationSettings defaults{};
            Expect(fx.presenter.SetGenerationSettings(defaults), "reset draft to defaults before field edit");

            if (i == 0 || i == 1 || i == 4)
            {
                fx.rt.editHasInt = true;
            }
            else
            {
                fx.rt.editHasFloat = true;
            }

            double expectedValue = 0.0;
            double actualValue = 0.0;
            const GenerationSettings& after = fx.presenter.GetSnapshot().DraftRecipe.Settings;

            switch (i)
            {
            case 0: fx.rt.editIntValue = 77777; expectedValue = 77777; break;
            case 1: fx.rt.editIntValue = 60000; expectedValue = 60000; break;
            case 2: fx.rt.editFloatValue = -1.5F; expectedValue = -1.5; break;
            case 3: fx.rt.editFloatValue = 11.0F; expectedValue = 11.0; break;
            case 4: fx.rt.editIntValue = 300; expectedValue = 300; break;
            case 5: fx.rt.editFloatValue = 0.55F; expectedValue = 0.55; break;
            case 6: fx.rt.editFloatValue = 0.2F; expectedValue = 0.2; break;
            case 7: fx.rt.editFloatValue = 2.2F; expectedValue = 2.2; break;
            case 8: fx.rt.editFloatValue = 0.3F; expectedValue = 0.3; break;
            case 9: fx.rt.editFloatValue = 0.4F; expectedValue = 0.4; break;
            case 10: fx.rt.editFloatValue = 0.7F; expectedValue = 0.7; break;
            case 11: fx.rt.editFloatValue = 0.7F; expectedValue = 0.7; break;
            case 12: fx.rt.editFloatValue = 4.0F; expectedValue = 4.0; break;
            case 13: fx.rt.editFloatValue = 3.5F; expectedValue = 3.5; break;
            case 14: fx.rt.editFloatValue = 30.0F; expectedValue = 30.0; break;
            case 15: fx.rt.editFloatValue = 8.0F; expectedValue = 8.0; break;
            case 16: fx.rt.editFloatValue = 0.75F; expectedValue = 0.75; break;
            case 17: fx.rt.editFloatValue = 0.6F; expectedValue = 0.6; break;
            case 18: fx.rt.editFloatValue = 0.4F; expectedValue = 0.4; break;
            case 19: fx.rt.editFloatValue = 40.0F; expectedValue = 40.0; break;
            case 20: fx.rt.editFloatValue = 0.3F; expectedValue = 0.3; break;
            default: break;
            }

            CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), kExpectedFieldIds[i]);
            fx.DrawView();
            

            switch (i)
            {
            case 0: actualValue = after.Seed; break;
            case 1: actualValue = after.Count; break;
            case 2: actualValue = after.MinMagnitude; break;
            case 3: actualValue = after.MaxMagnitude; break;
            case 4: actualValue = after.HeroCount; break;
            case 5: actualValue = after.MainSequenceStrength; break;
            case 6: actualValue = after.RedGiantFrequency; break;
            case 7: actualValue = after.ColorSaturation; break;
            case 8: actualValue = after.MagnitudeBias; break;
            case 9: actualValue = after.PopulationBias; break;
            case 10: actualValue = after.Clustering; break;
            case 11: actualValue = after.DiscFlatness; break;
            case 12: actualValue = after.DiscFalloff; break;
            case 13: actualValue = after.BandBoost; break;
            case 14: actualValue = after.BandSharpness; break;
            case 15: actualValue = after.BulgeIntensity; break;
            case 16: actualValue = after.BulgeWidth; break;
            case 17: actualValue = after.BulgeHeight; break;
            case 18: actualValue = after.BulgeSoftness; break;
            case 19: actualValue = after.BulgeNoiseScale; break;
            case 20: actualValue = after.BulgeNoiseStrength; break;
            default: break;
            }
            Expect(IsNearly(actualValue, expectedValue, 1e-4), "edited field updated in presenter draft");
            Expect(fx.presenter.GetSnapshot().DraftDirty, "DraftDirty set after field edit");
        }
    }

    void CaseCrossFieldValidationAndAllErrorsShown()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        GenerationSettings countOnly = fx.presenter.GetDraftRecipe().Settings;
        countOnly.Count = 1000;
        Expect(fx.presenter.SetGenerationSettings(countOnly), "Count 1000 valid initially");

        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "generation.heroCount");
        fx.rt.editHasInt = true;
        fx.rt.editIntValue = 1024;
        fx.DrawView();

        Expect(fx.presenter.GetDraftRecipe().Settings.HeroCount == 128,
            "cross-field HeroCount > Count/4 rejected preserving last-valid");
        const GeneratorViewSnapshot& snap = fx.presenter.GetSnapshot();
        Expect(!snap.ValidationErrors.empty(), "cross-field error recorded in snapshot");
        bool sawHeroFeedback = false;
        for (int i = 0; i < fx.rt.feedbackCount; ++i)
        {
            if (std::strcmp(fx.rt.feedbackFields[i], "generation.heroCount") == 0)
            {
                sawHeroFeedback = true;
            }
        }
        Expect(sawHeroFeedback, "setFieldFeedback emitted for heroCount cross-field error");

        GenerationSettings multiBad{};
        multiBad.Count = 0;
        multiBad.Seed = -10;
        multiBad.BulgeIntensity = 999.0F;
        Expect(!fx.presenter.SetGenerationSettings(multiBad), "multi-field invalid settings rejected");
        (void)fx.DrawView();
        const auto& errors = fx.presenter.GetSnapshot().ValidationErrors;
        Expect(errors.size() >= 3u, "multiple validation errors stored");
        bool allRendered = !errors.empty();
        for (const auto& e : errors)
        {
            allRendered = allRendered && fx.rt.HasTextContaining(e.Field.c_str());
        }
        Expect(allRendered, "all validation error fields rendered as text lines");
    }

    void CaseRotationSlidersAndEmptyState()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        (void)fx.DrawView();
        const char* rotIds[3] = {"metadata.rotationX", "metadata.rotationY", "metadata.rotationZ"};
        for (int a = 0; a < 3; ++a)
        {
            const ScalarRec* r = fx.rt.FindSlider(rotIds[a]);
            Expect(r != nullptr && r->disabled, "rotation slider drawn and disabled without active catalog");
            Expect(r != nullptr && IsNearly(r->minValue, 0.0) && IsNearly(r->maxValue, 360.0), "rotation slider range 0..360");
        }

        Expect(fx.LoadCatalogForTest("RotSky", false), "load active catalog for rotation");
        (void)fx.DrawView();
        for (int a = 0; a < 3; ++a)
        {
            const ScalarRec* r = fx.rt.FindSlider(rotIds[a]);
            Expect(r != nullptr && !r->disabled, "rotation enabled with unlocked active catalog");
        }
        Expect(fx.rt.HasTextContaining("RotSky (4)"), "active catalog display name and star count shown");

        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "metadata.rotationX");
        fx.rt.editHasFloat = true;
        fx.rt.editFloatValue = 120.5F;
        fx.DrawView();
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "metadata.rotationY");
        fx.rt.editFloatValue = 45.25F;
        fx.DrawView();
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "metadata.rotationZ");
        fx.rt.editFloatValue = 270.0F;
        fx.DrawView();

        const EulerDegrees& rot = fx.presenter.GetSnapshot().ActiveMetadata.Rotation;
        Expect(IsNearly(rot.X, 120.5) && IsNearly(rot.Y, 45.25) && IsNearly(rot.Z, 270.0),
            "rotation X/Y/Z edits applied to active catalog metadata");
        Expect(fx.preview.showCalls >= 3, "rotation edits refresh preview through C26");
        Expect(!fx.presenter.SetRotationX(400.0F), "out of range rotation rejected by presenter");
    }

    void CaseReadOnlyLockUnlockAndConfirmations()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("ProtectedSky", true), "load protected read-only catalog");
        Expect(fx.presenter.GetSnapshot().ReadOnlyLocked, "snapshot reports ReadOnlyLocked");

        (void)fx.DrawView();
        for (int i = 0; i < 21; ++i)
        {
            if (i == 0)
            {
                const ScalarRec* inp = fx.rt.FindInput(kExpectedFieldIds[i]);
                Expect(inp != nullptr && inp->disabled, "seed input disabled while read-only locked");
            }
            else
            {
                const ScalarRec* s = fx.rt.FindSlider(kExpectedFieldIds[i]);
                Expect(s != nullptr && s->disabled, "generation slider disabled while read-only locked");
            }
        }
        for (const char* rid : {"metadata.rotationX", "metadata.rotationY", "metadata.rotationZ"})
        {
            const ScalarRec* s = fx.rt.FindSlider(rid);
            Expect(s != nullptr && s->disabled, "rotation slider disabled while locked");
        }

        fx.rt.forceDisabledEditChange = true;
        fx.rt.editHasInt = true;
        fx.rt.editIntValue = 999;
        CopyStr(fx.rt.editFieldId, sizeof(fx.rt.editFieldId), "generation.seed");
        fx.DrawView();
        Expect(fx.presenter.GetDraftRecipe().Settings.Seed == 12345, "locked field cannot edit even if host reports change");

        const int unlockLabelIdx = fx.rt.FindButton(DmuiStrings::EnglishCStr("catalog.unlock"));
        Expect(unlockLabelIdx >= 0, "Unlock button drawn");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.unlock"));
        Expect(fx.view.IsDialogActive(), "unlock click opens confirm dialog");
        Expect(fx.rt.lastDialogKind == DMUI_DIALOG_KIND_CONFIRM, "unlock dialog kind CONFIRM");
        Expect(std::strstr(fx.rt.lastDialogBody, "ProtectedSky") != nullptr, "unlock body substitutes {name}");
        Expect(std::strstr(fx.rt.lastDialogBody, "{name}") == nullptr, "no raw {name} token left in body");

        fx.rt.dialogScript = DialogScript::SubmitOnce;
        (void)fx.DrawView();
        Expect(fx.presenter.GetSnapshot().ProtectionUnlocked && !fx.presenter.GetSnapshot().ReadOnlyLocked,
            "confirmed unlock calls presenter.Unlock");
        Expect(fx.rt.resolveDialogCalls == 1 && fx.rt.lastResolveAccepted == 1u
            && fx.rt.lastResolveSubmission == 77u && fx.rt.lastResolveErrorNull, "submission resolved accepted with exact id");
        Expect(!fx.view.IsDialogActive(), "dialog handle cleared after COMPLETED drain");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.unlock"));
        (void)fx.DrawView(); // click disabled while already unlocked -> no new dialog
        Expect(!fx.view.IsDialogActive(), "unlock button disabled after unlock");
        (void)fx.DrawView();
        for (int i = 0; i < 21; ++i)
        {
            if (i == 0)
            {
                const ScalarRec* inp = fx.rt.FindInput(kExpectedFieldIds[i]);
                Expect(inp != nullptr && !inp->disabled, "seed enabled after confirmed unlock");
            }
            else
            {
                const ScalarRec* s = fx.rt.FindSlider(kExpectedFieldIds[i]);
                Expect(s != nullptr && !s->disabled, "slider enabled after confirmed unlock");
            }
        }
    }

    void CaseReadOnlyCancelAndRelock()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("Protected2", true), "load protected catalog 2");
        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.unlock"));
        Expect(fx.view.IsDialogActive(), "unlock dialog active");
        fx.rt.dialogScript = DialogScript::CancelOnce;
        (void)fx.DrawView();
        Expect(fx.presenter.GetSnapshot().ReadOnlyLocked, "cancelled unlock keeps catalog locked");
        Expect(fx.rt.resolveDialogCalls == 0, "cancelled dialog does not resolve submission");
        Expect(!fx.view.IsDialogActive(), "CANCELLED event clears dialog state");

        Expect(fx.presenter.Unlock(), "unlock directly for relock test");
        Expect(fx.presenter.GetSnapshot().ProtectionUnlocked, "protection unlocked");
        (void)fx.DrawView();
        CopyStr(fx.rt.checkboxLabel, sizeof(fx.rt.checkboxLabel), "##catalog_readonly");
        fx.rt.checkboxNewValue = 1u;
        (void)fx.DrawView();
        Expect(fx.presenter.GetSnapshot().ReadOnlyLocked, "checkbox re-lock calls presenter.Lock");
    }

    void CaseGenerateCancelProgressAndAutoPreview()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("OriginalSky", false), "load baseline catalog");

        (void)fx.DrawView();
        const int cancelIdx = fx.rt.FindButton(DmuiStrings::EnglishCStr("generation.cancel"));
        Expect(cancelIdx >= 0 && fx.rt.buttons[cancelIdx].disabled, "Cancel disabled when Idle");
        Expect(fx.rt.progressBarCalls == 0, "no progress bar when Idle");

        fx.ClickButton(DmuiStrings::EnglishCStr("generation.generate"));
        Expect(fx.executor.startCalls == 1, "Generate button submits job through presenter/queue");
        Expect(fx.presenter.GetSnapshot().State == GenerationState::Generating, "state Generating after Generate");

        (void)fx.DrawView();
        Expect(fx.rt.progressBarCalls == 1 && IsNearly(fx.rt.lastProgressFraction, 0.0),
            "indeterminate progress bar uses fraction 0.0");
        Expect(std::strcmp(fx.rt.lastProgressOverlay, DmuiStrings::EnglishCStr("generation.generating")) == 0,
            "indeterminate progress overlay uses generating string");
        const int cancelRunning = fx.rt.FindButton(DmuiStrings::EnglishCStr("generation.cancel"));
        Expect(cancelRunning >= 0 && !fx.rt.buttons[cancelRunning].disabled, "Cancel enabled while Generating");
        const int genRunning = fx.rt.FindButton(DmuiStrings::EnglishCStr("generation.generate"));
        Expect(genRunning >= 0 && !fx.rt.buttons[genRunning].disabled, "Generate remains enabled (newest-wins)");

        fx.ClickButton(DmuiStrings::EnglishCStr("generation.cancel"));
        Expect(fx.executor.cancelCalls == 1, "Cancel button calls CancelGeneration -> executor.Cancel");
        fx.executor.CompleteCancelled();
        Expect(fx.PumpUntilIdle(), "pump completes cancellation");
        Expect(fx.presenter.GetSnapshot().State == GenerationState::Idle, "state Idle after cancellation");
        (void)fx.DrawView();
        Expect(fx.rt.HasTextContaining("cancelled"), "cancelled status surfaced in view");

        fx.ClickButton(DmuiStrings::EnglishCStr("generation.generate"));
        Catalog generated = MakeTestCatalog("GeneratedSky", false, false, 6);
        generated.SourcePath.clear();
        fx.executor.CompleteSuccess(generated);
        Expect(fx.PumpUntilIdle(), "pump applies generated completion");
        Expect(fx.preview.showCalls >= 2, "generated completion auto-previews through C26 IUiPreview");
        Expect(fx.presenter.GetSnapshot().CanRevert && fx.presenter.GetSnapshot().CatalogDirty,
            "generated preview has revert snapshot and unsaved dirty state");

        (void)fx.DrawView();
        const int revertIdx = fx.rt.FindButton(DmuiStrings::EnglishCStr("catalog.revertPreview"));
        Expect(revertIdx >= 0 && !fx.rt.buttons[revertIdx].disabled, "Revert Preview enabled when CanRevert");
        Expect(fx.rt.HasTextContaining("GeneratedSky"), "generated catalog active name drawn");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.revertPreview"));
        Expect(fx.view.IsDialogActive(), "Revert click opens confirm dialog");
        Expect(std::strstr(fx.rt.lastDialogBody, "Discard this preview") != nullptr, "revert body is confirm.revert");
        fx.rt.dialogScript = DialogScript::CancelOnce;
        (void)fx.DrawView();
        Expect(fx.presenter.GetSnapshot().CanRevert && fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "GeneratedSky",
            "cancelled revert keeps preview catalog");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.revertPreview"));
        fx.rt.dialogScript = DialogScript::SubmitOnce;
        (void)fx.DrawView();
        Expect(fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "OriginalSky", "confirmed revert restores previous catalog");
        Expect(fx.preview.revertCalls == 1, "presenter calls IUiPreview::RevertPreview on revert");
        Expect(fx.presenter.GetSnapshot().StatusMessage.find("Reverted") != std::string::npos,
            "revert status message recorded");
    }

    void CaseCatalogSaveRemovedAndNewRevert()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("OriginalNewSky", false), "load baseline catalog before New");
        Expect(fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "OriginalNewSky", "baseline catalog active");

        const char* newLabel = DmuiStrings::EnglishCStr("catalog.new");
        Expect(std::strcmp(newLabel, "New") == 0, "catalog.new label resolves to New");

        (void)fx.DrawView();
        const int newIdx = fx.rt.FindButton(newLabel);
        Expect(newIdx >= 0 && !fx.rt.buttons[newIdx].disabled, "New button drawn and enabled when idle");
        Expect(fx.rt.FindButton(DmuiStrings::EnglishCStr("catalog.save")) == -1, "Generator catalog Save button absent");
        Expect(fx.rt.FindButton(DmuiStrings::EnglishCStr("catalog.saveAs")) == -1, "Generator catalog Save As button absent");
        Expect(fx.rt.FindField("catalog.fileName") == nullptr, "Generator catalog filename field absent");
        Expect(fx.rt.inputTextCount == 1 && fx.rt.FindField("catalog.recipeFileName") != nullptr,
            "only recipe filename input remains in Generator");

        const int showBefore = fx.preview.showCalls;
        fx.ClickButton(newLabel);
        const GeneratorViewSnapshot& fresh = fx.presenter.GetSnapshot();
        Expect(fresh.HasActiveCatalog, "New activates a catalog");
        Expect(fresh.ActiveMetadata.Origin == CatalogOrigin::Procedural
            && fresh.ActiveMetadata.DisplayName == "Procedural Sky",
            "New creates Procedural Sky catalog");
        Expect(!fresh.ActiveMetadata.ReadOnly && !fresh.ReadOnlyLocked, "New catalog is unprotected");
        Expect(fresh.ActiveStarCount == 0, "New catalog is empty (0 stars)");
        Expect(fresh.ActiveSourcePath.empty(), "New catalog has empty SourcePath");
        Expect(fresh.CatalogDirty && fresh.DraftDirty, "New marks catalog and draft dirty");
        Expect(fresh.CanRevert, "New preserves previous catalog for Revert");
        Expect(fx.preview.showCalls == showBefore + 1 && fx.preview.lastShown == "Procedural Sky",
            "New previews fresh catalog via IUiPreview::ShowPreview");

        (void)fx.DrawView();
        Expect(fx.rt.HasTextContaining(DmuiStrings::EnglishCStr("catalog.unsaved")),
            "unsaved indicator drawn for empty SourcePath New catalog");

        const int revertIdx = fx.rt.FindButton(DmuiStrings::EnglishCStr("catalog.revertPreview"));
        Expect(revertIdx >= 0 && !fx.rt.buttons[revertIdx].disabled, "Revert enabled after New");
        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.revertPreview"));
        Expect(fx.view.IsDialogActive(), "Revert after New opens confirmation dialog");
        fx.rt.dialogScript = DialogScript::SubmitOnce;
        (void)fx.DrawView();
        Expect(!fx.view.IsDialogActive(), "Revert confirmation dialog drained");
        Expect(fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "OriginalNewSky"
            && fx.presenter.GetSnapshot().ActiveStarCount == 4,
            "confirmed Revert restores previous catalog after New");
        Expect(fx.preview.revertCalls == 1, "New Revert calls IUiPreview::RevertPreview once");
        Expect(fx.catalogRepo.saveCalls == 0, "New/Revert perform no catalog repository saves");
    }

    void CaseNewCatalogWhenReadOnlyLocked()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("LockedBeforeNew", true), "load protected catalog before New");
        Expect(fx.presenter.GetSnapshot().ReadOnlyLocked, "catalog starts read-only locked");

        const char* newLabel = DmuiStrings::EnglishCStr("catalog.new");
        (void)fx.DrawView();
        const int newIdx = fx.rt.FindButton(newLabel);
        Expect(newIdx >= 0 && !fx.rt.buttons[newIdx].disabled, "New enabled while catalog is read-only locked");

        fx.ClickButton(newLabel);
        Expect(fx.presenter.GetSnapshot().HasActiveCatalog
            && fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "Procedural Sky"
            && !fx.presenter.GetSnapshot().ReadOnlyLocked
            && !fx.presenter.GetSnapshot().ActiveMetadata.ReadOnly,
            "New from locked catalog activates fresh unlocked Procedural Sky");
    }

    void CaseNewCatalogBusyGuard()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("BusyBaselineSky", false), "load baseline catalog for busy New guard");
        const char* newLabel = DmuiStrings::EnglishCStr("catalog.new");

        {
            std::lock_guard<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockNextLoad = true;
            fx.catalogRepo.loadBlockedEntered = false;
        }
        Expect(fx.presenter.LoadCatalog(UserRootPath() / "BusySlowLoad.bin"), "enqueue blocking catalog load");
        {
            std::unique_lock<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockCv.wait_for(blockLock, std::chrono::seconds(2), [&]() { return fx.catalogRepo.loadBlockedEntered; });
        }
        Expect(fx.presenter.GetSnapshot().Busy, "snapshot Busy true while catalog worker blocked");

        (void)fx.DrawView();
        const int busyNewIdx = fx.rt.FindButton(newLabel);
        Expect(busyNewIdx >= 0 && fx.rt.buttons[busyNewIdx].disabled, "New button disabled while snapshot.Busy");

        const int showBefore = fx.preview.showCalls;
        const int revBefore = fx.preview.revertCalls;
        fx.ClickButton(newLabel);
        Expect(fx.preview.showCalls == showBefore && fx.preview.revertCalls == revBefore,
            "busy New click does not call NewCatalog/ShowPreview");
        Expect(fx.presenter.GetSnapshot().ActiveMetadata.DisplayName == "BusyBaselineSky",
            "busy New click leaves active catalog unchanged");

        {
            std::lock_guard<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockNextLoad = false;
        }
        fx.catalogRepo.blockCv.notify_all();
        Expect(fx.PumpUntilIdle() && !fx.presenter.GetSnapshot().Busy, "worker load completes and Busy clears");
        (void)fx.DrawView();
        const int idleNewIdx = fx.rt.FindButton(newLabel);
        Expect(idleNewIdx >= 0 && !fx.rt.buttons[idleNewIdx].disabled, "New re-enabled after Busy clears");

        fx.ClickButton(DmuiStrings::EnglishCStr("generation.generate"));
        Expect(fx.presenter.GetSnapshot().Busy
            && fx.presenter.GetSnapshot().State == GenerationState::Generating,
            "generation running sets Busy");
        (void)fx.DrawView();
        const int genBusyNewIdx = fx.rt.FindButton(newLabel);
        Expect(genBusyNewIdx >= 0 && fx.rt.buttons[genBusyNewIdx].disabled, "New disabled while Generating Busy");
        const int genShowBefore = fx.preview.showCalls;
        fx.ClickButton(newLabel);
        Expect(fx.preview.showCalls == genShowBefore
            && fx.presenter.GetSnapshot().State == GenerationState::Generating,
            "Generating busy New click guarded without changing active state");

        fx.ClickButton(DmuiStrings::EnglishCStr("generation.cancel"));
        fx.executor.CompleteCancelled();
        Expect(fx.PumpUntilIdle(), "cancel generation and return to idle");
    }

    void CaseDialogPollBufferAndPending()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.saveRecipe"));
        Expect(fx.view.IsDialogActive(), "Save Recipe click opens dialog");

        DMUI_DialogEvent directEvent{};
        char tinyBuffer[16]{};
        Expect(fx.rt.api.pollDialogEvent(fx.Client(), fx.rt.openDialogHandle,
            &directEvent, nullptr, 0) == DMUI_RESULT_INVALID_ARGUMENT,
            "fake pollDialogEvent rejects nullptr buffer with INVALID_ARGUMENT");
        Expect(fx.rt.api.pollDialogEvent(fx.Client(), fx.rt.openDialogHandle,
            &directEvent, tinyBuffer, 0) == DMUI_RESULT_INVALID_ARGUMENT,
            "fake pollDialogEvent rejects zero capacity with INVALID_ARGUMENT");
        Expect(fx.rt.pollDialogInvalidBufferCalls == 2 && fx.view.IsDialogActive(),
            "direct null/zero calls rejected by fake and dialog still open");

        const int cancelBefore = fx.rt.cancelDialogCalls;
        const int pollBefore = fx.rt.pollDialogCalls;
        for (int frame = 0; frame < 5; ++frame)
        {
            Expect(fx.DrawView() == DMUI_RESULT_OK, "pending dialog frame Draw returns DMUI_RESULT_OK");
            Expect(fx.view.IsDialogActive(), "pending dialog stays active across frames");
            Expect(fx.rt.lastPollTextNonNull && fx.rt.lastPollTextCapacity > 0,
                "view passes non-null fixed buffer with positive capacity");
            Expect(fx.rt.fieldCount > 25 && fx.rt.inputCount == 1,
                "page keeps drawing full field set while dialog pending");
        }
        Expect(fx.rt.pollDialogCalls >= pollBefore + 5, "view polled dialog at least once per frame");
        Expect(fx.rt.pollDialogInvalidBufferCalls == 2, "view never issued null/zero poll calls");
        Expect(fx.rt.cancelDialogCalls == cancelBefore, "pending dialog never cancelled by view");
        Expect(fx.rt.resolveDialogCalls == 0, "pending dialog not resolved as submission");

        fx.rt.requiredDialogTextBytes = 65536u;
        for (int frame = 0; frame < 3; ++frame)
        {
            Expect(fx.DrawView() == DMUI_RESULT_OK, "BUFFER_TOO_SMALL poll treated nonfatal: Draw returns OK");
            Expect(fx.view.IsDialogActive(), "BUFFER_TOO_SMALL leaves pending dialog active without cancel");
        }
        Expect(fx.rt.cancelDialogCalls == cancelBefore, "BUFFER_TOO_SMALL never cancels dialog");
        fx.rt.requiredDialogTextBytes = 0u;

        fx.rt.dialogScript = DialogScript::SubmitOnce;
        Expect(fx.DrawView() == DMUI_RESULT_OK, "submitted Save Recipe dialog draw OK");
        Expect(!fx.view.IsDialogActive(), "Save Recipe dialog closed after submission drain");
        Expect(fx.PumpUntilIdle(), "Save Recipe worker completes");
        Expect(fx.recipeRepo.saveCalls == 1, "recipe save still executes after fixed-buffer polling");
    }

    void CaseRecipeLoadSaveAndPaths()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        GenerationRecipe loaded{};
        loaded.Settings.Count = 77777;
        loaded.Settings.Seed = 4242;
        fx.recipeRepo.loadedRecipe = loaded;

        CopyStr(fx.rt.inputTextLabel, sizeof(fx.rt.inputTextLabel), "##recipe_file_name");
        CopyStr(fx.rt.inputTextValue, sizeof(fx.rt.inputTextValue), "MyRecipe.recipe.json");
        (void)fx.DrawView();

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.loadRecipe"));
        Expect(fx.PumpUntilIdle(), "worker recipe Load completes");
        Expect(fx.presenter.GetDraftRecipe().Settings.Count == 77777
            && fx.presenter.GetDraftRecipe().Settings.Seed == 4242, "recipe load updates draft settings");
        Expect(fx.executor.startCalls == 0, "recipe load does not auto-generate");
        {
            std::lock_guard<std::mutex> lock(fx.recipeRepo.mutex);
            Expect(!fx.recipeRepo.loadedPaths.empty() && fx.recipeRepo.loadedPaths.back() == UserRootPath() / "MyRecipe.recipe.json",
                "recipe load path under user root with chosen name");
        }

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.saveRecipe"));
        Expect(fx.view.IsDialogActive(), "Save Recipe opens confirmation dialog");
        fx.rt.dialogScript = DialogScript::SubmitOnce;
        (void)fx.DrawView();
        Expect(fx.PumpUntilIdle(), "worker recipe Save completes");
        {
            std::lock_guard<std::mutex> lock(fx.recipeRepo.mutex);
            bool foundSave = false;
            for (std::size_t i = 0; i < fx.recipeRepo.savedPaths.size(); ++i)
            {
                if (fx.recipeRepo.savedPaths[i] == UserRootPath() / "MyRecipe.recipe.json"
                    && fx.recipeRepo.savedOverwrites[i])
                {
                    foundSave = true;
                }
            }
            Expect(foundSave, "confirmed Save Recipe saves .recipe.json under user root with overwrite=true");
        }

        const int loadCallsBefore = fx.recipeRepo.loadCalls;
        CopyStr(fx.rt.inputTextLabel, sizeof(fx.rt.inputTextLabel), "##recipe_file_name");
        CopyStr(fx.rt.inputTextValue, sizeof(fx.rt.inputTextValue), "bad.bin");
        (void)fx.DrawView();
        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.loadRecipe"));
        Expect(fx.PumpUntilIdle(), "pump after invalid recipe extension");
        Expect(fx.recipeRepo.loadCalls == loadCallsBefore, "invalid recipe extension rejected without worker load");
    }

    void CaseOverlayActionsGeometryFocusAndPersistence()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.RegisterAndReady(), "bridge registered and ready for overlay tests");

        const auto actions = fx.view.GetActionRegistrations();
        Expect(actions[0].callback != nullptr && actions[1].callback != nullptr, "action callbacks set");
        Expect(fx.rt.regActions[0].desc.userData == &fx.view && fx.rt.regActions[1].desc.userData == &fx.view,
            "registered action userData points to view instance");
        Expect(fx.rt.regActions[0].desc.callback(fx.rt.regActions[0].desc.userData) == DMUI_RESULT_OK, "app.open action thunk OK");
        Expect(fx.rt.selectPageCalls == 1
            && fx.rt.lastSelectedPage == fx.bridge.FindPageHandle("generator"), "app.open selects generator page handle");

        const DMUI_PageHandle overlayHandle = fx.bridge.FindPageHandle("generator_preview");
        const auto& toggleReg = fx.rt.regActions[1].desc;
        Expect(std::strcmp(toggleReg.id, "app.togglePreview") == 0, "registered toggle action id");
        Expect(toggleReg.callback(toggleReg.userData) == DMUI_RESULT_OK, "app.togglePreview thunk OK");
        Expect(fx.presenter.GetPreviewVisible() && fx.settings.GetSnapshot().Ui.PreviewVisible, "PreviewVisible persisted true in SettingsService");
        Expect(fx.rt.requestFrameCalls == 1 && fx.rt.lastFramePage == overlayHandle, "open overlay demands frame on overlay page");
        Expect(fx.rt.configureOverlayCalls == 1 && fx.rt.lastConfiguredOverlay == overlayHandle,
            "configureOverlay called once on overlay page");
        const DMUI_ManagedOverlayOptions& opts = fx.rt.lastOverlayOptions;
        Expect(opts.anchor == DMUI_OVERLAY_ANCHOR_TOP_RIGHT, "overlay anchored top-right");
        Expect(IsNearly(opts.offset.x, 24.0) && IsNearly(opts.offset.y, 24.0), "overlay 24px margins");
        Expect(IsNearly(opts.size.x, 420.0) && IsNearly(opts.minimumSize.x, 320.0)
            && IsNearly(opts.maximumSize.x, 520.0), "overlay width 420 min 320 max 520");
        Expect(fx.rt.requestFocusCalls == 1 && fx.rt.lastFocusPage == overlayHandle, "requestOverlayFocus called for overlay");
        Expect(fx.view.IsOverlayOpen(), "view overlay open flag set");

        fx.rt.focusQueryFocused = 1u;
        fx.rt.ResetFrame();
        Expect(fx.view.OverlayPageDrawThunk(&fx.view) == DMUI_RESULT_OK, "overlay draw callback runs via thunk");
        Expect(fx.rt.sliderCount == 23 && fx.rt.inputCount == 1, "overlay reuses shared generator draw body");
        bool sawOverlayPushId = false;
        for (int i = 0; i < fx.rt.pushIdCalls && i < 8; ++i)
        {
            if (std::strcmp(fx.rt.pushedIds[i], "gen_preview_overlay") == 0)
            {
                sawOverlayPushId = true;
            }
        }
        Expect(sawOverlayPushId, "overlay draws inside distinct pushID scope");
        Expect(fx.rt.pushIdCalls == fx.rt.popIdCalls && fx.rt.idDepth == 0, "overlay pushID/popID balanced");

        Expect(toggleReg.callback(toggleReg.userData) == DMUI_RESULT_OK, "toggle off action OK");
        Expect(!fx.presenter.GetPreviewVisible() && !fx.view.IsOverlayOpen(), "PreviewVisible false after close toggle");
        Expect(fx.rt.releaseFocusCalls >= 1 && fx.rt.releaseFrameCalls >= 1, "close releases focus and frame demand");

        Expect(toggleReg.callback(toggleReg.userData) == DMUI_RESULT_OK, "toggle on for persisted true flush check");
        Expect(fx.settings.Flush(true), "SettingsService flush persists settings true");
        {
            std::lock_guard<std::mutex> lock(fx.settingsRepo.mutex);
            Expect(fx.settingsRepo.saved.Ui.PreviewVisible, "persisted settings file has PreviewVisible=true");
        }
        Expect(toggleReg.callback(toggleReg.userData) == DMUI_RESULT_OK, "toggle off after persisted true check");
        Expect(fx.settings.Flush(true), "SettingsService flush persists settings");
        {
            std::lock_guard<std::mutex> lock(fx.settingsRepo.mutex);
            Expect(!fx.settingsRepo.saved.Ui.PreviewVisible, "persisted settings file has PreviewVisible=false");
        }

        UiState uiBefore{};
        uiBefore.Scale = 125;
        uiBefore.PreviewVisible = false;
        uiBefore.CurrentPage = "page.catalogs";
        Expect(fx.settings.UpdateUiState(uiBefore), "preset custom UiState before toggle");
        Expect(toggleReg.callback(toggleReg.userData) == DMUI_RESULT_OK, "toggle on again");
        Expect(fx.settings.GetSnapshot().Ui.PreviewVisible
            && fx.settings.GetSnapshot().Ui.Scale == 125
            && fx.settings.GetSnapshot().Ui.CurrentPage == "page.catalogs",
            "SetPreviewVisible preserves other UiState fields");

        toggleReg.callback(toggleReg.userData);
        (void)fx.view.TogglePreview();

        fx.rt.focusQueryFocused = 1u;
        fx.rt.focusQueryEndReason = DMUI_OVERLAY_FOCUS_END_NONE;
        (void)fx.DrawBridgeOverlay();
        fx.rt.focusQueryFocused = 0u;
        fx.rt.focusQueryEndReason = DMUI_OVERLAY_FOCUS_END_CANCELED;
        (void)fx.DrawBridgeOverlay();
        Expect(!fx.presenter.GetPreviewVisible() && !fx.view.IsOverlayOpen(),
            "focus-loss endReason CANCELED persists PreviewVisible=false and releases overlay");
    }

    void CaseOverlayFailureRollbackAndMinorGate()
    {
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            Expect(fx.RegisterAndReady(2), "minor 2 bridge ready");
            fx.rt.requestFocusResult = DMUI_RESULT_BUSY;
            Expect(DmuiGeneratorView::TogglePreviewActionThunk(&fx.view) == DMUI_RESULT_OK, "toggle thunk OK on busy focus");
            Expect(!fx.presenter.GetPreviewVisible() && !fx.view.IsOverlayOpen(), "focus BUSY rolls back visibility");
            Expect(fx.rt.requestFrameCalls == 1 && fx.rt.releaseFrameCalls == 1, "focus BUSY releases acquired frame demand");
        }
        {
            std::unique_ptr<Fixture> fx2Owner = std::make_unique<Fixture>(); Fixture& fx2 = *fx2Owner;
            Expect(fx2.RegisterAndReady(2), "minor 2 fresh bridge ready for configure failure");
            fx2.rt.configureOverlayResult = DMUI_RESULT_CALLBACK_FAILED;
            (void)fx2.view.TogglePreview();
            Expect(!fx2.presenter.GetPreviewVisible(), "configureOverlay failure rolls back visibility");
            Expect(fx2.rt.requestFocusCalls == 0, "focus not requested when configureOverlay fails");
            Expect(fx2.rt.requestFrameCalls == 1 && fx2.rt.releaseFrameCalls == 1, "configure failure releases frame demand");
        }
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            Expect(fx.RegisterAndReady(0), "minor 0 host registers and becomes Ready");
            Expect(fx.bridge.GetAbiMinor() == 0u, "bridge negotiated ABI minor 0");
            (void)DmuiGeneratorView::TogglePreviewActionThunk(&fx.view);
            Expect(!fx.presenter.GetPreviewVisible() && !fx.view.IsOverlayOpen(),
                "minor 0 overlay focus unsupported -> preference stays false");
            Expect(fx.rt.requestFocusCalls == 0 && fx.rt.releaseFocusCalls == 0,
                "minor 0 never calls focus slots via view");
        }
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            fx.presenter.SetPreviewVisible(true);
            Expect(fx.RegisterAndReady(2), "bridge ready for persisted startup overlay");
            fx.rt.focusQueryFocused = 1u;
            (void)fx.DrawBridgeSettings();
            Expect(fx.view.IsOverlayOpen() && fx.presenter.GetPreviewVisible(), "persisted PreviewVisible restored on ready draw");
            const int frameReqAfterFirst = fx.rt.requestFrameCalls;
            (void)fx.DrawBridgeSettings();
            (void)fx.DrawBridgeSettings();
            Expect(fx.rt.requestFrameCalls == frameReqAfterFirst, "persisted overlay open does not re-request frame every draw");
        }
    }

    void CaseAppOpenMissingPageAndMissingHost()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(DmuiGeneratorView::PageDrawThunk(&fx.view) == DMUI_RESULT_OK, "settings draw with unregistered bridge OK");
        Expect(DmuiGeneratorView::OverlayPageDrawThunk(&fx.view) == DMUI_RESULT_OK, "overlay draw with unregistered bridge OK");
        Expect(fx.rt.fieldCount == 0, "missing bridge draws nothing from bridge callbacks");

        Expect(DmuiGeneratorView::PageDrawThunk(nullptr) == DMUI_RESULT_OK, "null userData settings thunk safe");
        Expect(DmuiGeneratorView::OverlayPageDrawThunk(nullptr) == DMUI_RESULT_OK, "null overlay thunk safe");
        Expect(DmuiGeneratorView::OpenActionThunk(nullptr) == DMUI_RESULT_OK, "null open action thunk safe");
        Expect(DmuiGeneratorView::TogglePreviewActionThunk(nullptr) == DMUI_RESULT_OK, "null toggle action thunk safe");

        Expect(DmuiGeneratorView::OpenActionThunk(&fx.view) == DMUI_RESULT_OK, "app.open without registered page safe OK");
        Expect(fx.rt.selectPageCalls == 0, "no selectPage when generator page missing");
        Expect(DmuiGeneratorView::TogglePreviewActionThunk(&fx.view) == DMUI_RESULT_OK, "toggle with bridge not ready safe OK");
        Expect(!fx.presenter.GetPreviewVisible(), "toggle when bridge not ready leaves preference unchanged");

        Expect(fx.view.Draw(fx.rt.api, 2u, DMUI_INVALID_CLIENT_HANDLE) == DMUI_RESULT_OK, "invalid client no-op");
        DMUI_HostAPI nullUiApi = fx.rt.api;
        nullUiApi.ui = nullptr;
        Expect(fx.view.Draw(nullUiApi, 2u, 0x101u) == DMUI_RESULT_OK, "null ui table no-op");

        {
            DmuiDiscoveryHooks absentHooks{};
            absentHooks.getModuleHandleW = &ViewFakeGetModuleHandleW;
            absentHooks.getProcAddress = &ViewFakeGetProcAddress;
            DmuiHostBridge absentBridge(absentHooks);
            g_rt->modulePresent = false;
            const bool absentRegistered = absentBridge.PostPostLoad();
            g_rt->modulePresent = true;
            Expect(!absentRegistered, "absent DMUI module fails bridge registration");
            DmuiGeneratorView absentView(fx.presenter, absentBridge, UserRootPath());
            Expect(absentView.DrawFromBridge() == DMUI_RESULT_OK && absentView.DrawOverlayFromBridge() == DMUI_RESULT_OK,
                "missing host view draws are no-op OK");
            absentView.CancelDialogs();
        }
    }

    class ThrowAfterBodyView final : public DmuiGeneratorView
    {
    public:
        using DmuiGeneratorView::DmuiGeneratorView;
        bool ThrowBeforeBase{false};

    protected:
        DMUI_Result RenderBody(const DMUI_HostAPI& api, uint32_t abiMinor, DMUI_ClientHandle client) override
        {
            if (ThrowBeforeBase)
            {
                throw std::runtime_error("throw before base body");
            }
            (void)DmuiGeneratorView::RenderBody(api, abiMinor, client);
            throw std::runtime_error("throw after base body");
        }
    };

    void CaseBracketSymmetryVisibilityAndExceptions()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        (void)fx.DrawView();
        Expect(fx.rt.fieldDepth == 0 && fx.rt.endFieldCalls == fx.rt.visibleFieldBegins
            && fx.rt.unbalancedEndFields == 0, "field brackets balanced on normal draw");
        Expect(fx.rt.disabledStackTop == 0 && fx.rt.disabledDepth == 0
            && fx.rt.endDisabledCalls == fx.rt.beginDisabledCalls
            && fx.rt.unbalancedEndDisabled == 0, "disabled brackets balanced on normal draw");
        Expect(fx.rt.idDepth == 0 && fx.rt.pushIdCalls == fx.rt.popIdCalls, "pushID/popID balanced");

        {
            ThrowAfterBodyView throwing(fx.presenter, fx.bridge, UserRootPath());
            fx.rt.ResetFrame();
            const DMUI_Result r = throwing.Draw(fx.rt.api, 2u, fx.Client());
            Expect(r == DMUI_RESULT_CALLBACK_FAILED, "throw after base body contained as CALLBACK_FAILED");
            Expect(fx.rt.fieldDepth == 0 && fx.rt.endFieldCalls == fx.rt.visibleFieldBegins
                && fx.rt.disabledStackTop == 0 && fx.rt.idDepth == 0, "RAII brackets balanced after exception unwind");

            fx.rt.ResetFrame();
            throwing.ThrowBeforeBase = true;
            Expect(throwing.Draw(fx.rt.api, 2u, fx.Client()) == DMUI_RESULT_CALLBACK_FAILED,
                "throw before base body contained");
        }

        fx.rt.ResetFrame();
        fx.rt.forceFieldInvisible = true;
        (void)fx.view.Draw(fx.rt.api, 2u, fx.Client());
        Expect(fx.rt.endFieldCalls == 0 && fx.rt.fieldDepth == 0, "invisible beginField never calls endField");
        Expect(fx.rt.sliderCount == 0 && fx.rt.inputCount == 0, "invisible fields draw no sliders/inputs inside them");

        fx.rt.ResetFrame();
        fx.rt.forceFieldInvisible = false;
        fx.rt.beginFieldResult = DMUI_RESULT_BUSY;
        (void)fx.view.Draw(fx.rt.api, 2u, fx.Client());
        Expect(fx.rt.endFieldCalls == 0 && fx.rt.fieldDepth == 0, "failed beginField never calls endField");
        fx.rt.beginFieldResult = DMUI_RESULT_OK;
    }

    void CaseDialogCleanupErrorAndCancel()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("DialogSky", false), "load catalog for dialog cleanup");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.saveRecipe"));
        Expect(fx.view.IsDialogActive(), "dialog open for poll error test");
        fx.rt.dialogScript = DialogScript::PollError;
        (void)fx.DrawView();
        Expect(!fx.view.IsDialogActive() && fx.rt.cancelDialogCalls == 1, "poll error cancels dialog and clears state");

        fx.ClickButton(DmuiStrings::EnglishCStr("catalog.saveRecipe"));
        Expect(fx.view.IsDialogActive(), "dialog reopened for CancelDialogs test");
        fx.view.CancelDialogs();
        Expect(!fx.view.IsDialogActive() && fx.rt.cancelDialogCalls == 2, "CancelDialogs cancels active dialog");

        fx.view.CancelDialogs();
        const int cancelBefore = fx.rt.cancelDialogCalls;
        {
            DmuiGeneratorView scopedView(fx.presenter, fx.bridge, UserRootPath());
            // Open dialog on scopedView via direct button press using Draw on scopedView.
            fx.rt.ResetFrame();
            CopyStr(fx.rt.buttonLabel, sizeof(fx.rt.buttonLabel), DmuiStrings::EnglishCStr("catalog.saveRecipe"));
            (void)scopedView.Draw(fx.rt.api, 2u, fx.Client());
            fx.rt.ClearPendingActions();
            Expect(scopedView.IsDialogActive(), "scoped view opened its own dialog");
        }
        Expect(fx.rt.cancelDialogCalls == cancelBefore + 1, "view destructor cancels still-open dialog");
    }

    void CaseLocalizationResolveTextMinorGateAndFallback()
    {
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            fx.rt.customResolvePrefix = true;
            (void)fx.DrawView(2u);
            const FieldRec* f = fx.rt.FindField("generation.seed");
            Expect(f != nullptr && std::strcmp(f->label, "T:$generation.seed") == 0,
                "resolveText receives $ translation key at ABI 2.2 and caches localized result");
            Expect(fx.view.AreStringsResolved(), "strings marked resolved after successful resolveText");
        }
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            fx.rt.customResolvePrefix = true;
            (void)fx.DrawView(1u);
            const FieldRec* f = fx.rt.FindField("generation.seed");
            Expect(fx.rt.resolveTextCalls == 0, "resolveText slot not called at ABI minor 1");
            Expect(f != nullptr && std::strcmp(f->label, "Catalog Seed") == 0, "English fallback used at minor 1");
        }
        {
            std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
            fx.rt.resolveHostNotReady = true;
            (void)fx.DrawView(2u);
            Expect(!fx.view.AreStringsResolved(), "HOST_NOT_READY leaves strings pending for retry");
            fx.rt.resolveHostNotReady = false;
            (void)fx.DrawView(2u);
            Expect(fx.view.AreStringsResolved(), "retry resolves strings once host ready");
            const FieldRec* f = fx.rt.FindField("generation.seed");
            Expect(f != nullptr && std::strcmp(f->label, "Catalog Seed") == 0, "resolved label present after retry");

            fx.rt.failResolveAll = true;
            fx.view.RefreshStrings(&fx.rt.api, 2u);
            const FieldRec* f2 = fx.rt.FindField("generation.seed");
            Expect(f2 != nullptr && std::strcmp(f2->label, "Catalog Seed") == 0, "TEXT_NOT_FOUND falls back to English string");
        }
    }

    void CaseZeroSteadyStateDrawAllocations()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        Expect(fx.LoadCatalogForTest("AllocSky", false), "load catalog for allocation test");
        Expect(fx.RegisterAndReady(2), "bridge ready for allocation test");

        for (int i = 0; i < 10; ++i)
        {
            (void)fx.DrawView(2u);
        }

        fx.rt.ResetFrame();
        std::size_t nonOk = 0;
        g_countNew = true;
        g_newCalls = 0;
        for (int i = 0; i < 200; ++i)
        {
            fx.rt.ResetFrame();
            if (fx.view.Draw(fx.rt.api, 2u, fx.Client()) != DMUI_RESULT_OK)
            {
                ++nonOk;
            }
        }
        const std::size_t settingsNewCalls = g_newCalls;
        g_countNew = false;

        Expect(nonOk == 0u && settingsNewCalls == 0u, "zero operator new across 200 settings draws count=" + std::to_string(settingsNewCalls));

        (void)DmuiGeneratorView::TogglePreviewActionThunk(&fx.view);
        fx.rt.focusQueryFocused = 1u;
        for (int i = 0; i < 5; ++i)
        {
            (void)fx.DrawBridgeOverlay();
        }

        nonOk = 0;
        g_countNew = true;
        g_newCalls = 0;
        for (int i = 0; i < 200; ++i)
        {
            fx.rt.ResetFrame();
            if (fx.view.DrawOverlayFromBridge() != DMUI_RESULT_OK)
            {
                ++nonOk;
            }
        }
        const std::size_t overlayNewCalls = g_newCalls;
        g_countNew = false;

        Expect(nonOk == 0u && overlayNewCalls == 0u, "zero operator new across 200 overlay draws count=" + std::to_string(overlayNewCalls));
    }

    void CaseBusyCatalogTaskDoesNotBlockDraw()
    {
        std::unique_ptr<Fixture> fxOwner = std::make_unique<Fixture>(); Fixture& fx = *fxOwner;
        {
            std::lock_guard<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockNextLoad = true;
            fx.catalogRepo.loadBlockedEntered = false;
        }
        Expect(fx.presenter.LoadCatalog(UserRootPath() / "SlowCatalog.bin"), "slow load enqueued");
        {
            std::unique_lock<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockCv.wait_for(blockLock, std::chrono::seconds(2), [&]() { return fx.catalogRepo.loadBlockedEntered; });
        }
        Expect(fx.presenter.GetSnapshot().Busy, "snapshot Busy while worker blocked on load");
        const auto start = std::chrono::steady_clock::now();
        const DMUI_Result r = fx.DrawView();
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();
        Expect(r == DMUI_RESULT_OK && elapsedMs < 500, "draw during busy load returns immediately OK");
        Expect(fx.rt.fieldCount > 25, "draw during busy renders full field set");

        {
            std::lock_guard<std::mutex> blockLock(fx.catalogRepo.blockMutex);
            fx.catalogRepo.blockNextLoad = false;
        }
        fx.catalogRepo.blockCv.notify_all();
        Expect(fx.PumpUntilIdle(), "slow load finishes after gate release");
    }
}


int main()
{
    RunCase("registrations_and_one_shot_bridge", &CaseRegistrationsAndOneShotBridge);
    RunCase("all_21_fields_inventory_ranges_and_sections", &CaseAll21FieldsInventoryRangesAndSections);
    RunCase("seed_full_range_and_algorithm_fixed", &CaseSeedFullRangeAndAlgorithmFixed);
    RunCase("all_21_fields_edit_dispatch", &CaseAll21FieldsEditDispatch);
    RunCase("cross_field_validation_and_all_errors_shown", &CaseCrossFieldValidationAndAllErrorsShown);
    RunCase("rotation_sliders_and_empty_state", &CaseRotationSlidersAndEmptyState);
    RunCase("read_only_lock_unlock_and_confirmations", &CaseReadOnlyLockUnlockAndConfirmations);
    RunCase("read_only_cancel_and_relock", &CaseReadOnlyCancelAndRelock);
    RunCase("generate_cancel_progress_and_auto_preview", &CaseGenerateCancelProgressAndAutoPreview);
    RunCase("catalog_save_removed_and_new_revert", &CaseCatalogSaveRemovedAndNewRevert);
    RunCase("new_catalog_when_read_only_locked", &CaseNewCatalogWhenReadOnlyLocked);
    RunCase("new_catalog_busy_guard", &CaseNewCatalogBusyGuard);
    RunCase("dialog_poll_buffer_and_pending", &CaseDialogPollBufferAndPending);
    RunCase("recipe_load_save_and_paths", &CaseRecipeLoadSaveAndPaths);
    RunCase("overlay_actions_geometry_focus_and_persistence", &CaseOverlayActionsGeometryFocusAndPersistence);
    RunCase("overlay_failure_rollback_and_minor_gate", &CaseOverlayFailureRollbackAndMinorGate);
    RunCase("app_open_missing_page_and_missing_host", &CaseAppOpenMissingPageAndMissingHost);
    RunCase("bracket_symmetry_visibility_and_exceptions", &CaseBracketSymmetryVisibilityAndExceptions);
    RunCase("dialog_cleanup_error_and_cancel", &CaseDialogCleanupErrorAndCancel);
    RunCase("localization_resolveText_minor_gate_and_fallback", &CaseLocalizationResolveTextMinorGateAndFallback);
    RunCase("zero_steady_state_draw_allocations", &CaseZeroSteadyStateDrawAllocations);
    RunCase("busy_catalog_task_does_not_block_draw", &CaseBusyCatalogTaskDoesNotBlockDraw);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
