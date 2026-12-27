#include "DmuiHostBridge.h"

#include <cstring>

namespace StarrySkies
{
    DmuiHostBridge::DmuiHostBridge() noexcept
        : DmuiHostBridge(DmuiDiscoveryHooks{})
    {
    }

    DmuiHostBridge::DmuiHostBridge(DmuiDiscoveryHooks hooks) noexcept
        : hooks_{hooks.getModuleHandleW != nullptr ? hooks.getModuleHandleW : &::GetModuleHandleW,
              hooks.getProcAddress != nullptr ? hooks.getProcAddress : &::GetProcAddress}
    {
        pageHandles_.fill(DMUI_INVALID_PAGE_HANDLE);
        actionHandles_.fill(DMUI_INVALID_ACTION_HANDLE);
    }

    bool DmuiHostBridge::PostPostLoad(
        std::span<const DmuiPageRegistration> extraPages,
        std::span<const DmuiActionRegistration> extraActions) noexcept
    {
        try
        {
            if (shutdown_.load(std::memory_order_acquire))
            {
                lastResult_.store(DMUI_RESULT_HOST_DISABLED, std::memory_order_release);
                return false;
            }
            if (registered_.load(std::memory_order_acquire))
            {
                lastResult_.store(DMUI_RESULT_OK, std::memory_order_release);
                return true;
            }

            lastResult_.store(DMUI_RESULT_OK, std::memory_order_release);
            unavailableReason_.store(DMUI_UNAVAILABLE_NONE, std::memory_order_release);
            ClearUiBindings();

            if (extraPages.size() > kMaxPages || extraActions.size() > kMaxActions)
            {
                return FailRegistration(DMUI_RESULT_INVALID_ARGUMENT);
            }
            for (const auto& page : extraPages)
            {
                if (page.id == nullptr || page.id[0] == '\0'
                    || page.displayName == nullptr || page.displayName[0] == '\0'
                    || page.draw == nullptr)
                {
                    return FailRegistration(DMUI_RESULT_INVALID_ARGUMENT);
                }
                if (page.kind != DMUI_PAGE_KIND_SETTINGS && page.kind != DMUI_PAGE_KIND_OVERLAY)
                {
                    return FailRegistration(DMUI_RESULT_INVALID_PAGE_KIND);
                }
            }
            for (const auto& action : extraActions)
            {
                if (action.id == nullptr || action.id[0] == '\0'
                    || action.displayLabel == nullptr || action.displayLabel[0] == '\0'
                    || action.callback == nullptr)
                {
                    return FailRegistration(DMUI_RESULT_INVALID_ARGUMENT);
                }
            }

            const HMODULE module = hooks_.getModuleHandleW(L"DearModdingUI.dll");
            if (module == nullptr)
            {
                return FailRegistration(DMUI_RESULT_HOST_NOT_INITIALIZED);
            }

            const auto proc = hooks_.getProcAddress(module, "DMUI_GetAPI");
            if (proc == nullptr)
            {
                return FailRegistration(DMUI_RESULT_HOST_NOT_INITIALIZED);
            }

            const auto getApi = reinterpret_cast<GetApiFn>(proc);
            const DMUI_HostAPI* api = nullptr;
            uint32_t negotiatedMinor = 0;
            for (uint32_t minor = DMUI_ABI_MINOR;; --minor)
            {
                const DMUI_HostAPI* candidate = getApi(DMUI_MAKE_ABI_VERSION(DMUI_ABI_MAJOR, minor));
                if (candidate != nullptr)
                {
                    api = candidate;
                    negotiatedMinor = minor;
                    break;
                }
                if (minor == 0u)
                {
                    break;
                }
            }

            if (api == nullptr || api->abiMajor != DMUI_ABI_MAJOR || !HasRequiredSlots(*api))
            {
                return FailRegistration(DMUI_RESULT_UNSUPPORTED_ABI);
            }
            if (!extraActions.empty() && api->registerAction == nullptr)
            {
                return FailRegistration(DMUI_RESULT_UNSUPPORTED_ABI);
            }

            api_.store(api, std::memory_order_release);
            abiMinor_.store(negotiatedMinor, std::memory_order_release);
            state_.store(DmuiBridgeState::Registering, std::memory_order_release);

            DMUI_ClientDescriptor clientDesc{};
            clientDesc.id = kClientId;
            clientDesc.displayName = kClientDisplayName;
            clientDesc.version = kClientVersion;
            clientDesc.onHostReady = &DmuiHostBridge::OnHostReadyThunk;
            clientDesc.onHostUnavailable = &DmuiHostBridge::OnHostUnavailableThunk;
            clientDesc.userData = this;
            clientDesc.capabilities = DMUI_CLIENT_CAPABILITY_NONE;
            clientDesc.iconName = nullptr;
            clientDesc.origin = DMUI_CLIENT_ORIGIN_NATIVE;
            clientDesc.bridgeSourceLabel = nullptr;

            DMUI_ClientHandle handle = DMUI_INVALID_CLIENT_HANDLE;
            DMUI_Result result = api->registerClient(&clientDesc, &handle);
            if (result != DMUI_RESULT_OK)
            {
                return FailRegistration(result);
            }
            if (handle == DMUI_INVALID_CLIENT_HANDLE)
            {
                return FailRegistration(DMUI_RESULT_CLIENT_NOT_FOUND);
            }

            clientHandle_.store(handle, std::memory_order_release);
            registered_.store(true, std::memory_order_release);

            DMUI_CategoryDescriptor category{};
            category.id = kCategoryId;
            category.displayName = kCategoryDisplayName;
            category.sortKey = 0;
            category.reserved = 0;
            category.iconName = nullptr;

            result = api->registerCategory(handle, &category);
            if (result != DMUI_RESULT_OK)
            {
                return FailRegistration(result);
            }

            std::size_t count = 0;
            for (const auto& entry : extraPages)
            {
                DMUI_PageDescriptor page{};
                page.id = entry.id;
                page.displayName = entry.displayName;
                page.categoryId = kCategoryId;
                page.summary = entry.summary;
                page.sortKey = entry.sortKey;
                page.kind = entry.kind;
                page.draw = entry.draw;
                page.userData = entry.userData;
                page.iconName = entry.iconName;

                DMUI_PageHandle pageHandle = DMUI_INVALID_PAGE_HANDLE;
                result = api->registerPage(handle, &page, &pageHandle);
                if (result != DMUI_RESULT_OK)
                {
                    return FailRegistration(result);
                }
                if (pageHandle == DMUI_INVALID_PAGE_HANDLE)
                {
                    return FailRegistration(DMUI_RESULT_PAGE_NOT_FOUND);
                }
                pageHandles_[count] = pageHandle;
                pageIds_[count] = entry.id;
                ++count;
            }

            std::size_t actionCount = 0;
            for (const auto& entry : extraActions)
            {
                DMUI_ActionDescriptor action{};
                action.id = entry.id;
                action.displayLabel = entry.displayLabel;
                action.iconName = entry.iconName;
                action.tooltip = entry.tooltip;
                action.sortKey = entry.sortKey;
                action.callback = entry.callback;
                action.userData = entry.userData;

                DMUI_ActionHandle actionHandle = DMUI_INVALID_ACTION_HANDLE;
                result = api->registerAction(handle, &action, &actionHandle);
                if (result != DMUI_RESULT_OK)
                {
                    return FailRegistration(result);
                }
                if (actionHandle == DMUI_INVALID_ACTION_HANDLE)
                {
                    return FailRegistration(DMUI_RESULT_ACTION_NOT_FOUND);
                }
                actionHandles_[actionCount] = actionHandle;
                ++actionCount;
            }

            pageCount_.store(count, std::memory_order_release);
            actionCount_.store(actionCount, std::memory_order_release);
            lastResult_.store(DMUI_RESULT_OK, std::memory_order_release);
            return true;
        }
        catch (...)
        {
            return FailRegistration(DMUI_RESULT_CALLBACK_FAILED);
        }
    }

