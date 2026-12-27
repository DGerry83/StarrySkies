#include "Infrastructure/UI/DmuiCatalogView.h"

#include <DearModdingUI/CUIAPI.h>

#include <chrono>
#include <cstring>
#include <thread>
#include <filesystem>
#include <iostream>
#include <limits>
#include <malloc.h>
#include <new>
#include <optional>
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

    static_assert(noexcept(std::declval<DmuiCatalogView&>().DrawFromBridge()));
    static_assert(noexcept(DmuiCatalogView::PageDrawThunk(nullptr)));
    static_assert(noexcept(std::declval<DmuiCatalogView&>().CancelActiveDialog(
        std::declval<const DMUI_HostAPI&>(), DMUI_INVALID_CLIENT_HANDLE)));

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

    struct FieldRecord
    {
        char id[64]{};
        char label[256]{};
        char description[512]{};
        bool hasDescription{false};
        bool visible{false};
    };

    struct ButtonRecord
    {
        char label[256]{};
        bool disabled{false};
    };

    struct CheckboxRecord
    {
        char label[128]{};
        uint32_t value{0};
        bool disabled{false};
    };

    struct InputRecord
    {
        char label[128]{};
        char text[512]{};
        uint32_t capacity{0};
        bool disabled{false};
    };

    struct SelectableRecord
    {
        char label[1024]{};
        bool selected{false};
        bool disabled{false};
    };

    struct FeedbackRecord
    {
        uint32_t severity{0};
        char message[512]{};
        std::size_t fieldDepth{0};
    };

    struct DialogRecord
    {
        uint32_t kind{0};
        char title[256]{};
        char body[1024]{};
        char acceptLabel[128]{};
        char cancelLabel[128]{};
        bool nullHint{true};
        char initialText[1024]{};
        uint32_t maximumTextBytes{0};
    };

    struct QueuedEvent
    {
        uint32_t kind{0};
        uint64_t submissionId{0};
        char text[1024]{};
    };

    struct TranslationEntry
    {
        char key[96]{};
        char text[512]{};
    };

    struct FakeUiRuntime
    {
        DMUI_HostAPI api{};
        DMUI_UIAPI ui{};

        FieldRecord fields[32]{};
        std::size_t fieldCount{0};
        ButtonRecord buttons[32]{};
        std::size_t buttonCount{0};
        CheckboxRecord checkboxes[8]{};
        std::size_t checkboxCount{0};
        InputRecord inputs[8]{};
        std::size_t inputCount{0};
        SelectableRecord selectables[64]{};
        std::size_t selectableCount{0};
        char comboLabel[256]{};
        char comboPreview[1024]{};
        std::size_t comboCount{0};
        std::size_t beginComboCalls{0};
        std::size_t endComboCalls{0};
        std::size_t comboDepth{0};
        bool comboOpen{true};
        DMUI_Result beginComboResult{DMUI_RESULT_OK};
        FeedbackRecord feedbacks[16]{};
        std::size_t feedbackCount{0};
        char texts[128][1024]{};
        std::size_t textCount{0};
        char sectionLabels[8][256]{};
        std::size_t sectionCount{0};

        std::size_t beginFieldCalls{0};
        std::size_t endFieldCalls{0};
        std::size_t beginDisabledCalls{0};
        std::size_t endDisabledCalls{0};
        std::size_t fieldDepth{0};
        std::size_t disabledDepth{0};
        uint32_t disabledStack[64]{};
        bool bracketError{false};
        std::size_t maxDisabledDepth{0};

        bool defaultFieldVisible{true};
        char hideFieldId[64]{};
        DMUI_Result beginFieldResult{DMUI_RESULT_OK};
        DMUI_Result beginDisabledResult{DMUI_RESULT_OK};
        DMUI_Result buttonResult{DMUI_RESULT_OK};

        char pressButtonLabel[256]{};
        bool pressEvenIfDisabled{false};
        char pressSelectableContains[256]{};
        bool pressAllSelectables{false};
        bool toggleCheckbox{false};
        char toggleCheckboxLabel[128]{};
        bool inputEditArmed{false};
        char inputEditText[512]{};

        DMUI_ClientHandle lastUiClient{DMUI_INVALID_CLIENT_HANDLE};

        TranslationEntry translations[16]{};
        std::size_t translationCount{0};
        char resolveTooSmallKey[96]{};
        bool resolveTextNotReady{false};
        std::size_t resolveTextCalls{0};
        char lastResolveKey[96]{};

        DMUI_DialogHandle activeDialogHandle{DMUI_INVALID_DIALOG_HANDLE};
        DMUI_DialogHandle nextDialogHandle{1001};
        DMUI_DialogHandle lastRequestedHandle{DMUI_INVALID_DIALOG_HANDLE};
        QueuedEvent events[64]{};
        std::size_t eventHead{0};
        std::size_t eventCount{0};
        DialogRecord lastDialog{};
        std::size_t requestDialogCalls{0};
        std::size_t pollDialogEventCalls{0};
        std::size_t resolveDialogSubmissionCalls{0};
        std::size_t cancelDialogCalls{0};
        DMUI_Result requestDialogResult{DMUI_RESULT_OK};
        DMUI_Result pollDialogResult{DMUI_RESULT_OK};
        std::size_t requestTextEntryCalls{0};
        std::size_t requestConfirmCalls{0};
        uint32_t lastResolveAccepted{0};
        uint64_t lastResolveSubmissionId{0};
        char lastResolveError[512]{};
        std::size_t resolveMismatchCount{0};

        std::size_t openExternalCalls{0};
        uint32_t lastExternalKind{0};
        char lastExternalTarget[2048]{};
        DMUI_Result openExternalResult{DMUI_RESULT_OK};

        DMUI_ClientDescriptor hostClientDesc{};
        DMUI_CategoryDescriptor hostCategoryDesc{};
        DMUI_PageDescriptor hostPageDesc{};
        std::size_t hostRegisterClientCalls{0};
        std::size_t hostRegisterCategoryCalls{0};
        std::size_t hostRegisterPageCalls{0};
        DMUI_ClientHandle hostClientHandle{0x1234};
        uint32_t maxAbiMinor{2};

        void SetupSlots();
        void ResetFrameRecords()
        {
            fieldCount = 0;
            buttonCount = 0;
            checkboxCount = 0;
            inputCount = 0;
            selectableCount = 0;
            comboCount = 0;
            comboLabel[0] = '\0';
            comboPreview[0] = '\0';
            beginComboCalls = 0;
            endComboCalls = 0;
            comboDepth = 0;
            feedbackCount = 0;
            textCount = 0;
            sectionCount = 0;
            beginFieldCalls = 0;
            endFieldCalls = 0;
            beginDisabledCalls = 0;
            endDisabledCalls = 0;
            fieldDepth = 0;
            disabledDepth = 0;
            bracketError = false;
            maxDisabledDepth = 0;
            lastUiClient = DMUI_INVALID_CLIENT_HANDLE;
        }

        bool BracketsBalanced() const noexcept
        {
            return fieldDepth == 0 && disabledDepth == 0 && comboDepth == 0 && !bracketError;
        }

        const ButtonRecord* FindButton(const char* label) const noexcept
        {
            for (std::size_t i = 0; i < buttonCount; ++i)
            {
                if (std::strcmp(buttons[i].label, label) == 0)
                {
                    return &buttons[i];
                }
            }
            return nullptr;
        }

        bool HasText(const char* fragment) const noexcept
        {
            for (std::size_t i = 0; i < textCount; ++i)
            {
                if (std::strstr(texts[i], fragment) != nullptr)
                {
                    return true;
                }
            }
            return false;
        }

        std::size_t CountText(const char* exact) const noexcept
        {
            std::size_t count = 0;
            for (std::size_t i = 0; i < textCount; ++i)
            {
                if (std::strcmp(texts[i], exact) == 0)
                {
                    ++count;
                }
            }
            return count;
        }

        void AddTranslation(const char* key, const char* text)
        {
            if (translationCount >= 16)
            {
                return;
            }
            CopyText(translations[translationCount].key, sizeof(translations[0].key), key);
            CopyText(translations[translationCount].text, sizeof(translations[0].text), text);
            ++translationCount;
        }

        bool PushEvent(uint32_t kind, uint64_t submissionId, const char* text) noexcept
        {
            if (eventCount >= 64)
            {
                return false;
            }
            const std::size_t tail = (eventHead + eventCount) % 64u;
            events[tail].kind = kind;
            events[tail].submissionId = submissionId;
            CopyText(events[tail].text, sizeof(events[tail].text), text != nullptr ? text : "");
            ++eventCount;
            return true;
        }

        uint64_t lastSubmittedSubmissionId{0};

        bool HostSubmit(const char* text = "") noexcept
        {
            if (activeDialogHandle == DMUI_INVALID_DIALOG_HANDLE)
            {
                return false;
            }
            lastSubmittedSubmissionId = 500u + eventCount + requestDialogCalls;
            return PushEvent(DMUI_DIALOG_EVENT_SUBMITTED, lastSubmittedSubmissionId, text);
        }

        bool HostCancel() noexcept
        {
            if (activeDialogHandle == DMUI_INVALID_DIALOG_HANDLE)
            {
                return false;
            }
            return PushEvent(DMUI_DIALOG_EVENT_CANCELLED, 0u, "");
        }
    };

    FakeUiRuntime* g_rt = nullptr;

    bool IsUiDisabled(const FakeUiRuntime* rt) noexcept
    {
        return rt->disabledDepth > 0 && rt->disabledStack[rt->disabledDepth - 1] != 0u;
    }

    DMUI_Result DMUI_CALL FakeBeginDisabled(DMUI_ClientHandle client, uint32_t disabled) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        ++rt->beginDisabledCalls;
        rt->lastUiClient = client;
        if (rt->beginDisabledResult != DMUI_RESULT_OK) return rt->beginDisabledResult;
        if (rt->disabledDepth >= 64u)
        {
            rt->bracketError = true;
            return DMUI_RESULT_UNBALANCED_BRACKET;
        }
        rt->disabledStack[rt->disabledDepth++] = disabled;
        if (rt->disabledDepth > rt->maxDisabledDepth) rt->maxDisabledDepth = rt->disabledDepth;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndDisabled(DMUI_ClientHandle client) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        ++rt->endDisabledCalls;
        rt->lastUiClient = client;
        if (rt->disabledDepth == 0u)
        {
            rt->bracketError = true;
            return DMUI_RESULT_UNBALANCED_BRACKET;
        }
        --rt->disabledDepth;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeButton(DMUI_ClientHandle client, const char* label, DMUI_Vec2, uint32_t* pressed) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr || pressed == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        *pressed = 0;
        rt->lastUiClient = client;
        const bool disabled = IsUiDisabled(rt);
        if (rt->buttonCount < 32u)
        {
            CopyText(rt->buttons[rt->buttonCount].label, sizeof(rt->buttons[0].label), label);
            rt->buttons[rt->buttonCount].disabled = disabled;
            ++rt->buttonCount;
        }
        if (rt->buttonResult != DMUI_RESULT_OK) return rt->buttonResult;
        if (rt->pressButtonLabel[0] != '\0' && std::strstr(label, rt->pressButtonLabel) != nullptr
            && (!disabled || rt->pressEvenIfDisabled))
        {
            *pressed = 1u;
            rt->pressButtonLabel[0] = '\0';
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeCheckbox(DMUI_ClientHandle client, const char* label, uint32_t* value, uint32_t* changed) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr || value == nullptr || changed == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        *changed = 0;
        rt->lastUiClient = client;
        const bool disabled = IsUiDisabled(rt);
        if (rt->checkboxCount < 8u)
        {
            CopyText(rt->checkboxes[rt->checkboxCount].label, sizeof(rt->checkboxes[0].label), label);
            rt->checkboxes[rt->checkboxCount].value = *value;
            rt->checkboxes[rt->checkboxCount].disabled = disabled;
            ++rt->checkboxCount;
        }
        if (rt->toggleCheckbox
            && (rt->toggleCheckboxLabel[0] == '\0' || std::strcmp(label, rt->toggleCheckboxLabel) == 0)
            && (!disabled || rt->pressEvenIfDisabled))
        {
            *value = *value != 0u ? 0u : 1u;
            *changed = 1u;
            rt->toggleCheckbox = false;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeInputText(
        DMUI_ClientHandle client, const char* label, char* buffer, uint32_t capacity,
        DMUI_UIInputTextFlags, uint32_t* changed) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr || buffer == nullptr || capacity == 0u || changed == nullptr)
        {
            if (rt != nullptr) rt->bracketError = true;
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        *changed = 0;
        rt->lastUiClient = client;
        const bool disabled = IsUiDisabled(rt);
        if (!disabled && rt->inputEditArmed)
        {
            CopyText(buffer, capacity, rt->inputEditText);
            *changed = 1u;
            rt->inputEditArmed = false;
        }
        if (rt->inputCount < 8u)
        {
            CopyText(rt->inputs[rt->inputCount].label, sizeof(rt->inputs[0].label), label);
            CopyText(rt->inputs[rt->inputCount].text, sizeof(rt->inputs[0].text), buffer);
            rt->inputs[rt->inputCount].capacity = capacity;
            rt->inputs[rt->inputCount].disabled = disabled;
            ++rt->inputCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSelectable(
        DMUI_ClientHandle client, const char* label, uint32_t selected,
        DMUI_UISelectableFlags, DMUI_Vec2, uint32_t* pressed) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr || pressed == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        *pressed = 0;
        rt->lastUiClient = client;
        const bool disabled = IsUiDisabled(rt);
        if (rt->selectableCount < 64u)
        {
            CopyText(rt->selectables[rt->selectableCount].label, sizeof(rt->selectables[0].label), label);
            rt->selectables[rt->selectableCount].selected = selected != 0u;
            rt->selectables[rt->selectableCount].disabled = disabled;
            ++rt->selectableCount;
        }
        if (rt->pressAllSelectables)
        {
            *pressed = 1u;
        }
        else if (rt->pressSelectableContains[0] != '\0'
            && std::strstr(label, rt->pressSelectableContains) != nullptr)
        {
            *pressed = 1u;
            rt->pressSelectableContains[0] = '\0';
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBeginCombo(
        DMUI_ClientHandle client, const char* label, const char* preview,
        DMUI_UIComboFlags, uint32_t* visible) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr || visible == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        *visible = 0;
        rt->lastUiClient = client;
        ++rt->beginComboCalls;
        if (rt->beginComboResult != DMUI_RESULT_OK) return rt->beginComboResult;
        CopyText(rt->comboLabel, sizeof(rt->comboLabel), label);
        CopyText(rt->comboPreview, sizeof(rt->comboPreview), preview != nullptr ? preview : "");
        ++rt->comboCount;
        if (rt->comboOpen)
        {
            *visible = 1u;
            ++rt->comboDepth;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndCombo(DMUI_ClientHandle client) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        rt->lastUiClient = client;
        ++rt->endComboCalls;
        if (rt->comboDepth == 0u)
        {
            rt->bracketError = true;
            return DMUI_RESULT_UNBALANCED_BRACKET;
        }
        --rt->comboDepth;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeText(DMUI_ClientHandle client, const char* text, std::size_t length) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || text == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        rt->lastUiClient = client;
        if (rt->textCount < 128u)
        {
            const std::size_t n = length < 1023u ? length : 1023u;
            std::memcpy(rt->texts[rt->textCount], text, n);
            rt->texts[rt->textCount][n] = '\0';
            ++rt->textCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeTextWrapped(DMUI_ClientHandle client, const char* text, std::size_t length) noexcept
    {
        return FakeText(client, text, length);
    }

    DMUI_Result DMUI_CALL FakeBeginField(
        DMUI_ClientHandle, const char* id, const char* label, const char* description,
        const DMUI_FieldBeginOptions*, uint32_t* visible) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || id == nullptr || label == nullptr || visible == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++rt->beginFieldCalls;
        const bool visibleBool = rt->beginFieldResult == DMUI_RESULT_OK
            && rt->defaultFieldVisible
            && (rt->hideFieldId[0] == '\0' || std::strcmp(id, rt->hideFieldId) != 0);
        *visible = visibleBool ? 1u : 0u;
        if (rt->fieldCount < 32u)
        {
            auto& rec = rt->fields[rt->fieldCount++];
            CopyText(rec.id, sizeof(rec.id), id);
            CopyText(rec.label, sizeof(rec.label), label);
            rec.hasDescription = description != nullptr;
            if (description != nullptr) CopyText(rec.description, sizeof(rec.description), description);
            rec.visible = visibleBool;
        }
        if (rt->beginFieldResult != DMUI_RESULT_OK) return rt->beginFieldResult;
        if (visibleBool)
        {
            ++rt->fieldDepth;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeEndField(DMUI_ClientHandle, const DMUI_FieldEndOptions*, uint32_t* resetPressed) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        ++rt->endFieldCalls;
        if (resetPressed != nullptr) *resetPressed = 0u;
        if (rt->fieldDepth == 0u)
        {
            rt->bracketError = true;
            return DMUI_RESULT_UNBALANCED_BRACKET;
        }
        --rt->fieldDepth;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeSetFieldFeedback(DMUI_ClientHandle, const DMUI_FieldFeedback* feedback) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || feedback == nullptr || feedback->message == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        if (rt->feedbackCount < 16u)
        {
            auto& rec = rt->feedbacks[rt->feedbackCount++];
            rec.severity = feedback->severity;
            rec.fieldDepth = rt->fieldDepth;
            CopyText(rec.message, sizeof(rec.message), feedback->message);
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeDrawSectionHeader(DMUI_ClientHandle, const char* label, uint32_t) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || label == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        if (rt->sectionCount < 8u)
        {
            CopyText(rt->sectionLabels[rt->sectionCount], sizeof(rt->sectionLabels[0]), label);
            ++rt->sectionCount;
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeResolveText(
        const char* owner, const char* key, char* buffer, uint32_t capacity, uint32_t* requiredCapacity) noexcept
    {
        auto* rt = g_rt;
        ++rt->resolveTextCalls;
        if (key != nullptr) CopyText(rt->lastResolveKey, sizeof(rt->lastResolveKey), key);
        if (owner == nullptr || key == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        if (rt->resolveTextNotReady) return DMUI_RESULT_HOST_NOT_READY;
        if (rt->resolveTooSmallKey[0] != '\0' && std::strcmp(key, rt->resolveTooSmallKey) == 0)
        {
            if (requiredCapacity != nullptr) *requiredCapacity = capacity + 100u;
            return DMUI_RESULT_BUFFER_TOO_SMALL;
        }
        for (std::size_t i = 0; i < rt->translationCount; ++i)
        {
            if (std::strcmp(rt->translations[i].key, key) == 0)
            {
                const uint32_t required = static_cast<uint32_t>(std::strlen(rt->translations[i].text)) + 1u;
                if (requiredCapacity != nullptr) *requiredCapacity = required;
                if (capacity < required || buffer == nullptr) return DMUI_RESULT_BUFFER_TOO_SMALL;
                std::memcpy(buffer, rt->translations[i].text, required);
                return DMUI_RESULT_OK;
            }
        }
        return DMUI_RESULT_TEXT_NOT_FOUND;
    }

    DMUI_Result DMUI_CALL FakeRequestDialog(
        DMUI_ClientHandle, const DMUI_DialogDescriptor* descriptor, DMUI_DialogHandle* dialog) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || descriptor == nullptr || dialog == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++rt->requestDialogCalls;
        *dialog = DMUI_INVALID_DIALOG_HANDLE;
        if (rt->requestDialogResult != DMUI_RESULT_OK) return rt->requestDialogResult;
        if (rt->activeDialogHandle != DMUI_INVALID_DIALOG_HANDLE) return DMUI_RESULT_BUSY;
        const DMUI_DialogHandle handle = rt->nextDialogHandle++;
        rt->activeDialogHandle = handle;
        rt->lastRequestedHandle = handle;
        *dialog = handle;
        rt->eventHead = 0;
        rt->eventCount = 0;
        rt->lastDialog.kind = descriptor->kind;
        CopyText(rt->lastDialog.title, sizeof(rt->lastDialog.title), descriptor->title);
        CopyText(rt->lastDialog.body, sizeof(rt->lastDialog.body), descriptor->body);
        CopyText(rt->lastDialog.acceptLabel, sizeof(rt->lastDialog.acceptLabel), descriptor->acceptLabel);
        CopyText(rt->lastDialog.cancelLabel, sizeof(rt->lastDialog.cancelLabel), descriptor->cancelLabel);
        rt->lastDialog.nullHint = descriptor->hint == nullptr;
        CopyText(rt->lastDialog.initialText, sizeof(rt->lastDialog.initialText),
            descriptor->initialText != nullptr ? descriptor->initialText : "");
        rt->lastDialog.maximumTextBytes = descriptor->maximumTextBytes;
        if (descriptor->kind == DMUI_DIALOG_KIND_TEXT_ENTRY) ++rt->requestTextEntryCalls;
        if (descriptor->kind == DMUI_DIALOG_KIND_CONFIRM) ++rt->requestConfirmCalls;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakePollDialogEvent(
        DMUI_ClientHandle, DMUI_DialogHandle dialog, DMUI_DialogEvent* event,
        char* textBuffer, uint32_t textCapacity) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || event == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++rt->pollDialogEventCalls;
        if (rt->pollDialogResult != DMUI_RESULT_OK) return rt->pollDialogResult;
        if (dialog == DMUI_INVALID_DIALOG_HANDLE || dialog != rt->activeDialogHandle)
        {
            return DMUI_RESULT_STALE_HANDLE;
        }
        if (rt->eventCount == 0u)
        {
            event->kind = DMUI_DIALOG_EVENT_PENDING;
            event->submissionId = 0u;
            event->requiredTextCapacity = 0u;
            return DMUI_RESULT_OK;
        }

        QueuedEvent& front = rt->events[rt->eventHead];
        const uint32_t required = static_cast<uint32_t>(std::strlen(front.text)) + 1u;
        if (textBuffer == nullptr || textCapacity < required)
        {
            event->kind = front.kind;
            event->submissionId = front.submissionId;
            event->requiredTextCapacity = required;
            return DMUI_RESULT_BUFFER_TOO_SMALL;
        }
        const uint32_t kind = front.kind;
        event->kind = kind;
        event->submissionId = front.submissionId;
        event->requiredTextCapacity = required;
        std::memcpy(textBuffer, front.text, required);

        if (kind != DMUI_DIALOG_EVENT_SUBMITTED)
        {
            rt->eventHead = (rt->eventHead + 1u) % 64u;
            --rt->eventCount;
            if (kind == DMUI_DIALOG_EVENT_CANCELLED || kind == DMUI_DIALOG_EVENT_COMPLETED)
            {
                rt->activeDialogHandle = DMUI_INVALID_DIALOG_HANDLE;
            }
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeResolveDialogSubmission(
        DMUI_ClientHandle, DMUI_DialogHandle dialog, uint64_t submissionId,
        uint32_t accepted, const char* error) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        ++rt->resolveDialogSubmissionCalls;
        rt->lastResolveAccepted = accepted;
        rt->lastResolveSubmissionId = submissionId;
        CopyText(rt->lastResolveError, sizeof(rt->lastResolveError), error != nullptr ? error : "");
        if (dialog != rt->activeDialogHandle) return DMUI_RESULT_STALE_HANDLE;
        if (rt->eventCount == 0u || rt->events[rt->eventHead].kind != DMUI_DIALOG_EVENT_SUBMITTED
            || rt->events[rt->eventHead].submissionId != submissionId)
        {
            ++rt->resolveMismatchCount;
            return DMUI_RESULT_STALE_SUBMISSION;
        }
        rt->eventHead = (rt->eventHead + 1u) % 64u;
        --rt->eventCount;
        if (accepted != 0u)
        {
            (void)rt->PushEvent(DMUI_DIALOG_EVENT_COMPLETED, submissionId, "");
        }
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeCancelDialog(DMUI_ClientHandle, DMUI_DialogHandle dialog) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr) return DMUI_RESULT_CALLBACK_FAILED;
        ++rt->cancelDialogCalls;
        if (dialog != rt->activeDialogHandle) return DMUI_RESULT_STALE_HANDLE;
        if (rt->eventCount > 0u && rt->events[rt->eventHead].kind == DMUI_DIALOG_EVENT_SUBMITTED)
        {
            return DMUI_RESULT_BUSY;
        }
        rt->eventHead = 0;
        rt->eventCount = 0;
        (void)rt->PushEvent(DMUI_DIALOG_EVENT_CANCELLED, 0u, "");
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeOpenExternal(
        DMUI_ClientHandle, const DMUI_ExternalOpenDescriptor* descriptor, uint32_t* nativeError) noexcept
    {
        auto* rt = g_rt;
        if (rt == nullptr || descriptor == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++rt->openExternalCalls;
        rt->lastExternalKind = descriptor->targetKind;
        CopyText(rt->lastExternalTarget, sizeof(rt->lastExternalTarget), descriptor->target);
        if (nativeError != nullptr) *nativeError = 0u;
        return rt->openExternalResult;
    }

    const DMUI_HostAPI* DMUI_CALL FakeBridgeGetApi(uint32_t requestedAbi) noexcept
    {
        if (g_rt == nullptr || DMUI_ABI_VERSION_MAJOR(requestedAbi) != DMUI_ABI_MAJOR)
        {
            return nullptr;
        }
        if (DMUI_ABI_VERSION_MINOR(requestedAbi) > g_rt->maxAbiMinor)
        {
            return nullptr;
        }
        return &g_rt->api;
    }

    HMODULE WINAPI FakeBridgeGetModuleHandleW(const wchar_t* name)
    {
        if (g_rt == nullptr || name == nullptr || std::wcscmp(name, L"DearModdingUI.dll") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<HMODULE>(static_cast<uintptr_t>(0x66660000));
    }

    FARPROC WINAPI FakeBridgeGetProcAddress(HMODULE module, const char* symbol)
    {
        if (g_rt == nullptr || module == nullptr || symbol == nullptr
            || std::strcmp(symbol, "DMUI_GetAPI") != 0)
        {
            return nullptr;
        }
        return reinterpret_cast<FARPROC>(&FakeBridgeGetApi);
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterClient(const DMUI_ClientDescriptor* descriptor, DMUI_ClientHandle* client) noexcept
    {
        if (g_rt == nullptr || descriptor == nullptr || client == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++g_rt->hostRegisterClientCalls;
        g_rt->hostClientDesc = *descriptor;
        *client = g_rt->hostClientHandle;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterCategory(DMUI_ClientHandle, const DMUI_CategoryDescriptor* descriptor) noexcept
    {
        if (g_rt == nullptr || descriptor == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        ++g_rt->hostRegisterCategoryCalls;
        g_rt->hostCategoryDesc = *descriptor;
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeRegisterPage(DMUI_ClientHandle client, const DMUI_PageDescriptor* descriptor, DMUI_PageHandle* page) noexcept
    {
        if (g_rt == nullptr || descriptor == nullptr || page == nullptr || client != g_rt->hostClientHandle)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        ++g_rt->hostRegisterPageCalls;
        g_rt->hostPageDesc = *descriptor;
        *page = static_cast<DMUI_PageHandle>(0x99);
        return DMUI_RESULT_OK;
    }

    DMUI_Result DMUI_CALL FakeBridgeQueryState(DMUI_HostStateInfo* state) noexcept
    {
        if (state == nullptr) return DMUI_RESULT_INVALID_ARGUMENT;
        *state = DMUI_HostStateInfo{};
        state->state = DMUI_HOST_STATE_READY;
        state->registrationOpen = 1u;
        return DMUI_RESULT_OK;
    }

    void FakeUiRuntime::SetupSlots()
    {
        api = DMUI_HostAPI{};
        ui = DMUI_UIAPI{};
        ui.beginDisabled = &FakeBeginDisabled;
        ui.endDisabled = &FakeEndDisabled;
        ui.button = &FakeButton;
        ui.checkbox = &FakeCheckbox;
        ui.inputText = &FakeInputText;
        ui.selectable = &FakeSelectable;
        ui.beginCombo = &FakeBeginCombo;
        ui.endCombo = &FakeEndCombo;
        ui.text = &FakeText;
        ui.textWrapped = &FakeTextWrapped;

        api.abiMajor = DMUI_ABI_MAJOR;
        api.ui = &ui;
        api.beginField = &FakeBeginField;
        api.endField = &FakeEndField;
        api.setFieldFeedback = &FakeSetFieldFeedback;
        api.drawSectionHeader = &FakeDrawSectionHeader;
        api.resolveText = &FakeResolveText;
        api.requestDialog = &FakeRequestDialog;
        api.pollDialogEvent = &FakePollDialogEvent;
        api.resolveDialogSubmission = &FakeResolveDialogSubmission;
        api.cancelDialog = &FakeCancelDialog;
        api.openExternal = &FakeOpenExternal;
        api.registerClient = &FakeBridgeRegisterClient;
        api.registerCategory = &FakeBridgeRegisterCategory;
        api.registerPage = &FakeBridgeRegisterPage;
        api.queryState = &FakeBridgeQueryState;
    }

    struct FakePresenterState
    {
        GeneratorViewSnapshot snapshot{};
        std::size_t refreshCalls{0};
        std::size_t selectEntryCalls{0};
        std::size_t setFileNameCalls{0};
        std::size_t loadSelectedCalls{0};
        std::size_t saveCalls{0};
        std::size_t saveAsCalls{0};
        std::size_t deleteSelectedCalls{0};
        std::size_t unlockCalls{0};
        std::size_t lockCalls{0};
        std::size_t revertCalls{0};

        std::filesystem::path lastEntryPath{};
        std::wstring lastFileName{};
        bool lastSaveOverwrite{false};
        bool lastSaveAsOverwrite{false};
        bool lastDeleteConfirmed{false};
        bool lastRevertConfirmed{false};

        bool mirrorFileName{true};
        bool nextSetFileNameResult{true};
        bool throwOnSelectEntry{false};
        bool throwOnSetFileName{false};
        bool throwOnSave{false};
        bool throwOnOpenFolder{false};

        static bool ValidateName(const std::wstring& name)
        {
            if (name.empty() || name.find(L'/') != std::wstring::npos || name.find(L'\\') != std::wstring::npos)
            {
                return false;
            }
            return name.size() > 4 && name.compare(name.size() - 4, 4, L".bin") == 0;
        }

        void ResetCounters()
        {
            refreshCalls = selectEntryCalls = setFileNameCalls = 0;
            loadSelectedCalls = saveCalls = saveAsCalls = deleteSelectedCalls = 0;
            unlockCalls = lockCalls = revertCalls = 0;
        }
    };

    const GeneratorViewSnapshot& FakeGetSnapshot(void* context)
    {
        return static_cast<FakePresenterState*>(context)->snapshot;
    }

    bool FakeRefresh(void* context)
    {
        ++static_cast<FakePresenterState*>(context)->refreshCalls;
        return true;
    }

    bool FakeSelectEntry(void* context, const std::filesystem::path& path)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        if (s->throwOnSelectEntry) throw std::runtime_error("selectEntry throw");
        ++s->selectEntryCalls;
        s->lastEntryPath = path;
        return true;
    }

    bool FakeSetFileName(void* context, const std::wstring& fileName)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        if (s->throwOnSetFileName) throw std::runtime_error("setFileName throw");
        ++s->setFileNameCalls;
        s->lastFileName = fileName;
        const bool valid = s->nextSetFileNameResult && FakePresenterState::ValidateName(fileName);
        if (s->mirrorFileName)
        {
            s->snapshot.FileName = fileName;
            ++s->snapshot.Revision;
        }
        return valid;
    }

    bool FakeLoadSelected(void* context)
    {
        ++static_cast<FakePresenterState*>(context)->loadSelectedCalls;
        return true;
    }

    bool FakeSave(void* context, bool overwriteConfirmed)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        if (s->throwOnSave) throw std::runtime_error("save throw");
        ++s->saveCalls;
        s->lastSaveOverwrite = overwriteConfirmed;
        return true;
    }

    bool FakeSaveAs(void* context, bool overwriteConfirmed)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        ++s->saveAsCalls;
        s->lastSaveAsOverwrite = overwriteConfirmed;
        return true;
    }

    bool FakeDeleteSelected(void* context, bool confirmed)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        ++s->deleteSelectedCalls;
        s->lastDeleteConfirmed = confirmed;
        return true;
    }

    bool FakeUnlock(void* context)
    {
        ++static_cast<FakePresenterState*>(context)->unlockCalls;
        return true;
    }

    bool FakeLock(void* context)
    {
        ++static_cast<FakePresenterState*>(context)->lockCalls;
        return true;
    }

    bool FakeRevertPreview(void* context, bool confirmed)
    {
        auto* s = static_cast<FakePresenterState*>(context);
        ++s->revertCalls;
        s->lastRevertConfirmed = confirmed;
        return true;
    }

    CatalogViewActionTable MakeActionTable(FakePresenterState& state)
    {
        CatalogViewActionTable table{};
        table.context = &state;
        table.getSnapshot = &FakeGetSnapshot;
        table.refresh = &FakeRefresh;
        table.selectEntry = &FakeSelectEntry;
        table.setFileName = &FakeSetFileName;
        table.loadSelected = &FakeLoadSelected;
        table.save = &FakeSave;
        table.saveAs = &FakeSaveAs;
        table.deleteSelected = &FakeDeleteSelected;
        table.unlock = &FakeUnlock;
        table.lock = &FakeLock;
        table.revertPreview = &FakeRevertPreview;
        return table;
    }

    struct ViewFixture
    {
        FakeUiRuntime rt{};
        FakePresenterState presenter{};
        DmuiHostBridge bridge{};
        CatalogViewActionTable actions{};
        DmuiCatalogView view;
        DMUI_ClientHandle client{0x1234};

        ViewFixture()
            : actions(MakeActionTable(presenter))
            , view(actions, &bridge)
        {
            rt.SetupSlots();
            g_rt = &rt;
        }

        ~ViewFixture() { g_rt = nullptr; }

        DMUI_Result Draw()
        {
            rt.ResetFrameRecords();
            return view.Draw(rt.api, 2u, client);
        }

        void PressButton(const char* label)
        {
            CopyText(rt.pressButtonLabel, sizeof(rt.pressButtonLabel), label);
        }

        void PressEntry(const char* substring)
        {
            CopyText(rt.pressSelectableContains, sizeof(rt.pressSelectableContains), substring);
        }
    };

    bool RegisterAndReadyBridge(DmuiHostBridge& bridge, DmuiCatalogView& view, FakeUiRuntime& rt)
    {
        auto reg = view.GetPageRegistration();
        if (!bridge.PostPostLoad(std::span<const DmuiPageRegistration>(&reg, 1u))) return false;
        if (rt.hostClientDesc.onHostReady == nullptr || rt.hostPageDesc.draw == nullptr) return false;
        DMUI_HostReadyInfo info{};
        info.abiMajor = DMUI_ABI_MAJOR;
        rt.hostClientDesc.onHostReady(&info, rt.hostClientDesc.userData);
        return bridge.IsReady();
    }

    void CasePageRegistrationAndMissingHost()
    {
        ViewFixture f;
        const auto reg = f.view.GetPageRegistration();
        Expect(std::strcmp(reg.id, "catalogs") == 0, "page id catalogs");
        Expect(std::strcmp(reg.displayName, "$page.catalogs") == 0, "page display $page.catalogs");
        Expect(reg.sortKey == 1, "page sortKey 1");
        Expect(reg.kind == DMUI_PAGE_KIND_SETTINGS, "page settings kind");
        Expect(reg.draw == &DmuiCatalogView::PageDrawThunk && reg.userData == &f.view, "page draw thunk and userData");
        Expect(reg.summary == nullptr && reg.iconName == nullptr, "page summary/icon null");

        Expect(DmuiCatalogView::PageDrawThunk(nullptr) == DMUI_RESULT_OK, "null userData returns OK");
        Expect(f.view.DrawFromBridge() == DMUI_RESULT_OK, "unready bridge DrawFromBridge returns OK");
        Expect(DmuiCatalogView::PageDrawThunk(&f.view) == DMUI_RESULT_OK, "PageDrawThunk with unready bridge OK");
        f.rt.ResetFrameRecords();
        Expect(f.view.DrawFromBridge() == DMUI_RESULT_OK, "unready bridge second draw OK");
        Expect(f.rt.buttonCount == 0 && f.rt.fieldCount == 0 && f.rt.selectableCount == 0, "missing host draws zero controls");

        f.rt.ResetFrameRecords();
        Expect(f.view.Draw(f.rt.api, 2u, DMUI_INVALID_CLIENT_HANDLE) == DMUI_RESULT_OK, "invalid client returns OK");
        Expect(f.rt.buttonCount == 0, "invalid client draws nothing");

        DMUI_HostAPI noUi = f.rt.api;
        noUi.ui = nullptr;
        f.rt.ResetFrameRecords();
        Expect(f.view.Draw(noUi, 2u, f.client) == DMUI_RESULT_OK, "null ui api returns OK");
        Expect(f.rt.buttonCount == 0, "null ui draws nothing");

        CatalogViewActionTable nullSnapshotTable{};
        DmuiCatalogView nullView(nullSnapshotTable, nullptr);
        Expect(nullView.Draw(f.rt.api, 2u, f.client) == DMUI_RESULT_OK, "null snapshot table safe no-op");
    }

    void CaseControlInventoryAndEntries()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.UserCatalogRoot = std::filesystem::path(L"C:\\Users\\Tester\\Documents\\StarrySkies\\Catalogs");
        s.FileName = L"MyStarfield.bin";
        s.HasActiveCatalog = true;
        s.ActiveMetadata.DisplayName = "Active Stars";
        s.ActiveSourcePath = std::filesystem::path(L"C:\\Users\\Tester\\Documents\\StarrySkies\\Catalogs\\ProtectedOne.bin");
        s.CanRevert = true;
        s.CanDeleteSelected = true;
        s.StatusKey = "status.ready";
        s.StatusMessage = "Ready detail message";

        CatalogMetadataEntry e0{};
        e0.Path = std::filesystem::path(L"C:\\Game\\Catalogs\\RealSky.bin");
        e0.Metadata.DisplayName = "RealSky";
        e0.Metadata.ReadOnly = false;
        CatalogMetadataEntry e1{};
        e1.Path = std::filesystem::path(L"C:\\Users\\Tester\\Documents\\StarrySkies\\Catalogs\\ProtectedOne.bin");
        e1.Metadata.DisplayName = "ProtectedOne";
        e1.Metadata.ReadOnly = true;
        CatalogMetadataEntry e2{};
        e2.Path = std::filesystem::path(L"C:\\Users\\Tester\\Documents\\StarrySkies\\Catalogs\\fallback_name.bin");
        e2.Metadata.DisplayName.clear();
        s.BrowserEntries = {e0, e1, e2};
        s.SelectedPath = e1.Path;

        Expect(f.Draw() == DMUI_RESULT_OK, "inventory draw returns OK");
        Expect(f.rt.buttonCount == 4, "four expected buttons drawn");
        const char* expectedButtons[] = {"Save", "Save As...", "Delete Catalog", "Revert to Previous Catalog"};
        for (const char* label : expectedButtons)
        {
            Expect(f.rt.FindButton(label) != nullptr, std::string("button present: ") + label);
        }
        const char* absentButtons[] = {
            "User Catalogs", "Game Catalogs", "Refresh", "Open Folder", "Load"
        };
        for (const char* label : absentButtons)
        {
            Expect(f.rt.FindButton(label) == nullptr, std::string("folder/load button absent: ") + label);
        }
        Expect(f.rt.checkboxCount == 1 && std::strcmp(f.rt.checkboxes[0].label, "Read-Only Protection") == 0
            && f.rt.checkboxes[0].value == 0u, "protection checkbox label and initial state");
        Expect(f.rt.inputCount == 0, "standalone filename input removed");
        Expect(f.rt.fieldCount == 2, "active catalog and catalog dropdown fields drawn");
        Expect(f.rt.comboCount == 1 && std::strcmp(f.rt.comboLabel, "##catalogDropdown") == 0,
            "single catalog dropdown combo drawn");
        Expect(std::strstr(f.rt.comboPreview, "Active Stars") != nullptr, "combo preview shows active catalog name");
        Expect(f.rt.sectionCount == 1 && std::strcmp(f.rt.sectionLabels[0], "Star Catalog") == 0, "section header label");
        Expect(f.rt.selectableCount == 3, "three dropdown entry selectables");
        if (f.rt.selectableCount == 3)
        {
            Expect(std::strstr(f.rt.selectables[0].label, "RealSky##catalogEntry0") != nullptr, "entry0 label and unique id");
            Expect(std::strstr(f.rt.selectables[1].label, "[RO] ProtectedOne##catalogEntry1") != nullptr, "read-only prefix on protected entry");
            Expect(f.rt.selectables[1].selected && !f.rt.selectables[0].selected, "selected flag matches ActiveSourcePath/SelectedPath");
            Expect(std::strstr(f.rt.selectables[2].label, "fallback_name.bin##catalogEntry2") != nullptr, "empty display name falls back to filename");
        }
        Expect(f.rt.HasText("Active Stars"), "active catalog name drawn");
        Expect(f.rt.HasText("Ready detail message"), "status message drawn");
        Expect(f.rt.BracketsBalanced(), "brackets balanced on full draw");
        Expect(f.view.AreStringsResolved(), "strings resolved with English fallback when keys missing from fake host");

        s.ActiveMetadata.DisplayName = "Generated Sky";
        s.ActiveSourcePath.clear();
        s.CatalogDirty = true;
        (void)f.Draw();
        Expect(std::strstr(f.rt.comboPreview, "Generated Sky") != nullptr
            && std::strstr(f.rt.comboPreview, "Unsaved") != nullptr,
            "unsaved generated catalog shown in combo preview with Unsaved marker");
        s.HasActiveCatalog = false;
        s.CatalogDirty = false;
        (void)f.Draw();
        Expect(std::strcmp(f.rt.comboPreview, "(None)") == 0, "no active catalog shows (None) in combo preview");
    }

    void CaseDuplicateNamesDisambiguated()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.UserCatalogRoot = std::filesystem::path(L"C:\\User\\Catalogs");

        CatalogMetadataEntry a{};
        a.Path = std::filesystem::path(L"C:\\Game\\Catalogs\\Twin.bin");
        a.Metadata.DisplayName = "Twin";
        CatalogMetadataEntry b{};
        b.Path = std::filesystem::path(L"C:\\User\\Catalogs\\TwinCopy.bin");
        b.Metadata.DisplayName = "Twin";
        CatalogMetadataEntry c{};
        c.Path = std::filesystem::path(L"C:\\User\\Catalogs\\One.bin");
        c.Metadata.DisplayName = "Twin";
        CatalogMetadataEntry d{};
        d.Path = std::filesystem::path(L"C:\\Game\\Catalogs\\Unique.bin");
        d.Metadata.DisplayName = "Solo";
        s.BrowserEntries = {a, b, c, d};

        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.selectableCount == 4, "four entries drawn");
        if (f.rt.selectableCount == 4)
        {
            Expect(std::strstr(f.rt.selectables[0].label, "Twin (Game Catalogs)") != nullptr,
                "game duplicate disambiguated with source when other source is unique");
            Expect(std::strstr(f.rt.selectables[1].label, "Twin (User Catalogs, TwinCopy.bin)") != nullptr,
                "first user duplicate disambiguated with source and filename");
            Expect(std::strstr(f.rt.selectables[2].label, "Twin (User Catalogs, One.bin)") != nullptr,
                "second user duplicate disambiguated with source and filename");
            Expect(std::strcmp(f.rt.selectables[3].label, "Solo##catalogEntry3") == 0,
                "non-duplicate label is not given a disambiguating suffix");
        }
        Expect(f.rt.BracketsBalanced(), "brackets balanced with duplicate labels");
    }

    void CaseDropdownLoadsOnSelectionAndAutoRefresh()
    {
        FakeUiRuntime rt{};
        rt.SetupSlots();
        g_rt = &rt;
        FakePresenterState presenter{};
        presenter.snapshot.UserCatalogRoot = std::filesystem::path(L"C:\\User\\Catalogs");
        presenter.snapshot.BrowserEntries.resize(2);
        presenter.snapshot.BrowserEntries[0].Path = std::filesystem::path(L"C:\\Game\\Catalogs\\First.bin");
        presenter.snapshot.BrowserEntries[0].Metadata.DisplayName = "First";
        presenter.snapshot.BrowserEntries[1].Path = std::filesystem::path(L"C:\\User\\Catalogs\\Second.bin");
        presenter.snapshot.BrowserEntries[1].Metadata.DisplayName = "Second";
        CatalogViewActionTable actions = MakeActionTable(presenter);

        DmuiCatalogView view(actions, nullptr);
        rt.ResetFrameRecords();
        Expect(view.Draw(rt.api, 2u, 0x1234) == DMUI_RESULT_OK, "initial dropdown draw OK");
        Expect(presenter.refreshCalls == 1, "initial draw triggers automatic enumeration");
        for (int i = 0; i < 5; ++i)
        {
            (void)view.Draw(rt.api, 2u, 0x1234);
        }
        Expect(presenter.refreshCalls == 1, "steady-state draws do not spam enumeration");

        rt.ResetFrameRecords();
        CopyText(rt.pressSelectableContains, sizeof(rt.pressSelectableContains), "Second");
        (void)view.Draw(rt.api, 2u, 0x1234);
        Expect(presenter.selectEntryCalls == 1 && presenter.lastEntryPath == presenter.snapshot.BrowserEntries[1].Path,
            "dropdown selection forwards exact entry path");
        Expect(presenter.loadSelectedCalls == 1, "dropdown selection immediately loads selected catalog");

        rt.ResetFrameRecords();
        rt.pressAllSelectables = true;
        (void)view.Draw(rt.api, 2u, 0x1234);
        rt.pressAllSelectables = false;
        Expect(presenter.selectEntryCalls == 2 && presenter.loadSelectedCalls == 2
            && presenter.lastEntryPath == presenter.snapshot.BrowserEntries[0].Path,
            "multiple simultaneous presses dispatch and load only first entry once");
        Expect(rt.BracketsBalanced(), "brackets balanced after entry selection");

        presenter.snapshot.Busy = true;
        CopyText(rt.pressSelectableContains, sizeof(rt.pressSelectableContains), "First");
        (void)view.Draw(rt.api, 2u, 0x1234);
        Expect(presenter.selectEntryCalls == 2 && presenter.loadSelectedCalls == 2,
            "busy state blocks dropdown selection dispatch");
        presenter.snapshot.Busy = false;

        rt.comboOpen = false;
        rt.ResetFrameRecords();
        (void)view.Draw(rt.api, 2u, 0x1234);
        Expect(rt.selectableCount == 0 && rt.comboCount == 1, "closed combo draws no entry items");
        const std::size_t refreshBeforeReopen = presenter.refreshCalls;
        rt.comboOpen = true;
        (void)view.Draw(rt.api, 2u, 0x1234);
        Expect(presenter.refreshCalls == refreshBeforeReopen + 1,
            "opening dropdown refreshes catalog list on demand once per open transition");
        (void)view.Draw(rt.api, 2u, 0x1234);
        Expect(presenter.refreshCalls == refreshBeforeReopen + 1,
            "keeping dropdown open does not re-enumerate every frame");

        Expect(rt.openExternalCalls == 0, "catalog view never opens external folders");
        g_rt = nullptr;
    }

    void CaseSelectionGatingAndFilenameEditing()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.FileName = L"MyStarfield.bin";
        s.SelectedPath.clear();
        s.CanDeleteSelected = false;

        Expect(f.Draw() == DMUI_RESULT_OK, "initial draw OK");
        const ButtonRecord* delBtn = f.rt.FindButton("Delete Catalog");
        Expect(delBtn != nullptr && delBtn->disabled, "Delete disabled when selected catalog not deletable");

        f.rt.pressEvenIfDisabled = true;
        f.PressButton("Delete Catalog");
        f.Draw();
        f.rt.pressEvenIfDisabled = false;
        Expect(f.presenter.deleteSelectedCalls == 0 && f.rt.requestDialogCalls == 0,
            "forced disabled press cannot invoke Delete");

        s.CanDeleteSelected = true;
        s.SelectedPath = std::filesystem::path(L"C:\\User\\Sky.bin");
        s.FileName = L"Sky.bin";
        Expect(f.Draw() == DMUI_RESULT_OK, "draw with deletable user catalog OK");
        Expect(!f.rt.FindButton("Delete Catalog")->disabled, "Delete enabled for eligible user catalog");

        Expect(f.rt.inputCount == 0 && f.rt.fieldCount == 2, "no standalone filename input");
        s.FileName.clear();
        Expect(f.Draw() == DMUI_RESULT_OK, "draw with empty filename OK");
        const ButtonRecord* saveAsBtn = f.rt.FindButton("Save As...");
        Expect(saveAsBtn != nullptr && !saveAsBtn->disabled, "Save As enabled with empty current filename when not busy");
        s.FileName = L"ExternalSet.bin";
        (void)f.Draw();
        f.PressButton("Save As...");
        (void)f.Draw();
        Expect(f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY
            && std::strcmp(f.rt.lastDialog.initialText, "ExternalSet.bin") == 0,
            "Save As TEXT_ENTRY uses current presenter filename");
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(f.rt.BracketsBalanced(), "brackets balanced after Save As cancel");
    }

    void CaseOverwriteSaveSaveAsAndCancel()
    {
        ViewFixture f;
        f.presenter.snapshot.FileName = L"CustomSky.bin";
        f.presenter.snapshot.SelectedPath = std::filesystem::path(L"C:\\User\\CustomSky.bin");

        f.PressButton("Save");
        Expect(f.Draw() == DMUI_RESULT_OK, "Save button opens dialog OK");
        Expect(f.rt.requestDialogCalls == 1 && f.view.HasActiveDialog(), "overwrite dialog requested");
        Expect(std::strcmp(f.rt.lastDialog.title, "Save") == 0
            && std::strcmp(f.rt.lastDialog.body, "Overwrite existing files?") == 0
            && std::strcmp(f.rt.lastDialog.acceptLabel, "Overwrite") == 0
            && std::strcmp(f.rt.lastDialog.cancelLabel, "Cancel") == 0, "Save overwrite dialog strings");
        Expect(f.presenter.saveCalls == 0, "Save not called before confirmation");

        f.PressButton("Save As...");
        (void)f.Draw();
        Expect(f.rt.requestDialogCalls == 1, "second dialog not opened while one active");

        Expect(f.rt.HostSubmit("ignored") , "host submit queued");
        Expect(f.Draw() == DMUI_RESULT_OK, "Save submission draw OK");
        Expect(f.presenter.saveCalls == 1 && f.presenter.lastSaveOverwrite && !f.presenter.lastSaveAsOverwrite,
            "Save dispatched once with overwriteConfirmed=true");
        Expect(f.rt.resolveDialogSubmissionCalls == 1 && f.rt.lastResolveAccepted == 1u
            && f.rt.lastResolveSubmissionId == f.rt.lastSubmittedSubmissionId
            && f.rt.resolveMismatchCount == 0,
            "submission resolved with matching id and accepted");
        Expect(!f.view.HasActiveDialog(), "dialog closed after COMPLETED drain");

        (void)f.Draw();
        Expect(f.presenter.saveCalls == 1, "no duplicate Save dispatch on following frame");

        f.PressButton("Save As...");
        (void)f.Draw();
        Expect(f.rt.requestDialogCalls == 2 && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY,
            "Save As opens TEXT_ENTRY first");
        Expect(std::strcmp(f.rt.lastDialog.title, "Save Catalog As") == 0
            && std::strcmp(f.rt.lastDialog.initialText, "CustomSky.bin") == 0
            && f.rt.lastDialog.maximumTextBytes == DmuiCatalogView::kDialogTextCapacity - 1
            && std::strcmp(f.rt.lastDialog.acceptLabel, "Save As...") == 0
            && std::strcmp(f.rt.lastDialog.cancelLabel, "Cancel") == 0,
            "Save As TEXT_ENTRY descriptor fields");
        Expect(f.presenter.setFileNameCalls == 0 && f.presenter.saveAsCalls == 0,
            "TEXT_ENTRY open does not validate or save yet");

        (void)f.rt.HostSubmit("EditedSky.bin");
        Expect(f.Draw() == DMUI_RESULT_OK, "Save As text entry submission draw OK");
        Expect(f.presenter.setFileNameCalls == 1 && f.presenter.lastFileName == L"EditedSky.bin",
            "submitted text validated through SetFileName");
        Expect(f.rt.lastResolveAccepted == 1u && f.rt.resolveMismatchCount == 0,
            "valid text entry resolved accepted");
        Expect(f.presenter.saveAsCalls == 0, "SaveAs not called before overwrite confirmation");
        Expect(f.view.HasActiveDialog() && f.rt.requestDialogCalls == 3
            && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_CONFIRM
            && std::strcmp(f.rt.lastDialog.title, "Save Catalog As") == 0
            && std::strcmp(f.rt.lastDialog.body, "Overwrite existing files?") == 0
            && std::strcmp(f.rt.lastDialog.acceptLabel, "Overwrite") == 0,
            "second stage overwrite confirmation opened after first dialog drain");

        (void)f.rt.HostSubmit();
        Expect(f.Draw() == DMUI_RESULT_OK, "Save As overwrite submission OK");
        Expect(f.presenter.saveAsCalls == 1 && f.presenter.lastSaveAsOverwrite && f.presenter.saveCalls == 1,
            "Save As dispatched with overwriteConfirmed=true");
        (void)f.Draw();
        Expect(f.presenter.saveAsCalls == 1, "no duplicate Save As on following frame");

        f.PressButton("Save As...");
        (void)f.Draw();
        Expect(std::strcmp(f.rt.lastDialog.initialText, "EditedSky.bin") == 0,
            "TEXT_ENTRY prefilled with updated presenter filename");
        const std::size_t setBeforeCancel = f.presenter.setFileNameCalls;
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(!f.view.HasActiveDialog() && f.presenter.setFileNameCalls == setBeforeCancel
            && f.presenter.saveAsCalls == 1, "TEXT_ENTRY cancel calls neither setFileName nor saveAs");

        f.PressButton("Save As...");
        (void)f.Draw();
        (void)f.rt.HostSubmit("OverwriteCancelled.bin");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog() && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_CONFIRM,
            "overwrite stage open before overwrite cancel");
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(!f.view.HasActiveDialog() && f.presenter.saveAsCalls == 1,
            "overwrite cancel dispatches zero saves");

        f.PressButton("Save As...");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog() && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY,
            "TEXT_ENTRY open for CancelActiveDialog");
        Expect(f.view.CancelActiveDialog(f.rt.api, f.client) == DMUI_RESULT_OK
            && !f.view.HasActiveDialog() && f.presenter.saveAsCalls == 1,
            "CancelActiveDialog closes TEXT_ENTRY without saving");

        f.PressButton("Save");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog(), "Save dialog open for cancel");
        Expect(f.rt.HostCancel(), "host cancel queued");
        Expect(f.Draw() == DMUI_RESULT_OK, "cancel draw OK");
        Expect(!f.view.HasActiveDialog() && f.presenter.saveCalls == 1 && f.presenter.saveAsCalls == 1,
            "cancel closes dialog without calling Save");

        f.PressButton("Save");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog(), "dialog open for CancelActiveDialog");
        const std::size_t cancelsBefore = f.rt.cancelDialogCalls;
        Expect(f.view.CancelActiveDialog(f.rt.api, f.client) == DMUI_RESULT_OK, "CancelActiveDialog returns OK");
        Expect(f.rt.cancelDialogCalls == cancelsBefore + 1 && !f.view.HasActiveDialog()
            && f.rt.activeDialogHandle == DMUI_INVALID_DIALOG_HANDLE, "CancelActiveDialog cancels host and local handle");
        Expect(f.view.CancelActiveDialog(f.rt.api, f.client) == DMUI_RESULT_OK
            && f.rt.cancelDialogCalls == cancelsBefore + 1, "CancelActiveDialog idempotent when inactive");

        f.PressButton("Save");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog(), "dialog open for BUSY cancel test");
        (void)f.rt.HostSubmit();
        Expect(f.view.CancelActiveDialog(f.rt.api, f.client) == DMUI_RESULT_OK,
            "CancelActiveDialog resolves unresolved submission rejected before cancel on BUSY");
        Expect(!f.view.HasActiveDialog() && f.rt.activeDialogHandle == DMUI_INVALID_DIALOG_HANDLE
            && f.presenter.saveCalls == 1 && f.rt.lastResolveAccepted == 0u
            && f.rt.resolveMismatchCount == 0, "BUSY cancel rejected submission without dispatching Save");

        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.BracketsBalanced(), "post-cancel frames balanced");
    }

    void CaseDeleteUnlockLockRevertConfirmations()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.FileName = L"TargetFile.bin";
        s.SelectedPath = std::filesystem::path(L"C:\\User\\TargetFile.bin");
        s.CanDeleteSelected = true;
        s.HasActiveCatalog = true;
        s.ActiveMetadata.DisplayName = "My Protected Sky";

        f.PressButton("Delete Catalog");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog() && f.presenter.deleteSelectedCalls == 0, "Delete opens dialog without deleting");
        Expect(std::strcmp(f.rt.lastDialog.title, "Delete Catalog") == 0, "Delete dialog title");
        Expect(std::strstr(f.rt.lastDialog.body, "TargetFile.bin") != nullptr
            && std::strstr(f.rt.lastDialog.body, "{name}") == nullptr, "Delete body substitutes filename for name");
        (void)f.rt.HostSubmit();
        (void)f.Draw();
        Expect(f.presenter.deleteSelectedCalls == 1 && f.presenter.lastDeleteConfirmed, "Delete confirmed forwards true");

        f.PressButton("Delete Catalog");
        (void)f.Draw();
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(f.presenter.deleteSelectedCalls == 1, "Delete cancel does not delete");

        f.rt.toggleCheckbox = true;
        (void)f.Draw();
        Expect(f.presenter.unlockCalls == 0 && f.view.HasActiveDialog(), "unlock checkbox opens confirm dialog only");
        Expect(std::strcmp(f.rt.lastDialog.title, "Unlock for Editing") == 0, "unlock dialog title");
        Expect(std::strcmp(f.rt.lastDialog.body,
            "Unlock My Protected Sky for editing? Changes affect the saved catalog only when you save.") == 0,
            "unlock body substitutes active catalog display name");
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(f.presenter.unlockCalls == 0, "unlock cancel leaves locked");

        f.rt.toggleCheckbox = true;
        (void)f.Draw();
        (void)f.rt.HostSubmit();
        (void)f.Draw();
        Expect(f.presenter.unlockCalls == 1 && f.presenter.lockCalls == 0, "unlock submitted calls Unlock once");

        s.ProtectionUnlocked = true;
        f.rt.toggleCheckbox = true;
        Expect(f.Draw() == DMUI_RESULT_OK, "lock toggle draw OK");
        Expect(f.presenter.lockCalls == 1 && f.presenter.unlockCalls == 1 && !f.view.HasActiveDialog(),
            "unchecking protection calls Lock immediately without dialog");

        s.CanRevert = false;
        const std::size_t requestsBeforeDisabledRevert = f.rt.requestDialogCalls;
        f.PressButton("Revert to Previous Catalog");
        f.rt.pressEvenIfDisabled = true;
        (void)f.Draw();
        f.rt.pressEvenIfDisabled = false;
        Expect(f.rt.requestDialogCalls == requestsBeforeDisabledRevert && f.presenter.revertCalls == 0,
            "disabled Revert cannot open dialog");

        s.CanRevert = true;
        f.PressButton("Revert to Previous Catalog");
        (void)f.Draw();
        Expect(f.view.HasActiveDialog() && std::strcmp(f.rt.lastDialog.body,
            "Discard this preview and restore the previous catalog?") == 0, "revert confirmation dialog body");
        (void)f.rt.HostSubmit();
        (void)f.Draw();
        Expect(f.presenter.revertCalls == 1 && f.presenter.lastRevertConfirmed, "revert confirmed forwards true");

        f.PressButton("Revert to Previous Catalog");
        (void)f.Draw();
        (void)f.rt.HostCancel();
        (void)f.Draw();
        Expect(f.presenter.revertCalls == 1 && !f.view.HasActiveDialog(), "revert cancel dispatches nothing");
        Expect(f.rt.BracketsBalanced(), "brackets balanced after all confirmation flows");
    }

    void CaseBusyErrorAndMissingDialogSlots()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.Busy = true;
        s.SelectedPath = std::filesystem::path(L"C:\\User\\A.bin");
        s.CanDeleteSelected = true;
        s.CanRevert = true;
        s.StatusKey = "status.loadingCatalog";
        s.StatusMessage = "Loading catalog...";

        Expect(f.Draw() == DMUI_RESULT_OK, "busy draw OK");
        const char* disabledButtons[] = { "Save", "Save As...", "Delete Catalog", "Revert to Previous Catalog" };
        for (const char* label : disabledButtons)
        {
            const ButtonRecord* b = f.rt.FindButton(label);
            Expect(b != nullptr && b->disabled, std::string("busy disables button ") + label);
        }
        Expect(f.rt.checkboxCount == 1 && f.rt.checkboxes[0].disabled, "busy disables protection checkbox");
        Expect(f.rt.inputCount == 0, "busy draw has no standalone filename input");
        Expect(f.rt.HasText("Loading catalog..."), "busy status text drawn");

        f.rt.pressEvenIfDisabled = true;
        f.PressButton("Save");
        f.Draw();
        f.PressButton("Save As...");
        f.Draw();
        f.PressButton("Delete Catalog");
        f.Draw();
        f.PressButton("Revert to Previous Catalog");
        f.Draw();
        f.rt.toggleCheckbox = true;
        f.rt.pressEvenIfDisabled = true;
        f.Draw();
        f.rt.pressEvenIfDisabled = false;
        Expect(f.presenter.saveCalls == 0 && f.presenter.saveAsCalls == 0
            && f.presenter.deleteSelectedCalls == 0 && f.presenter.revertCalls == 0
            && f.presenter.unlockCalls == 0 && f.presenter.lockCalls == 0
            && f.rt.requestDialogCalls == 0, "forced presses during busy dispatch nothing");

        s.Busy = false;
        s.LastError = Error{ErrorCode::WriteFailed, "Disk write failed detail"};
        s.StatusMessage = "Save failed";
        s.StatusRevision = 2;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.HasText("Disk write failed detail"), "error message drawn");

        s.StatusMessage = "Disk write failed detail";
        s.StatusRevision = 3;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.CountText("Disk write failed detail") == 1,
            "duplicate status/error text deduplicated");

        s.LastError.reset();
        s.StatusMessage.clear();
        s.StatusKey = "status.ready";
        f.PressButton("Save");
        f.rt.api.requestDialog = nullptr;
        (void)f.Draw();
        f.rt.api.requestDialog = &FakeRequestDialog;
        f.PressButton("Save");
        f.rt.api.resolveDialogSubmission = nullptr;
        (void)f.Draw();
        f.rt.api.resolveDialogSubmission = &FakeResolveDialogSubmission;
        f.PressButton("Save");
        f.rt.api.cancelDialog = nullptr;
        (void)f.Draw();
        f.rt.api.cancelDialog = &FakeCancelDialog;
        f.PressButton("Save");
        f.rt.api.pollDialogEvent = nullptr;
        (void)f.Draw();
        f.rt.api.pollDialogEvent = &FakePollDialogEvent;
        Expect(!f.view.HasActiveDialog() && f.presenter.saveCalls == 0, "missing dialog slots never bypass confirmation");

        f.presenter.snapshot.BrowserEntries.resize(1);
        f.presenter.snapshot.BrowserEntries[0].Path = std::filesystem::path(L"C:\\User\\A.bin");
        f.presenter.snapshot.BrowserEntries[0].Metadata.DisplayName = "A";
        f.PressEntry("A##catalogEntry");
        (void)f.Draw();
        Expect(f.presenter.loadSelectedCalls == 1, "dropdown immediate load still works without dialog slots");
        Expect(f.rt.BracketsBalanced(), "brackets balanced in busy/error cases");
    }

    void CaseLocalizationAndStatusCaching()
    {
        ViewFixture f;
        f.rt.api.resolveText = &FakeResolveText;
        f.presenter.snapshot.StatusKey = "status.ready";
        f.presenter.snapshot.StatusRevision = 1;

        DMUI_Result r1 = f.view.Draw(f.rt.api, 1u, f.client);
        Expect(r1 == DMUI_RESULT_OK && f.rt.resolveTextCalls == 0 && f.view.AreStringsResolved(),
            "abiMinor 1 skips resolveText and uses English");
        Expect(f.rt.FindButton("Save") != nullptr, "English fallback Save label at minor 1");

        f.rt.api.resolveText = nullptr;
        f.view.RefreshStrings(&f.rt.api, 2u);
        Expect(f.rt.resolveTextCalls == 0 && f.view.AreStringsResolved(), "null resolveText falls back to English");
        f.rt.api.resolveText = &FakeResolveText;

        f.view.RefreshStrings(&f.rt.api, 2u);
        f.rt.AddTranslation("$catalog.save", "LocalizedSaveTag");
        f.rt.resolveTextNotReady = true;
        f.view.RefreshStrings(&f.rt.api, 2u);
        Expect(!f.view.AreStringsResolved(), "HOST_NOT_READY leaves strings unresolved for retry");
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.FindButton("Save") != nullptr, "English fallback drawn while host not ready");

        f.rt.resolveTextNotReady = false;
        f.rt.resolveTooSmallKey[0] = '$';
        CopyText(f.rt.resolveTooSmallKey, sizeof(f.rt.resolveTooSmallKey), "$catalog.delete");
        Expect(f.Draw() == DMUI_RESULT_OK && f.view.AreStringsResolved(), "strings resolve once host ready");
        Expect(f.rt.FindButton("LocalizedSaveTag") != nullptr, "host translated label cached");
        Expect(f.rt.FindButton("Delete Catalog") != nullptr, "BUFFER_TOO_SMALL falls back to English");
        Expect(f.rt.FindButton("Save As...") != nullptr, "Save As label falls back to English");

        const std::size_t callsAfterResolve = f.rt.resolveTextCalls;
        f.presenter.snapshot.StatusRevision = 10;
        f.presenter.snapshot.StatusKey = "status.savingCatalog";
        (void)f.Draw();
        const std::size_t callsAfterStatusChange = f.rt.resolveTextCalls;
        Expect(callsAfterStatusChange > callsAfterResolve, "status revision change refreshes cached status text");
        Expect(f.rt.HasText("Saving catalog..."), "updated status text drawn");
        for (int i = 0; i < 20; ++i) (void)f.Draw();
        Expect(f.rt.resolveTextCalls == callsAfterStatusChange, "steady-state draws call resolveText zero times");
        Expect(f.rt.BracketsBalanced(), "brackets balanced in localization case");
    }

    void CaseBracketEdgeCasesAndMissingSlots()
    {
        ViewFixture f;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.fieldCount == 2 && f.rt.inputCount == 0,
            "active and dropdown fields drawn by default without standalone filename input");
        CopyText(f.rt.hideFieldId, sizeof(f.rt.hideFieldId), DmuiCatalogView::kFieldCatalogList);
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.fieldCount == 2 && !f.rt.fields[1].visible
            && f.rt.selectableCount == 0 && f.rt.BracketsBalanced(),
            "hidden dropdown field stays balanced and draws no items");

        f.rt.hideFieldId[0] = '\0';
        f.rt.beginFieldResult = DMUI_RESULT_INVALID_ARGUMENT;
        Expect(f.Draw() == DMUI_RESULT_INVALID_ARGUMENT, "beginField failure returned via firstError");
        Expect(f.rt.BracketsBalanced(), "failed beginField not closed");

        f.rt.beginFieldResult = DMUI_RESULT_OK;
        f.rt.beginDisabledResult = DMUI_RESULT_INVALID_ARGUMENT;
        Expect(f.Draw() == DMUI_RESULT_INVALID_ARGUMENT, "beginDisabled failure returned via firstError");
        Expect(f.rt.BracketsBalanced(), "failed beginDisabled not closed");

        f.rt.beginDisabledResult = DMUI_RESULT_OK;
        f.rt.api.beginField = nullptr;
        f.rt.api.endField = nullptr;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.inputCount == 0 && f.rt.buttonCount == 4 && f.rt.BracketsBalanced(),
            "null beginField/endField slots handled safely");

        f.rt.api.beginField = &FakeBeginField;
        f.rt.api.endField = &FakeEndField;
        f.rt.ui.beginCombo = nullptr;
        f.rt.ui.endCombo = nullptr;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.selectableCount == 0 && f.rt.BracketsBalanced(),
            "missing combo slots safe and balanced");
        f.rt.ui.beginCombo = &FakeBeginCombo;
        f.rt.ui.endCombo = &FakeEndCombo;
        f.rt.ui.button = nullptr;
        Expect(f.Draw() == DMUI_RESULT_OK, "null button slot safe");
        f.rt.ui.button = &FakeButton;
        f.rt.ui.inputText = nullptr;
        f.rt.ui.checkbox = nullptr;
        f.rt.ui.selectable = nullptr;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.BracketsBalanced(), "missing widget slots still balance brackets");

        f.rt.ui.inputText = &FakeInputText;
        f.rt.ui.beginDisabled = nullptr;
        f.rt.ui.endDisabled = nullptr;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.buttonCount == 4 && f.rt.BracketsBalanced(),
            "null beginDisabled/endDisabled slots safe");
    }

    void CaseCallbackExceptionContainment()
    {
        ViewFixture f;
        f.presenter.snapshot.FileName = L"Keep.bin";
        f.PressButton("Save As...");
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        Expect(f.view.HasActiveDialog() && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY,
            "TEXT_ENTRY open before SetFileName throw test");
        f.presenter.throwOnSetFileName = true;
        (void)f.rt.HostSubmit("Trigger.bin");
        f.rt.ResetFrameRecords();
        Expect(f.view.Draw(f.rt.api, 2u, f.client) == DMUI_RESULT_CALLBACK_FAILED,
            "SetFileName throw contained as CALLBACK_FAILED");
        Expect(f.rt.BracketsBalanced() && f.view.HasActiveDialog()
            && f.rt.lastResolveAccepted == 0u && f.presenter.saveAsCalls == 0,
            "SetFileName throw rejects submission cleanly and saves nothing");
        f.presenter.throwOnSetFileName = false;
        (void)f.rt.HostCancel();
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        Expect(!f.view.HasActiveDialog(), "dialog closed after SetFileName throw recovery");
        f.presenter.throwOnSelectEntry = true;
        f.presenter.snapshot.BrowserEntries.resize(1);
        f.presenter.snapshot.BrowserEntries[0].Path = std::filesystem::path(L"C:\\U\\E.bin");
        f.PressEntry("##catalogEntry0");
        Expect(f.Draw() == DMUI_RESULT_CALLBACK_FAILED && f.rt.BracketsBalanced(), "SelectEntry throw contained");

        f.presenter.throwOnSave = true;
        f.PressButton("Save");
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        Expect(f.view.HasActiveDialog(), "Save dialog opened before throw test");
        (void)f.rt.HostSubmit();
        f.rt.ResetFrameRecords();
        const std::size_t resolvesBefore = f.rt.resolveDialogSubmissionCalls;
        Expect(f.view.Draw(f.rt.api, 2u, f.client) == DMUI_RESULT_CALLBACK_FAILED, "confirmed action throw contained");
        Expect(f.rt.resolveDialogSubmissionCalls == resolvesBefore + 1 && !f.view.HasActiveDialog() && f.rt.BracketsBalanced(),
            "throwing action still resolves submission and closes dialog");
    }

    void CaseBridgeIntegrationAndThunk()
    {
        ViewFixture f;
        f.presenter.snapshot.FileName = L"BridgeSky.bin";
        DmuiHostBridge readyBridge(DmuiDiscoveryHooks{&FakeBridgeGetModuleHandleW, &FakeBridgeGetProcAddress});
        DmuiCatalogView view(MakeActionTable(f.presenter), &readyBridge);

        Expect(RegisterAndReadyBridge(readyBridge, view, f.rt), "bridge registers and reaches ready state");
        Expect(readyBridge.GetAbiMinor() == 2u && readyBridge.GetClientHandle() == f.rt.hostClientHandle,
            "bridge negotiated minor 2 and client handle");
        Expect(std::strcmp(f.rt.hostPageDesc.id, "catalogs") == 0
            && std::strcmp(f.rt.hostPageDesc.displayName, "$page.catalogs") == 0
            && f.rt.hostPageDesc.sortKey == 1
            && f.rt.hostPageDesc.categoryId == nullptr
            && f.rt.hostPageDesc.kind == DMUI_PAGE_KIND_SETTINGS, "host registered uncategorized page descriptor fields");

        f.rt.ResetFrameRecords();
        Expect(view.DrawFromBridge() == DMUI_RESULT_OK && f.rt.buttonCount == 4, "DrawFromBridge draws via bridge api");
        Expect(f.rt.lastUiClient == f.rt.hostClientHandle, "controls drawn with bridge client handle");

        f.rt.ResetFrameRecords();
        Expect(f.rt.hostPageDesc.draw != nullptr
            && f.rt.hostPageDesc.draw(f.rt.hostPageDesc.userData) == DMUI_RESULT_OK
            && f.rt.buttonCount == 4, "host page callback invokes PageDrawThunk successfully");

        f.presenter.throwOnSelectEntry = true;
        f.presenter.snapshot.BrowserEntries.resize(1);
        f.presenter.snapshot.BrowserEntries[0].Path = std::filesystem::path(L"C:\\B\\T.bin");
        f.PressEntry("T.bin");
        f.rt.ResetFrameRecords();
        Expect(f.rt.hostPageDesc.draw(f.rt.hostPageDesc.userData) == DMUI_RESULT_CALLBACK_FAILED
            && f.rt.BracketsBalanced(), "PageDrawThunk returns CALLBACK_FAILED on contained callback throw");
        f.presenter.throwOnSelectEntry = false;

        readyBridge.Shutdown();
        f.rt.ResetFrameRecords();
        Expect(!readyBridge.IsReady() && view.DrawFromBridge() == DMUI_RESULT_OK && f.rt.buttonCount == 0,
            "after bridge shutdown DrawFromBridge disables page cleanly");

        FakeUiRuntime minorRt{};
        minorRt.SetupSlots();
        minorRt.maxAbiMinor = 1u;
        g_rt = &minorRt;
        DmuiHostBridge minorBridge(DmuiDiscoveryHooks{&FakeBridgeGetModuleHandleW, &FakeBridgeGetProcAddress});
        FakePresenterState minorState{};
        DmuiCatalogView minorView(MakeActionTable(minorState), &minorBridge);
        Expect(RegisterAndReadyBridge(minorBridge, minorView, minorRt) && minorBridge.GetAbiMinor() == 1u,
            "bridge negotiates ABI minor 1 when host max is 1");
        minorRt.ResetFrameRecords();
        Expect(minorView.DrawFromBridge() == DMUI_RESULT_OK && minorRt.resolveTextCalls == 0
            && minorRt.FindButton("Save") != nullptr, "negotiated minor 1 draw skips resolveText");
        minorBridge.Shutdown();
        g_rt = nullptr;
    }

    void CaseZeroSteadyStateAllocations()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        s.BrowserEntries.resize(4);
        for (std::size_t i = 0; i < 4; ++i)
        {
            s.BrowserEntries[i].Path = std::filesystem::path(L"C:\\Long\\Directory\\Path\\CatalogFileNumber" + std::to_wstring(i) + L".bin");
            s.BrowserEntries[i].Metadata.DisplayName = "A Catalog Display Name " + std::to_string(i);
            s.BrowserEntries[i].Metadata.ReadOnly = (i % 2u) == 0u;
        }
        s.SelectedPath = s.BrowserEntries[1].Path;
        s.CanDeleteSelected = true;
        s.UserCatalogRoot = std::filesystem::path(L"C:\\Long\\Directory\\Path");
        s.HasActiveCatalog = true;
        s.ActiveMetadata.DisplayName = "Active Catalog Display Name";
        s.FileName = L"MySteadyStateCatalogName.bin";
        s.CanRevert = true;
        s.StatusKey = "status.catalogLoaded";
        s.StatusMessage = "Loaded catalog with detail status message";
        s.LastError = Error{ErrorCode::ReadOnlyRoot, "Read-only warning detail"};

        for (int i = 0; i < 5; ++i) (void)f.Draw();

        f.rt.ResetFrameRecords();
        g_newCalls = 0;
        g_countNew = true;
        std::size_t nonOk = 0;
        for (int i = 0; i < 500; ++i)
        {
            f.rt.ResetFrameRecords();
            if (f.view.Draw(f.rt.api, 2u, f.client) != DMUI_RESULT_OK) ++nonOk;
        }
        g_countNew = false;
        Expect(nonOk == 0u, "500 steady-state Draw calls return OK");
        Expect(g_newCalls == 0u, "zero heap allocations in 500 steady-state Draw calls");
        Expect(f.rt.buttonCount == 4 && f.rt.selectableCount == 4 && f.rt.BracketsBalanced(),
            "steady-state draw still emits full control inventory");

        f.PressButton("Save");
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        for (int i = 0; i < 3; ++i) (void)f.view.Draw(f.rt.api, 2u, f.client);

        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 200; ++i)
        {
            f.rt.ResetFrameRecords();
            if (f.view.Draw(f.rt.api, 2u, f.client) != DMUI_RESULT_OK) ++nonOk;
        }
        g_countNew = false;
        Expect(g_newCalls == 0u && f.view.HasActiveDialog(), "zero heap allocations while polling pending dialog");

        if (f.view.HasActiveDialog())
        {
            (void)f.rt.HostCancel();
            (void)f.view.Draw(f.rt.api, 2u, f.client);
        }

        f.PressButton("Save As...");
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        for (int i = 0; i < 3; ++i) (void)f.view.Draw(f.rt.api, 2u, f.client);
        const std::size_t dialogsBeforeTextPoll = f.rt.requestDialogCalls;

        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 200; ++i)
        {
            f.rt.ResetFrameRecords();
            if (f.view.Draw(f.rt.api, 2u, f.client) != DMUI_RESULT_OK) ++nonOk;
        }
        g_countNew = false;
        Expect(g_newCalls == 0u && f.view.HasActiveDialog() && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY
            && f.rt.requestDialogCalls == dialogsBeforeTextPoll,
            "zero heap allocations while polling pending TEXT_ENTRY dialog");

        (void)f.rt.HostSubmit("AllocTestSky.bin");
        (void)f.view.Draw(f.rt.api, 2u, f.client);
        Expect(f.view.HasActiveDialog() && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_CONFIRM,
            "TEXT_ENTRY valid submit transitions to overwrite stage for allocation check");
        for (int i = 0; i < 3; ++i) (void)f.view.Draw(f.rt.api, 2u, f.client);

        g_newCalls = 0;
        g_countNew = true;
        for (int i = 0; i < 200; ++i)
        {
            f.rt.ResetFrameRecords();
            if (f.view.Draw(f.rt.api, 2u, f.client) != DMUI_RESULT_OK) ++nonOk;
        }
        g_countNew = false;
        Expect(g_newCalls == 0u && f.view.HasActiveDialog() && f.presenter.saveAsCalls == 0,
            "zero heap allocations while polling pending Save As overwrite stage");

        if (f.view.HasActiveDialog())
        {
            (void)f.rt.HostCancel();
            (void)f.view.Draw(f.rt.api, 2u, f.client);
        }
    }

    void CaseSaveAsInvalidAndDocumentsTarget()
    {
        ViewFixture f;
        auto& s = f.presenter.snapshot;
        const std::filesystem::path gamePath = std::filesystem::path(L"C:\\Game\\Data\\StarrySkies\\Catalogs");
        s.FileName = L"Original.bin";
        s.SelectedPath = gamePath / L"Original.bin";

        f.PressButton("Save As...");
        Expect(f.Draw() == DMUI_RESULT_OK, "Save As on selected game catalog opens TEXT_ENTRY OK");
        Expect(f.rt.requestTextEntryCalls == 1 && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY
            && std::strcmp(f.rt.lastDialog.initialText, "Original.bin") == 0,
            "TEXT_ENTRY prefilled with current filename");

        (void)f.rt.HostSubmit("bad/name.bin");
        Expect(f.Draw() == DMUI_RESULT_OK, "invalid filename submit returns OK page result");
        Expect(f.presenter.setFileNameCalls == 1 && f.presenter.lastFileName == L"bad/name.bin",
            "invalid candidate validated through presenter setFileName");
        Expect(f.rt.lastResolveAccepted == 0u && f.rt.lastResolveSubmissionId == f.rt.lastSubmittedSubmissionId
            && std::strcmp(f.rt.lastResolveError, "Choose a .bin file.") == 0 && f.rt.resolveMismatchCount == 0,
            "invalid candidate rejected with localized .bin feedback");
        Expect(f.view.HasActiveDialog() && f.rt.requestDialogCalls == 1 && f.presenter.saveAsCalls == 0,
            "invalid filename keeps TEXT_ENTRY open without overwrite or save");

        (void)f.Draw();
        Expect(f.presenter.setFileNameCalls == 1 && f.view.HasActiveDialog() && f.rt.BracketsBalanced(),
            "pending rejected TEXT_ENTRY polls cleanly without revalidation");

        (void)f.rt.HostSubmit("");
        Expect(f.Draw() == DMUI_RESULT_OK && f.presenter.setFileNameCalls == 2
            && f.rt.lastResolveAccepted == 0u
            && std::strcmp(f.rt.lastResolveError, "Enter a file name.") == 0
            && f.view.HasActiveDialog() && f.presenter.saveAsCalls == 0,
            "empty filename rejected with required-name feedback without saving");

        (void)f.rt.HostSubmit("wrong.txt");
        Expect(f.Draw() == DMUI_RESULT_OK && f.presenter.setFileNameCalls == 3
            && f.rt.lastResolveAccepted == 0u
            && std::strcmp(f.rt.lastResolveError, "Choose a .bin file.") == 0
            && f.view.HasActiveDialog() && f.presenter.saveAsCalls == 0,
            "non-.bin filename rejected with extension feedback without saving");

        (void)f.rt.HostSubmit("GameBrowsedName.bin");
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.lastResolveAccepted == 1u
            && f.rt.lastDialog.kind == DMUI_DIALOG_KIND_CONFIRM && f.view.HasActiveDialog()
            && f.presenter.saveAsCalls == 0,
            "valid retry after rejection transitions to overwrite confirmation");
        Expect(s.SelectedPath == gamePath / L"Original.bin",
            "Save As flow does not retarget selected source path");

        (void)f.rt.HostSubmit();
        Expect(f.Draw() == DMUI_RESULT_OK && f.presenter.saveAsCalls == 1
            && f.presenter.lastSaveAsOverwrite && !f.view.HasActiveDialog()
            && s.SelectedPath == gamePath / L"Original.bin",
            "overwrite confirm invokes saveAs(true) once without changing source path");

        CatalogViewActionTable noSetName = MakeActionTable(f.presenter);
        noSetName.setFileName = nullptr;
        DmuiCatalogView noSetView(noSetName, nullptr);
        const std::size_t requestsBefore = f.rt.requestDialogCalls;
        f.rt.ResetFrameRecords();
        CopyText(f.rt.pressButtonLabel, sizeof(f.rt.pressButtonLabel), "Save As...");
        Expect(noSetView.Draw(f.rt.api, 2u, f.client) == DMUI_RESULT_OK
            && !noSetView.HasActiveDialog() && f.rt.requestDialogCalls == requestsBefore,
            "null setFileName action prevents TEXT_ENTRY dialog open");
    }

    void CaseConcreteStatusPathShownOnce()
    {
        ViewFixture f;
        f.rt.AddTranslation("$status.catalogSaved", "Catalog saved to {path}.");
        const char* concrete = "Catalog saved to C:/Users/Matt/Documents/My Games/Fallout4/F4SE/StarrySkies/Catalogs/MyStarfield.bin.";
        f.presenter.snapshot.StatusKey = "status.catalogSaved";
        f.presenter.snapshot.StatusMessage = concrete;
        f.presenter.snapshot.StatusRevision = 5;

        Expect(f.Draw() == DMUI_RESULT_OK, "concrete save status draw OK");
        Expect(f.rt.CountText(concrete) == 1, "concrete status message drawn exactly once");
        bool templateDrawn = false;
        for (std::size_t i = 0; i < f.rt.textCount; ++i)
        {
            if (std::strstr(f.rt.texts[i], "{path}") != nullptr) templateDrawn = true;
        }
        Expect(!templateDrawn, "literal {path} translation template never drawn alongside concrete path");

        const std::size_t resolveBefore = f.rt.resolveTextCalls;
        f.presenter.snapshot.StatusMessage = "Catalog saved to D:/Other/MyStarfield.bin.";
        f.presenter.snapshot.StatusRevision = 6;
        Expect(f.Draw() == DMUI_RESULT_OK
            && f.rt.CountText("Catalog saved to D:/Other/MyStarfield.bin.") == 1
            && f.rt.resolveTextCalls == resolveBefore,
            "concrete status revision update skips translation lookup and draws once");

        f.presenter.snapshot.StatusMessage.clear();
        f.presenter.snapshot.StatusKey = "status.savingCatalog";
        f.presenter.snapshot.StatusRevision = 7;
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.CountText("Saving catalog...") == 1,
            "empty StatusMessage still resolves and draws StatusKey translation once");

        f.presenter.snapshot.StatusKey = "status.catalogSaved";
        f.presenter.snapshot.StatusMessage = concrete;
        f.presenter.snapshot.StatusRevision = 8;
        f.presenter.snapshot.LastError = Error{ErrorCode::WriteFailed, concrete};
        Expect(f.Draw() == DMUI_RESULT_OK && f.rt.CountText(concrete) == 1,
            "matching LastError is deduplicated against concrete status message");
        Expect(f.rt.BracketsBalanced(), "brackets balanced in concrete status case");
    }

    struct RealClock final : IClock
    {
        double NowMilliseconds() const override { return 1000.0; }
    };

    struct RealSettingsRepo final : ISettingsRepository
    {
        Result<SettingsSnapshot> Load(const std::filesystem::path&) const override
        {
            return Result<SettingsSnapshot>::Success(SettingsSnapshot{});
        }
        Result<SaveReceipt> Save(const std::filesystem::path&, const SettingsSnapshot&) const override
        {
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }
        Result<BackupReceipt> Backup(const std::filesystem::path&) const override
        {
            return Result<BackupReceipt>::Success(BackupReceipt{});
        }
    };

    struct RealExecStub final : IGenerationExecutor
    {
        Result<Unit> Start(GenerationJobId, const GenerationRecipe&, GenerationCompletionCallback) override
        {
            return Result<Unit>::Success(Unit{});
        }
        void Cancel(GenerationJobId) noexcept override {}
        void Shutdown() noexcept override {}
    };

    struct RealCatalogRepoStub final : ICatalogRepository
    {
        Result<Catalog> Load(const std::filesystem::path&) const override
        {
            return Result<Catalog>::Failure(Error{ErrorCode::NotFound, "stub"});
        }
        Result<SaveReceipt> Save(const std::filesystem::path&, const Catalog&, bool) const override
        {
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }
        Result<CatalogSummaryList> Enumerate(const std::filesystem::path&) const override
        {
            return Result<CatalogSummaryList>::Success(CatalogSummaryList{});
        }
        Result<Unit> Delete(const std::filesystem::path&) override
        {
            return Result<Unit>::Success(Unit{});
        }
    };

    struct RealFsStub final : IFileSystem
    {
        bool Exists(const std::filesystem::path&) const override { return false; }
        bool IsDirectory(const std::filesystem::path&) const override { return false; }
        Result<Unit> CreateDirectories(const std::filesystem::path&) override { return Result<Unit>::Success(Unit{}); }
        Result<FileLocation> Canonical(const std::filesystem::path& p) const override
        {
            FileLocation loc{};
            loc.Path = p;
            loc.Root = FileRootKind::UserCatalog;
            return Result<FileLocation>::Success(loc);
        }
        Result<Unit> DeleteFile(const std::filesystem::path&) override { return Result<Unit>::Success(Unit{}); }
    };

    struct RealRecipeRepoStub final : IRecipeRepository
    {
        Result<GenerationRecipe> Load(const std::filesystem::path&) const override
        {
            return Result<GenerationRecipe>::Failure(Error{ErrorCode::NotFound, "stub"});
        }
        Result<SaveReceipt> Save(const std::filesystem::path&, const GenerationRecipe&, bool) const override
        {
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }
    };

    struct RealPreviewStub final : IUiPreview
    {
        Result<Unit> ShowPreview(const Catalog&) override { return Result<Unit>::Success(Unit{}); }
        Result<Unit> RevertPreview(const Catalog&) override { return Result<Unit>::Success(Unit{}); }
        Unit ShowProgress(std::optional<double>) noexcept override { return Unit{}; }
    };

    void CaseRealPresenterBindingCtorForwards()
    {
        FakeUiRuntime rt{};
        rt.SetupSlots();
        g_rt = &rt;

        RealClock clock;
        RealSettingsRepo settingsRepo;
        SettingsService settings(settingsRepo, clock);
        (void)settings.Load("settings.json");
        RealExecStub executor;
        GenerationJobQueue queue(executor);
        RealCatalogRepoStub catalogRepo;
        RealFsStub fileSystem;
        RealRecipeRepoStub recipeRepo;
        RealPreviewStub preview;
        const std::filesystem::path userRoot = std::filesystem::path(L"C:\\Stub\\UserCatalogs");
        const std::filesystem::path gameRoot = std::filesystem::path(L"C:\\Stub\\GameCatalogs");
        std::vector<ApprovedRoot> roots{ApprovedRoot{userRoot, FileRootKind::UserCatalog, false}};
        CatalogSaver catalogSaver(catalogRepo, fileSystem, roots);

        {
            GeneratorPresenter generator(settings, queue, catalogRepo, catalogSaver, recipeRepo,
                fileSystem, preview, userRoot, gameRoot, nullptr);
            CatalogBrowserPresenter browser(generator);
            DmuiHostBridge bridge;
            DmuiCatalogView view(browser, bridge);
            const DMUI_ClientHandle client = 0x1234;

            rt.ResetFrameRecords();
            Expect(view.Draw(rt.api, 2u, client) == DMUI_RESULT_OK, "real presenter initial draw OK");
            Expect(rt.inputCount == 0, "real presenter view has no standalone filename input");

            for (int i = 0; i < 1000 && generator.GetSnapshot().Busy; ++i)
            {
                (void)generator.Pump();
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            Expect(!generator.GetSnapshot().Busy, "initial auto-refresh enumeration settles on real presenter");

            CopyText(rt.pressButtonLabel, sizeof(rt.pressButtonLabel), "Save As...");
            rt.ResetFrameRecords();
            Expect(view.Draw(rt.api, 2u, client) == DMUI_RESULT_OK, "real presenter Save As click draw OK");
            Expect(rt.lastDialog.kind == DMUI_DIALOG_KIND_TEXT_ENTRY
                && std::strcmp(rt.lastDialog.initialText, "MyStarfield.bin") == 0,
                "real presenter default filename passed as TEXT_ENTRY initialText");

            (void)rt.HostSubmit("RealPresenterSky.bin");
            rt.ResetFrameRecords();
            Expect(view.Draw(rt.api, 2u, client) == DMUI_RESULT_OK, "real presenter filename submit draw OK");
            Expect(generator.GetSnapshot().FileName == L"RealPresenterSky.bin",
                "real presenter SetFileName forwarded through table binding");
            Expect(view.HasActiveDialog() && rt.lastDialog.kind == DMUI_DIALOG_KIND_CONFIRM,
                "real presenter valid submit opens overwrite confirmation");
            (void)rt.HostCancel();
            rt.ResetFrameRecords();
            Expect(view.Draw(rt.api, 2u, client) == DMUI_RESULT_OK && !view.HasActiveDialog(),
                "real presenter overwrite cancel closes dialog");

            rt.ResetFrameRecords();
            Expect(view.Draw(rt.api, 2u, client) == DMUI_RESULT_OK
                && rt.FindButton("User Catalogs") == nullptr
                && rt.FindButton("Game Catalogs") == nullptr
                && rt.FindButton("Open Folder") == nullptr
                && rt.FindButton("Refresh") == nullptr
                && rt.FindButton("Load") == nullptr
                && rt.comboCount == 1,
                "real presenter view draws only catalog dropdown plus file actions, no folder controls");

            generator.Shutdown();
            Expect(generator.IsShutdown(), "real generator presenter shuts down cleanly");
        }

        g_rt = nullptr;
    }
}

