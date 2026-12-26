#pragma once

#include "Application/Diagnostics/IDiagnosticsSink.h"

#include <array>
#include <filesystem>

namespace StarrySkies
{
    class FileLogger final : public IDiagnosticsSink
    {
    public:
        explicit FileLogger(std::filesystem::path logFilePath);
        ~FileLogger() override;

        FileLogger(const FileLogger&) = delete;
        FileLogger& operator=(const FileLogger&) = delete;
        FileLogger(FileLogger&&) = delete;
        FileLogger& operator=(FileLogger&&) = delete;

        Unit Publish(const DiagnosticsRecord& record) noexcept override;

    private:
        bool OpenCold() noexcept;

        std::filesystem::path logFilePath_;
        void* fileHandle_{nullptr};
        std::array<char, 1024> lineBuffer_{};
    };
}
