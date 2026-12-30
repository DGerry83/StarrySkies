#pragma once

#include "../../Core/Generation/GenerationRecipe.h"
#include "../../Core/Rendering/RenderSettings.h"
#include "../Persistence/IAtomicFileWriter.h"
#include "../Persistence/Result.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace StarrySkies
{
    struct UiState
    {
        int Scale = 100;
        bool PreviewVisible = false;
        int PreviewPanelWidth = 420;
        std::string CurrentPage = "page.rendering";
        std::optional<std::filesystem::path> SelectedCatalog{};

        bool operator==(const UiState&) const = default;
    };

    struct SettingsSnapshot
    {
        int SchemaVersion = 1;
        RenderSettings Render{};
        std::filesystem::path ActiveCatalogPath{};
        UiState Ui{};
        bool DetailedGpuDiagnostics = false;
        bool DiagnosticLogging = false;
        GenerationRecipe Recipe{};

        bool operator==(const SettingsSnapshot&) const = default;
    };

    struct BackupReceipt
    {
        std::filesystem::path SourcePath;
        std::filesystem::path BackupPath;
        std::uintmax_t BytesWritten = 0;
        bool Overwritten = false;

        bool operator==(const BackupReceipt&) const = default;
    };

    class ISettingsRepository
    {
    public:
        virtual ~ISettingsRepository() = default;

        virtual Result<SettingsSnapshot> Load(const std::filesystem::path& path) const = 0;
        virtual Result<SaveReceipt> Save(const std::filesystem::path& path, const SettingsSnapshot& snapshot) const = 0;
        virtual Result<BackupReceipt> Backup(const std::filesystem::path& path) const = 0;
    };
}
