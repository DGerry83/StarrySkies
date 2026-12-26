#pragma once

#include "Application/Rendering/IRenderBackend.h"
#include "Core/State/CatalogState.h"
#include "Core/State/RendererState.h"

#include <type_traits>

namespace StarrySkies
{
    struct DiagnosticsRecord
    {
        DiagnosticsSnapshot Snapshot{};
        RendererState Renderer{RendererState::Initializing};
        CatalogState Catalog{CatalogState::Loading};
        double TimestampMs{0.0};
    };

    static_assert(std::is_trivially_copyable_v<DiagnosticsRecord>);

    class IDiagnosticsSink
    {
    public:
        virtual ~IDiagnosticsSink() = default;

        virtual Unit Publish(const DiagnosticsRecord& record) = 0;
    };
}
