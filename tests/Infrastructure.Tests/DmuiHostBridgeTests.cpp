#include "Infrastructure/UI/DmuiHostBridge.h"
#include "Infrastructure/UI/DmuiStrings.h"

#include <DearModdingUI/CUIAPI.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#ifndef STARRYSKIES_SOURCE_DIR
#define STARRYSKIES_SOURCE_DIR "."
#endif

namespace
{
    using namespace StarrySkies;

    static_assert(std::is_base_of_v<IErrorPresenter, DmuiHostBridge>);
    static_assert(noexcept(std::declval<DmuiHostBridge&>().PostPostLoad()));
    static_assert(noexcept(std::declval<DmuiHostBridge&>().Shutdown()));
    static_assert(noexcept(std::declval<DmuiHostBridge&>().Notify(std::declval<const Error&>())));
    static_assert(noexcept(DmuiStrings::English("render.exposure")));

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

    struct RecordedPage
    {
        std::string id;
        std::string displayName;
        std::string categoryId;
        DMUI_PageKind kind{0};
        DMUI_PageDrawCallback draw{nullptr};
        void* userData{nullptr};
        DMUI_PageHandle handle{0};
    };

    struct FakeHostState
    {
        DMUI_HostAPI api{};
        DMUI_UIAPI ui{};

        bool modulePresent{true};
        bool exportPresent{true};
        bool returnNullApi{false};
        uint32_t maxSupportedMinor{2};
        uint32_t reportedAbiMajor{DMUI_ABI_MAJOR};
        bool nullUi{false};
        bool nullRegisterClient{false};
        bool nullRegisterPage{false};
        bool nullRegisterCategory{false};
        bool nullQueryState{false};
        bool nullRegisterAction{false};
        bool nullConfigureOverlay{false};
        bool nullOverlayFocusSlots{false};

        bool registrationOpen{true};
        DMUI_HostState hostState{DMUI_HOST_STATE_WAITING_FOR_PRESENT};
        DMUI_Result clientResult{DMUI_RESULT_OK};
        bool clientZeroHandle{false};
        DMUI_Result categoryResult{DMUI_RESULT_OK};
        DMUI_Result pageResult{DMUI_RESULT_OK};
        std::size_t failPageIndex{static_cast<std::size_t>(-1)};

        int getModuleCalls{0};
        int getProcCalls{0};
        int clientRegisterCalls{0};
        int categoryRegisterCalls{0};
        int pageRegisterCalls{0};
        int queryStateCalls{0};
        int diagnosticCalls{0};
        DMUI_Result diagnosticResult{DMUI_RESULT_OK};

        std::vector<std::wstring> moduleNames;
        std::vector<std::string> symbolNames;
        std::vector<uint32_t> requestedAbis;
        std::vector<std::string> eventLog;

        DMUI_ClientDescriptor clientDesc{};
        bool clientRegistered{false};
        DMUI_ClientHandle nextClientHandle{0x101};
        DMUI_ClientHandle clientHandle{0};
        std::string clientId;
        std::string clientDisplayName;
        uint32_t clientVersion{0};

        std::string categoryId;
        std::string categoryDisplayName;
        bool categoryRegistered{false};
        std::vector<RecordedPage> pages;

        std::vector<DMUI_ClientHandle> diagnosticClients;
        std::vector<DMUI_StatusSeverity> diagnosticSeverities;
        std::vector<std::string> diagnosticScopes;
        std::vector<std::string> diagnosticSummaries;
        std::vector<std::string> diagnosticDetails;
        std::vector<bool> diagnosticDetailNull;

        int actionRegisterCalls{0};
        DMUI_Result actionResult{DMUI_RESULT_OK};
        std::size_t failActionIndex{static_cast<std::size_t>(-1)};
        bool actionZeroHandle{false};
        std::vector<DMUI_ActionDescriptor> actions;
        std::vector<DMUI_ActionHandle> actionHandles;
        std::vector<DMUI_PageKind> pageKinds;

        int configureOverlayCalls{0};
        int selectPageCalls{0};
        int requestFrameCalls{0};
        int releaseFrameCalls{0};
        int requestFocusCalls{0};
        int releaseFocusCalls{0};
        int queryFocusCalls{0};
        DMUI_PageHandle lastOverlayPage{DMUI_INVALID_PAGE_HANDLE};
        DMUI_PageHandle lastSelectPageHandle{DMUI_INVALID_PAGE_HANDLE};
        DMUI_PageHandle lastFramePage{DMUI_INVALID_PAGE_HANDLE};
        DMUI_PageHandle lastFocusPage{DMUI_INVALID_PAGE_HANDLE};
        DMUI_ManagedOverlayOptions lastOverlayOptions{};
        uint32_t focusQueryValue{0};
        DMUI_OverlayFocusEndReason focusEndReason{DMUI_OVERLAY_FOCUS_END_NONE};
    };

    FakeHostState* g_host = nullptr;

    const DMUI_HostAPI* DMUI_CALL FakeGetApi(uint32_t requestedAbi) noexcept;
    DMUI_Result DMUI_CALL FakeRegisterClient(const DMUI_ClientDescriptor* descriptor, DMUI_ClientHandle* outClient) noexcept;
    DMUI_Result DMUI_CALL FakeRegisterCategory(DMUI_ClientHandle client, const DMUI_CategoryDescriptor* descriptor) noexcept;
    DMUI_Result DMUI_CALL FakeRegisterPage(DMUI_ClientHandle client, const DMUI_PageDescriptor* descriptor, DMUI_PageHandle* outPage) noexcept;
    DMUI_Result DMUI_CALL FakeQueryState(DMUI_HostStateInfo* state) noexcept;
    DMUI_Result DMUI_CALL FakeReportDiagnostic(DMUI_ClientHandle client, const DMUI_DiagnosticDescriptor* diagnostic) noexcept;
    DMUI_Result DMUI_CALL FakeRegisterAction(DMUI_ClientHandle client, const DMUI_ActionDescriptor* descriptor, DMUI_ActionHandle* outAction) noexcept;
    DMUI_Result DMUI_CALL FakeConfigureOverlay(DMUI_ClientHandle client, DMUI_PageHandle page, const DMUI_ManagedOverlayOptions* options) noexcept;
    DMUI_Result DMUI_CALL FakeSelectPage(DMUI_ClientHandle client, DMUI_PageHandle page) noexcept;
    DMUI_Result DMUI_CALL FakeRequestFrame(DMUI_ClientHandle client, DMUI_PageHandle page) noexcept;
    DMUI_Result DMUI_CALL FakeReleaseFrame(DMUI_ClientHandle client, DMUI_PageHandle page) noexcept;
    DMUI_Result DMUI_CALL FakeRequestOverlayFocus(DMUI_ClientHandle client, DMUI_PageHandle page) noexcept;
    DMUI_Result DMUI_CALL FakeReleaseOverlayFocus(DMUI_ClientHandle client, DMUI_PageHandle page) noexcept;
    DMUI_Result DMUI_CALL FakeQueryOverlayFocus(DMUI_ClientHandle client, DMUI_PageHandle page, DMUI_OverlayFocusInfo* info) noexcept;