int main()
{
    RunCase("page_registration_and_missing_host", &CasePageRegistrationAndMissingHost);
    RunCase("control_inventory_and_entries", &CaseControlInventoryAndEntries);
    RunCase("duplicate_names_disambiguated", &CaseDuplicateNamesDisambiguated);
    RunCase("dropdown_loads_on_selection_and_auto_refresh", &CaseDropdownLoadsOnSelectionAndAutoRefresh);
    RunCase("selection_gating_and_filename_editing", &CaseSelectionGatingAndFilenameEditing);
    RunCase("overwrite_save_saveas_and_cancel", &CaseOverwriteSaveSaveAsAndCancel);
    RunCase("delete_unlock_lock_revert_confirmations", &CaseDeleteUnlockLockRevertConfirmations);
    RunCase("busy_error_and_missing_dialog_slots", &CaseBusyErrorAndMissingDialogSlots);
    RunCase("localization_and_status_caching", &CaseLocalizationAndStatusCaching);
    RunCase("bracket_edge_cases_and_missing_slots", &CaseBracketEdgeCasesAndMissingSlots);
    RunCase("callback_exception_containment", &CaseCallbackExceptionContainment);
    RunCase("bridge_integration_and_thunk", &CaseBridgeIntegrationAndThunk);
    RunCase("zero_steady_state_allocations", &CaseZeroSteadyStateAllocations);
    RunCase("save_as_invalid_and_documents_target", &CaseSaveAsInvalidAndDocumentsTarget);
    RunCase("concrete_status_path_shown_once", &CaseConcreteStatusPathShownOnce);
    RunCase("real_presenter_binding_ctor_forwards", &CaseRealPresenterBindingCtorForwards);

    std::cout << "SUMMARY: cases " << g_casesPassed << "/" << g_casesRun
        << " checks " << (g_checks - g_failures) << "/" << g_checks
        << " failures " << g_failures << '\n';
    return g_failures == 0 ? 0 : 1;
}