    void DmuiHostBridge::Shutdown() noexcept
    {
        if (shutdown_.exchange(true, std::memory_order_acq_rel))
        {
            return;
        }
        ClearUiBindings();
        lastResult_.store(DMUI_RESULT_OK, std::memory_order_release);
    }

    DmuiBridgeState DmuiHostBridge::GetState() const noexcept
    {
        return state_.load(std::memory_order_acquire);
    }

    bool DmuiHostBridge::IsReady() const noexcept
    {
        return !shutdown_.load(std::memory_order_acquire)
            && state_.load(std::memory_order_acquire) == DmuiBridgeState::Ready;
    }

    bool DmuiHostBridge::IsRegistered() const noexcept
    {
        return !shutdown_.load(std::memory_order_acquire)
            && registered_.load(std::memory_order_acquire)
            && clientHandle_.load(std::memory_order_acquire) != DMUI_INVALID_CLIENT_HANDLE;
    }

    bool DmuiHostBridge::IsShutdown() const noexcept
    {
        return shutdown_.load(std::memory_order_acquire);
    }

    const DMUI_HostAPI* DmuiHostBridge::GetApi() const noexcept
    {
        return api_.load(std::memory_order_acquire);
    }

    const DMUI_UIAPI* DmuiHostBridge::GetUiApi() const noexcept
    {
        const auto* api = api_.load(std::memory_order_acquire);
        return api != nullptr ? api->ui : nullptr;
    }

