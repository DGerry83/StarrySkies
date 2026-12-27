#include "DmuiCatalogView.h"

#include <DearModdingUI/CUIAPI.h>

#include "DmuiStrings.h"

#include <cstring>
#include <cwchar>
#include <cwctype>
#include <limits>
#include <string_view>

namespace
{
    using StarrySkies::DmuiStrings::EnglishCStr;
    using StarrySkies::DmuiStrings::TranslationKeyCStr;

    constexpr const char* kLabelTextKeys[] = {
        "$catalog.section",
        "$catalog.active",
        "$catalog.none",
        "$common.userCatalogs",
        "$common.gameCatalogs",
        "$catalog.fileName",
        "$catalog.save",
        "$catalog.saveAs",
        "$catalog.saveAsTitle",
        "$catalog.delete",
        "$catalog.readOnly",
        "$catalog.readOnlyPrefix",
        "$catalog.readOnlyTip",
        "$catalog.unlock",
        "$catalog.revertPreview",
        "$catalog.unsaved",
        "$confirm.overwrite",
        "$common.overwrite",
        "$confirm.unlock",
        "$confirm.delete",
        "$confirm.revert",
        "$common.cancel",
        "$common.revert",
        "$error.fileNameRequired",
        "$error.fileExtension"
    };

    constexpr char kCatalogActiveFieldId[] = "catalog.active";
    constexpr char kCatalogDropdownWidgetId[] = "##catalogDropdown";

    void RecordResult(DMUI_Result result, DMUI_Result& firstError) noexcept
    {
        if (result != DMUI_RESULT_OK
            && result != DMUI_RESULT_BUSY
            && result != DMUI_RESULT_UNSUPPORTED_ABI
            && firstError == DMUI_RESULT_OK)
        {
            firstError = result;
        }
    }

    class FieldBracket final
    {
    public:
        FieldBracket(
            const DMUI_HostAPI& api,
            DMUI_ClientHandle client,
            const char* id,
            const char* label,
            const char* description,
            DMUI_Result& firstError) noexcept
            : api_(&api)
            , client_(client)
        {
            if (api.beginField == nullptr || api.endField == nullptr)
            {
                return;
            }
            DMUI_FieldBeginOptions options{DMUI_FIELD_LAYOUT_LABEL_VALUE};
            uint32_t visible = 0;
            const DMUI_Result result = api.beginField(client, id, label, description, &options, &visible);
            RecordResult(result, firstError);
            open_ = result == DMUI_RESULT_OK && visible != 0u;
        }

        ~FieldBracket()
        {
            if (open_)
            {
                DMUI_FieldEndOptions options{0u, 0u};
                uint32_t resetPressed = 0;
                (void)api_->endField(client_, &options, &resetPressed);
            }
        }

        FieldBracket(const FieldBracket&) = delete;
        FieldBracket& operator=(const FieldBracket&) = delete;

        bool Visible() const noexcept
        {
            return open_;
        }

    private:
        const DMUI_HostAPI* api_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };

    class DisabledBracket final
    {
    public:
        DisabledBracket(
            const DMUI_UIAPI* ui,
            DMUI_ClientHandle client,
            uint32_t disabled,
            DMUI_Result& firstError) noexcept
            : ui_(ui)
            , client_(client)
        {
            if (ui_ != nullptr && ui_->beginDisabled != nullptr && ui_->endDisabled != nullptr)
            {
                const DMUI_Result result = ui_->beginDisabled(client_, disabled);
                RecordResult(result, firstError);
                open_ = result == DMUI_RESULT_OK;
            }
        }

        ~DisabledBracket()
        {
            if (open_)
            {
                (void)ui_->endDisabled(client_);
            }
        }

        DisabledBracket(const DisabledBracket&) = delete;
        DisabledBracket& operator=(const DisabledBracket&) = delete;

    private:
        const DMUI_UIAPI* ui_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };

    class ComboBracket final
    {
    public:
        ComboBracket(
            const DMUI_UIAPI* ui,
            DMUI_ClientHandle client,
            const char* label,
            const char* preview,
            DMUI_Result& firstError) noexcept
            : ui_(ui)
            , client_(client)
        {
            if (ui_ != nullptr && ui_->beginCombo != nullptr && ui_->endCombo != nullptr)
            {
                uint32_t visible = 0;
                const DMUI_Result result =
                    ui_->beginCombo(client_, label, preview, DMUI_UI_COMBO_FLAGS_NONE, &visible);
                RecordResult(result, firstError);
                open_ = result == DMUI_RESULT_OK && visible != 0u;
            }
        }

        ~ComboBracket()
        {
            if (open_)
            {
                (void)ui_->endCombo(client_);
            }
        }

        ComboBracket(const ComboBracket&) = delete;
        ComboBracket& operator=(const ComboBracket&) = delete;

        bool Visible() const noexcept
        {
            return open_;
        }

    private:
        const DMUI_UIAPI* ui_;
        DMUI_ClientHandle client_;
        bool open_{false};
    };

    void CopyBounded(char* dst, std::size_t dstCapacity, const char* src, std::size_t srcLength) noexcept
    {
        if (dst == nullptr || dstCapacity == 0)
        {
            return;
        }
        const std::size_t count = srcLength < dstCapacity - 1 ? srcLength : dstCapacity - 1;
        if (src != nullptr && count > 0)
        {
            std::memcpy(dst, src, count);
        }
        dst[count] = '\0';
    }

    void AppendBounded(char* dst, std::size_t dstCapacity, std::size_t& pos, const char* src) noexcept
    {
        if (dst == nullptr || dstCapacity == 0 || src == nullptr)
        {
            return;
        }
        const std::size_t length = std::strlen(src);
        const std::size_t room = pos < dstCapacity - 1 ? dstCapacity - 1 - pos : 0;
        const std::size_t count = length < room ? length : room;
        if (count > 0)
        {
            std::memcpy(dst + pos, src, count);
            pos += count;
        }
        dst[pos] = '\0';
    }

