#include "Infrastructure/Persistence/SettingsSaveWorker.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <mutex>
#include <string_view>
#include <thread>

namespace
{
    using namespace StarrySkies;

    class FakeRepository final : public ISettingsRepository
    {
    public:
        Result<SettingsSnapshot> Load(const std::filesystem::path&) const override
        {
            Error error{};
            error.Code = ErrorCode::NotFound;
            return Result<SettingsSnapshot>::Failure(error);
        }

        Result<SaveReceipt> Save(const std::filesystem::path&, const SettingsSnapshot& snapshot) const override
        {
            const std::lock_guard lock(mutex_);
            ++saves_;
            last_ = snapshot;
            return Result<SaveReceipt>::Success(SaveReceipt{});
        }

        Result<BackupReceipt> Backup(const std::filesystem::path&) const override
        {
            return Result<BackupReceipt>::Success(BackupReceipt{});
        }

        int Saves() const noexcept
        {
            const std::lock_guard lock(mutex_);
            return saves_;
        }

        mutable std::mutex mutex_;
        mutable int saves_{0};
        mutable SettingsSnapshot last_{};
    };

    class FakeClock final : public IClock
    {
    public:
        double NowMilliseconds() const override
        {
            return now_.load();
        }

        std::atomic<double> now_{1000.0};
    };

    int failures = 0;

    void Expect(bool condition, std::string_view message)
    {
        if (!condition)
        {
            ++failures;
            std::cerr << "FAIL: " << message << '\n';
        }
    }

    void PeriodicFlush()
    {
        FakeRepository repository;
        FakeClock clock;
        SettingsService settings(repository, clock);
        RenderSettings edited{};
        edited.Exposure = 4.0F;
        Expect(settings.UpdateRenderSettings(edited), "edit accepted");
        clock.now_ = 2000.0;
        {
            SettingsSaveWorker worker(settings, std::chrono::milliseconds{5});
            for (int index = 0; index < 200 && repository.Saves() == 0; ++index)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds{5});
            }
            Expect(repository.Saves() > 0, "periodic worker flushes debounced settings");
        }
        Expect(settings.GetSnapshotCopy().Render.Exposure == 4.0F, "periodic flush preserves edited value");
    }

    void ForcedStopFlush()
    {
        FakeRepository repository;
        FakeClock clock;
        SettingsService settings(repository, clock);
        clock.now_ = 0.0;
        RenderSettings edited{};
        edited.Exposure = 5.0F;
        Expect(settings.UpdateRenderSettings(edited), "second edit accepted");
        SettingsSaveWorker worker(settings, std::chrono::hours{1});
        std::this_thread::sleep_for(std::chrono::milliseconds{20});
        Expect(repository.Saves() == 0, "debounce prevents early background save");
        Expect(worker.Stop(), "stop forces pending save");
        Expect(repository.Saves() == 1, "forced stop saves exactly once");
        Expect(!worker.Stop(), "second stop is idempotent");
    }

    void ConcurrentAccess()
    {
        FakeRepository repository;
        FakeClock clock;
        SettingsService settings(repository, clock);
        SettingsSaveWorker worker(settings, std::chrono::milliseconds{1});
        for (int index = 0; index < 200; ++index)
        {
            clock.now_ = 1000.0 + index;
            RenderSettings edited{};
            edited.Exposure = -2.0F + static_cast<float>(index % 100) * 0.1F;
            Expect(settings.UpdateRenderSettings(edited), "concurrent edit accepted");
            const RenderSettings read = settings.GetRenderSettings();
            Expect(read.Exposure >= -2.0F && read.Exposure <= 8.0F, "locked read is valid");
        }
        (void)worker.Stop();
        Expect(repository.Saves() > 0, "concurrent edits eventually save");
        Expect(std::fabs(settings.GetSnapshotCopy().Render.Exposure - 7.9F) < 0.0001F,
            "last valid edit survives worker stop");
    }
}

int main()
{
    PeriodicFlush();
    ForcedStopFlush();
    ConcurrentAccess();
    std::cout << "SettingsSaveWorkerTests: 3 cases, failures=" << failures << '\n';
    return failures == 0 ? 0 : 1;
}
