#pragma once

#include "Application/Persistence/IFileSystem.h"
#include "Application/Settings/ISettingsRepository.h"

namespace StarrySkies
{
    class JsonSettingsRepository final : public ISettingsRepository
    {
    public:
        JsonSettingsRepository(IFileSystem& fileSystem, IAtomicFileWriter& writer) noexcept;

        Result<SettingsSnapshot> Load(const std::filesystem::path& path) const override;
        Result<SaveReceipt> Save(const std::filesystem::path& path, const SettingsSnapshot& snapshot) const override;
        Result<BackupReceipt> Backup(const std::filesystem::path& path) const override;

    private:
        IFileSystem* fileSystem_;
        IAtomicFileWriter* writer_;
    };
}