    uint32_t DmuiHostBridge::GetAbiMinor() const noexcept
    {
        return abiMinor_.load(std::memory_order_acquire);
    }

    DMUI_ClientHandle DmuiHostBridge::GetClientHandle() const noexcept
    {
        return clientHandle_.load(std::memory_order_acquire);
    }

    std::span<const DMUI_PageHandle> DmuiHostBridge::GetPageHandles() const noexcept
    {
        return std::span<const DMUI_PageHandle>{pageHandles_.data(), pageCount_.load(std::memory_order_acquire)};
    }

    std::size_t DmuiHostBridge::GetPageCount() const noexcept
    {
        return pageCount_.load(std::memory_order_acquire);
    }

    DMUI_PageHandle DmuiHostBridge::GetPageHandle(std::size_t index) const noexcept
    {
        const std::size_t count = pageCount_.load(std::memory_order_acquire);
        if (index >= count)
        {
            return DMUI_INVALID_PAGE_HANDLE;
        }
        return pageHandles_[index];
    }

    DMUI_PageHandle DmuiHostBridge::FindPageHandle(const char* id) const noexcept
    {
        if (id == nullptr)
        {
            return DMUI_INVALID_PAGE_HANDLE;
        }
        const std::size_t count = pageCount_.load(std::memory_order_acquire);
        for (std::size_t index = 0; index < count; ++index)
        {
            const char* stored = pageIds_[index];
            if (stored != nullptr && std::strcmp(stored, id) == 0)
            {
                return pageHandles_[index];
            }
        }
        return DMUI_INVALID_PAGE_HANDLE;
    }

    std::span<const DMUI_ActionHandle> DmuiHostBridge::GetActionHandles() const noexcept
    {
        return std::span<const DMUI_ActionHandle>{
            actionHandles_.data(), actionCount_.load(std::memory_order_acquire)};
    }

    std::size_t DmuiHostBridge::GetActionCount() const noexcept
    {
        return actionCount_.load(std::memory_order_acquire);
    }

    DMUI_Result DmuiHostBridge::SelectPage(DMUI_PageHandle page) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (api->selectPage == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->selectPage(client, page);
    }

    DMUI_Result DmuiHostBridge::RequestFrame(DMUI_PageHandle page) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (api->requestFrame == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->requestFrame(client, page);
    }

    DMUI_Result DmuiHostBridge::ReleaseFrame(DMUI_PageHandle page) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (api->releaseFrame == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->releaseFrame(client, page);
    }

    DMUI_Result DmuiHostBridge::ConfigureOverlay(
        DMUI_PageHandle page,
        const DMUI_ManagedOverlayOptions& options) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (api->configureOverlay == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->configureOverlay(client, page, &options);
    }

    DMUI_Result DmuiHostBridge::RequestOverlayFocus(DMUI_PageHandle page) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (abiMinor_.load(std::memory_order_acquire) < 1u)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        if (api->requestOverlayFocus == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->requestOverlayFocus(client, page);
    }

    DMUI_Result DmuiHostBridge::ReleaseOverlayFocus(DMUI_PageHandle page) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (abiMinor_.load(std::memory_order_acquire) < 1u)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        if (api->releaseOverlayFocus == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->releaseOverlayFocus(client, page);
    }