    void FormatTemplateInto(
        char* dst,
        std::size_t dstCapacity,
        const char* bodyTemplate,
        const char* placeholder,
        const char* replacement) noexcept
    {
        if (dst == nullptr || dstCapacity == 0)
        {
            return;
        }
        dst[0] = '\0';
        if (bodyTemplate == nullptr)
        {
            return;
        }
        const char* marker = std::strstr(bodyTemplate, placeholder);
        if (marker == nullptr)
        {
            CopyBounded(dst, dstCapacity, bodyTemplate, std::strlen(bodyTemplate));
            return;
        }

        const std::size_t prefixLength = static_cast<std::size_t>(marker - bodyTemplate);
        const char* tail = marker + std::strlen(placeholder);
        const std::size_t tailLength = std::strlen(tail);
        const std::size_t replLength = replacement != nullptr ? std::strlen(replacement) : 0;

        std::size_t pos = 0;
        const std::size_t maxData = dstCapacity - 1;
        const std::size_t prefixCopy = prefixLength < maxData - pos ? prefixLength : maxData - pos;
        if (prefixCopy > 0)
        {
            std::memcpy(dst + pos, bodyTemplate, prefixCopy);
            pos += prefixCopy;
        }
        const std::size_t replCopy = replLength < maxData - pos ? replLength : maxData - pos;
        if (replCopy > 0 && replacement != nullptr)
        {
            std::memcpy(dst + pos, replacement, replCopy);
            pos += replCopy;
        }
        const std::size_t tailCopy = tailLength < maxData - pos ? tailLength : maxData - pos;
        if (tailCopy > 0)
        {
            std::memcpy(dst + pos, tail, tailCopy);
            pos += tailCopy;
        }
        dst[pos] = '\0';
    }

    int WideToUtf8Buffer(const wchar_t* wide, std::size_t wideLength, char* out, int outCapacity) noexcept
    {
        if (out == nullptr || outCapacity <= 1)
        {
            return 0;
        }
        out[0] = '\0';
        if (wide == nullptr || wideLength == 0 || wideLength > static_cast<std::size_t>((std::numeric_limits<int>::max)()))
        {
            return 0;
        }
        const int written = ::WideCharToMultiByte(
            CP_UTF8, 0, wide, static_cast<int>(wideLength), out, outCapacity - 1, nullptr, nullptr);
        if (written <= 0)
        {
            out[0] = '\0';
            return 0;
        }
        out[written] = '\0';
        return written;
    }

    int Utf8ToWideBuffer(const char* utf8, wchar_t* out, int outCapacity) noexcept
    {
        if (out == nullptr || outCapacity <= 1)
        {
            return 0;
        }
        out[0] = L'\0';
        if (utf8 == nullptr)
        {
            return 0;
        }
        const std::size_t rawLength = strnlen(utf8, 1024);
        if (rawLength == 0)
        {
            return 0;
        }
        const int byteLength = static_cast<int>(rawLength);
        int written = ::MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, utf8, byteLength, out, outCapacity - 1);
        if (written == 0)
        {
            written = ::MultiByteToWideChar(CP_UTF8, 0, utf8, byteLength, out, outCapacity - 1);
        }
        if (written <= 0)
        {
            out[0] = L'\0';
            return 0;
        }
        out[written] = L'\0';
        return written;
    }

    bool WideEqualsNoCase(std::wstring_view lhs, std::wstring_view rhs) noexcept
    {
        if (lhs.size() != rhs.size())
        {
            return false;
        }
        for (std::size_t i = 0; i < lhs.size(); ++i)
        {
            if (std::towlower(lhs[i]) != std::towlower(rhs[i]))
            {
                return false;
            }
        }
        return true;
    }

    bool IsPathUnderRoot(const std::wstring& path, const std::wstring& root) noexcept
    {
        if (path.empty() || root.empty())
        {
            return false;
        }
        std::wstring_view p(path.data(), path.size());
        std::wstring_view r(root.data(), root.size());
        while (!p.empty() && (p.back() == L'\\' || p.back() == L'/'))
        {
            p.remove_suffix(1);
        }
        while (!r.empty() && (r.back() == L'\\' || r.back() == L'/'))
        {
            r.remove_suffix(1);
        }
        if (p.size() <= r.size() || !WideEqualsNoCase(p.substr(0, r.size()), r))
        {
            return false;
        }
        return p[r.size()] == L'\\' || p[r.size()] == L'/';
    }

    bool IsSamePathString(const std::filesystem::path& lhs, const std::filesystem::path& rhs) noexcept
    {
        if (lhs.empty() || rhs.empty())
        {
            return false;
        }
        std::wstring_view a(lhs.native().data(), lhs.native().size());
        std::wstring_view b(rhs.native().data(), rhs.native().size());
        while (!a.empty() && (a.back() == L'\\' || a.back() == L'/'))
        {
            a.remove_suffix(1);
        }
        while (!b.empty() && (b.back() == L'\\' || b.back() == L'/'))
        {
            b.remove_suffix(1);
        }
        return WideEqualsNoCase(a, b);
    }

    bool Utf8EqualsNoCase(const char* lhs, const char* rhs) noexcept
    {
        if (lhs == nullptr || rhs == nullptr)
        {
            return false;
        }
        std::size_t i = 0;
        while (lhs[i] != '\0' && rhs[i] != '\0')
        {
            const unsigned char a = static_cast<unsigned char>(lhs[i]);
            const unsigned char b = static_cast<unsigned char>(rhs[i]);
            const unsigned char la = (a >= 'A' && a <= 'Z') ? static_cast<unsigned char>(a + 32) : a;
            const unsigned char lb = (b >= 'A' && b <= 'Z') ? static_cast<unsigned char>(b + 32) : b;
            if (la != lb)
            {
                return false;
            }
            ++i;
        }
        return lhs[i] == rhs[i];
    }

    void EntryBaseUtf8(const StarrySkies::CatalogMetadataEntry& entry, char* out, int outCapacity) noexcept
    {
        out[0] = '\0';
        if (!entry.Metadata.DisplayName.empty())
        {
            CopyBounded(out, static_cast<std::size_t>(outCapacity),
                entry.Metadata.DisplayName.data(), entry.Metadata.DisplayName.size());
            return;
        }
        const std::wstring& native = entry.Path.native();
        const std::size_t slash = native.find_last_of(L"\\/");
        const std::size_t start = slash == std::wstring::npos ? 0 : slash + 1;
        (void)WideToUtf8Buffer(native.data() + start, native.size() - start, out, outCapacity);
    }

    void DrawText(
        const DMUI_UIAPI* ui,
        DMUI_ClientHandle client,
        const char* text,
        std::size_t length,
        DMUI_Result& firstError) noexcept
    {
        if (ui == nullptr || text == nullptr || length == 0)
        {
            return;
        }
        if (ui->textWrapped != nullptr)
        {
            RecordResult(ui->textWrapped(client, text, length), firstError);
        }
        else if (ui->text != nullptr)
        {
            RecordResult(ui->text(client, text, length), firstError);
        }
    }

    bool DrawActionButton(
        const DMUI_UIAPI* ui,
        DMUI_ClientHandle client,
        const char* label,
        bool enabled,
        DMUI_Result& firstError) noexcept
    {
        if (ui == nullptr || ui->button == nullptr)
        {
            return false;
        }
        bool clicked = false;
        {
            DisabledBracket disabled(ui, client, enabled ? 0u : 1u, firstError);
            uint32_t pressed = 0;
            const DMUI_Result result = ui->button(client, label, DMUI_Vec2{0.0f, 0.0f}, &pressed);
            RecordResult(result, firstError);
            clicked = result == DMUI_RESULT_OK && pressed != 0u && enabled;
        }
        return clicked;
    }

    const StarrySkies::GeneratorViewSnapshot& TableGetSnapshot(void* context)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->GetSnapshot();
    }

    bool TableRefresh(void* context)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->Refresh();
    }

    bool TableSelectEntry(void* context, const std::filesystem::path& path)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->SelectEntry(path);
    }

    bool TableSetFileName(void* context, const std::wstring& fileName)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->SetFileName(fileName);
    }

    bool TableLoadSelected(void* context)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->LoadSelected();
    }

    bool TableSave(void* context, bool overwriteConfirmed)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->Save(overwriteConfirmed);
    }

    bool TableSaveAs(void* context, bool overwriteConfirmed)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->SaveAs(overwriteConfirmed);
    }

    bool TableDeleteSelected(void* context, bool confirmed)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->DeleteSelected(confirmed);
    }

    bool TableUnlock(void* context)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->Unlock();
    }

    bool TableLock(void* context)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->Lock();
    }

    bool TableRevertPreview(void* context, bool confirmed)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->RevertPreview(confirmed);
    }
}

