#include <F4SE/Impl/PCH.hpp>

#include "Composition.h"

#include "AppConfig.h"

#include <REX/Log.hpp>

namespace StarrySkies::Composition
{
    void Initialize() noexcept
    {
        REX::LogInformation("{} version {}.{}.{}.{} initialized",
            PluginName,
            VersionMajor,
            VersionMinor,
            VersionPatch,
            VersionBuild);
    }
}