    DMUI_Result DmuiHostBridge::QueryOverlayFocus(
        DMUI_PageHandle page,
        DMUI_OverlayFocusInfo& info) const noexcept
    {
        if (shutdown_.load(std::memory_order_acquire))
        {
            return DMUI_RESULT_HOST_DISABLED;
        }
        if (page == DMUI_INVALID_PAGE_HANDLE)
        {
            return DMUI_RESULT_INVALID_ARGUMENT;
        }
        const DMUI_HostAPI* api = api_.load(std::memory_order_acquire);
        const DMUI_ClientHandle client = clientHandle_.load(std::memory_order_acquire);
        if (api == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
        {
            return DMUI_RESULT_HOST_NOT_INITIALIZED;
        }
        if (abiMinor_.load(std::memory_order_acquire) < 1u)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        if (api->queryOverlayFocus == nullptr)
        {
            return DMUI_RESULT_UNSUPPORTED_ABI;
        }
        return api->queryOverlayFocus(client, page, &info);
    }

    DMUI_Result DmuiHostBridge::GetLastResult() const noexcept
    {
        return lastResult_.load(std::memory_order_acquire);
    }

    DMUI_UnavailableReason DmuiHostBridge::GetUnavailableReason() const noexcept
    {
        return unavailableReason_.load(std::memory_order_acquire);
    }

    Unit DmuiHostBridge::Notify(const Error& error) noexcept
    {
        try
        {
            if (shutdown_.load(std::memory_order_acquire) || !IsReady())
            {
                return Unit{};
            }
            const auto* api = api_.load(std::memory_order_acquire);
            const auto client = clientHandle_.load(std::memory_order_acquire);
            if (api == nullptr || api->reportDiagnostic == nullptr || client == DMUI_INVALID_CLIENT_HANDLE)
            {
                return Unit{};
            }

            char summary[1024]{};
            const char* source = error.Message.empty() ? "Starry Skies error" : error.Message.c_str();
            const std::size_t summaryLength = std::strlen(source) < sizeof(summary) - 1
                ? std::strlen(source)
                : sizeof(summary) - 1;
            std::memcpy(summary, source, summaryLength);

            char detail[256]{};
            const char* detailPtr = nullptr;
            if (error.Field.has_value() && !error.Field->empty())
            {
                const std::size_t detailLength = error.Field->size() < sizeof(detail) - 1
                    ? error.Field->size()
                    : sizeof(detail) - 1;
                std::memcpy(detail, error.Field->data(), detailLength);
                detailPtr = detail;
            }

            DMUI_DiagnosticDescriptor diagnostic{};
            diagnostic.severity = error.Code == ErrorCode::InvalidArgument
                ? DMUI_STATUS_SEVERITY_WARNING
                : DMUI_STATUS_SEVERITY_ERROR;
            diagnostic.scope = kClientId;
            diagnostic.summary = summary;
            diagnostic.detail = detailPtr;

            lastResult_.store(api->reportDiagnostic(client, &diagnostic), std::memory_order_release);
        }
        catch (...)
        {
        }
        return Unit{};
    }

    bool DmuiHostBridge::FailRegistration(DMUI_Result result) noexcept
    {
        ClearUiBindings();
        lastResult_.store(result, std::memory_order_release);
        return false;
    }

    void DmuiHostBridge::ClearUiBindings() noexcept
    {
        registered_.store(false, std::memory_order_release);
        clientHandle_.store(DMUI_INVALID_CLIENT_HANDLE, std::memory_order_release);
        pageCount_.store(0, std::memory_order_release);
        for (std::size_t index = 0; index < kMaxPages; ++index)
        {
            pageHandles_[index] = DMUI_INVALID_PAGE_HANDLE;
            pageIds_[index] = nullptr;
        }
        actionCount_.store(0, std::memory_order_release);
        for (auto& handle : actionHandles_)
        {
            handle = DMUI_INVALID_ACTION_HANDLE;
        }
        api_.store(nullptr, std::memory_order_release);
        abiMinor_.store(0, std::memory_order_release);
        state_.store(DmuiBridgeState::Unavailable, std::memory_order_release);
    }

    bool DmuiHostBridge::HasRequiredSlots(const DMUI_HostAPI& api) const noexcept
    {
        return api.registerClient != nullptr
            && api.registerPage != nullptr
            && api.registerCategory != nullptr
            && api.queryState != nullptr
            && api.ui != nullptr;
    }

    void DMUI_CALL DmuiHostBridge::OnHostReadyThunk(const DMUI_HostReadyInfo* info, void* userData) noexcept
    {
        auto* self = static_cast<DmuiHostBridge*>(userData);
        if (self == nullptr || info == nullptr)
        {
            return;
        }
        try
        {
            if (self->shutdown_.load(std::memory_order_acquire)
                || !self->registered_.load(std::memory_order_acquire))
            {
                return;
            }
            if (info->abiMajor != DMUI_ABI_MAJOR)
            {
                self->FailRegistration(DMUI_RESULT_UNSUPPORTED_ABI);
                return;
            }
            self->unavailableReason_.store(DMUI_UNAVAILABLE_NONE, std::memory_order_release);
            self->state_.store(DmuiBridgeState::Ready, std::memory_order_release);
            self->lastResult_.store(DMUI_RESULT_OK, std::memory_order_release);
        }
        catch (...)
        {
        }
    }

    void DMUI_CALL DmuiHostBridge::OnHostUnavailableThunk(DMUI_UnavailableReason reason, void* userData) noexcept
    {
        auto* self = static_cast<DmuiHostBridge*>(userData);
        if (self == nullptr)
        {
            return;
        }
        try
        {
            if (self->shutdown_.load(std::memory_order_acquire))
            {
                return;
            }
            self->unavailableReason_.store(reason, std::memory_order_release);
            self->state_.store(DmuiBridgeState::Unavailable, std::memory_order_release);
            self->lastResult_.store(DMUI_RESULT_HOST_DISABLED, std::memory_order_release);
        }
        catch (...)
        {
        }
    }
}