namespace StarrySkies
{
    DmuiCatalogView::DmuiCatalogView(
        CatalogBrowserPresenter& presenter,
        const DmuiHostBridge& bridge) noexcept
        : DmuiCatalogView(CatalogViewActionTable{
            &presenter,
            &TableGetSnapshot,
            &TableRefresh,
            &TableSelectEntry,
            &TableSetFileName,
            &TableLoadSelected,
            &TableSave,
            &TableSaveAs,
            &TableDeleteSelected,
            &TableUnlock,
            &TableLock,
            &TableRevertPreview
        }, &bridge)
    {
    }

    DmuiCatalogView::DmuiCatalogView(
        const CatalogViewActionTable& actions,
        const DmuiHostBridge* bridge) noexcept
        : actions_(actions)
        , bridge_(bridge)
    {
    }

    DmuiPageRegistration DmuiCatalogView::GetPageRegistration() noexcept
    {
        DmuiPageRegistration registration{};
        registration.id = kPageId;
        registration.displayName = kPageDisplayName;
        registration.summary = nullptr;
        registration.iconName = nullptr;
        registration.draw = &DmuiCatalogView::PageDrawThunk;
        registration.userData = this;
        registration.sortKey = 1;
        registration.kind = DMUI_PAGE_KIND_SETTINGS;
        return registration;
    }

