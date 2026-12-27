#include "Infrastructure/UI/DmuiRenderingView.h"

#include <DearModdingUI/CUIAPI.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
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

    static_assert(noexcept(std::declval<DmuiRenderingView&>().DrawFromBridge()));
    static_assert(noexcept(DmuiRenderingView::PageDrawThunk(nullptr)));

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

    void CopyText(char* dst, std::size_t capacity, const char* src)
    {
        if (capacity == 0)
        {
            return;
        }
        dst[0] = '\0';
        if (src == nullptr)
        {
            return;
        }
        const std::size_t len = std::strlen(src);
        const std::size_t n = len < capacity - 1 ? len : capacity - 1;
        std::memcpy(dst, src, n);
        dst[n] = '\0';
    }

    bool IsNearly(float a, float b) noexcept
    {
        return std::fabs(a - b) < 1.0e-5F;
    }

    struct FieldRecord
    {
        char id[64]{};
        char label[256]{};
        char description[512]{};
        bool hasDescription{false};
        bool visible{false};
    };

    struct SliderRecord
    {
        char widgetId[64]{};
        char fieldId[64]{};
        float value{0.0F};
        float minValue{0.0F};
        float maxValue{0.0F};
        bool disabled{false};
        char format[32]{};
        uint32_t dataType{0};
        uint32_t dataSize{0};
        uint32_t minSize{0};
        uint32_t maxSize{0};
    };

    struct ComboRecord
    {
        char widgetId[64]{};
        char fieldId[64]{};
        char preview[256]{};
        bool disabled{false};
    };

    struct SelectableRecord
    {
        char optionLabel[128]{};
        char comboWidgetId[64]{};
        bool selected{false};
        bool disabled{false};
    };

    struct CheckboxRecord
    {
        char widgetId[64]{};
        char fieldId[64]{};
        uint32_t value{0};
        bool disabled{false};
    };

    struct FeedbackRecord
    {
        char fieldId[64]{};
        DMUI_FieldFeedbackSeverity severity{0};
        char message[1024]{};
    };

    struct FakeUiRuntime
    {
        DMUI_HostAPI api{};
        DMUI_UIAPI ui{};

        FieldRecord fields[32]{};
        std::size_t fieldCount{0};
        SliderRecord sliders[32]{};
        std::size_t sliderCount{0};
        ComboRecord combos[32]{};
        std::size_t comboCount{0};
        SelectableRecord selectables[128]{};
        std::size_t selectableCount{0};
        CheckboxRecord checkboxes[8]{};
        std::size_t checkboxCount{0};
        FeedbackRecord feedbacks[16]{};
        std::size_t feedbackCount{0};

        char sectionLabels[4][256]{};
        std::size_t sectionCount{0};
        char buttonLabels[8][256]{};
        std::size_t buttonCount{0};
        char textWrapped[8][1024]{};
        std::size_t textWrappedCount{0};

        char fieldStack[64][64]{};
        char bracketStack[64]{};
        int bracketDepth{0};
        int fieldDepth{0};
        uint32_t disabledFlags[64]{};
        int disabledDepth{0};
        int endFieldCalls{0};
        int endDisabledCalls{0};
        int endComboCalls{0};
        int beginFieldCalls{0};
        int beginDisabledCalls{0};
        int beginComboCalls{0};
        bool lifoViolation{false};
        bool bracketError{false};

        uint32_t nextFieldVisible{1u};
        DMUI_Result beginFieldResult{DMUI_RESULT_OK};
        DMUI_Result beginComboResult{DMUI_RESULT_OK};
        uint32_t nextComboVisible{1u};
        uint32_t selectableCounterInCombo{0u};

        bool simulateEdit{false};
        char editTargetWidgetId[64]{};
        char editTargetFieldId[64]{};
        float editSliderValue{0.0F};
        uint32_t editCheckboxValue{1u};
        int pressOptionIndex{-1};
        bool pressButton{false};

        bool resolveSupported{true};
        bool resolveHostNotReady{false};
        bool resolveTooSmall{false};
        int resolveCalls{0};
        char lastResolveOwner[64]{};
        char lastResolveKey[128]{};

        bool ThrowFromPublishOnEdit{false};

        bool modulePresent{true};
        DMUI_ClientDescriptor hostClientDesc{};
        DMUI_PageDescriptor hostPageDesc{};
        DMUI_ClientHandle hostClientHandle{0x77};
        int hostRegisterClientCalls{0};
        int hostRegisterCategoryCalls{0};
        int hostRegisterPageCalls{0};
        int hostDiagnosticCalls{0};
    };

    FakeUiRuntime* g_uiRt = nullptr;

    bool IsDisabledNow() noexcept
    {
        for (int i = 0; i < g_uiRt->disabledDepth; ++i)
        {
            if (g_uiRt->disabledFlags[i] != 0u)
            {
                return true;
            }
        }
        return false;
    }

    const char* CurrentFieldId() noexcept
    {
        return g_uiRt->fieldDepth > 0 ? g_uiRt->fieldStack[g_uiRt->fieldDepth - 1] : "";
    }

    void PushBracket(char c, const char* fieldId) noexcept
    {
        if (g_uiRt->bracketDepth < 64)
        {
            g_uiRt->bracketStack[g_uiRt->bracketDepth++] = c;
        }
        if (c == 'F')
        {
            ++g_uiRt->fieldDepth;
            if (g_uiRt->fieldDepth <= 64)
            {
                CopyText(g_uiRt->fieldStack[g_uiRt->fieldDepth - 1], 64, fieldId);
            }
        }
    }

    void PopBracket(char expected) noexcept
    {
        if (g_uiRt->bracketDepth <= 0 || g_uiRt->bracketStack[g_uiRt->bracketDepth - 1] != expected)
        {
            g_uiRt->lifoViolation = true;
        }
        if (g_uiRt->bracketDepth > 0)
        {
            --g_uiRt->bracketDepth;
        }
        if (expected == 'F' && g_uiRt->fieldDepth > 0)
        {
            --g_uiRt->fieldDepth;
        }
    }

    bool MatchesCurrentField(const char* fieldId) noexcept
    {
        if (fieldId == nullptr)
        {
            return false;
        }
        if (std::strcmp(CurrentFieldId(), fieldId) == 0)
        {
            return true;
        }
        return false;
    }

    DMUI_Result DMUI_CALL FakeBeginField(
        DMUI_ClientHandle, const char* id, const char* label, const char* description,
        const DMUI_FieldBeginOptions* options, uint32_t* visible) noexcept
    {
        ++g_uiRt->beginFieldCalls;
        if (g_uiRt->beginFieldResult != DMUI_RESULT_OK)
        {
            *visible = 0u;
            return g_uiRt->beginFieldResult;
        }
        uint32_t vis = g_uiRt->nextFieldVisible;
        *visible = vis;
        if (g_uiRt->fieldCount < 32)
        {
            auto& rec = g_uiRt->fields[g_uiRt->fieldCount++];
            CopyText(rec.id, sizeof(rec.id), id);
            CopyText(rec.label, sizeof(rec.label), label);
            rec.hasDescription = description != nullptr;
            if (description != nullptr)
            {
                CopyText(rec.description, sizeof(rec.description), description);
            }
            rec.visible = vis != 0u;
        }
        (void)options;
        if (vis != 0u)
        {
            PushBracket('F', id);
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndField(
        DMUI_ClientHandle, const DMUI_FieldEndOptions*, uint32_t* resetPressed) noexcept
    {
        ++g_uiRt->endFieldCalls;
        if (resetPressed != nullptr)
        {
            *resetPressed = 0u;
        }
        PopBracket('F');
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBeginDisabled(DMUI_ClientHandle, uint32_t disabled) noexcept
    {
        ++g_uiRt->beginDisabledCalls;
        if (g_uiRt->disabledDepth < 64)
        {
            g_uiRt->disabledFlags[g_uiRt->disabledDepth++] = disabled;
        }
        PushBracket('D', nullptr);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndDisabled(DMUI_ClientHandle) noexcept
    {
        ++g_uiRt->endDisabledCalls;
        PopBracket('D');
        if (g_uiRt->disabledDepth > 0)
        {
            --g_uiRt->disabledDepth;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBeginCombo(
        DMUI_ClientHandle, const char* label, const char* previewValue,
        DMUI_UIComboFlags, uint32_t* visible) noexcept
    {
        ++g_uiRt->beginComboCalls;
        if (g_uiRt->beginComboResult != DMUI_RESULT_OK)
        {
            *visible = 0u;
            return g_uiRt->beginComboResult;
        }
        uint32_t vis = g_uiRt->nextComboVisible;
        *visible = vis;
        if (g_uiRt->comboCount < 32)
        {
            auto& rec = g_uiRt->combos[g_uiRt->comboCount++];
            CopyText(rec.widgetId, sizeof(rec.widgetId), label);
            CopyText(rec.preview, sizeof(rec.preview), previewValue);
            rec.disabled = IsDisabledNow();
        }
        g_uiRt->selectableCounterInCombo = 0u;
        if (vis != 0u)
        {
            PushBracket('C', label);
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndCombo(DMUI_ClientHandle) noexcept
    {
        ++g_uiRt->endComboCalls;
        PopBracket('C');
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSelectable(
        DMUI_ClientHandle, const char* label, uint32_t selected,
        DMUI_UISelectableFlags, DMUI_Vec2, uint32_t* pressed) noexcept
    {
        *pressed = 0u;
        char comboId[64]{};
        if (g_uiRt->comboCount > 0)
        {
            CopyText(comboId, sizeof(comboId), g_uiRt->combos[g_uiRt->comboCount - 1].widgetId);
        }
        uint32_t optionIndex = g_uiRt->selectableCounterInCombo++;
        if (g_uiRt->selectableCount < 128)
        {
            auto& rec = g_uiRt->selectables[g_uiRt->selectableCount++];
            CopyText(rec.optionLabel, sizeof(rec.optionLabel), label);
            CopyText(rec.comboWidgetId, sizeof(rec.comboWidgetId), comboId);
            rec.selected = selected != 0u;
            rec.disabled = IsDisabledNow();
        }
        if (g_uiRt->simulateEdit)
        {
            const bool targetCombo = std::strcmp(g_uiRt->editTargetWidgetId, comboId) == 0
                || (g_uiRt->editTargetWidgetId[0] == '\0' && g_uiRt->editTargetFieldId[0] != '\0'
                    && std::strcmp(CurrentFieldId(), g_uiRt->editTargetFieldId) == 0);
            if (targetCombo && static_cast<int>(optionIndex) == g_uiRt->pressOptionIndex)
            {
                *pressed = 1u;
            }
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSliderScalar(
        DMUI_ClientHandle, const char* label, DMUI_UIDataType dataType, void* data,
        uint32_t dataSize, const void* minimum, uint32_t minimumSize,
        const void* maximum, uint32_t maximumSize, const char* format,
        DMUI_UISliderFlags, uint32_t* changed) noexcept
    {
        *changed = 0u;
        if (g_uiRt->sliderCount < 32)
        {
            auto& rec = g_uiRt->sliders[g_uiRt->sliderCount++];
            CopyText(rec.widgetId, sizeof(rec.widgetId), label);
            CopyText(rec.fieldId, sizeof(rec.fieldId), CurrentFieldId());
            rec.value = *static_cast<const float*>(data);
            rec.minValue = *static_cast<const float*>(minimum);
            rec.maxValue = *static_cast<const float*>(maximum);
            rec.disabled = IsDisabledNow();
            CopyText(rec.format, sizeof(rec.format), format);
            rec.dataType = dataType;
            rec.dataSize = dataSize;
            rec.minSize = minimumSize;
            rec.maxSize = maximumSize;
        }
        if (g_uiRt->simulateEdit)
        {
            bool match = std::strcmp(label, g_uiRt->editTargetWidgetId) == 0
                || (g_uiRt->editTargetWidgetId[0] == '\0' && MatchesCurrentField(g_uiRt->editTargetFieldId));
            if (match)
            {
                *static_cast<float*>(data) = g_uiRt->editSliderValue;
                *changed = 1u;
            }
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeCheckbox(
        DMUI_ClientHandle, const char* label, uint32_t* value, uint32_t* changed) noexcept
    {
        *changed = 0u;
        if (g_uiRt->checkboxCount < 8)
        {
            auto& rec = g_uiRt->checkboxes[g_uiRt->checkboxCount++];
            CopyText(rec.widgetId, sizeof(rec.widgetId), label);
            CopyText(rec.fieldId, sizeof(rec.fieldId), CurrentFieldId());
            rec.value = *value;
            rec.disabled = IsDisabledNow();
        }
        if (g_uiRt->simulateEdit && std::strcmp(label, g_uiRt->editTargetWidgetId) == 0)
        {
            *value = g_uiRt->editCheckboxValue;
            *changed = 1u;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeButton(DMUI_ClientHandle, const char* label, DMUI_Vec2, uint32_t* pressed) noexcept
    {
        *pressed = 0u;
        if (g_uiRt->buttonCount < 8)
        {
            CopyText(g_uiRt->buttonLabels[g_uiRt->buttonCount++], 256, label);
        }
        if (g_uiRt->pressButton)
        {
            *pressed = 1u;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSetFieldFeedback(DMUI_ClientHandle, const DMUI_FieldFeedback* feedback) noexcept
    {
        if (g_uiRt->feedbackCount < 16 && feedback != nullptr)
        {
            auto& rec = g_uiRt->feedbacks[g_uiRt->feedbackCount++];
            CopyText(rec.fieldId, sizeof(rec.fieldId), CurrentFieldId());
            rec.severity = feedback->severity;
            CopyText(rec.message, sizeof(rec.message), feedback->message);
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeDrawSectionHeader(DMUI_ClientHandle, const char* text, uint32_t) noexcept
    {
        if (g_uiRt->sectionCount < 4)
        {
            CopyText(g_uiRt->sectionLabels[g_uiRt->sectionCount++], 256, text);
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeTextWrapped(DMUI_ClientHandle, const char* text, size_t textLength) noexcept
    {
        if (g_uiRt->textWrappedCount < 8)
        {
            char* dst = g_uiRt->textWrapped[g_uiRt->textWrappedCount++];
            std::size_t n = textLength < 1023u ? textLength : 1023u;
            std::memcpy(dst, text, n);
            dst[n] = '\0';
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeResolveText(
        const char* owner, const char* key, char* buffer, uint32_t capacity, uint32_t* requiredCapacity) noexcept
    {
        ++g_uiRt->resolveCalls;
        CopyText(g_uiRt->lastResolveOwner, sizeof(g_uiRt->lastResolveOwner), owner);
        CopyText(g_uiRt->lastResolveKey, sizeof(g_uiRt->lastResolveKey), key);
        if (g_uiRt->resolveHostNotReady)
        {
            return DMUI_RESULT_HOST_NOT_READY;
        }
        if (owner == nullptr || key == nullptr || std::strcmp(owner, "StarrySkies") != 0)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        if (g_uiRt->resolveTooSmall && std::strcmp(key, "$render.exposure") == 0)
        {
            const char* longText =
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
                "AAAA";
            const uint32_t required = static_cast<uint32_t>(std::strlen(longText)) + 1u;
            if (requiredCapacity != nullptr)
            {
                *requiredCapacity = required;
            }
            return DMUI_RESULT_BUFFER_TOO_SMALL;
        }
        if (std::strcmp(key, "$render.exposure") == 0)
        {
            const char* translated = "Localized Exposure Label";
            const uint32_t required = static_cast<uint32_t>(std::strlen(translated)) + 1u;
            if (requiredCapacity != nullptr)
            {
                *requiredCapacity = required;
            }
            if (capacity < required)
            {
                return DMUI_RESULT_BUFFER_TOO_SMALL;
            }
            std::memcpy(buffer, translated, required);
            return DMUI_RESULT_OK;
        }
        return DMUI_RESULT_TEXT_NOT_FOUND;
    }

    const DMUI_HostAPI* DMUI_CALL FakeBridgeGetApi(uint32_t requestedAbi) noexcept
    {
        if (g_uiRt == nullptr || DMUI_ABI_VERSION_MAJOR(requestedAbi) != DMUI_ABI_MAJOR)
        {
            return nullptr;
        }
        return &g_uiRt->api;
    }

    HMODULE WINAPI FakeBridgeGetModuleHandleW(const wchar_t* name)
    {
        if (g_uiRt == nullptr || !g_uiRt->modulePresent || name == nullptr
            || std::wcscmp(name, L"DearModdingUI.dll") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x66660000));
    }

    FARPROC WINAPI FakeBridgeGetProcAddress(HMODULE module, const char* symbol)
    {
        if (g_uiRt == nullptr || module == nullptr || symbol == nullptr
            || std::strcmp(symbol, "DMUI_GetAPI") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<FARPROC>(&FakeBridgeGetApi);
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterClient(const DMUI_ClientDescriptor* descriptor, DMUI_ClientHandle* client) noexcept
    {
        if (g_uiRt == nullptr || descriptor == nullptr || client == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_uiRt->hostRegisterClientCalls;
        g_uiRt->hostClientDesc = *descriptor;
        *client = g_uiRt->hostClientHandle;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterCategory(DMUI_ClientHandle, const DMUI_CategoryDescriptor*) noexcept
    {
        if (g_uiRt == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_uiRt->hostRegisterCategoryCalls;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterPage(
        DMUI_ClientHandle client, const DMUI_PageDescriptor* descriptor, DMUI_PageHandle* page) noexcept
    {
        if (g_uiRt == nullptr || descriptor == nullptr || page == nullptr || client != g_uiRt->hostClientHandle)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_uiRt->hostRegisterPageCalls;
        g_uiRt->hostPageDesc = *descriptor;
        *page = static_cast<DMUI_PageHandle>(0x99);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeQueryState(DMUI_HostStateInfo* state) noexcept
    {
        if (state == nullptr)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *state = DMUI_HostStateInfo{};
        state->state = DMUI_HOST_STATE_READY;
        state->registrationOpen = 1u;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeHostReportDiagnostic(DMUI_ClientHandle, const DMUI_DiagnosticDescriptor*) noexcept
    {
        ++g_uiRt->hostDiagnosticCalls;
        return DMUI_RESULT_OK;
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
            return Result<SettingsSnapshot>::Success(initial);
        }
        Result<SaveReceipt> Save(const std::filesystem::path&, const SettingsSnapshot&) const override
        {
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }
        Result<BackupReceipt> Backup(const std::filesystem::path&) const override
        {
            return Result<BackupReceipt>::Failure(Error{});
        }
        SettingsSnapshot initial{};
    };

    struct ViewFixture
    {
        FakeClock clock;
        MemoryRepository repo;
        SettingsService service;
        std::vector<RenderSettings> published;
        bool publishFail{false};
        bool publishThrow{false};
        RenderingPresenter presenter;
        FakeUiRuntime rt;
        DmuiHostBridge bridge;
        DmuiRenderingView view;

        ViewFixture()
            : service(repo, clock)
            , presenter(
                service,
                [this](const RenderSettings& s) -> Result<Unit> {
                    published.push_back(s);
                    if (publishThrow)
                    {
                        throw std::runtime_error("injected publish throw");
                    }
                    if (publishFail)
                    {
                        Error error{};
                        error.Message = "publish rejected";
                        return Result<Unit>::Failure(error);
                    }
                    return Result<Unit>::Success(Unit{});
                })
            , bridge(DmuiDiscoveryHooks{&FakeBridgeGetModuleHandleW, &FakeBridgeGetProcAddress})
            , view(presenter, bridge)
        {
            (void)service.Load("settings.json");
            g_uiRt = &rt;

            rt.ui.beginCombo = &FakeBeginCombo;
            rt.ui.endCombo = &FakeEndCombo;
            rt.ui.beginDisabled = &FakeBeginDisabled;
            rt.ui.endDisabled = &FakeEndDisabled;
            rt.ui.button = &FakeButton;
            rt.ui.checkbox = &FakeCheckbox;
            rt.ui.selectable = &FakeSelectable;
            rt.ui.sliderScalar = &FakeSliderScalar;
            rt.ui.textWrapped = &FakeTextWrapped;

            rt.api.abiMajor = DMUI_ABI_MAJOR;
            rt.api.ui = &rt.ui;
            rt.api.registerClient = &FakeBridgeRegisterClient;
            rt.api.registerCategory = &FakeBridgeRegisterCategory;
            rt.api.registerPage = &FakeBridgeRegisterPage;
            rt.api.queryState = &FakeBridgeQueryState;
            rt.api.reportDiagnostic = &FakeHostReportDiagnostic;
            rt.api.beginField = &FakeBeginField;
            rt.api.endField = &FakeEndField;
            rt.api.setFieldFeedback = &FakeSetFieldFeedback;
            rt.api.drawSectionHeader = &FakeDrawSectionHeader;
            rt.api.resolveText = &FakeResolveText;
        }

        ~ViewFixture() { g_uiRt = nullptr; }

        bool RegisterAndReadyBridge()
        {
            auto pageReg = view.GetPageRegistration();
            if (!bridge.PostPostLoad(std::span<const DmuiPageRegistration>(&pageReg, 1)))
            {
                return false;
            }
            if (rt.hostClientDesc.onHostReady == nullptr || rt.hostPageDesc.draw == nullptr)
            {
                return false;
            }
            DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
            rt.hostClientDesc.onHostReady(&info, rt.hostClientDesc.userData);
            return bridge.IsReady();
        }

        void ClearRecordedWidgets()
        {
            rt.fieldCount = 0;
            rt.sliderCount = 0;
            rt.comboCount = 0;
            rt.selectableCount = 0;
            rt.checkboxCount = 0;
            rt.feedbackCount = 0;
            rt.sectionCount = 0;
            rt.buttonCount = 0;
            rt.textWrappedCount = 0;
            rt.bracketDepth = 0;
            rt.fieldDepth = 0;
            rt.disabledDepth = 0;
            rt.endFieldCalls = 0;
            rt.endDisabledCalls = 0;
            rt.endComboCalls = 0;
            rt.beginFieldCalls = 0;
            rt.beginDisabledCalls = 0;
            rt.beginComboCalls = 0;
            rt.lifoViolation = false;
            rt.bracketError = false;
            rt.simulateEdit = false;
            rt.pressButton = false;
            rt.pressOptionIndex = -1;
            rt.editTargetWidgetId[0] = '\0';
            rt.editTargetFieldId[0] = '\0';
        }

        DMUI_Result DrawClean(uint32_t minor = 2u, DMUI_ClientHandle client = 0x1234)
        {
            return view.Draw(rt.api, minor, client);
        }

        bool Balanced() const noexcept
        {
            return rt.bracketDepth == 0 && rt.fieldDepth == 0 && rt.disabledDepth == 0 && !rt.lifoViolation
                && rt.endFieldCalls == static_cast<int>(CountVisibleFields());
        }

        std::size_t CountVisibleFields() const noexcept
        {
            std::size_t n = 0;
            for (std::size_t i = 0; i < rt.fieldCount; ++i)
            {
                if (rt.fields[i].visible)
                {
                    ++n;
                }
            }
            return n;
        }

        const SliderRecord* FindSlider(const char* fieldId) const noexcept
        {
            for (std::size_t i = 0; i < rt.sliderCount; ++i)
            {
                if (std::strcmp(rt.sliders[i].fieldId, fieldId) == 0)
                {
                    return &rt.sliders[i];
                }
            }
            return nullptr;
        }

        const FieldRecord* FindField(const char* fieldId) const noexcept
        {
            for (std::size_t i = 0; i < rt.fieldCount; ++i)
            {
                if (std::strcmp(rt.fields[i].id, fieldId) == 0)
                {
                    return &rt.fields[i];
                }
            }
            return nullptr;
        }

        const ComboRecord* FindCombo(const char* widgetId) const noexcept
        {
            for (std::size_t i = 0; i < rt.comboCount; ++i)
            {
                if (std::strcmp(rt.combos[i].widgetId, widgetId) == 0)
                {
                    return &rt.combos[i];
                }
            }
            return nullptr;
        }

        std::size_t CountSelectables(const char* comboWidgetId) const noexcept
        {
            std::size_t n = 0;
            for (std::size_t i = 0; i < rt.selectableCount; ++i)
            {
                if (std::strcmp(rt.selectables[i].comboWidgetId, comboWidgetId) == 0)
                {
                    ++n;
                }
            }
            return n;
        }

        void SimulateSlider(const char* widgetId, float value)
        {
            rt.simulateEdit = true;
            CopyText(rt.editTargetWidgetId, sizeof(rt.editTargetWidgetId), widgetId);
            rt.editTargetFieldId[0] = '\0';
            rt.editSliderValue = value;
        }

        void SimulateCombo(const char* widgetId, int optionIndex)
        {
            rt.simulateEdit = true;
            CopyText(rt.editTargetWidgetId, sizeof(rt.editTargetWidgetId), widgetId);
            rt.editTargetFieldId[0] = '\0';
            rt.pressOptionIndex = optionIndex;
        }
    };

    class ThrowingView final : public DmuiRenderingView
    {
    public:
        enum class Mode { None, ThrowBefore, ThrowAfterBase };
        Mode mode{Mode::None};

        using DmuiRenderingView::DmuiRenderingView;

    protected:
        DMUI_Result RenderBody(const DMUI_HostAPI& api, uint32_t minor, DMUI_ClientHandle client) override
        {
            if (mode == Mode::ThrowBefore)
            {
                throw std::runtime_error("throw before base body");
            }
            const DMUI_Result result = DmuiRenderingView::RenderBody(api, minor, client);
            if (mode == Mode::ThrowAfterBase)
            {
                throw std::runtime_error("throw after base body");
            }
            return result;
        }
    };

    void CaseControlInventoryAndDefaultValues()
    {
        ViewFixture f;
        f.rt.api.resolveText = nullptr;
        Expect(f.DrawClean() == DMUI_RESULT_OK, "default draw returns OK");
        Expect(f.Balanced(), "default draw brackets balanced LIFO");
        Expect(f.rt.fieldCount == 12u, "12 setting fields drawn");
        Expect(f.rt.endComboCalls == 4, "4 combos ended");

        const char* expectedIds[] = {
            DmuiRenderingView::kFieldExposure,
            DmuiRenderingView::kFieldSizeMode,
            DmuiRenderingView::kFieldAngularSigma,
            DmuiRenderingView::kFieldLegacySigma,
            DmuiRenderingView::kFieldBloomMode,
            DmuiRenderingView::kFieldBloomPipeline,
            DmuiRenderingView::kFieldBloomThreshold,
            DmuiRenderingView::kFieldBloomIntensity,
            DmuiRenderingView::kFieldExtinction,
            DmuiRenderingView::kFieldDimming,
            DmuiRenderingView::kFieldUiScale,
            DmuiRenderingView::kFieldDetailedGpu
        };
        for (std::size_t i = 0; i < 12; ++i)
        {
            Expect(std::strcmp(f.rt.fields[i].id, expectedIds[i]) == 0, "field order/index matches inventory");
        }

        Expect(f.rt.sectionCount == 1u && std::strcmp(f.rt.sectionLabels[0], "RENDERING") == 0,
            "section header drawn with render.section text");
        Expect(f.rt.buttonCount == 1u && std::strcmp(f.rt.buttonLabels[0], "Reset to Defaults") == 0,
            "reset button drawn with common.resetDefaults text");

        const FieldRecord* exposure = f.FindField(DmuiRenderingView::kFieldExposure);
        Expect(exposure != nullptr && std::strcmp(exposure->label, "Exposure") == 0
            && exposure->hasDescription && std::strcmp(exposure->description, "Exposure in EV stops.") == 0,
            "exposure field label and tooltip match strings");
        const FieldRecord* sizeMode = f.FindField(DmuiRenderingView::kFieldSizeMode);
        Expect(sizeMode != nullptr && std::strcmp(sizeMode->label, "Star Size Mode") == 0, "size mode label");
        const FieldRecord* ang = f.FindField(DmuiRenderingView::kFieldAngularSigma);
        const FieldRecord* leg = f.FindField(DmuiRenderingView::kFieldLegacySigma);
        Expect(ang != nullptr && leg != nullptr && std::strcmp(ang->label, "Star Softness") == 0
            && std::strcmp(leg->label, "Star Softness") == 0, "sigma fields use render.starSoftness label");
        Expect(std::strcmp(ang->id, leg->id) != 0, "sigma field IDs distinct");
        const FieldRecord* uiScale = f.FindField(DmuiRenderingView::kFieldUiScale);
        Expect(uiScale != nullptr && std::strcmp(uiScale->label, "UI Scale") == 0, "UI Scale literal label");
        const FieldRecord* gpu = f.FindField(DmuiRenderingView::kFieldDetailedGpu);
        Expect(gpu != nullptr && std::strcmp(gpu->label, "Detailed GPU diagnostics") == 0, "Detailed GPU literal label");

        const SliderRecord* expSlider = f.FindSlider(DmuiRenderingView::kFieldExposure);
        Expect(expSlider != nullptr && expSlider->value == 3.0F && expSlider->minValue == -2.0F && expSlider->maxValue == 8.0F,
            "exposure slider default and bounds");
        Expect(expSlider != nullptr && expSlider->dataType == DMUI_UI_DATA_TYPE_FLOAT
            && expSlider->dataSize == sizeof(float) && expSlider->minSize == sizeof(float)
            && expSlider->maxSize == sizeof(float) && std::strcmp(expSlider->format, "%.2f") == 0,
            "slider scalar type/sizes/format exact");

        const SliderRecord* thr = f.FindSlider(DmuiRenderingView::kFieldBloomThreshold);
        Expect(thr != nullptr && std::fabs(thr->value - 8.0F) < 1e-4F && thr->minValue == 0.0F && thr->maxValue == 10.0F,
            "threshold slider UI default 8 bounds 0..10");
        const SliderRecord* inten = f.FindSlider(DmuiRenderingView::kFieldBloomIntensity);
        Expect(inten != nullptr && std::fabs(inten->value - 1.0F) < 1e-4F && inten->minValue == 0.0F && inten->maxValue == 2.0F,
            "intensity slider UI default 1 bounds 0..2");

        const ComboRecord* sizeCombo = f.FindCombo("##sizeMode");
        Expect(sizeCombo != nullptr && std::strcmp(sizeCombo->preview, "Legacy (pixels)") == 0,
            "size mode preview shows Legacy");
        Expect(f.CountSelectables("##sizeMode") == 2u, "size mode has 2 options");
        Expect(f.CountSelectables("##bloomMode") == 3u, "bloom mode has 3 options");
        Expect(f.CountSelectables("##customBloomPipeline") == 2u, "pipeline has 2 options");
        Expect(f.CountSelectables("##uiScale") == 4u, "UI scale has 4 options");
        Expect(f.rt.checkboxCount == 1u && f.rt.checkboxes[0].value == 0u
            && std::strcmp(f.rt.checkboxes[0].widgetId, "##detailedGpu") == 0, "checkbox value false default");
    }

    void CaseEnabledStatesAcrossModes()
    {
        ViewFixture f;
        Expect(f.DrawClean() == DMUI_RESULT_OK, "draw Game/Legacy");
        Expect(f.FindSlider(DmuiRenderingView::kFieldAngularSigma)->disabled, "angular sigma disabled in Legacy");
        Expect(!f.FindSlider(DmuiRenderingView::kFieldLegacySigma)->disabled, "legacy sigma enabled in Legacy");
        Expect(f.FindSlider(DmuiRenderingView::kFieldBloomThreshold)->disabled, "threshold disabled in Game");
        Expect(f.FindSlider(DmuiRenderingView::kFieldBloomIntensity)->disabled, "intensity disabled in Game");
        Expect(f.FindCombo("##customBloomPipeline")->disabled, "pipeline combo disabled in Game");
        Expect(!f.FindSlider(DmuiRenderingView::kFieldExposure)->disabled, "exposure enabled in Game");
        Expect(!f.FindCombo("##sizeMode")->disabled, "size mode enabled");
        Expect(!f.FindCombo("##bloomMode")->disabled, "bloom mode enabled");
        Expect(!f.FindCombo("##uiScale")->disabled, "UI scale enabled");

        Expect(f.presenter.SetSizeMode(StarSizeMode::Angular), "set Angular via presenter");
        Expect(f.presenter.SetBloomMode(BloomMode::Custom), "set Custom via presenter");
        f.ClearRecordedWidgets();
        Expect(f.DrawClean() == DMUI_RESULT_OK, "draw Angular/Custom");
        Expect(!f.FindSlider(DmuiRenderingView::kFieldAngularSigma)->disabled, "angular sigma enabled in Angular");
        Expect(f.FindSlider(DmuiRenderingView::kFieldLegacySigma)->disabled, "legacy sigma disabled in Angular");
        Expect(!f.FindSlider(DmuiRenderingView::kFieldBloomThreshold)->disabled, "threshold enabled in Custom");
        Expect(!f.FindSlider(DmuiRenderingView::kFieldBloomIntensity)->disabled, "intensity enabled in Custom");
        Expect(!f.FindCombo("##customBloomPipeline")->disabled, "pipeline combo enabled in Custom");
        bool anyPipelineSelectableDisabled = false;
        for (std::size_t i = 0; i < f.rt.selectableCount; ++i)
        {
            if (std::strcmp(f.rt.selectables[i].comboWidgetId, "##customBloomPipeline") == 0
                && f.rt.selectables[i].disabled)
            {
                anyPipelineSelectableDisabled = true;
            }
        }
        Expect(!anyPipelineSelectableDisabled, "pipeline options enabled in Custom");

        Expect(f.presenter.SetBloomMode(BloomMode::Off), "set Off via presenter");
        f.ClearRecordedWidgets();
        Expect(f.DrawClean() == DMUI_RESULT_OK, "draw Off");
        Expect(f.FindCombo("##customBloomPipeline")->disabled, "pipeline disabled in Off");
        Expect(f.FindSlider(DmuiRenderingView::kFieldBloomThreshold)->disabled, "threshold disabled in Off");
        Expect(f.FindSlider(DmuiRenderingView::kFieldBloomIntensity)->disabled, "intensity disabled in Off");
    }

    void CaseEditDispatchSlidersAndConversions()
    {
        ViewFixture f;
        f.presenter.SetSizeMode(StarSizeMode::Angular);
        f.presenter.SetBloomMode(BloomMode::Custom);

        struct EditCase { const char* widgetId; float uiValue; };
        const EditCase edits[] = {
            {"##exposure", -1.25F},
            {"##angularSigma", 1.75F},
            {"##bloomThreshold", 5.0F},
            {"##bloomIntensity", 1.5F},
            {"##extinction", 1.2F},
            {"##dimming", 0.6F}
        };
        for (const auto& edit : edits)
        {
            f.ClearRecordedWidgets();
            f.SimulateSlider(edit.widgetId, edit.uiValue);
            Expect(f.DrawClean() == DMUI_RESULT_OK, "slider edit draw returns OK");
            Expect(f.Balanced(), "slider edit draw brackets balanced");
        }
        f.ClearRecordedWidgets();
        f.SimulateSlider("##angularSigma", 1.9F);
        (void)f.DrawClean();
        f.ClearRecordedWidgets();
        f.SimulateSlider("##legacyPixelSigma", 2.5F); // disabled in Angular -> should NOT apply
        (void)f.DrawClean();

        const auto& r = f.service.GetSnapshot().Render;
        Expect(std::fabs(r.Exposure - (-1.25F)) < 1e-5F, "exposure dispatched");
        Expect(std::fabs(r.AngularSigma - 1.9F) < 1e-5F, "angular sigma dispatched");
        Expect(std::fabs(r.BloomThreshold - BloomThresholdFromUi(5.0F)) < 1e-5F, "threshold converted via BloomThresholdFromUi");
        Expect(std::fabs(r.BloomIntensity - BloomIntensityFromUi(1.5F)) < 1e-5F, "intensity converted via BloomIntensityFromUi");
        Expect(std::fabs(r.Extinction - 1.2F) < 1e-5F, "extinction dispatched");
        Expect(std::fabs(r.Dimming - 0.6F) < 1e-5F, "dimming dispatched");
        Expect(std::fabs(r.LegacyPixelSigma - 0.5F) < 1e-5F, "disabled legacy slider not dispatched in Angular mode");

        f.presenter.SetSizeMode(StarSizeMode::Legacy);
        f.ClearRecordedWidgets();
        f.SimulateSlider("##legacyPixelSigma", 2.5F);
        (void)f.DrawClean();
        Expect(std::fabs(f.service.GetSnapshot().Render.LegacyPixelSigma - 2.5F) < 1e-5F,
            "legacy sigma dispatched in Legacy mode");
        Expect(f.presenter.LastError() == std::nullopt, "no LastError after valid slider dispatches");
    }

    void CaseEditDispatchCombosCheckboxAndReset()
    {
        ViewFixture f;
        f.ClearRecordedWidgets();
        f.SimulateCombo("##sizeMode", 0); // Angular
        (void)f.DrawClean();
        Expect(f.presenter.GetSizeMode() == StarSizeMode::Angular, "size mode combo dispatches Angular");

        f.ClearRecordedWidgets();
        f.SimulateCombo("##bloomMode", 1); // Custom
        (void)f.DrawClean();
        Expect(f.presenter.GetBloomMode() == BloomMode::Custom, "bloom mode combo dispatches Custom");

        f.ClearRecordedWidgets();
        f.SimulateCombo("##customBloomPipeline", 0); // Classic
        (void)f.DrawClean();
        Expect(f.presenter.GetBloomPipeline() == CustomBloomPipeline::Classic, "pipeline combo dispatches Classic");

        const std::size_t publishBeforeScale = f.published.size();
        f.ClearRecordedWidgets();
        f.SimulateCombo("##uiScale", 2); // 150
        (void)f.DrawClean();
        Expect(f.presenter.GetUiScale() == 150, "UI scale combo dispatches 150");
        Expect(f.published.size() == publishBeforeScale, "UI scale combo edit does not publish RenderSettings");

        f.ClearRecordedWidgets();
        f.rt.simulateEdit = true;
        CopyText(f.rt.editTargetWidgetId, sizeof(f.rt.editTargetWidgetId), "##detailedGpu");
        f.rt.editCheckboxValue = 1u;
        (void)f.DrawClean();
        Expect(f.presenter.IsDetailedGpuDiagnosticsEnabled(), "checkbox dispatches detailed GPU true");

        Expect(f.presenter.SetExposure(7.0F), "change render before reset");
        f.ClearRecordedWidgets();
        f.rt.pressButton = true;
        (void)f.DrawClean();
        Expect(f.service.GetSnapshot().Render == RenderSettings{}, "Reset button resets RenderSettings");
        Expect(f.presenter.GetUiScale() == 150, "Reset preserves UI scale");
        Expect(f.presenter.IsDetailedGpuDiagnosticsEnabled(), "Reset preserves detailed GPU flag");
    }

    void CaseDisabledControlsCannotBypassValidation()
    {
        ViewFixture f;
        const RenderSettings before = f.service.GetSnapshot().Render;
        f.SimulateSlider("##angularSigma", 1.8F);
        (void)f.DrawClean();
        f.ClearRecordedWidgets();
        f.SimulateSlider("##bloomThreshold", 7.0F);
        (void)f.DrawClean();
        f.ClearRecordedWidgets();
        f.SimulateSlider("##bloomIntensity", 1.9F);
        (void)f.DrawClean();
        f.ClearRecordedWidgets();
        f.SimulateCombo("##customBloomPipeline", 0); // pipeline default is SoftHdr, option 0 Classic
        (void)f.DrawClean();

        Expect(f.service.GetSnapshot().Render == before, "disabled widgets never mutate settings even with fake changed");
        Expect(f.published.empty(), "disabled widgets never publish");
        Expect(f.presenter.LastError() == std::nullopt, "disabled widget blocked without spurious error");
    }

    void CaseInvalidEditFeedbackAndContainment()
    {
        ViewFixture f;
        f.ClearRecordedWidgets();
        f.SimulateSlider("##exposure", 42.0F);
        Expect(f.DrawClean() == DMUI_RESULT_OK, "invalid edit draw returns OK (page not disabled)");
        Expect(f.Balanced(), "invalid edit draw brackets balanced");
        Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 3.0F), "invalid edit preserves last valid exposure");
        Expect(f.published.empty(), "invalid edit does not publish");
        Expect(f.presenter.LastError().has_value(), "invalid edit sets LastError");
        Expect(f.rt.feedbackCount == 1u, "one field feedback supplied");
        Expect(std::strcmp(f.rt.feedbacks[0].fieldId, DmuiRenderingView::kFieldExposure) == 0,
            "feedback attached to exposure field");
        Expect(f.rt.feedbacks[0].severity == DMUI_FIELD_FEEDBACK_SEVERITY_ERROR, "feedback severity error");
        Expect(f.rt.feedbacks[0].message[0] != '\0', "feedback message non-empty");
        Expect(f.rt.textWrappedCount == 1u, "error summary text drawn at bottom");

        f.ClearRecordedWidgets();
        Expect(f.DrawClean() == DMUI_RESULT_OK, "subsequent steady frame with pending error returns OK");
        Expect(f.Balanced() && f.rt.feedbackCount == 1u, "field feedback re-applied while error persists");

        f.ClearRecordedWidgets();
        f.SimulateSlider("##exposure", 3.5F);
        Expect(f.DrawClean() == DMUI_RESULT_OK, "corrective edit succeeds");
        Expect(f.presenter.LastError() == std::nullopt, "corrective edit clears LastError");

        f.ClearRecordedWidgets();
        Expect(f.DrawClean() == DMUI_RESULT_OK, "clean frame after recovery");
        Expect(f.rt.feedbackCount == 0u && f.rt.textWrappedCount == 0u, "no feedback after error cleared");

        f.ClearRecordedWidgets();
        f.SimulateSlider("##exposure", std::numeric_limits<float>::quiet_NaN());
        Expect(f.DrawClean() == DMUI_RESULT_OK, "NaN edit contained");
        Expect(f.Balanced() && f.rt.feedbackCount == 1u, "NaN edit shows feedback and balanced brackets");
    }

    void CaseMissingHostAndBridgeIntegration()
    {
        ViewFixture f;
        Expect(f.view.DrawFromBridge() == DMUI_RESULT_OK, "DrawFromBridge without registration returns OK");
        Expect(f.rt.fieldCount == 0u, "unregistered bridge draws no controls");
        Expect(f.view.Draw(f.rt.api, 2u, DMUI_INVALID_CLIENT_HANDLE) == DMUI_RESULT_OK, "invalid client handle returns OK");
        Expect(f.rt.fieldCount == 0u, "invalid client handle draws nothing");

        DmuiPageRegistration reg = f.view.GetPageRegistration();
        Expect(std::strcmp(reg.id, "rendering") == 0, "view page id rendering");
        Expect(std::strcmp(reg.displayName, "$page.rendering") == 0, "view page display key $page.rendering");
        Expect(reg.draw == &DmuiRenderingView::PageDrawThunk && reg.userData == &f.view,
            "view page registration draw/userData bound");

        Expect(f.bridge.PostPostLoad(std::span<const DmuiPageRegistration>(&reg, 1)), "bridge registers view page");
        Expect(f.rt.hostRegisterClientCalls == 1 && f.rt.hostRegisterCategoryCalls == 1
            && f.rt.hostRegisterPageCalls == 1, "client/category/page each registered once");
        Expect(std::string(f.rt.hostPageDesc.categoryId) == "starry_skies", "registered page under bridge category");

        DMUI_Result beforeReady = f.rt.hostPageDesc.draw(f.rt.hostPageDesc.userData);
        Expect(beforeReady == DMUI_RESULT_OK, "page draw before host ready returns OK");
        Expect(f.rt.fieldCount == 0u, "page draws nothing before host ready");

        DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
        f.rt.hostClientDesc.onHostReady(&info, f.rt.hostClientDesc.userData);
        Expect(f.bridge.IsReady(), "bridge ready after onHostReady");

        f.ClearRecordedWidgets();
        const DMUI_PageDrawCallback hostDraw = f.rt.hostPageDesc.draw;
        void* const hostUserData = f.rt.hostPageDesc.userData;
        Expect(hostDraw(hostUserData) == DMUI_RESULT_OK, "host-dispatched page draw returns OK");
        Expect(f.rt.fieldCount == 12u && f.Balanced(), "host-dispatched page draw renders 12 fields balanced");

        f.bridge.Shutdown();
        f.ClearRecordedWidgets();
        Expect(hostDraw(hostUserData) == DMUI_RESULT_OK, "post-shutdown host callback returns OK");
        Expect(f.rt.fieldCount == 0u && f.rt.sliderCount == 0u, "post-shutdown host callback draws nothing");
        Expect(DmuiRenderingView::PageDrawThunk(nullptr) == DMUI_RESULT_OK, "null userData thunk returns OK");
        Expect(DmuiRenderingView::PageDrawThunk(&f.view) == DMUI_RESULT_OK, "view thunk after shutdown returns OK");
    }

    void CaseBracketVisibilityAndComboClosedPairing()
    {
        {
            ViewFixture f;
            f.rt.nextComboVisible = 0u;
            Expect(f.DrawClean() == DMUI_RESULT_OK, "closed combo dropdowns draw OK");
            Expect(f.Balanced(), "closed combos do not require endCombo and brackets balanced");
            Expect(f.rt.endComboCalls == 0, "endCombo never called for visible==0");
            Expect(f.rt.selectableCount == 0u, "combo options skipped when combo closed");
        }
        {
            ViewFixture f;
            f.rt.nextFieldVisible = 0u;
            Expect(f.DrawClean() == DMUI_RESULT_OK, "invisible fields draw returns OK");
            Expect(f.rt.beginFieldCalls == 12, "all 12 beginField called");
            Expect(f.rt.endFieldCalls == 0, "endField skipped when visible==0");
            Expect(f.Balanced(), "invisible fields leave no open brackets");
            Expect(f.rt.sliderCount == 0u && f.rt.comboCount == 0u, "widgets skipped in invisible fields");
            Expect(f.rt.buttonCount == 1u, "reset button outside fields still drawn");
        }
        {
            ViewFixture f;
            f.rt.beginFieldResult = DMUI_RESULT_BACKEND_FAILED;
            Expect(f.DrawClean() == DMUI_RESULT_BACKEND_FAILED, "host field failure result propagated");
            Expect(f.rt.endFieldCalls == 0, "endField not called when beginField failed");
            Expect(f.rt.bracketDepth == 0, "no brackets left open on beginField failure");
        }
    }

    void CaseCallbackExceptionContainment()
    {
        {
            ViewFixture f;
            f.publishThrow = true;
            f.SimulateSlider("##exposure", 4.5F);
            Expect(f.DrawClean() == DMUI_RESULT_OK, "throwing publish contained inside page draw -> OK");
            Expect(IsNearly(f.service.GetSnapshot().Render.Exposure, 3.0F), "throwing publish restored settings");
            Expect(f.Balanced(), "throwing publish leaves brackets balanced");
            Expect(f.rt.feedbackCount == 1u, "publish failure reported as field feedback");
        }
        {
            ViewFixture f;
            ThrowingView throwingView(f.presenter, f.bridge);
            auto pageReg = throwingView.GetPageRegistration();
            Expect(f.bridge.PostPostLoad(std::span<const DmuiPageRegistration>(&pageReg, 1)),
                "throwing view page registered on bridge");
            DMUI_HostReadyInfo info{DMUI_ABI_MAJOR};
            f.rt.hostClientDesc.onHostReady(&info, f.rt.hostClientDesc.userData);
            Expect(f.bridge.IsReady(), "bridge ready for throwing view");

            throwingView.mode = ThrowingView::Mode::ThrowBefore;
            Expect(throwingView.Draw(f.rt.api, 2u, 0x1234) == DMUI_RESULT_CALLBACK_FAILED,
                "Draw catches pre-body exception -> CALLBACK_FAILED");
            Expect(f.Balanced(), "pre-body throw opens zero brackets");

            f.ClearRecordedWidgets();
            Expect(throwingView.DrawFromBridge() == DMUI_RESULT_CALLBACK_FAILED,
                "DrawFromBridge catches pre-body exception -> CALLBACK_FAILED");

            f.ClearRecordedWidgets();
            Expect(DmuiRenderingView::PageDrawThunk(&throwingView) == DMUI_RESULT_CALLBACK_FAILED,
                "PageDrawThunk contains pre-body exception -> CALLBACK_FAILED");

            f.ClearRecordedWidgets();
            throwingView.mode = ThrowingView::Mode::ThrowAfterBase;
            Expect(DmuiRenderingView::PageDrawThunk(&throwingView) == DMUI_RESULT_CALLBACK_FAILED,
                "PageDrawThunk returns CALLBACK_FAILED on post-body exception");
            Expect(f.Balanced(), "post-body exception unwound/closed all brackets via RAII");

            f.ClearRecordedWidgets();
            throwingView.mode = ThrowingView::Mode::None;
            Expect(DmuiRenderingView::PageDrawThunk(&throwingView) == DMUI_RESULT_OK, "recovered throwing view draws OK");
            Expect(f.rt.fieldCount == 12u && f.Balanced(), "recovered view draws all fields balanced");
        }
    }

    void CaseLocalizationCacheFallbackAndMinorGating()
    {
        {
            ViewFixture f;
            Expect(f.DrawClean(2u) == DMUI_RESULT_OK, "localized draw OK");
            Expect(f.view.AreStringsResolved(), "strings resolved after first draw");
            Expect(f.rt.resolveCalls == 25, "25 label slots resolved once on first draw");
            Expect(std::strcmp(f.rt.fields[0].label, "Localized Exposure Label") == 0,
                "resolveText translation used for exposure label");
            Expect(std::strcmp(f.rt.fields[1].label, "Star Size Mode") == 0, "English fallback for TEXT_NOT_FOUND keys");
            Expect(std::strcmp(f.rt.lastResolveOwner, "StarrySkies") == 0, "resolveText owner StarrySkies");
            Expect(f.rt.lastResolveKey[0] == '$', "resolveText key carries leading dollar");

            f.ClearRecordedWidgets();
            const int afterWarm = f.rt.resolveCalls;
            for (int i = 0; i < 5; ++i)
            {
                (void)f.DrawClean(2u);
            }
            Expect(f.rt.resolveCalls == afterWarm, "cached labels do zero resolveText calls on later draws");
            Expect(std::strcmp(f.rt.fields[0].label, "Localized Exposure Label") == 0, "cached translation reused");
        }
        {
            ViewFixture f;
            Expect(f.DrawClean(1u) == DMUI_RESULT_OK, "ABI minor 1 draw OK");
            Expect(f.rt.resolveCalls == 0, "minor 1 never reads/calls resolveText slot");
            Expect(std::strcmp(f.rt.fields[0].label, "Exposure") == 0, "minor 1 uses English label");
            Expect(f.view.AreStringsResolved(), "minor 1 English fallback final");
        }
        {
            ViewFixture g;
            g.rt.api.resolveText = nullptr;
            (void)g.DrawClean(2u);
            Expect(g.rt.resolveCalls == 0 && std::strcmp(g.rt.fields[0].label, "Exposure") == 0,
                "null resolveText slot uses English fallback");
        }
        {
            ViewFixture f;
            f.rt.resolveHostNotReady = true;
            (void)f.DrawClean(2u);
            Expect(!f.view.AreStringsResolved(), "HOST_NOT_READY leaves strings pending retry");
            Expect(std::strcmp(f.rt.fields[0].label, "Exposure") == 0, "HOST_NOT_READY draws English fallback");
            f.ClearRecordedWidgets();
            f.rt.resolveHostNotReady = false;
            (void)f.DrawClean(2u);
            Expect(f.view.AreStringsResolved(), "retry after language known marks strings resolved");
            Expect(std::strcmp(f.rt.fields[0].label, "Localized Exposure Label") == 0, "retry picks up localized label");
            f.ClearRecordedWidgets();
            const int settledCalls = f.rt.resolveCalls;
            (void)f.DrawClean(2u);
            Expect(f.rt.resolveCalls == settledCalls, "no resolveText after retry success");
        }
        {
            ViewFixture f;
            f.rt.resolveTooSmall = true;
            (void)f.DrawClean(2u);
            Expect(f.view.AreStringsResolved(), "BUFFER_TOO_SMALL falls back without retry loop");
            Expect(std::strcmp(f.rt.fields[0].label, "Exposure") == 0, "long translated string uses English fallback");
            Expect(f.Balanced(), "too-small fallback draw brackets balanced");
        }
    }

    void CaseZeroSteadyStateDrawAllocations()
    {
        ViewFixture f;
        Expect(f.RegisterAndReadyBridge(), "register bridge and reach ready for allocation test");

        for (int i = 0; i < 5; ++i)
        {
            (void)f.view.DrawFromBridge();
        }

        std::size_t nonOk = 0;
        g_countNew = true;
        g_newCalls = 0;
        for (int i = 0; i < 100; ++i)
        {
            if (f.view.Draw(f.rt.api, 2u, f.bridge.GetClientHandle()) != DMUI_RESULT_OK)
            {
                ++nonOk;
            }
        }
        for (int i = 0; i < 100; ++i)
        {
            if (DmuiRenderingView::PageDrawThunk(&f.view) != DMUI_RESULT_OK)
            {
                ++nonOk;
            }
        }
        const std::size_t measuredNewCalls = g_newCalls;
        g_countNew = false;

        Expect(nonOk == 0u, "200 steady-state draws all return OK");
        Expect(measuredNewCalls == 0u, "zero heap operator new calls across 200 steady-state draws");
    }
}

int main()
{
    RunCase("control_inventory_and_default_values", &CaseControlInventoryAndDefaultValues);
    RunCase("enabled_states_across_modes", &CaseEnabledStatesAcrossModes);
    RunCase("edit_dispatch_sliders_and_conversions", &CaseEditDispatchSlidersAndConversions);
    RunCase("edit_dispatch_combos_checkbox_and_reset", &CaseEditDispatchCombosCheckboxAndReset);
    RunCase("disabled_controls_cannot_bypass_validation", &CaseDisabledControlsCannotBypassValidation);
    RunCase("invalid_edit_feedback_and_containment", &CaseInvalidEditFeedbackAndContainment);
    RunCase("missing_host_and_bridge_integration", &CaseMissingHostAndBridgeIntegration);
    RunCase("bracket_visibility_and_combo_closed_pairing", &CaseBracketVisibilityAndComboClosedPairing);
    RunCase("callback_exception_containment", &CaseCallbackExceptionContainment);
    RunCase("localization_cache_fallback_and_minor_gating", &CaseLocalizationCacheFallbackAndMinorGating);
    RunCase("zero_steady_state_draw_allocations", &CaseZeroSteadyStateDrawAllocations);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}