    HMODULE WINAPI FakeGetModuleHandleW(const wchar_t* name)
    {
        if (g_host != nullptr)
        {
            ++g_host->getModuleCalls;
            g_host->moduleNames.emplace_back(name != nullptr ? name : L"");
        }
        if (g_host == nullptr || !g_host->modulePresent || name == nullptr || std::wcscmp(name, L"DearModdingUI.dll") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x55550000));
    }

    FARPROC WINAPI FakeGetProcAddress(HMODULE module, const char* symbol)
    {
        if (g_host != nullptr)
        {
            ++g_host->getProcCalls;
            g_host->symbolNames.emplace_back(symbol != nullptr ? symbol : "");
        }
        if (g_host == nullptr || module == nullptr || symbol == nullptr || std::strcmp(symbol, "DMUI_GetAPI") != 0
            || !g_host->exportPresent)
        {
            return nullptr;
        }
        return reinterpret_cast<FARPROC>(&FakeGetApi);
    }

    const DMUI_HostAPI* DMUI_CALL FakeGetApi(uint32_t requestedAbi) noexcept
    {
        try
        {
            if (g_host == nullptr)
            {
                return nullptr;
            }
            g_host->requestedAbis.push_back(requestedAbi);
            const uint32_t major = DMUI_ABI_VERSION_MAJOR(requestedAbi);
            const uint32_t minor = DMUI_ABI_VERSION_MINOR(requestedAbi);
            if (g_host->returnNullApi || major != DMUI_ABI_MAJOR || minor > g_host->maxSupportedMinor)
            {
                return nullptr;
            }
            g_host->api.abiMajor = g_host->reportedAbiMajor;
            g_host->api.ui = g_host->nullUi ? nullptr : &g_host->ui;
            g_host->api.registerClient = g_host->nullRegisterClient ? nullptr : &FakeRegisterClient;
            g_host->api.registerPage = g_host->nullRegisterPage ? nullptr : &FakeRegisterPage;
            g_host->api.registerCategory = g_host->nullRegisterCategory ? nullptr : &FakeRegisterCategory;
            g_host->api.queryState = g_host->nullQueryState ? nullptr : &FakeQueryState;
            g_host->api.reportDiagnostic = &FakeReportDiagnostic;
            g_host->api.registerAction = g_host->nullRegisterAction ? nullptr : &FakeRegisterAction;
            g_host->api.configureOverlay = g_host->nullConfigureOverlay ? nullptr : &FakeConfigureOverlay;
            g_host->api.selectPage = &FakeSelectPage;
            g_host->api.requestFrame = &FakeRequestFrame;
            g_host->api.releaseFrame = &FakeReleaseFrame;
            g_host->api.requestOverlayFocus = g_host->nullOverlayFocusSlots ? nullptr : &FakeRequestOverlayFocus;
            g_host->api.releaseOverlayFocus = g_host->nullOverlayFocusSlots ? nullptr : &FakeReleaseOverlayFocus;
            g_host->api.queryOverlayFocus = g_host->nullOverlayFocusSlots ? nullptr : &FakeQueryOverlayFocus;
            return &g_host->api;
        }
        catch (...)
        {
            return nullptr;
        }
    }

    DMUI_Result DMUI_CALL FakeRegisterClient(const DMUI_ClientDescriptor* descriptor, DMUI_ClientHandle* outClient) noexcept
    {
        try
        {
            if (g_host == nullptr || descriptor == nullptr || outClient == nullptr)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            ++g_host->clientRegisterCalls;
            *outClient = DMUI_INVALID_CLIENT_HANDLE;
            if (!g_host->registrationOpen)
            {
                return DMUI_RESULT_REGISTRATION_CLOSED;
            }
            if (descriptor->onHostReady == nullptr || descriptor->onHostUnavailable == nullptr)
            {
                return DMUI_RESULT_INVALID_DESCRIPTOR;
            }
            if (g_host->clientResult != DMUI_RESULT_OK)
            {
                return g_host->clientResult;
            }
            g_host->clientDesc = *descriptor;
            g_host->clientId = descriptor->id != nullptr ? descriptor->id : "";
            g_host->clientDisplayName = descriptor->displayName != nullptr ? descriptor->displayName : "";
            g_host->clientVersion = descriptor->version;
            g_host->clientHandle = g_host->clientZeroHandle ? DMUI_INVALID_CLIENT_HANDLE : g_host->nextClientHandle;
            g_host->clientRegistered = true;
            g_host->eventLog.emplace_back("client");
            *outClient = g_host->clientHandle;
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_RESOURCE_EXHAUSTED;
        }
    }

    DMUI_Result DMUI_CALL FakeRegisterCategory(DMUI_ClientHandle client, const DMUI_CategoryDescriptor* descriptor) noexcept
    {
        try
        {
            if (g_host == nullptr || descriptor == nullptr)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            ++g_host->categoryRegisterCalls;
            if (client != g_host->clientHandle || !g_host->clientRegistered)
            {
                return DMUI_RESULT_CLIENT_NOT_FOUND;
            }
            if (!g_host->registrationOpen)
            {
                return DMUI_RESULT_REGISTRATION_CLOSED;
            }
            if (g_host->categoryResult != DMUI_RESULT_OK)
            {
                return g_host->categoryResult;
            }
            g_host->categoryId = descriptor->id != nullptr ? descriptor->id : "";
            g_host->categoryDisplayName = descriptor->displayName != nullptr ? descriptor->displayName : "";
            g_host->categoryRegistered = true;
            g_host->eventLog.emplace_back("category");
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_RESOURCE_EXHAUSTED;
        }
    }

    DMUI_Result DMUI_CALL FakeRegisterPage(DMUI_ClientHandle client, const DMUI_PageDescriptor* descriptor, DMUI_PageHandle* outPage) noexcept
    {
        try
        {
            if (g_host == nullptr || descriptor == nullptr || outPage == nullptr)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            *outPage = DMUI_INVALID_PAGE_HANDLE;
            const std::size_t index = g_host->pages.size();
            ++g_host->pageRegisterCalls;
            if (client != g_host->clientHandle || !g_host->clientRegistered)
            {
                return DMUI_RESULT_CLIENT_NOT_FOUND;
            }
            if (!g_host->registrationOpen)
            {
                return DMUI_RESULT_REGISTRATION_CLOSED;
            }
            if (descriptor->categoryId != nullptr && descriptor->categoryId[0] != '\0'
                && (!g_host->categoryRegistered || std::string(descriptor->categoryId) != g_host->categoryId))
            {
                return DMUI_RESULT_CATEGORY_NOT_FOUND;
            }
            if (g_host->pageResult != DMUI_RESULT_OK || index == g_host->failPageIndex)
            {
                return g_host->pageResult != DMUI_RESULT_OK ? g_host->pageResult : DMUI_RESULT_DUPLICATE_PAGE_ID;
            }
            RecordedPage recorded{};
            recorded.id = descriptor->id != nullptr ? descriptor->id : "";
            recorded.displayName = descriptor->displayName != nullptr ? descriptor->displayName : "";
            recorded.categoryId = descriptor->categoryId != nullptr ? descriptor->categoryId : "";
            recorded.kind = descriptor->kind;
            recorded.draw = descriptor->draw;
            recorded.userData = descriptor->userData;
            recorded.handle = static_cast<DMUI_PageHandle>(0x201 + index);
            g_host->pages.push_back(recorded);
            g_host->pageKinds.push_back(descriptor->kind);
            g_host->eventLog.push_back(std::string("page:") + recorded.id);
            *outPage = recorded.handle;
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_RESOURCE_EXHAUSTED;
        }
    }

    DMUI_Result DMUI_CALL FakeQueryState(DMUI_HostStateInfo* state) noexcept
    {
        if (g_host == nullptr || state == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->queryStateCalls;
        *state = DMUI_HostStateInfo{};
        state->state = g_host->hostState;
        state->registrationOpen = g_host->registrationOpen ? 1u : 0u;
        state->clientCount = g_host->clientRegistered ? 1u : 0u;
        state->pageCount = static_cast<uint32_t>(g_host->pages.size());
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeReportDiagnostic(DMUI_ClientHandle client, const DMUI_DiagnosticDescriptor* diagnostic) noexcept
    {
        try
        {
            if (g_host == nullptr || diagnostic == nullptr)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            ++g_host->diagnosticCalls;
            g_host->diagnosticClients.push_back(client);
            g_host->diagnosticSeverities.push_back(diagnostic->severity);
            g_host->diagnosticScopes.emplace_back(diagnostic->scope != nullptr ? diagnostic->scope : "");
            g_host->diagnosticSummaries.emplace_back(diagnostic->summary != nullptr ? diagnostic->summary : "");
            g_host->diagnosticDetailNull.push_back(diagnostic->detail == nullptr);
            g_host->diagnosticDetails.emplace_back(diagnostic->detail != nullptr ? diagnostic->detail : "");
            return g_host->diagnosticResult;
        }
        catch (...)
        {
            return DMUI_RESULT_RESOURCE_EXHAUSTED;
        }
    }

    DMUI_Result DMUI_CALL FakeRegisterAction(DMUI_ClientHandle client, const DMUI_ActionDescriptor* descriptor, DMUI_ActionHandle* outAction) noexcept
    {
        try
        {
            if (g_host == nullptr || descriptor == nullptr || outAction == nullptr)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            *outAction = DMUI_INVALID_ACTION_HANDLE;
            const std::size_t index = g_host->actions.size();
            ++g_host->actionRegisterCalls;
            if (!g_host->registrationOpen)
            {
                return DMUI_RESULT_REGISTRATION_CLOSED;
            }
            if (client != g_host->clientHandle || !g_host->clientRegistered)
            {
                return DMUI_RESULT_CLIENT_NOT_FOUND;
            }
            if (g_host->actionResult != DMUI_RESULT_OK || index == g_host->failActionIndex)
            {
                return g_host->actionResult != DMUI_RESULT_OK ? g_host->actionResult : DMUI_RESULT_DUPLICATE_ACTION_ID;
            }
            g_host->actions.push_back(*descriptor);
            const DMUI_ActionHandle handle = g_host->actionZeroHandle
                ? DMUI_INVALID_ACTION_HANDLE
                : static_cast<DMUI_ActionHandle>(0x301 + index);
            g_host->actionHandles.push_back(handle);
            g_host->eventLog.push_back(std::string("action:") + (descriptor->id != nullptr ? descriptor->id : ""));
            *outAction = handle;
            return DMUI_RESULT_OK;
        }
        catch (...)
        {
            return DMUI_RESULT_RESOURCE_EXHAUSTED;
        }
    }

    DMUI_Result DMUI_CALL FakeConfigureOverlay(DMUI_ClientHandle, DMUI_PageHandle page, const DMUI_ManagedOverlayOptions* options) noexcept
    {
        if (g_host == nullptr || options == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->configureOverlayCalls;
        g_host->lastOverlayPage = page;
        g_host->lastOverlayOptions = *options;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSelectPage(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_host == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->selectPageCalls;
        g_host->lastSelectPageHandle = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeRequestFrame(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_host == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->requestFrameCalls;
        g_host->lastFramePage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeReleaseFrame(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_host == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->releaseFrameCalls;
        g_host->lastFramePage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeRequestOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_host == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->requestFocusCalls;
        g_host->lastFocusPage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeReleaseOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle page) noexcept
    {
        if (g_host == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->releaseFocusCalls;
        g_host->lastFocusPage = page;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeQueryOverlayFocus(DMUI_ClientHandle, DMUI_PageHandle page, DMUI_OverlayFocusInfo* info) noexcept
    {
        if (g_host == nullptr || info == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_host->queryFocusCalls;
        g_host->lastFocusPage = page;
        info->focused = g_host->focusQueryValue;
        info->endReason = g_host->focusEndReason;
        info->generation = 1u;
        return DMUI_RESULT_OK;
    }

    struct ScopedFakeHost
    {
        FakeHostState state{};
        ScopedFakeHost()
        {
            state.api.reportDiagnostic = &FakeReportDiagnostic;
            g_host = &state;
        }
        ~ScopedFakeHost() { g_host = nullptr; }
        ScopedFakeHost(const ScopedFakeHost&) = delete;
        ScopedFakeHost& operator=(const ScopedFakeHost&) = delete;
    };

    DmuiDiscoveryHooks MakeHooks()
    {
        DmuiDiscoveryHooks hooks{};
        hooks.getModuleHandleW = &FakeGetModuleHandleW;
        hooks.getProcAddress = &FakeGetProcAddress;
        return hooks;
    }

    DMUI_Result DMUI_CALL DummyPageDraw(void* userData) noexcept
    {
        int* counter = static_cast<int*>(userData);
        if (counter != nullptr)
        {
            ++(*counter);
        }
        return DMUI_RESULT_OK;
    }

    std::vector<std::string> ReadUtf16TranslationLines(const std::filesystem::path& path, bool& bomOk)
    {
        std::ifstream stream(path, std::ios::binary);
        const std::vector<unsigned char> bytes{
            std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};

        bomOk = bytes.size() >= 2 && bytes[0] == 0xFFu && bytes[1] == 0xFEu && ((bytes.size() - 2) % 2 == 0);
        std::vector<std::string> lines;
        if (!bomOk)
        {
            return lines;
        }

        std::string current;
        for (std::size_t offset = 2; offset < bytes.size(); offset += 2)
        {
            const unsigned int codeUnit = static_cast<unsigned int>(bytes[offset])
                | (static_cast<unsigned int>(bytes[offset + 1]) << 8u);
            if (codeUnit == 0x0Au)
            {
                lines.push_back(current);
                current.clear();
            }
            else if (codeUnit != 0x0Du)
            {
                if (codeUnit < 0x80u)
                {
                    current.push_back(static_cast<char>(codeUnit));
                }
                else if (codeUnit < 0x800u)
                {
                    current.push_back(static_cast<char>(0xC0u | (codeUnit >> 6u)));
                    current.push_back(static_cast<char>(0x80u | (codeUnit & 0x3Fu)));
                }
            }
        }
        if (!current.empty())
        {
            lines.push_back(current);
        }
        return lines;
    }

    std::vector<DmuiPageRegistration> MakePageList(int count)
    {
        static const char* ids[] = {"rendering", "extra2", "extra3", "extra4"};
        static const char* names[] = {"$page.rendering", "$app.open", "$app.name", "$status.ready"};
        std::vector<DmuiPageRegistration> list;
        for (int i = 0; i < count; ++i)
        {
            DmuiPageRegistration reg{};
            reg.id = ids[i % 4];
            reg.displayName = names[i % 4];
            reg.draw = &DummyPageDraw;
            reg.userData = nullptr;
            reg.sortKey = i;
            list.push_back(reg);
        }
        return list;
    }

    void CaseStringsMatchGeneratedAsset()
    {
        bool bomOk = false;
        const std::filesystem::path path = std::filesystem::path(STARRYSKIES_SOURCE_DIR)
            / "assets" / "translations" / "StarrySkies_en.txt";
        const auto lines = ReadUtf16TranslationLines(path, bomOk);
        Expect(bomOk, "translation asset has UTF-16LE BOM and even byte length");
        Expect(lines.size() == 169u, "translation asset has 169 lines");

        const auto entries = DmuiStrings::All();
        Expect(entries.size() == 169u, "DmuiStrings has 169 entries");

        std::set<std::string> uniqueKeys;
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            const auto& entry = entries[i];
            uniqueKeys.insert(std::string(entry.Key));
            const std::string expectedLine = std::string(entry.TextKey) + "\t" + std::string(entry.English);
            Expect(i < lines.size() && lines[i] == expectedLine, "line " + std::to_string(i) + " matches entry");
            Expect(!entry.Key.empty() && entry.Key.front() != '$', "bare key without dollar");
            Expect(!entry.TextKey.empty() && entry.TextKey.front() == '$', "text key starts with dollar");
            Expect(DmuiStrings::English(entry.Key) == entry.English, "English lookup by bare key");
            Expect(DmuiStrings::English(entry.TextKey) == entry.English, "English lookup by dollar key");
            Expect(DmuiStrings::TranslationKey(entry.Key) == entry.TextKey, "TranslationKey returns dollar key");
            Expect(std::string_view(DmuiStrings::EnglishCStr(entry.Key)) == entry.English, "EnglishCStr NUL-terminated literal");
            Expect(std::string_view(DmuiStrings::TranslationKeyCStr(entry.TextKey)) == entry.TextKey, "TranslationKeyCStr literal");
        }
        Expect(uniqueKeys.size() == 169u, "169 unique bare keys");
        Expect(DmuiStrings::English("no.such.key").empty(), "unknown key English empty");
        Expect(DmuiStrings::TranslationKey("no.such.key").empty(), "unknown key TranslationKey empty");
        Expect(std::string_view(DmuiStrings::EnglishCStr("no.such.key")).empty(), "unknown key EnglishCStr empty string");
        Expect(DmuiStrings::kOwner == "StarrySkies", "owner matches client ID and file stem");
        Expect(DmuiStrings::English("render.exposure") == "Exposure", "spot check exposure");
        Expect(DmuiStrings::English("app.name") == "Starry Skies", "spot check app name");
        Expect(DmuiStrings::English("page.rendering") == "Rendering", "spot check page rendering");
    }

    void CaseHostAbsent()
    {
        ScopedFakeHost fake;
        fake.state.modulePresent = false;
        DmuiHostBridge bridge(MakeHooks());
        const auto pages = MakePageList(1);

        Expect(!bridge.PostPostLoad(pages), "absent host registration fails");
        Expect(fake.state.getModuleCalls == 1, "GetModuleHandleW called once");
        Expect(fake.state.moduleNames.size() == 1 && fake.state.moduleNames[0] == L"DearModdingUI.dll",
            "GetModuleHandleW queried exact DearModdingUI.dll");
        Expect(fake.state.getProcCalls == 0, "GetProcAddress not called without module");
        Expect(!bridge.IsRegistered() && !bridge.IsReady(), "absent host not registered/ready");
        Expect(bridge.GetState() == DmuiBridgeState::Unavailable, "state Unavailable when host absent");
        Expect(bridge.GetApi() == nullptr && bridge.GetUiApi() == nullptr, "API pointers cleared");
        Expect(bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE, "client handle invalid");
        Expect(bridge.GetPageCount() == 0, "zero page handles retained");
        Expect(bridge.GetLastResult() == DMUI_RESULT_HOST_NOT_INITIALIZED, "last result HOST_NOT_INITIALIZED");
    }

    void CaseMissingExportAndNullApi()
    {
        {
            ScopedFakeHost fake;
            fake.state.exportPresent = false;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(), "missing DMUI_GetAPI export fails");
            Expect(fake.state.getProcCalls == 1, "GetProcAddress called once");
            Expect(fake.state.symbolNames.size() == 1 && fake.state.symbolNames[0] == "DMUI_GetAPI",
                "GetProcAddress queried exact DMUI_GetAPI");
            Expect(!bridge.IsRegistered() && bridge.GetApi() == nullptr, "missing export disables UI");
        }
        {
            ScopedFakeHost fake;
            fake.state.returnNullApi = true;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(), "null API table for all minors fails");
            Expect(fake.state.requestedAbis.size() == 3u, "tried all 3 minors 2,1,0");
            Expect(fake.state.requestedAbis[0] == DMUI_MAKE_ABI_VERSION(2, 2), "first request ABI 2.2");
            Expect(fake.state.requestedAbis[1] == DMUI_MAKE_ABI_VERSION(2, 1), "second request ABI 2.1");
            Expect(fake.state.requestedAbis[2] == DMUI_MAKE_ABI_VERSION(2, 0), "third request ABI 2.0");
            Expect(bridge.GetLastResult() == DMUI_RESULT_UNSUPPORTED_ABI, "last result UNSUPPORTED_ABI");
            Expect(!bridge.IsRegistered() && bridge.GetApi() == nullptr, "null API disables UI");
        }
    }

    void CaseAbiNegotiationMinorsAndMajorMismatch()
    {
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 2;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 2 negotiation succeeds");
            Expect(bridge.GetAbiMinor() == 2u, "negotiated minor 2");
            Expect(fake.state.requestedAbis.size() == 1u, "minor 2 accepted on first request");
        }
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 1;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 1 fallback succeeds");
            Expect(bridge.GetAbiMinor() == 1u, "negotiated minor 1");
            Expect(fake.state.requestedAbis.size() == 2u, "2 requests for minor 1");
        }
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 0;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 0 fallback succeeds");
            Expect(bridge.GetAbiMinor() == 0u, "negotiated minor 0");
            Expect(fake.state.requestedAbis.size() == 3u, "3 requests for minor 0");
        }
        {
            ScopedFakeHost fake;
            fake.state.reportedAbiMajor = 3;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(), "abiMajor mismatch rejected");
            Expect(bridge.GetLastResult() == DMUI_RESULT_UNSUPPORTED_ABI, "abiMajor mismatch result code");
            Expect(bridge.GetApi() == nullptr && bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE,
                "mismatch clears API and client handle");
        }
    }

    void CaseNullRequiredSlots()
    {
        auto expectPreflightFail = [](const char* label, void (*configure)(FakeHostState&)) {
            ScopedFakeHost fake;
            configure(fake.state);
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(MakePageList(1)), std::string(label) + " fails registration");
            Expect(fake.state.clientRegisterCalls == 0, std::string(label) + " fails before registerClient");
            Expect(bridge.GetApi() == nullptr && bridge.GetUiApi() == nullptr, std::string(label) + " leaves API cleared");
        };
        expectPreflightFail("null ui", [](FakeHostState& s) { s.nullUi = true; });
        expectPreflightFail("null registerClient", [](FakeHostState& s) { s.nullRegisterClient = true; });
        expectPreflightFail("null registerPage", [](FakeHostState& s) { s.nullRegisterPage = true; });
        expectPreflightFail("null queryState", [](FakeHostState& s) { s.nullQueryState = true; });
        {
            ScopedFakeHost fake;
            fake.state.nullRegisterCategory = true;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(MakePageList(1)), "uncategorized pages do not require registerCategory");
            Expect(fake.state.categoryRegisterCalls == 0, "registerCategory is never called");
        }
    }

    void CaseRegistrationOrderAndBeforeClose()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());
        auto pages = MakePageList(2);

        Expect(bridge.PostPostLoad(pages), "PostPostLoad registration succeeds");
        Expect(bridge.GetState() == DmuiBridgeState::Registering, "state Registering before onHostReady");
        Expect(!bridge.IsReady(), "onHostReady required for readiness");
        Expect(bridge.IsRegistered(), "client registered flag true");
        Expect(bridge.GetApi() == &fake.state.api && bridge.GetUiApi() == &fake.state.ui, "GetApi/GetUiApi valid");
        Expect(bridge.GetClientHandle() == fake.state.clientHandle && bridge.GetClientHandle() != 0, "client handle matches");

        Expect(fake.state.eventLog.size() == 3u, "3 host registration calls total");
        Expect(fake.state.eventLog[0] == "client", "client registered first");
        Expect(fake.state.eventLog[1] == "page:rendering", "first page registered directly after client");
        Expect(fake.state.eventLog[2] == "page:extra2", "second page registered in order");
        Expect(fake.state.categoryRegisterCalls == 0, "no category registration for uncategorized pages");

        Expect(fake.state.clientId == "StarrySkies", "client id StarrySkies");
        Expect(fake.state.clientDisplayName == "$app.name", "client displayName $app.name");
        Expect(fake.state.clientVersion == DMUI_MAKE_VERSION(0, 1), "client version 0.1");
        Expect(fake.state.clientDesc.capabilities == DMUI_CLIENT_CAPABILITY_NONE, "client capabilities NONE");
        Expect(fake.state.clientDesc.origin == DMUI_CLIENT_ORIGIN_NATIVE, "client origin NATIVE");
        Expect(fake.state.clientDesc.iconName == nullptr && fake.state.clientDesc.bridgeSourceLabel == nullptr,
            "client icon and bridge label null");
        Expect(fake.state.clientDesc.userData == &bridge, "client userData is bridge");
        Expect(fake.state.clientDesc.onHostReady != nullptr && fake.state.clientDesc.onHostUnavailable != nullptr,
            "client lifecycle callbacks set");

        Expect(fake.state.categoryId.empty() && fake.state.categoryDisplayName.empty(),
            "no category metadata is registered");
        Expect(fake.state.pages[0].categoryId.empty(), "page is uncategorized");
        Expect(fake.state.pages[0].displayName == "$page.rendering", "rendering displayName key");
        Expect(fake.state.pages[0].kind == DMUI_PAGE_KIND_SETTINGS, "page kind SETTINGS");
        Expect(fake.state.pages[0].draw == &DummyPageDraw, "page draw callback preserved");
        Expect(bridge.GetPageCount() == 2u && bridge.GetPageHandles().size() == 2u, "2 page handles tracked");
        Expect(bridge.GetPageHandles()[0] == fake.state.pages[0].handle
            && bridge.GetPageHandles()[1] == fake.state.pages[1].handle, "page handles match host returned handles");

        DMUI_HostStateInfo info{};
        Expect(fake.state.api.queryState(&info) == DMUI_RESULT_OK && info.registrationOpen == 1u,
            "host registration still open during PostPostLoad completion");

        Expect(bridge.PostPostLoad(pages), "repeated PostPostLoad is idempotent");
        Expect(fake.state.clientRegisterCalls == 1, "repeated PostPostLoad does not re-register client");
        Expect(fake.state.pageRegisterCalls == 2, "repeated PostPostLoad does not duplicate pages");
    }

    void CaseRegistrationClosedAndPreflightErrors()
    {
        {
            ScopedFakeHost fake;
            fake.state.registrationOpen = false;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(MakePageList(1)), "closed registration fails");
            Expect(bridge.GetLastResult() == DMUI_RESULT_REGISTRATION_CLOSED, "REGISTRATION_CLOSED propagated");
            Expect(!bridge.IsRegistered() && bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE,
                "closed registration leaves client handle cleared");
        }
        {
            ScopedFakeHost fake;
            DmuiHostBridge bridge(MakeHooks());
            auto tooMany = std::vector<DmuiPageRegistration>(DmuiHostBridge::kMaxPages + 1, MakePageList(1)[0]);
            Expect(!bridge.PostPostLoad(tooMany), "too many pages rejected");
            Expect(fake.state.clientRegisterCalls == 0, "page count preflight before registerClient");

            auto invalid = MakePageList(1);
            invalid[0].draw = nullptr;
            Expect(!bridge.PostPostLoad(invalid), "null page draw rejected");
            invalid = MakePageList(1);
            invalid[0].id = "";
            Expect(!bridge.PostPostLoad(invalid), "empty page id rejected");
            Expect(fake.state.clientRegisterCalls == 0, "invalid descriptor preflight before registerClient");
        }
    }

    void CaseRegistrationAndPartialFailures()
    {
        {
            ScopedFakeHost fake;
            fake.state.clientResult = DMUI_RESULT_DUPLICATE_CLIENT_ID;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(MakePageList(1)), "client registration failure disables UI");
            Expect(bridge.GetLastResult() == DMUI_RESULT_DUPLICATE_CLIENT_ID, "client failure code preserved");
            Expect(bridge.GetApi() == nullptr && bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE,
                "client failure clears API/handle");
        }
        {
            ScopedFakeHost fake;
            fake.state.clientZeroHandle = true;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(MakePageList(1)), "zero client handle treated as failure");
            Expect(bridge.GetLastResult() == DMUI_RESULT_CLIENT_NOT_FOUND, "zero client handle result");
            Expect(!bridge.IsRegistered(), "zero handle not registered");
        }
        {
            ScopedFakeHost fake;
            fake.state.categoryResult = DMUI_RESULT_DUPLICATE_CATEGORY_ID;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(MakePageList(1)), "unused category failure cannot affect uncategorized pages");
            Expect(bridge.IsRegistered() && bridge.GetApi() != nullptr, "uncategorized registration remains valid");
            Expect(fake.state.categoryRegisterCalls == 0, "category failure slot is never called");
        }
        {
            ScopedFakeHost fake;
            fake.state.failPageIndex = 1;
            DmuiHostBridge bridge(MakeHooks());
            Expect(!bridge.PostPostLoad(MakePageList(2)), "second page failure fails registration");
            Expect(bridge.GetLastResult() == DMUI_RESULT_DUPLICATE_PAGE_ID, "page failure code preserved");
            Expect(!bridge.IsRegistered() && !bridge.IsReady(), "partial pages not usable");
            Expect(bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE && bridge.GetPageCount() == 0,
                "partial page failure clears client and page handles");
            Expect(bridge.GetApi() == nullptr, "partial failure clears API");

            DMUI_HostReadyInfo ready{DMUI_ABI_MAJOR};
            fake.state.clientDesc.onHostReady(&ready, fake.state.clientDesc.userData);
            Expect(!bridge.IsReady(), "late onHostReady after failed registration ignored");
        }
    }

    void CaseHostReadyUnavailableLifecycle()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());
        Expect(bridge.PostPostLoad(MakePageList(1)), "registration for lifecycle test");
        auto onReady = fake.state.clientDesc.onHostReady;
        auto onUnavailable = fake.state.clientDesc.onHostUnavailable;

        onReady(nullptr, fake.state.clientDesc.userData);
        Expect(!bridge.IsReady(), "null HostReadyInfo does not mark ready");

        DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
        onReady(&info, fake.state.clientDesc.userData);
        Expect(bridge.IsReady() && bridge.GetState() == DmuiBridgeState::Ready, "onHostReady marks Ready");
        Expect(bridge.IsRegistered(), "still registered when ready");

        onUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED, fake.state.clientDesc.userData);
        Expect(!bridge.IsReady() && bridge.GetState() == DmuiBridgeState::Unavailable,
            "onHostUnavailable clears readiness");
        Expect(bridge.GetUnavailableReason() == DMUI_UNAVAILABLE_BACKEND_FAILED, "unavailable reason stored");

        onReady(&info, fake.state.clientDesc.userData);
        Expect(bridge.IsReady() && bridge.GetUnavailableReason() == DMUI_UNAVAILABLE_NONE,
            "subsequent onHostReady restores ready and clears reason");

        onReady(&info, nullptr);
        onUnavailable(DMUI_UNAVAILABLE_NONE, nullptr);
        Expect(bridge.IsReady(), "null userData callbacks ignored safely");

        DMUI_HostReadyInfo wrongMajor{3u};
        onReady(&wrongMajor, fake.state.clientDesc.userData);
        Expect(!bridge.IsReady() && bridge.GetLastResult() == DMUI_RESULT_UNSUPPORTED_ABI,
            "onHostReady with wrong abiMajor disables UI");
    }

    void CaseNotifyAndErrorPresenter()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());
        IErrorPresenter* asInterface = &bridge;

        Error error{};
        error.Code = ErrorCode::InvalidArgument;
        error.Message = "Exposure out of range";
        error.Field = std::string("render.exposure");
        asInterface->Notify(error);
        Expect(fake.state.diagnosticCalls == 0, "Notify before registration is no-op");

        Expect(bridge.PostPostLoad(), "bridge registered");
        bridge.Notify(error);
        Expect(fake.state.diagnosticCalls == 0, "Notify before host ready is no-op");

        DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
        fake.state.clientDesc.onHostReady(&info, fake.state.clientDesc.userData);
        bridge.Notify(error);
        Expect(fake.state.diagnosticCalls == 1, "Notify when ready calls reportDiagnostic once");
        Expect(fake.state.diagnosticClients[0] == bridge.GetClientHandle(), "diagnostic uses bridge client handle");
        Expect(fake.state.diagnosticSeverities[0] == DMUI_STATUS_SEVERITY_WARNING, "InvalidArgument uses warning severity");
        Expect(fake.state.diagnosticScopes[0] == "StarrySkies", "diagnostic scope StarrySkies");
        Expect(fake.state.diagnosticSummaries[0] == "Exposure out of range", "diagnostic summary matches message");
        Expect(fake.state.diagnosticDetails[0] == "render.exposure", "diagnostic detail uses field");

        Error other{};
        other.Code = ErrorCode::Unknown;
        other.Message = "";
        bridge.Notify(other);
        Expect(fake.state.diagnosticCalls == 2, "second diagnostic reported");
        Expect(fake.state.diagnosticSeverities[1] == DMUI_STATUS_SEVERITY_ERROR, "non-InvalidArgument uses error severity");
        Expect(!fake.state.diagnosticSummaries[1].empty(), "empty message replaced with non-empty summary");
        Expect(fake.state.diagnosticDetailNull[1], "detail null when no field");

        Error huge{};
        huge.Message = std::string(5000, 'x');
        bridge.Notify(huge);
        Expect(fake.state.diagnosticSummaries[2].size() == 1023u, "oversize summary bounded below host limit");

        fake.state.clientDesc.onHostUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED, fake.state.clientDesc.userData);
        bridge.Notify(error);
        Expect(fake.state.diagnosticCalls == 3, "Notify when host unavailable no-ops");
    }

    void CaseShutdownCleanupAndPostShutdownSafety()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());
        Expect(bridge.PostPostLoad(MakePageList(2)), "registered before shutdown");
        DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
        fake.state.clientDesc.onHostReady(&info, fake.state.clientDesc.userData);
        Expect(bridge.IsReady(), "ready before shutdown");

        bridge.Shutdown();
        Expect(bridge.IsShutdown(), "IsShutdown true after Shutdown");
        Expect(!bridge.IsReady() && !bridge.IsRegistered(), "not ready/registered after shutdown");
        Expect(bridge.GetState() == DmuiBridgeState::Unavailable, "state Unavailable after shutdown");
        Expect(bridge.GetApi() == nullptr && bridge.GetUiApi() == nullptr, "API/UI pointers cleared on shutdown");
        Expect(bridge.GetClientHandle() == DMUI_INVALID_CLIENT_HANDLE, "client handle cleared on shutdown");
        Expect(bridge.GetPageCount() == 0 && bridge.GetPageHandles().empty(), "page handles cleared on shutdown");
        Expect(bridge.GetAbiMinor() == 0u, "negotiated minor cleared on shutdown");

        bridge.Shutdown();
        Expect(bridge.IsShutdown(), "second Shutdown idempotent");

        fake.state.clientDesc.onHostReady(&info, fake.state.clientDesc.userData);
        Expect(!bridge.IsReady(), "onHostReady after shutdown is safe no-op");
        fake.state.clientDesc.onHostUnavailable(DMUI_UNAVAILABLE_BACKEND_FAILED, fake.state.clientDesc.userData);
        Expect(!bridge.IsReady(), "onHostUnavailable after shutdown safe no-op");

        Error error{};
        error.Message = "after shutdown";
        bridge.Notify(error);
        Expect(fake.state.diagnosticCalls == 0, "Notify after shutdown does not report diagnostic");

        Expect(!bridge.PostPostLoad(MakePageList(1)), "PostPostLoad after shutdown returns false");
        Expect(bridge.GetLastResult() == DMUI_RESULT_HOST_DISABLED, "PostPostLoad after shutdown result HOST_DISABLED");
        Expect(fake.state.clientRegisterCalls == 1, "no re-registration after shutdown");
    }

    void CaseDefaultWin32DiscoveryNoModuleLoaded()
    {
        HMODULE before = ::GetModuleHandleW(L"DearModdingUI.dll");
        DmuiHostBridge defaultBridge;
        const bool result = defaultBridge.PostPostLoad();
        HMODULE after = ::GetModuleHandleW(L"DearModdingUI.dll");
        Expect(before == after, "default discovery does not load DearModdingUI.dll into process");
        if (before == nullptr)
        {
            Expect(!result, "real GetModuleHandleW returns null without DMUI loaded -> disabled");
            Expect(defaultBridge.GetLastResult() == DMUI_RESULT_HOST_NOT_INITIALIZED,
                "real absent module last result HOST_NOT_INITIALIZED");
        }

        DmuiDiscoveryHooks partialHooks{};
        partialHooks.getModuleHandleW = &FakeGetModuleHandleW;
        DmuiHostBridge partialBridge(partialHooks);
        Expect(!partialBridge.PostPostLoad(), "custom module hook returning null works with default GetProcAddress");
    }

    DMUI_Result DMUI_CALL DummyAction(void*) noexcept
    {
        return DMUI_RESULT_OK;
    }

    std::vector<DmuiActionRegistration> MakeActions()
    {
        DmuiActionRegistration first{};
        first.id = "app.open";
        first.displayLabel = "$app.open";
        first.iconName = "star";
        first.tooltip = "$app.open";
        first.sortKey = 5;
        first.callback = &DummyAction;
        first.userData = reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234));

        DmuiActionRegistration second{};
        second.id = "app.togglePreview";
        second.displayLabel = "$app.togglePreview";
        second.iconName = nullptr;
        second.tooltip = nullptr;
        second.sortKey = 6;
        second.callback = &DummyAction;
        second.userData = nullptr;

        return {first, second};
    }

    void CasePageKindsAndOverlayRegistration()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());

        DmuiPageRegistration settings{};
        settings.id = "generator";
        settings.displayName = "$page.generator";
        settings.sortKey = 2;
        settings.draw = &DummyPageDraw;

        DmuiPageRegistration overlay{};
        overlay.id = "generator_preview";
        overlay.displayName = "$page.generator";
        overlay.sortKey = 2;
        overlay.draw = &DummyPageDraw;
        overlay.kind = DMUI_PAGE_KIND_OVERLAY;

        DmuiPageRegistration defaults{};
        Expect(defaults.kind == DMUI_PAGE_KIND_SETTINGS, "default DmuiPageRegistration kind is SETTINGS");

        const std::array pages{settings, overlay};
        Expect(bridge.PostPostLoad(pages), "settings + overlay registration succeeds");
        Expect(fake.state.pageKinds.size() == 2u, "2 page kinds passed to host");
        Expect(fake.state.pageKinds[0] == DMUI_PAGE_KIND_SETTINGS, "generator page kind SETTINGS");
        Expect(fake.state.pageKinds[1] == DMUI_PAGE_KIND_OVERLAY, "overlay page kind OVERLAY");
        Expect(bridge.GetPageHandle(0) == fake.state.pages[0].handle, "GetPageHandle index 0");
        Expect(bridge.GetPageHandle(1) == fake.state.pages[1].handle, "GetPageHandle index 1");
        Expect(bridge.GetPageHandle(2) == DMUI_INVALID_PAGE_HANDLE, "out of range GetPageHandle invalid");
        Expect(bridge.FindPageHandle("generator") == fake.state.pages[0].handle, "FindPageHandle generator");
        Expect(bridge.FindPageHandle("generator_preview") == fake.state.pages[1].handle, "FindPageHandle overlay");
        Expect(bridge.FindPageHandle("missing") == DMUI_INVALID_PAGE_HANDLE, "unknown page id invalid handle");
        Expect(bridge.FindPageHandle(nullptr) == DMUI_INVALID_PAGE_HANDLE, "null page id invalid handle");

        {
            ScopedFakeHost badFake;
            DmuiHostBridge badBridge(MakeHooks());
            DmuiPageRegistration bad = settings;
            bad.kind = 99u;
            Expect(!badBridge.PostPostLoad(std::span<const DmuiPageRegistration>(&bad, 1)), "invalid page kind rejected");
            Expect(badBridge.GetLastResult() == DMUI_RESULT_INVALID_PAGE_KIND, "invalid kind result INVALID_PAGE_KIND");
            Expect(badFake.state.clientRegisterCalls == 0, "invalid kind fails before registerClient");
        }
    }

    void CaseActionRegistrationOrderAndHandles()
    {
        ScopedFakeHost fake;
        DmuiHostBridge bridge(MakeHooks());
        auto pages = MakePageList(2);
        pages[1].kind = DMUI_PAGE_KIND_OVERLAY;
        pages[1].id = "overlay_extra";
        pages[1].displayName = "$app.togglePreview";
        const auto actions = MakeActions();

        Expect(bridge.PostPostLoad(pages, actions), "pages + actions registration succeeds");
        Expect(fake.state.eventLog.size() == 5u, "client + 2 pages + 2 actions logged without category");
        Expect(fake.state.eventLog[0] == "client", "client first");
        Expect(fake.state.eventLog[1] == "page:rendering", "page 0 second");
        Expect(fake.state.eventLog[2] == "page:overlay_extra", "page 1 third");
        Expect(fake.state.eventLog[3] == "action:app.open", "action 0 fourth");
        Expect(fake.state.eventLog[4] == "action:app.togglePreview", "action 1 fifth");

        Expect(bridge.GetActionCount() == 2u && bridge.GetActionHandles().size() == 2u, "2 action handles tracked");
        Expect(bridge.GetActionHandles()[0] == 0x301u && bridge.GetActionHandles()[1] == 0x302u,
            "action handles match host handles");
        Expect(fake.state.actions[0].displayLabel[0] == '$' && std::string(fake.state.actions[0].displayLabel) == "$app.open",
            "action displayLabel key preserved");
        Expect(fake.state.actions[0].iconName != nullptr && std::string(fake.state.actions[0].iconName) == "star",
            "action iconName preserved");
        Expect(fake.state.actions[0].sortKey == 5 && fake.state.actions[1].sortKey == 6, "action sortKeys preserved");
        Expect(fake.state.actions[0].callback == &DummyAction
            && fake.state.actions[0].userData == reinterpret_cast<void*>(static_cast<uintptr_t>(0x1234)),
            "action callback/userData preserved");

        Expect(bridge.PostPostLoad(pages, actions), "repeated PostPostLoad with actions idempotent");
        Expect(fake.state.actionRegisterCalls == 2, "repeated PostPostLoad does not duplicate actions");

        bridge.Shutdown();
        Expect(bridge.GetActionCount() == 0u && bridge.GetActionHandles().empty(), "shutdown clears action handles");
        Expect(bridge.FindPageHandle("rendering") == DMUI_INVALID_PAGE_HANDLE, "shutdown clears page id lookup");
    }

    void CaseActionPreflightAndFailureCleanup()
    {
        {
            ScopedFakeHost fake;
            fake.state.nullRegisterAction = true;
            DmuiHostBridge bridge(MakeHooks());
            const auto actions = MakeActions();
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "null registerAction with actions fails");
            Expect(bridge.GetLastResult() == DMUI_RESULT_UNSUPPORTED_ABI, "null registerAction result UNSUPPORTED_ABI");
            Expect(fake.state.clientRegisterCalls == 0, "null registerAction fails before registerClient");
        }
        {
            ScopedFakeHost fake;
            fake.state.nullRegisterAction = true;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(MakePageList(1)), "null registerAction without actions still registers pages");
            Expect(bridge.GetActionCount() == 0u, "no actions registered when none requested");
        }
        {
            ScopedFakeHost fake;
            DmuiHostBridge bridge(MakeHooks());
            auto actions = MakeActions();
            actions[0].callback = nullptr;
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "null action callback rejected");
            Expect(bridge.GetLastResult() == DMUI_RESULT_INVALID_ARGUMENT, "null action callback INVALID_ARGUMENT");
            actions = MakeActions();
            actions[0].id = "";
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "empty action id rejected");
            actions = MakeActions();
            actions[0].displayLabel = nullptr;
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "null action displayLabel rejected");
            Expect(fake.state.clientRegisterCalls == 0, "action preflight runs before registerClient");

            std::vector<DmuiActionRegistration> tooMany(
                DmuiHostBridge::kMaxActions + 1, MakeActions()[0]);
            Expect(!bridge.PostPostLoad({}, tooMany), "too many actions rejected preflight");
            Expect(fake.state.clientRegisterCalls == 0, "action count preflight before registerClient");
        }
        {
            ScopedFakeHost fake;
            fake.state.failActionIndex = 1;
            fake.state.actionResult = DMUI_RESULT_DUPLICATE_ACTION_ID;
            DmuiHostBridge bridge(MakeHooks());
            const auto actions = MakeActions();
            Expect(!bridge.PostPostLoad(MakePageList(2), actions), "second action failure fails registration");
            Expect(bridge.GetLastResult() == DMUI_RESULT_DUPLICATE_ACTION_ID, "action failure result preserved");
            Expect(bridge.GetActionCount() == 0u && bridge.GetActionHandles().empty(), "partial action failure clears action handles");
            Expect(bridge.GetPageCount() == 0u && bridge.GetPageHandles().empty(), "partial action failure clears page handles");
            Expect(!bridge.IsRegistered() && bridge.GetApi() == nullptr, "partial action failure disables bridge");
            Expect(bridge.FindPageHandle("rendering") == DMUI_INVALID_PAGE_HANDLE, "partial failure clears page ids");
        }
        {
            ScopedFakeHost fake;
            fake.state.actionZeroHandle = true;
            DmuiHostBridge bridge(MakeHooks());
            const auto actions = MakeActions();
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "zero action handle fails");
            Expect(bridge.GetLastResult() == DMUI_RESULT_ACTION_NOT_FOUND, "zero action handle ACTION_NOT_FOUND");
            Expect(bridge.GetActionCount() == 0u, "zero action handle leaves zero count");
        }
        {
            ScopedFakeHost fake;
            fake.state.actionResult = DMUI_RESULT_REGISTRATION_CLOSED;
            DmuiHostBridge bridge(MakeHooks());
            const auto actions = MakeActions();
            Expect(!bridge.PostPostLoad(MakePageList(1), actions), "registration closed on action fails cleanly");
            Expect(bridge.GetLastResult() == DMUI_RESULT_REGISTRATION_CLOSED, "action REGISTRATION_CLOSED propagated");
            Expect(bridge.GetActionCount() == 0u, "closed registration leaves no action handles");
        }
    }

    void CaseOverlayWrappersAndMinorGates()
    {
        const DMUI_PageHandle anyPage = static_cast<DMUI_PageHandle>(0x555);
        DMUI_ManagedOverlayOptions options{};
        options.anchor = DMUI_OVERLAY_ANCHOR_TOP_RIGHT;
        options.size = DMUI_Vec2{420.0f, 0.0f};
        options.minimumSize = DMUI_Vec2{320.0f, 0.0f};
        options.maximumSize = DMUI_Vec2{520.0f, 0.0f};

        {
            DmuiHostBridge unregistered;
            Expect(unregistered.RequestOverlayFocus(anyPage) == DMUI_RESULT_HOST_NOT_INITIALIZED,
                "unregistered focus returns HOST_NOT_INITIALIZED");
            Expect(unregistered.RequestOverlayFocus(DMUI_INVALID_PAGE_HANDLE) == DMUI_RESULT_INVALID_ARGUMENT,
                "invalid page handle rejected");
        }
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 0;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 0 host registered");
            Expect(bridge.GetAbiMinor() == 0u, "negotiated minor 0");

            DMUI_OverlayFocusInfo info{};
            Expect(bridge.RequestOverlayFocus(anyPage) == DMUI_RESULT_UNSUPPORTED_ABI, "minor 0 request focus gated");
            Expect(bridge.ReleaseOverlayFocus(anyPage) == DMUI_RESULT_UNSUPPORTED_ABI, "minor 0 release focus gated");
            Expect(bridge.QueryOverlayFocus(anyPage, info) == DMUI_RESULT_UNSUPPORTED_ABI, "minor 0 query focus gated");
            Expect(fake.state.requestFocusCalls == 0 && fake.state.releaseFocusCalls == 0
                && fake.state.queryFocusCalls == 0, "minor 0 focus slots never called");

            Expect(bridge.ConfigureOverlay(anyPage, options) == DMUI_RESULT_OK, "minor 0 configureOverlay allowed");
            Expect(fake.state.configureOverlayCalls == 1
                && fake.state.lastOverlayOptions.size.x == 420.0f
                && fake.state.lastOverlayOptions.minimumSize.x == 320.0f
                && fake.state.lastOverlayOptions.maximumSize.x == 520.0f
                && fake.state.lastOverlayOptions.anchor == DMUI_OVERLAY_ANCHOR_TOP_RIGHT,
                "configureOverlay forwards geometry options");
            Expect(bridge.SelectPage(anyPage) == DMUI_RESULT_OK && fake.state.selectPageCalls == 1,
                "minor 0 SelectPage works");
            Expect(bridge.RequestFrame(anyPage) == DMUI_RESULT_OK && fake.state.requestFrameCalls == 1,
                "minor 0 RequestFrame works");
            Expect(bridge.ReleaseFrame(anyPage) == DMUI_RESULT_OK && fake.state.releaseFrameCalls == 1,
                "minor 0 ReleaseFrame works");

            bridge.Shutdown();
            Expect(bridge.RequestOverlayFocus(anyPage) == DMUI_RESULT_HOST_DISABLED,
                "post-shutdown focus returns HOST_DISABLED");
            Expect(bridge.ConfigureOverlay(anyPage, options) == DMUI_RESULT_HOST_DISABLED,
                "post-shutdown configureOverlay returns HOST_DISABLED");
            Expect(bridge.SelectPage(anyPage) == DMUI_RESULT_HOST_DISABLED,
                "post-shutdown SelectPage returns HOST_DISABLED");
        }
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 1;
            fake.state.focusQueryValue = 1u;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 1 host registered");
            Expect(bridge.GetAbiMinor() == 1u, "negotiated minor 1");

            DMUI_OverlayFocusInfo info{};
            Expect(bridge.RequestOverlayFocus(anyPage) == DMUI_RESULT_OK && fake.state.requestFocusCalls == 1,
                "minor 1 requestOverlayFocus called");
            Expect(bridge.ReleaseOverlayFocus(anyPage) == DMUI_RESULT_OK && fake.state.releaseFocusCalls == 1,
                "minor 1 releaseOverlayFocus called");
            Expect(bridge.QueryOverlayFocus(anyPage, info) == DMUI_RESULT_OK
                && fake.state.queryFocusCalls == 1 && info.focused == 1u, "minor 1 queryOverlayFocus called");
        }
        {
            ScopedFakeHost fake;
            fake.state.maxSupportedMinor = 2;
            fake.state.nullOverlayFocusSlots = true;
            fake.state.nullConfigureOverlay = true;
            DmuiHostBridge bridge(MakeHooks());
            Expect(bridge.PostPostLoad(), "minor 2 host with null focus slots registered");
            Expect(bridge.GetAbiMinor() == 2u, "negotiated minor 2");
            DMUI_OverlayFocusInfo info{};
            Expect(bridge.RequestOverlayFocus(anyPage) == DMUI_RESULT_UNSUPPORTED_ABI,
                "null requestOverlayFocus slot safe");
            Expect(bridge.ReleaseOverlayFocus(anyPage) == DMUI_RESULT_UNSUPPORTED_ABI,
                "null releaseOverlayFocus slot safe");
            Expect(bridge.QueryOverlayFocus(anyPage, info) == DMUI_RESULT_UNSUPPORTED_ABI,
                "null queryOverlayFocus slot safe");
            Expect(bridge.ConfigureOverlay(anyPage, options) == DMUI_RESULT_UNSUPPORTED_ABI,
                "null configureOverlay slot safe");
            Expect(bridge.RequestOverlayFocus(DMUI_INVALID_PAGE_HANDLE) == DMUI_RESULT_INVALID_ARGUMENT,
                "invalid handle rejected before slot access");
        }
    }
}

