#include "FileLogger.h"

#include <windows.h>

#include <charconv>
#include <cstring>
#include <string_view>
#include <system_error>
#include <utility>

namespace
{
    struct LineWriter
    {
        char* Data;
        std::size_t Capacity;
        std::size_t Size{0};

        bool AppendText(std::string_view text) noexcept
        {
            if (text.size() > Capacity - Size)
            {
                return false;
            }
            std::memcpy(Data + Size, text.data(), text.size());
            Size += text.size();
            return true;
        }

        template <typename T>
        bool AppendNumber(T value) noexcept
        {
            const auto result = std::to_chars(Data + Size, Data + Capacity, value);
            if (result.ec != std::errc{})
            {
                return false;
            }
            Size = static_cast<std::size_t>(result.ptr - Data);
            return true;
        }
    };

    constexpr std::string_view RendererName(StarrySkies::RendererState state) noexcept
    {
        switch (state)
        {
        case StarrySkies::RendererState::Initializing:
            return "Initializing";
        case StarrySkies::RendererState::Active:
            return "Active";
        case StarrySkies::RendererState::VanillaFallback:
            return "VanillaFallback";
        case StarrySkies::RendererState::UnsupportedRuntime:
            return "UnsupportedRuntime";
        }
        return "Unknown";
    }

    constexpr std::string_view CatalogName(StarrySkies::CatalogState state) noexcept
    {
        switch (state)
        {
        case StarrySkies::CatalogState::Loading:
            return "Loading";
        case StarrySkies::CatalogState::Ready:
            return "Ready";
        case StarrySkies::CatalogState::Failed:
            return "Failed";
        }
        return "Unknown";
    }
}

namespace StarrySkies
{
    FileLogger::FileLogger(std::filesystem::path logFilePath)
        : logFilePath_(std::move(logFilePath))
    {
    }

    FileLogger::~FileLogger()
    {
        if (fileHandle_ != nullptr)
        {
            (void)CloseHandle(static_cast<HANDLE>(fileHandle_));
            fileHandle_ = nullptr;
        }
    }

    bool FileLogger::OpenCold() noexcept
    {
        try
        {
            const std::filesystem::path parent = logFilePath_.parent_path();
            if (!parent.empty())
            {
                std::error_code ec;
                std::filesystem::create_directories(parent, ec);
                if (ec)
                {
                    return false;
                }
            }

            const HANDLE handle = CreateFileW(
                logFilePath_.c_str(),
                FILE_APPEND_DATA,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                OPEN_ALWAYS,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (handle == INVALID_HANDLE_VALUE)
            {
                return false;
            }

            fileHandle_ = static_cast<void*>(handle);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    Unit FileLogger::Publish(const DiagnosticsRecord& record) noexcept
    {
        try
        {
            if (fileHandle_ == nullptr && !OpenCold())
            {
                return Unit{};
            }

            LineWriter writer{lineBuffer_.data(), lineBuffer_.size(), 0};
            bool formatted =
                writer.AppendText("ts_ms=") &&
                writer.AppendNumber(record.TimestampMs) &&
                writer.AppendText(" seq=") &&
                writer.AppendNumber(record.Snapshot.FrameSequence) &&
                writer.AppendText(" renderer=") &&
                writer.AppendText(RendererName(record.Renderer)) &&
                writer.AppendText(" catalog=") &&
                writer.AppendText(CatalogName(record.Catalog)) &&
                writer.AppendText(" catalog_count=") &&
                writer.AppendNumber(record.Snapshot.CatalogStarCount) &&
                writer.AppendText(" target=") &&
                writer.AppendNumber(record.Snapshot.TargetWidth) &&
                writer.AppendText("x") &&
                writer.AppendNumber(record.Snapshot.TargetHeight) &&
                writer.AppendText(" device_lost=") &&
                writer.AppendText(record.Snapshot.DeviceLost ? "1" : "0");

            if (formatted && record.Snapshot.LastPlatformCodeValid)
            {
                formatted = writer.AppendText(" platform=")
                    && writer.AppendNumber(record.Snapshot.LastPlatformCode);
            }

            if (formatted)
            {
                formatted = writer.AppendText(" gpu=not measured visible=not measured\n");
            }

            if (!formatted)
            {
                return Unit{};
            }

            DWORD written = 0;
            const HANDLE handle = static_cast<HANDLE>(fileHandle_);
            const DWORD length = static_cast<DWORD>(writer.Size);
            if (WriteFile(handle, lineBuffer_.data(), length, &written, nullptr) != FALSE
                && written == length)
            {
                (void)FlushFileBuffers(handle);
            }
            return Unit{};
        }
        catch (...)
        {
            return Unit{};
        }
    }
}