    DMUI_Result DMUI_CALL DmuiCatalogView::PageDrawThunk(void* userData) noexcept
    {
        auto* self = static_cast<DmuiCatalogView*>(userData);
        if (self == nullptr)
        {
            return DMUI_RESULT_OK;
        }
        try
        {
            return self->DrawFromBridge();
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    DMUI_Result DmuiCatalogView::DrawFromBridge() noexcept
    {
        if (bridge_ == nullptr || !bridge_->IsReady())
        {
            return DMUI_RESULT_OK;
        }
        const DMUI_HostAPI* api = bridge_->GetApi();
        const DMUI_ClientHandle client = bridge_->GetClientHandle();
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_OK;
        }
        return Draw(*api, bridge_->GetAbiMinor(), client);
    }

    DMUI_Result DmuiCatalogView::Draw(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        DMUI_ClientHandle client) noexcept
    {
        try
        {
            if (client == DMUI_INVALID_CLIENT_HANDLE || api.ui == nullptr || actions_.getSnapshot == nullptr)
            {
                return DMUI_RESULT_OK;
            }
            if (!stringsResolved_)
            {
                RefreshStrings(&api, abiMinor);
            }
            return RenderBody(api, abiMinor, client);
        }
        catch (...)
        {
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    void DmuiCatalogView::RefreshStrings(const DMUI_HostAPI* api, uint32_t abiMinor) noexcept
    {
        static_assert(
            sizeof(kLabelTextKeys) / sizeof(kLabelTextKeys[0])
                == static_cast<std::size_t>(LabelIndex::LabelCount),
            "Label key table must match LabelIndex count");

        bool hostLanguagePending = false;
        const bool canResolve = api != nullptr && abiMinor >= 2u && api->resolveText != nullptr;

        for (std::size_t index = 0; index < labelCache_.size(); ++index)
        {
            bool resolved = false;
            auto& slot = labelCache_[index];
            if (canResolve)
            {
                char buffer[kLabelCapacity]{};
                uint32_t required = 0;
                const DMUI_Result result = api->resolveText(
                    DmuiStrings::kOwner.data(),
                    kLabelTextKeys[index],
                    buffer,
                    static_cast<uint32_t>(sizeof(buffer)),
                    &required);
                if (result == DMUI_RESULT_OK && required > 1u && required <= sizeof(buffer)
                    && buffer[required - 1] == '\0')
                {
                    std::memcpy(slot.data(), buffer, required);
                    resolved = true;
                }
                else if (result == DMUI_RESULT_HOST_NOT_READY)
                {
                    hostLanguagePending = true;
                }
            }

            if (!resolved)
            {
                const char* fallback = EnglishCStr(kLabelTextKeys[index]);
                if (fallback[0] == '\0')
                {
                    fallback = kLabelTextKeys[index];
                }
                const std::size_t length = std::strlen(fallback);
                std::memcpy(slot.data(), fallback, length + 1);
            }
        }

        stringsResolved_ = !hostLanguagePending;
    }

    bool DmuiCatalogView::AreStringsResolved() const noexcept
    {
        return stringsResolved_;
    }

    bool DmuiCatalogView::HasActiveDialog() const noexcept
    {
        return dialogHandle_ != DMUI_INVALID_DIALOG_HANDLE;
    }

    const char* DmuiCatalogView::Label(LabelIndex index) const noexcept
    {
        return labelCache_[static_cast<std::size_t>(index)].data();
    }

    const GeneratorViewSnapshot& DmuiCatalogView::Snapshot() const noexcept
    {
        return actions_.getSnapshot(actions_.context);
    }

    void DmuiCatalogView::ResetDialog() noexcept
    {
        dialogHandle_ = DMUI_INVALID_DIALOG_HANDLE;
        pendingAction_ = PendingAction::None;
    }

    DMUI_Result DmuiCatalogView::CancelDialogRaw(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client) noexcept
    {
        if (dialogHandle_ == DMUI_INVALID_DIALOG_HANDLE)
        {
            return DMUI_RESULT_OK;
        }
        if (api.cancelDialog == nullptr)
        {
            ResetDialog();
            return DMUI_RESULT_OK;
        }

        DMUI_Result last = api.cancelDialog(client, dialogHandle_);
        if (last == DMUI_RESULT_BUSY && api.pollDialogEvent != nullptr
            && api.resolveDialogSubmission != nullptr)
        {
            DMUI_DialogEvent event{};
            dialogText_[0] = '\0';
            last = api.pollDialogEvent(
                client, dialogHandle_, &event,
                dialogText_.data(), static_cast<uint32_t>(dialogText_.size()));
            if (last == DMUI_RESULT_OK && event.kind == DMUI_DIALOG_EVENT_SUBMITTED)
            {
                if (api.resolveDialogSubmission(
                        client, dialogHandle_, event.submissionId, 0u, nullptr) == DMUI_RESULT_OK)
                {
                    last = api.cancelDialog(client, dialogHandle_);
                }
                else
                {
                    last = DMUI_RESULT_STALE_SUBMISSION;
                }
            }
        }

        if (last == DMUI_RESULT_OK && api.pollDialogEvent != nullptr)
        {
            DMUI_DialogEvent event{};
            dialogText_[0] = '\0';
            const DMUI_Result pollResult = api.pollDialogEvent(
                client, dialogHandle_, &event,
                dialogText_.data(), static_cast<uint32_t>(dialogText_.size()));
            if (pollResult == DMUI_RESULT_OK || pollResult == DMUI_RESULT_STALE_HANDLE
                || pollResult == DMUI_RESULT_CLIENT_NOT_FOUND)
            {
                ResetDialog();
                return DMUI_RESULT_OK;
            }
            return pollResult;
        }
        if (last == DMUI_RESULT_STALE_HANDLE || last == DMUI_RESULT_CLIENT_NOT_FOUND)
        {
            ResetDialog();
            return DMUI_RESULT_OK;
        }
        return last;
    }

    DMUI_Result DmuiCatalogView::CancelActiveDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client) noexcept
    {
        try
        {
            if (client == DMUI_INVALID_CLIENT_HANDLE)
            {
                return DMUI_RESULT_INVALID_ARGUMENT;
            }
            return CancelDialogRaw(api, client);
        }
        catch (...)
        {
            ResetDialog();
            return DMUI_RESULT_CALLBACK_FAILED;
        }
    }

    void DmuiCatalogView::UpdateStatusCache(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        const GeneratorViewSnapshot& snapshot) noexcept
    {
        if (statusCacheValid_ && cachedStatusRevision_ == snapshot.StatusRevision)
        {
            return;
        }

        char next[kStatusCapacity]{};
        bool hostPending = false;
        if (!snapshot.StatusMessage.empty())
        {
            CopyBounded(next, sizeof(next), snapshot.StatusMessage.data(), snapshot.StatusMessage.size());
        }
        else if (!snapshot.StatusKey.empty())
        {
            std::string_view keyView(snapshot.StatusKey.data(), snapshot.StatusKey.size());
            const char* textKey = TranslationKeyCStr(keyView);
            if (textKey[0] == '\0' && snapshot.StatusKey.front() == '$')
            {
                textKey = snapshot.StatusKey.c_str();
            }
            if (textKey[0] != '\0')
            {
                if (abiMinor >= 2u && api.resolveText != nullptr)
                {
                    uint32_t required = 0;
                    char resolved[kStatusCapacity]{};
                    const DMUI_Result result = api.resolveText(
                        DmuiStrings::kOwner.data(),
                        textKey,
                        resolved,
                        static_cast<uint32_t>(sizeof(resolved)),
                        &required);
                    if (result == DMUI_RESULT_OK && required > 1u && required <= sizeof(next)
                        && resolved[required - 1] == '\0')
                    {
                        CopyBounded(next, sizeof(next), resolved, required - 1);
                    }
                    else if (result == DMUI_RESULT_HOST_NOT_READY)
                    {
                        hostPending = true;
                    }
                }
                if (next[0] == '\0')
                {
                    const char* english = EnglishCStr(keyView);
                    if (english[0] != '\0')
                    {
                        CopyBounded(next, sizeof(next), english, std::strlen(english));
                    }
                }
            }
        }

        CopyBounded(statusCache_.data(), statusCache_.size(), next, std::strlen(next));
        cachedStatusRevision_ = snapshot.StatusRevision;
        statusCacheValid_ = !hostPending;
    }

    void DmuiCatalogView::BuildFileNameErrorText(
        bool nameEmpty,
        char* out,
        std::size_t capacity) const noexcept
    {
        if (out == nullptr || capacity == 0)
        {
            return;
        }
        if (nameEmpty)
        {
            const char* required = Label(LabelIndex::FileNameRequiredErrorLabel);
            CopyBounded(out, capacity, required, std::strlen(required));
            return;
        }
        FormatTemplateInto(
            out,
            capacity,
            Label(LabelIndex::FileExtensionErrorLabel),
            "{extension}",
            ".bin");
    }

    void DmuiCatalogView::OpenSaveAsTextDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const GeneratorViewSnapshot& snapshot,
        DMUI_Result& firstError)
    {
        if (dialogHandle_ != DMUI_INVALID_DIALOG_HANDLE || pendingAction_ != PendingAction::None)
        {
            return;
        }
        if (actions_.setFileName == nullptr
            || api.requestDialog == nullptr || api.pollDialogEvent == nullptr
            || api.resolveDialogSubmission == nullptr || api.cancelDialog == nullptr)
        {
            return;
        }

        (void)WideToUtf8Buffer(
            snapshot.FileName.data(),
            snapshot.FileName.size(),
            dialogBody_.data(),
            static_cast<int>(dialogBody_.size()));

        DMUI_DialogDescriptor descriptor{};
        descriptor.kind = DMUI_DIALOG_KIND_TEXT_ENTRY;
        descriptor.title = Label(LabelIndex::SaveAsTitleLabel);
        descriptor.body = Label(LabelIndex::FileNameLabel);
        descriptor.acceptLabel = Label(LabelIndex::SaveAsLabel);
        descriptor.cancelLabel = Label(LabelIndex::CancelLabel);
        descriptor.hint = nullptr;
        descriptor.initialText = dialogBody_.data();
        descriptor.maximumTextBytes = static_cast<uint32_t>(kDialogTextCapacity - 1);

        DMUI_DialogHandle handle = DMUI_INVALID_DIALOG_HANDLE;
        const DMUI_Result result = api.requestDialog(client, &descriptor, &handle);
        RecordResult(result, firstError);
        if (result == DMUI_RESULT_OK && handle != DMUI_INVALID_DIALOG_HANDLE)
        {
            dialogHandle_ = handle;
            pendingAction_ = PendingAction::SaveAsFileName;
        }
    }

    void DmuiCatalogView::OpenConfirmDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const char* title,
        const char* bodyTemplate,
        const char* acceptLabel,
        const char* name,
        PendingAction action,
        DMUI_Result& firstError)
    {
        if (dialogHandle_ != DMUI_INVALID_DIALOG_HANDLE || pendingAction_ != PendingAction::None)
        {
            return;
        }
        if (api.requestDialog == nullptr || api.pollDialogEvent == nullptr
            || api.resolveDialogSubmission == nullptr || api.cancelDialog == nullptr)
        {
            return;
        }

        FormatTemplateInto(dialogBody_.data(), dialogBody_.size(), bodyTemplate, "{name}", name);

        DMUI_DialogDescriptor descriptor{};
        descriptor.kind = DMUI_DIALOG_KIND_CONFIRM;
        descriptor.title = title;
        descriptor.body = dialogBody_.data();
        descriptor.acceptLabel = acceptLabel;
        descriptor.cancelLabel = Label(LabelIndex::CancelLabel);
        descriptor.hint = nullptr;
        descriptor.initialText = nullptr;
        descriptor.maximumTextBytes = 0;

        DMUI_DialogHandle handle = DMUI_INVALID_DIALOG_HANDLE;
        const DMUI_Result result = api.requestDialog(client, &descriptor, &handle);
        RecordResult(result, firstError);
        if (result == DMUI_RESULT_OK && handle != DMUI_INVALID_DIALOG_HANDLE)
        {
            dialogHandle_ = handle;
            pendingAction_ = action;
        }
    }

