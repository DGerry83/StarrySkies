#pragma once

#include "Application/Diagnostics/IDiagnosticsSink.h"
#include "Application/Persistence/IClock.h"

namespace StarrySkies
{
    class DiagnosticsService final
    {
    public:
        DiagnosticsService(IDiagnosticsSink& sink, IClock& clock) noexcept;
        ~DiagnosticsService() = default;

        DiagnosticsService(const DiagnosticsService&) = delete;
        DiagnosticsService& operator=(const DiagnosticsService&) = delete;
        DiagnosticsService(DiagnosticsService&&) = delete;
        DiagnosticsService& operator=(DiagnosticsService&&) = delete;

        Unit Publish(RendererState renderer, CatalogState catalog, const DiagnosticsSnapshot& snapshot) noexcept;

    private:
        IDiagnosticsSink* sink_;
        IClock* clock_;
        bool hasPublished_{false};
        double lastPublishedMs_{0.0};
    };
}