int main()
{
    RunCase("strings_match_generated_asset", &CaseStringsMatchGeneratedAsset);
    RunCase("host_absent", &CaseHostAbsent);
    RunCase("missing_export_and_null_api", &CaseMissingExportAndNullApi);
    RunCase("abi_negotiation_minors_and_major_mismatch", &CaseAbiNegotiationMinorsAndMajorMismatch);
    RunCase("null_required_slots", &CaseNullRequiredSlots);
    RunCase("registration_order_and_before_close", &CaseRegistrationOrderAndBeforeClose);
    RunCase("registration_closed_and_preflight_errors", &CaseRegistrationClosedAndPreflightErrors);
    RunCase("registration_and_partial_failures", &CaseRegistrationAndPartialFailures);
    RunCase("host_ready_unavailable_lifecycle", &CaseHostReadyUnavailableLifecycle);
    RunCase("notify_and_error_presenter", &CaseNotifyAndErrorPresenter);
    RunCase("shutdown_cleanup_and_post_shutdown_safety", &CaseShutdownCleanupAndPostShutdownSafety);
    RunCase("default_win32_discovery_no_module_loaded", &CaseDefaultWin32DiscoveryNoModuleLoaded);
    RunCase("page_kinds_and_overlay_registration", &CasePageKindsAndOverlayRegistration);
    RunCase("action_registration_order_and_handles", &CaseActionRegistrationOrderAndHandles);
    RunCase("action_preflight_and_failure_cleanup", &CaseActionPreflightAndFailureCleanup);
    RunCase("overlay_wrappers_and_minor_gates", &CaseOverlayWrappersAndMinorGates);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}

