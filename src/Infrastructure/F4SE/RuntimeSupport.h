#pragma once

#include "Core/State/RendererState.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <future>
#include <ios>
#include <iostream>
#include <iterator>
#include <limits>
#include <locale>
#include <memory>
#include <ostream>
#include <print>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace REX
{
    using namespace std::literals;
}

namespace REL
{
    using namespace std::literals;
}

#include <fmt/format.h>
#include <fmt/xchar.h>

#include <REX/Float.hpp>
#include <REX/Version.hpp>

namespace StarrySkies
{
    enum class RuntimeFamily
    {
        OG = 0,
        AE = 1,
        Unsupported = 2
    };

    struct RuntimeSupportResult
    {
        RuntimeFamily Family = RuntimeFamily::Unsupported;
        RendererState State = RendererState::UnsupportedRuntime;

        [[nodiscard]] constexpr bool CanInstallOgType5Hook() const noexcept
        {
            return Family == RuntimeFamily::OG
                && State == RendererState::Initializing;
        }

        [[nodiscard]] constexpr bool CanInstallType5Hook() const noexcept
        {
            return (Family == RuntimeFamily::OG || Family == RuntimeFamily::AE)
                && State == RendererState::Initializing;
        }

        [[nodiscard]] constexpr bool CanInstallPostUpscaleHook() const noexcept
        {
            return Family == RuntimeFamily::OG
                && State == RendererState::Initializing;
        }

        [[nodiscard]] constexpr bool operator==(const RuntimeSupportResult&) const noexcept = default;
    };

    struct RuntimeSupport final
    {
        [[nodiscard]] static RuntimeSupportResult Evaluate(REX::Version version) noexcept;
    };
}