    void DmuiCatalogView::DispatchConfirmedAction(PendingAction action)
    {
        switch (action)
        {
            case PendingAction::Save:
                if (actions_.save != nullptr)
                {
                    (void)actions_.save(actions_.context, true);
                }
                break;
            case PendingAction::SaveAs:
                if (actions_.saveAs != nullptr)
                {
                    (void)actions_.saveAs(actions_.context, true);
                }
                break;
            case PendingAction::Delete:
                if (actions_.deleteSelected != nullptr)
                {
                    (void)actions_.deleteSelected(actions_.context, true);
                }
                break;
            case PendingAction::Unlock:
                if (actions_.unlock != nullptr)
                {
                    (void)actions_.unlock(actions_.context);
                }
                break;
            case PendingAction::Revert:
                if (actions_.revertPreview != nullptr)
                {
                    (void)actions_.revertPreview(actions_.context, true);
                }
                break;
            case PendingAction::None:
            default:
                break;
        }
    }

    void DmuiCatalogView::PollDialog(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        DMUI_Result& firstError)
    {
        if (dialogHandle_ == DMUI_INVALID_DIALOG_HANDLE)
        {
            return;
        }
        if (api.pollDialogEvent == nullptr || api.resolveDialogSubmission == nullptr)
        {
            return;
        }

        bool openSaveAsConfirmAfterDrain = false;
        for (int iteration = 0; iteration < kMaxDialogPollIterations; ++iteration)
        {
            if (dialogHandle_ == DMUI_INVALID_DIALOG_HANDLE)
            {
                break;
            }

            DMUI_DialogEvent event{};
            dialogText_[0] = '\0';
            const DMUI_Result result = api.pollDialogEvent(
                client,
                dialogHandle_,
                &event,
                dialogText_.data(),
                static_cast<uint32_t>(dialogText_.size()));

            if (result != DMUI_RESULT_OK)
            {
                if (result == DMUI_RESULT_BUSY || result == DMUI_RESULT_BUFFER_TOO_SMALL)
                {
                    break;
                }
                if (result != DMUI_RESULT_STALE_HANDLE && result != DMUI_RESULT_CLIENT_NOT_FOUND)
                {
                    RecordResult(result, firstError);
                    (void)CancelDialogRaw(api, client);
                }
                ResetDialog();
                break;
            }

            if (event.kind == DMUI_DIALOG_EVENT_PENDING)
            {
                break;
            }
            if (event.kind == DMUI_DIALOG_EVENT_CANCELLED || event.kind == DMUI_DIALOG_EVENT_COMPLETED)
            {
                const bool openOverwriteNext = openSaveAsConfirmAfterDrain
                    && event.kind == DMUI_DIALOG_EVENT_COMPLETED;
                ResetDialog();
                if (openOverwriteNext)
                {
                    OpenConfirmDialog(
                        api,
                        client,
                        Label(LabelIndex::SaveAsTitleLabel),
                        Label(LabelIndex::OverwriteBodyLabel),
                        Label(LabelIndex::OverwriteAcceptLabel),
                        nullptr,
                        PendingAction::SaveAs,
                        firstError);
                }
                break;
            }
            if (event.kind == DMUI_DIALOG_EVENT_SUBMITTED)
            {
                const PendingAction action = pendingAction_;
                if (action == PendingAction::SaveAsFileName)
                {
                    wchar_t wide[kDialogTextCapacity]{};
                    const int wideLength = Utf8ToWideBuffer(
                        dialogText_.data(), wide, static_cast<int>(kDialogTextCapacity));
                    bool validName = false;
                    bool callbackThrew = false;
                    try
                    {
                        const std::wstring candidate(wide, static_cast<std::size_t>(wideLength));
                        validName = actions_.setFileName != nullptr
                            && actions_.setFileName(actions_.context, candidate);
                    }
                    catch (...)
                    {
                        callbackThrew = true;
                        validName = false;
                    }

                    if (callbackThrew)
                    {
                        RecordResult(DMUI_RESULT_CALLBACK_FAILED, firstError);
                    }

                    if (validName)
                    {
                        const DMUI_Result resolveResult = api.resolveDialogSubmission(
                            client, dialogHandle_, event.submissionId, 1u, nullptr);
                        if (resolveResult != DMUI_RESULT_OK)
                        {
                            RecordResult(resolveResult, firstError);
                            (void)CancelDialogRaw(api, client);
                            ResetDialog();
                            break;
                        }
                        openSaveAsConfirmAfterDrain = true;
                        continue;
                    }

                    char errorText[kLabelCapacity]{};
                    BuildFileNameErrorText(wideLength == 0, errorText, sizeof(errorText));
                    const DMUI_Result rejectResult = api.resolveDialogSubmission(
                        client, dialogHandle_, event.submissionId, 0u, errorText);
                    if (rejectResult != DMUI_RESULT_OK)
                    {
                        RecordResult(rejectResult, firstError);
                        (void)CancelDialogRaw(api, client);
                        ResetDialog();
                    }
                    break;
                }

                pendingAction_ = PendingAction::None;
                try
                {
                    DispatchConfirmedAction(action);
                }
                catch (...)
                {
                    RecordResult(DMUI_RESULT_CALLBACK_FAILED, firstError);
                }

                const DMUI_Result resolveResult = api.resolveDialogSubmission(
                    client, dialogHandle_, event.submissionId, 1u, nullptr);
                if (resolveResult != DMUI_RESULT_OK)
                {
                    RecordResult(resolveResult, firstError);
                    (void)CancelDialogRaw(api, client);
                    ResetDialog();
                    break;
                }
            }
        }
    }

