#include "SettingsSaveWorker.h"

namespace StarrySkies
{
    SettingsSaveWorker::SettingsSaveWorker(SettingsService& settings, std::chrono::milliseconds interval)
        : settings_(&settings)
        , interval_(interval)
        , thread_([this](std::stop_token stopToken) { Run(stopToken); })
    {
    }

    SettingsSaveWorker::~SettingsSaveWorker()
    {
        (void)Stop();
    }

    bool SettingsSaveWorker::Stop() noexcept
    {
        {
            const std::lock_guard lock(mutex_);
            if (stopped_)
            {
                return false;
            }
            stopped_ = true;
        }
        thread_.request_stop();
        wake_.notify_all();
        if (thread_.joinable())
        {
            thread_.join();
        }
        return settings_->Flush(true);
    }

    void SettingsSaveWorker::Run(std::stop_token stopToken) noexcept
    {
        std::unique_lock lock(mutex_);
        while (!wake_.wait_for(lock, interval_, [this, &stopToken]
        {
            return stopToken.stop_requested() || stopped_;
        }))
        {
            lock.unlock();
            (void)settings_->Flush(false);
            lock.lock();
        }
    }
}
