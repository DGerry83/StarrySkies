#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <DearModdingUI/API.h>

#include "Application/Presentation/IErrorPresenter.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

namespace StarrySkies
{
    enum class DmuiBridgeState : uint8_t
    {
        Unavailable = 0,
        Registering = 1,
        Ready = 2
    };

    struct DmuiPageRegistration
    {
        const char* id{nullptr};
        const char* displayName{nullptr};
        const char* summary{nullptr};
        const char* iconName{nullptr};
        DMUI_PageDrawCallback draw{nullptr};
        void* userData{nullptr};
        int32_t sortKey{0};
    };

    struct DmuiDiscoveryHooks
    {
        using GetModuleHandleWFn = decltype(&::GetModuleHandleW);
        using GetProcAddressFn = decltype(&::GetProcAddress);

        GetModuleHandleWFn getModuleHandleW{nullptr};
        GetProcAddressFn getProcAddress{nullptr};
    };

    class DmuiHostBridge final : public IErrorPresenter
    {
    public:
        static constexpr std::size_t kMaxPages = 8;
        inline static constexpr char kClientId[] = "StarrySkies";
        inline static constexpr char kCategoryId[] = "starry_skies";
        inline static constexpr char kClientDisplayName[] = "$app.name";
        inline static constexpr char kCategoryDisplayName[] = "$app.name";
        static constexpr uint32_t kClientVersion = DMUI_MAKE_VERSION(0, 1);

        DmuiHostBridge() noexcept;
        explicit DmuiHostBridge(DmuiDiscoveryHooks hooks) noexcept;
        ~DmuiHostBridge() override = default;

        DmuiHostBridge(const DmuiHostBridge&) = delete;
        DmuiHostBridge& operator=(const DmuiHostBridge&) = delete;
        DmuiHostBridge(DmuiHostBridge&&) = delete;
        DmuiHostBridge& operator=(DmuiHostBridge&&) = delete;

        bool PostPostLoad(std::span<const DmuiPageRegistration> extraPages = {}) noexcept;
        bool Initialize(std::span<const DmuiPageRegistration> extraPages = {}) noexcept
        {
            return PostPostLoad(extraPages);
        }
        void Shutdown() noexcept;

        DmuiBridgeState GetState() const noexcept;
        bool IsReady() const noexcept;
        bool IsRegistered() const noexcept;
        bool IsShutdown() const noexcept;
        const DMUI_HostAPI* GetApi() const noexcept;
        const DMUI_UIAPI* GetUiApi() const noexcept;
        uint32_t GetAbiMinor() const noexcept;
        DMUI_ClientHandle GetClientHandle() const noexcept;
        std::span<const DMUI_PageHandle> GetPageHandles() const noexcept;
        std::size_t GetPageCount() const noexcept;
        DMUI_Result GetLastResult() const noexcept;
        DMUI_UnavailableReason GetUnavailableReason() const noexcept;

        Unit Notify(const Error& error) noexcept override;

    private:
        using GetApiFn = const DMUI_HostAPI* (DMUI_CALL*)(uint32_t requestedAbiVersion) noexcept;

        static void DMUI_CALL OnHostReadyThunk(const DMUI_HostReadyInfo* info, void* userData) noexcept;
        static void DMUI_CALL OnHostUnavailableThunk(DMUI_UnavailableReason reason, void* userData) noexcept;

        bool FailRegistration(DMUI_Result result) noexcept;
        void ClearUiBindings() noexcept;
        bool HasRequiredSlots(const DMUI_HostAPI& api) const noexcept;

        DmuiDiscoveryHooks hooks_{};
        std::atomic<DmuiBridgeState> state_{DmuiBridgeState::Unavailable};
        std::atomic<bool> shutdown_{false};
        std::atomic<bool> registered_{false};
        std::atomic<const DMUI_HostAPI*> api_{nullptr};
        std::atomic<uint32_t> abiMinor_{0};
        std::atomic<DMUI_ClientHandle> clientHandle_{DMUI_INVALID_CLIENT_HANDLE};
        std::array<DMUI_PageHandle, kMaxPages> pageHandles_{};
        std::atomic<std::size_t> pageCount_{0};
        std::atomic<DMUI_Result> lastResult_{DMUI_RESULT_OK};
        std::atomic<DMUI_UnavailableReason> unavailableReason_{DMUI_UNAVAILABLE_NONE};
    };
}
