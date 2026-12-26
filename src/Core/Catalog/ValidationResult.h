#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace StarrySkies
{
    struct ValidationError
    {
        std::string Field;
        std::string Message;
        std::optional<std::size_t> StarIndex;

        bool operator==(const ValidationError&) const = default;
    };

    struct ValidationResult
    {
        std::vector<ValidationError> Errors;
        std::size_t RejectedCount{0};
        std::size_t AcceptedCount{0};

        bool IsValid() const noexcept { return Errors.empty(); }
        bool HasErrors() const noexcept { return !Errors.empty(); }
        std::size_t ErrorCount() const noexcept { return Errors.size(); }

        bool operator==(const ValidationResult&) const = default;
    };
}