    void DmuiCatalogView::BuildEntryLabel(
        const GeneratorViewSnapshot& snapshot,
        std::size_t index,
        char* out,
        std::size_t capacity) const noexcept
    {
        if (out == nullptr || capacity == 0)
        {
            return;
        }
        out[0] = '\0';
        std::size_t pos = 0;
        const auto& entry = snapshot.BrowserEntries[index];

        if (entry.Metadata.ReadOnly)
        {
            AppendBounded(out, capacity, pos, Label(LabelIndex::ReadOnlyPrefixLabel));
            AppendBounded(out, capacity, pos, " ");
        }

        char base[512]{};
        EntryBaseUtf8(entry, base, static_cast<int>(sizeof(base)));
        AppendBounded(out, capacity, pos, base);

        bool duplicateName = false;
        bool duplicateSource = false;
        const bool isUser = IsPathUnderRoot(entry.Path.native(), snapshot.UserCatalogRoot.native());
        for (std::size_t other = 0; other < snapshot.BrowserEntries.size(); ++other)
        {
            if (other == index)
            {
                continue;
            }
            char otherBase[512]{};
            EntryBaseUtf8(snapshot.BrowserEntries[other], otherBase, static_cast<int>(sizeof(otherBase)));
            if (Utf8EqualsNoCase(base, otherBase))
            {
                duplicateName = true;
                const bool otherIsUser = IsPathUnderRoot(
                    snapshot.BrowserEntries[other].Path.native(), snapshot.UserCatalogRoot.native());
                if (otherIsUser == isUser)
                {
                    duplicateSource = true;
                }
            }
        }

        if (duplicateName)
        {
            AppendBounded(out, capacity, pos, " (");
            AppendBounded(out, capacity, pos,
                Label(isUser ? LabelIndex::UserSourceLabel : LabelIndex::GameSourceLabel));
            if (duplicateSource)
            {
                AppendBounded(out, capacity, pos, ", ");
                const std::wstring& native = entry.Path.native();
                const std::size_t slash = native.find_last_of(L"\\/");
                const std::size_t start = slash == std::wstring::npos ? 0 : slash + 1;
                char fileUtf8[512]{};
                (void)WideToUtf8Buffer(native.data() + start, native.size() - start,
                    fileUtf8, static_cast<int>(sizeof(fileUtf8)));
                AppendBounded(out, capacity, pos, fileUtf8);
            }
            AppendBounded(out, capacity, pos, ")");
        }

        AppendBounded(out, capacity, pos, "##catalogEntry");
        char digits[24]{};
        std::size_t digitCount = 0;
        std::size_t value = index;
        do
        {
            digits[digitCount++] = static_cast<char>('0' + (value % 10u));
            value /= 10u;
        } while (value != 0u && digitCount < sizeof(digits));
        while (digitCount > 0 && pos + 1 < capacity)
        {
            --digitCount;
            out[pos++] = digits[digitCount];
        }
        out[pos] = '\0';
    }

