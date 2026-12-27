#pragma once

#include <span>
#include <string_view>

namespace StarrySkies::DmuiStrings
{
    struct Entry
    {
        std::string_view Key;
        std::string_view TextKey;
        std::string_view English;
    };

    inline constexpr std::string_view kOwner = "StarrySkies";
    inline constexpr std::string_view kClientDisplayKey = "$app.name";
    inline constexpr std::string_view kRenderingPageDisplayKey = "$page.rendering";

    std::span<const Entry> All() noexcept;
    std::string_view English(std::string_view key) noexcept;
    std::string_view TranslationKey(std::string_view key) noexcept;
    const char* EnglishCStr(std::string_view key) noexcept;
    const char* TranslationKeyCStr(std::string_view key) noexcept;
}
