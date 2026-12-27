#pragma once

#include "Application/Settings/SettingsService.h"

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace StarrySkies
{
    class SettingsSaveWorker final
    {
    public:
        explicit SettingsSaveWorker(
            SettingsService& settings,
            std::chrono::milliseconds interval = std::chrono::milliseconds{100});
        ~SettingsSaveWorker();

        SettingsSaveWorker(const SettingsSaveWorker&) = delete;
        SettingsSaveWorker& operator=(const SettingsSaveWorker&) = delete;
        SettingsSaveWorker(SettingsSaveWorker&&) = delete;
        SettingsSaveWorker& operator=(SettingsSaveWorker&&) = delete;

        bool Stop() noexcept;

    private:
        void Run(std::stop_token stopToken) noexcept;

        SettingsService* settings_;
        std::chrono::milliseconds interval_;
        std::mutex mutex_;
        std::condition_variable wake_;
        std::jthread thread_;
        bool stopped_{false};
    };
}