    DMUI_Result DmuiCatalogView::RenderBody(
        const DMUI_HostAPI& api,
        uint32_t abiMinor,
        DMUI_ClientHandle client)
    {
        DMUI_Result firstError = DMUI_RESULT_OK;
        const DMUI_UIAPI* ui = api.ui;
        if (ui == nullptr)
        {
            return DMUI_RESULT_OK;
        }

        PollDialog(api, client, firstError);

        if (api.drawSectionHeader != nullptr)
        {
            RecordResult(api.drawSectionHeader(client, Label(LabelIndex::SectionLabel), 0u), firstError);
        }

        const GeneratorViewSnapshot& snapshot = Snapshot();
        bool didInitialRefresh = false;
        if (!initialRefreshRequested_ && !snapshot.Busy && actions_.refresh != nullptr)
        {
            initialRefreshRequested_ = true;
            didInitialRefresh = true;
            (void)actions_.refresh(actions_.context);
        }

        {
            FieldBracket field(api, client, kCatalogActiveFieldId, Label(LabelIndex::ActiveLabel), nullptr, firstError);
            if (field.Visible())
            {
                if (snapshot.HasActiveCatalog && !snapshot.ActiveMetadata.DisplayName.empty())
                {
                    DrawText(ui, client, snapshot.ActiveMetadata.DisplayName.data(),
                        snapshot.ActiveMetadata.DisplayName.size(), firstError);
                }
                else
                {
                    const char* none = Label(LabelIndex::NoneLabel);
                    DrawText(ui, client, none, std::strlen(none), firstError);
                }
                if (snapshot.CatalogDirty)
                {
                    const char* unsaved = Label(LabelIndex::UnsavedLabel);
                    DrawText(ui, client, unsaved, std::strlen(unsaved), firstError);
                }
            }
        }

        std::size_t clickedIndex = snapshot.BrowserEntries.size();
        bool comboOpenNow = false;
        {
            FieldBracket field(api, client, kFieldCatalogList, Label(LabelIndex::SectionLabel), nullptr, firstError);
            if (field.Visible())
            {
                char preview[1024]{};
                std::size_t previewPos = 0;
                preview[0] = '\0';
                if (snapshot.HasActiveCatalog)
                {
                    if (!snapshot.ActiveMetadata.DisplayName.empty())
                    {
                        AppendBounded(preview, sizeof(preview), previewPos, snapshot.ActiveMetadata.DisplayName.c_str());
                    }
                    else
                    {
                        char nameUtf8[512]{};
                        const std::wstring& native = snapshot.ActiveSourcePath.native();
                        const std::size_t slash = native.find_last_of(L"\\/");
                        const std::size_t start = slash == std::wstring::npos ? 0 : slash + 1;
                        (void)WideToUtf8Buffer(native.data() + start, native.size() - start,
                            nameUtf8, static_cast<int>(sizeof(nameUtf8)));
                        AppendBounded(preview, sizeof(preview), previewPos,
                            nameUtf8[0] != '\0' ? nameUtf8 : Label(LabelIndex::NoneLabel));
                    }
                    if (snapshot.CatalogDirty || snapshot.ActiveSourcePath.empty())
                    {
                        AppendBounded(preview, sizeof(preview), previewPos, " (");
                        AppendBounded(preview, sizeof(preview), previewPos, Label(LabelIndex::UnsavedLabel));
                        AppendBounded(preview, sizeof(preview), previewPos, ")");
                    }
                }
                else
                {
                    AppendBounded(preview, sizeof(preview), previewPos, Label(LabelIndex::NoneLabel));
                }

                DisabledBracket disabled(ui, client, snapshot.Busy ? 1u : 0u, firstError);
                ComboBracket combo(ui, client, kCatalogDropdownWidgetId, preview, firstError);
                comboOpenNow = combo.Visible();
                if (combo.Visible() && ui->selectable != nullptr)
                {
                    for (std::size_t index = 0; index < snapshot.BrowserEntries.size(); ++index)
                    {
                        char label[1024]{};
                        BuildEntryLabel(snapshot, index, label, sizeof(label));
                        const bool selected =
                            IsSamePathString(snapshot.BrowserEntries[index].Path, snapshot.ActiveSourcePath)
                            || IsSamePathString(snapshot.BrowserEntries[index].Path, snapshot.SelectedPath);
                        uint32_t pressed = 0;
                        const DMUI_Result result = ui->selectable(
                            client,
                            label,
                            selected ? 1u : 0u,
                            DMUI_UI_SELECTABLE_FLAGS_NONE,
                            DMUI_Vec2{0.0f, 0.0f},
                            &pressed);
                        RecordResult(result, firstError);
                        if (result == DMUI_RESULT_OK && pressed != 0u && clickedIndex == snapshot.BrowserEntries.size())
                        {
                            clickedIndex = index;
                        }
                    }
                }
            }
        }

        if (!didInitialRefresh && comboOpenNow && !comboWasOpen_ && !snapshot.Busy && actions_.refresh != nullptr)
        {
            (void)actions_.refresh(actions_.context);
        }
        comboWasOpen_ = comboOpenNow;

        if (clickedIndex < snapshot.BrowserEntries.size() && !snapshot.Busy)
        {
            bool selectedOk = actions_.selectEntry == nullptr
                || actions_.selectEntry(actions_.context, snapshot.BrowserEntries[clickedIndex].Path);
            if (selectedOk && actions_.loadSelected != nullptr)
            {
                (void)actions_.loadSelected(actions_.context);
            }
        }

        bool protectionToggled = false;
        bool protectionNewValue = false;
        {
            DisabledBracket disabled(ui, client, snapshot.Busy ? 1u : 0u, firstError);
            if (ui->checkbox != nullptr)
            {
                uint32_t value = snapshot.ProtectionUnlocked ? 1u : 0u;
                uint32_t changed = 0;
                const DMUI_Result result = ui->checkbox(
                    client, Label(LabelIndex::ReadOnlyLabel), &value, &changed);
                RecordResult(result, firstError);
                if (result == DMUI_RESULT_OK && changed != 0u && !snapshot.Busy)
                {
                    protectionToggled = true;
                    protectionNewValue = value != 0u;
                }
            }
        }
        {
            const char* tip = Label(LabelIndex::ReadOnlyTipLabel);
            DrawText(ui, client, tip, std::strlen(tip), firstError);
        }
        if (protectionToggled)
        {
            if (protectionNewValue)
            {
                const char* name = snapshot.ActiveMetadata.DisplayName.empty()
                    ? Label(LabelIndex::NoneLabel)
                    : snapshot.ActiveMetadata.DisplayName.c_str();
                OpenConfirmDialog(
                    api, client,
                    Label(LabelIndex::UnlockLabel),
                    Label(LabelIndex::ConfirmUnlockBodyLabel),
                    Label(LabelIndex::UnlockLabel),
                    name,
                    PendingAction::Unlock,
                    firstError);
            }
            else if (actions_.lock != nullptr)
            {
                (void)actions_.lock(actions_.context);
            }
        }

        if (DrawActionButton(ui, client, Label(LabelIndex::SaveLabel), !snapshot.Busy, firstError))
        {
            OpenConfirmDialog(
                api, client,
                Label(LabelIndex::SaveLabel),
                Label(LabelIndex::OverwriteBodyLabel),
                Label(LabelIndex::OverwriteAcceptLabel),
                nullptr,
                PendingAction::Save,
                firstError);
        }

        if (DrawActionButton(ui, client, Label(LabelIndex::SaveAsLabel), !snapshot.Busy, firstError))
        {
            OpenSaveAsTextDialog(api, client, snapshot, firstError);
        }

        if (DrawActionButton(ui, client, Label(LabelIndex::DeleteLabel),
                !snapshot.Busy && snapshot.CanDeleteSelected, firstError))
        {
            char nameUtf8[512]{};
            if (!snapshot.FileName.empty())
            {
                (void)WideToUtf8Buffer(
                    snapshot.FileName.data(),
                    snapshot.FileName.size(),
                    nameUtf8,
                    static_cast<int>(sizeof(nameUtf8)));
            }
            OpenConfirmDialog(
                api, client,
                Label(LabelIndex::DeleteLabel),
                Label(LabelIndex::ConfirmDeleteBodyLabel),
                Label(LabelIndex::DeleteLabel),
                nameUtf8[0] != '\0' ? nameUtf8 : Label(LabelIndex::NoneLabel),
                PendingAction::Delete,
                firstError);
        }

        if (DrawActionButton(ui, client, Label(LabelIndex::RevertLabel),
                !snapshot.Busy && snapshot.CanRevert, firstError))
        {
            OpenConfirmDialog(
                api, client,
                Label(LabelIndex::RevertLabel),
                Label(LabelIndex::ConfirmRevertBodyLabel),
                Label(LabelIndex::RevertAcceptLabel),
                nullptr,
                PendingAction::Revert,
                firstError);
        }

        UpdateStatusCache(api, abiMinor, snapshot);
        if (statusCache_[0] != '\0')
        {
            DrawText(ui, client, statusCache_.data(), std::strlen(statusCache_.data()), firstError);
        }

        const auto& error = snapshot.LastError;
        if (error.has_value() && !error->Message.empty())
        {
            const bool sameAsMessage = !snapshot.StatusMessage.empty()
                && snapshot.StatusMessage.size() == error->Message.size()
                && std::memcmp(snapshot.StatusMessage.data(), error->Message.data(), error->Message.size()) == 0;
            if (!sameAsMessage)
            {
                DrawText(ui, client, error->Message.data(), error->Message.size(), firstError);
            }
        }

        return firstError;
    }
}
