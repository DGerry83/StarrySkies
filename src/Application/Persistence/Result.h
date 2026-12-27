#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>

namespace StarrySkies
{
    enum class ErrorCode
    {
        Unknown,
        InvalidArgument,
        NotFound,
        AlreadyExists,
        PermissionDenied,
        OutsideRoot,
        ReadOnlyRoot,
        NotDirectory,
        IsDirectory,
        OverwriteRefused,
        TempCreateFailed,
        WriteFailed,
        FlushFailed,
        CloseFailed,
        ReplaceFailed,
        DeleteFailed,
        CanonicalizeFailed,
        Cancelled
    };

    struct Error
    {
        ErrorCode Code{ErrorCode::Unknown};
        std::string Message;
        std::optional<std::filesystem::path> Path;
        std::optional<std::string> Field;
        std::optional<std::int64_t> PlatformCode;
        std::optional<std::size_t> SourceLine;

        bool operator==(const Error&) const = default;
    };

    struct Unit
    {
        bool operator==(const Unit&) const = default;
    };

    template <typename T>
    class Result
    {
    public:
        static Result Success(T value)
        {
            return Result(std::move(value));
        }

        static Result Failure(StarrySkies::Error error)
        {
            return Result(std::move(error));
        }

        bool HasValue() const noexcept
        {
            return std::holds_alternative<T>(storage_);
        }

        bool HasError() const noexcept
        {
            return std::holds_alternative<StarrySkies::Error>(storage_);
        }

        T& Value()
        {
            assert(HasValue());
            return std::get<T>(storage_);
        }

        const T& Value() const
        {
            assert(HasValue());
            return std::get<T>(storage_);
        }

        StarrySkies::Error& Error()
        {
            assert(HasError());
            return std::get<StarrySkies::Error>(storage_);
        }

        const StarrySkies::Error& Error() const
        {
            assert(HasError());
            return std::get<StarrySkies::Error>(storage_);
        }

    private:
        explicit Result(T value)
            : storage_(std::move(value))
        {
        }

        explicit Result(StarrySkies::Error error)
            : storage_(std::move(error))
        {
        }

        std::variant<T, StarrySkies::Error> storage_;
    };
}
