#pragma once

#include "Result.h"

#include <cstdint>
#include <filesystem>
#include <span>

namespace StarrySkies
{
    struct SaveReceipt
    {
        std::filesystem::path Path;
        std::uintmax_t BytesWritten{0};
        bool Overwritten{false};

        bool operator==(const SaveReceipt&) const = default;
    };

    class IAtomicFileWriter
    {
    public:
        virtual ~IAtomicFileWriter() = default;

        virtual Result<SaveReceipt> WriteAtomic(
            const std::filesystem::path& path,
            std::span<const std::byte> bytes,
            bool overwrite) = 0;
    };
}
