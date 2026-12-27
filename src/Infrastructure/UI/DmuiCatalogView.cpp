#include "DmuiCatalogView.h"

#include <DearModdingUI/CUIAPI.h>

#include "DmuiStrings.h"

#include <cstring>
#include <cwchar>
#include <limits>
#include <string_view>

namespace
{
    using StarrySkies::DmuiStrings::EnglishCStr;
    using StarrySkies::DmuiStrings::TranslationKeyCStr;

    constexpr const char* kLabelTextKeys[] = {
        "$catalog.section",
        "$common.userCatalogs",
        "$common.gameCatalogs",
        "$common.refresh",
        "$catalog.openFolder",
        "$common.directory",
        "$catalog.active",
        "$catalog.none",
        "$catalog.fileName",
        "$catalog.load",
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

    constexpr char kRefreshEnglishFallback[] = "Refresh";
    constexpr char kCatalogActiveFieldId[] = "catalog.active";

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

    bool TableSelectRoot(void* context, StarrySkies::CatalogBrowserRoot root)
    {
        return static_cast<StarrySkies::CatalogBrowserPresenter*>(context)->SelectRoot(root);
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
        const DmuiHostBridge& bridge,
        OpenFolderCallback openFolder,
        void* openFolderContext) noexcept
        : DmuiCatalogView(CatalogViewActionTable{
            &presenter,
            &TableGetSnapshot,
            &TableSelectRoot,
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
        }, &bridge, openFolder, openFolderContext)
    {
    }

    DmuiCatalogView::DmuiCatalogView(
        const CatalogViewActionTable& actions,
        const DmuiHostBridge* bridge,
        OpenFolderCallback openFolder,
        void* openFolderContext) noexcept
        : actions_(actions)
        , bridge_(bridge)
        , openFolder_(openFolder)
        , openFolderContext_(openFolderContext)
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
        const std::size_t refreshSlot = static_cast<std::size_t>(LabelIndex::RefreshLabel);

        for (std::size_t index = 0; index < labelCache_.size(); ++index)
        {
            bool resolved = false;
            auto& slot = labelCache_[index];
            if (canResolve)
            {
                char buffer[kLabelCapacity]{};
                uint32_t required = 0;
                const char* textKey = index == refreshSlot
                    ? "$common.refresh"
                    : kLabelTextKeys[index];
                const DMUI_Result result = api->resolveText(
                    DmuiStrings::kOwner.data(),
                    textKey,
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
                const char* fallback = index == refreshSlot
                    ? kRefreshEnglishFallback
                    : EnglishCStr(kLabelTextKeys[index]);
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

    bool DmuiCatalogView::InvokeOpenFolder(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const GeneratorViewSnapshot& snapshot,
        DMUI_Result& firstError)
    {
        if (openFolder_ != nullptr)
        {
            openFolder_(snapshot.CurrentRootPath, openFolderContext_);
            return true;
        }
        if (api.openExternal != nullptr)
        {
            char pathUtf8[2048]{};
            const std::wstring& native = snapshot.CurrentRootPath.native();
            const int length = WideToUtf8Buffer(
                native.data(), native.size(), pathUtf8, static_cast<int>(sizeof(pathUtf8)));
            if (length > 0)
            {
                DMUI_ExternalOpenDescriptor descriptor{};
                descriptor.targetKind = DMUI_EXTERNAL_TARGET_DIRECTORY;
                descriptor.target = pathUtf8;
                uint32_t nativeError = 0;
                const DMUI_Result result = api.openExternal(client, &descriptor, &nativeError);
                RecordResult(result, firstError);
                return result == DMUI_RESULT_OK;
            }
        }
        return false;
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

    void DmuiCatalogView::DrawEntries(
        const DMUI_HostAPI& api,
        DMUI_ClientHandle client,
        const GeneratorViewSnapshot& snapshot,
        DMUI_Result& firstError)
    {
        const DMUI_UIAPI* ui = api.ui;
        if (ui == nullptr || ui->selectable == nullptr)
        {
            return;
        }

        const std::size_t count = snapshot.BrowserEntries.size();
        std::size_t clickedIndex = count;
        for (std::size_t index = 0; index < count; ++index)
        {
            const auto& entry = snapshot.BrowserEntries[index];
            char label[1024]{};
            std::size_t pos = 0;
            auto append = [&](const char* data, std::size_t length) noexcept
            {
                if (data == nullptr || pos >= sizeof(label) - 1)
                {
                    return;
                }
                const std::size_t room = sizeof(label) - 1 - pos;
                const std::size_t n = length < room ? length : room;
                if (n > 0)
                {
                    std::memcpy(label + pos, data, n);
                    pos += n;
                }
                label[pos] = '\0';
            };

            if (entry.Metadata.ReadOnly)
            {
                const char* prefix = Label(LabelIndex::ReadOnlyPrefixLabel);
                const std::size_t prefixLength = std::strlen(prefix);
                append(prefix, prefixLength);
                if (prefixLength > 0 && prefix[prefixLength - 1] != ' ')
                {
                    append(" ", 1);
                }
            }

            if (!entry.Metadata.DisplayName.empty())
            {
                append(entry.Metadata.DisplayName.data(), entry.Metadata.DisplayName.size());
            }
            else
            {
                char nameUtf8[512]{};
                const std::wstring& native = entry.Path.native();
                const std::size_t slash = native.find_last_of(L"\\/");
                const std::size_t start = slash == std::wstring::npos ? 0 : slash + 1;
                const wchar_t* base = native.data() + start;
                const std::size_t baseLength = native.size() - start;
                const int written = WideToUtf8Buffer(
                    base, baseLength, nameUtf8, static_cast<int>(sizeof(nameUtf8)));
                if (written > 0)
                {
                    append(nameUtf8, static_cast<std::size_t>(written));
                }
            }

            constexpr char kIdSuffix[] = "##catalogEntry";
            append(kIdSuffix, sizeof(kIdSuffix) - 1);
            char digits[24]{};
            std::size_t digitCount = 0;
            std::size_t value = index;
            do
            {
                digits[digitCount++] = static_cast<char>('0' + (value % 10u));
                value /= 10u;
            } while (value != 0u && digitCount < sizeof(digits));
            while (digitCount > 0)
            {
                --digitCount;
                append(&digits[digitCount], 1);
            }

            uint32_t pressed = 0;
            const uint32_t selected = snapshot.SelectedPath == entry.Path ? 1u : 0u;
            const DMUI_Result result = ui->selectable(
                client,
                label,
                selected,
                DMUI_UI_SELECTABLE_FLAGS_NONE,
                DMUI_Vec2{0.0f, 0.0f},
                &pressed);
            RecordResult(result, firstError);
            if (result == DMUI_RESULT_OK && pressed != 0u && clickedIndex == count)
            {
                clickedIndex = index;
            }
        }

        if (clickedIndex < count && actions_.selectEntry != nullptr)
        {
            (void)actions_.selectEntry(actions_.context, snapshot.BrowserEntries[clickedIndex].Path);
        }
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

        if (DrawActionButton(ui, client, Label(LabelIndex::UserRootLabel), true, firstError)
            && actions_.selectRoot != nullptr)
        {
            (void)actions_.selectRoot(actions_.context, CatalogBrowserRoot::User);
        }
        if (DrawActionButton(ui, client, Label(LabelIndex::GameRootLabel), true, firstError)
            && actions_.selectRoot != nullptr)
        {
            (void)actions_.selectRoot(actions_.context, CatalogBrowserRoot::Game);
        }
        if (DrawActionButton(ui, client, Label(LabelIndex::RefreshLabel), true, firstError)
            && actions_.refresh != nullptr)
        {
            (void)actions_.refresh(actions_.context);
        }

        const GeneratorViewSnapshot& snapshot = Snapshot();
        if (DrawActionButton(ui, client, Label(LabelIndex::OpenFolderLabel), true, firstError))
        {
            (void)InvokeOpenFolder(api, client, snapshot, firstError);
        }

        {
            FieldBracket field(api, client, kFieldRootPath, Label(LabelIndex::DirectoryLabel), nullptr, firstError);
            if (field.Visible())
            {
                char rootUtf8[2048]{};
                const std::wstring& native = snapshot.CurrentRootPath.native();
                const int length = WideToUtf8Buffer(
                    native.data(), native.size(), rootUtf8, static_cast<int>(sizeof(rootUtf8)));
                if (length > 0)
                {
                    DrawText(ui, client, rootUtf8, static_cast<std::size_t>(length), firstError);
                }
            }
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

        if (DrawActionButton(ui, client, Label(LabelIndex::LoadLabel),
                !snapshot.Busy && !snapshot.SelectedPath.empty(), firstError)
            && actions_.loadSelected != nullptr)
        {
            (void)actions_.loadSelected(actions_.context);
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

        if (DrawActionButton(ui, client, Label(LabelIndex::SaveAsLabel),
                !snapshot.Busy, firstError))
        {
            OpenSaveAsTextDialog(api, client, snapshot, firstError);
        }

        if (DrawActionButton(ui, client, Label(LabelIndex::DeleteLabel),
                !snapshot.Busy && !snapshot.SelectedPath.empty(), firstError))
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

        DrawEntries(api, client, snapshot, firstError);
        return firstError;
    }
}
