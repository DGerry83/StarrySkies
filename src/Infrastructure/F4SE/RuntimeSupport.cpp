#include "Infrastructure/F4SE/RuntimeSupport.h"

namespace StarrySkies
{
    namespace
    {
        constexpr REX::Version OgSupportedVersion{ 1, 10, 163, 0 };
        constexpr REX::Version AeSupportedVersion{ 1, 11, 240, 0 };
    }

    RuntimeSupportResult RuntimeSupport::Evaluate(REX::Version version) noexcept
    {
        if (version == OgSupportedVersion)
        {
            return RuntimeSupportResult{ RuntimeFamily::OG, RendererState::Initializing };
        }
        if (version == AeSupportedVersion)
        {
            return RuntimeSupportResult{ RuntimeFamily::AE, RendererState::Initializing };
        }
        return RuntimeSupportResult{ RuntimeFamily::Unsupported, RendererState::UnsupportedRuntime };
    }
}
