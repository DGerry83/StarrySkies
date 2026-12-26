#include "DiagnosticsService.h"

namespace
{
    constexpr double kPublishIntervalMs = 1000.0;
}

namespace StarrySkies
{
    DiagnosticsService::DiagnosticsService(IDiagnosticsSink& sink, IClock& clock) noexcept
        : sink_(&sink)
        , clock_(&clock)
    {
    }

    Unit DiagnosticsService::Publish(
        RendererState renderer,
        CatalogState catalog,
        const DiagnosticsSnapshot& snapshot) noexcept
    {
        const double nowMs = clock_->NowMilliseconds();
        if (hasPublished_ && (nowMs - lastPublishedMs_) < kPublishIntervalMs)
        {
            return Unit{};
        }

        DiagnosticsRecord record{};
        record.Snapshot = snapshot;
        record.Renderer = renderer;
        record.Catalog = catalog;
        record.TimestampMs = nowMs;

        try
        {
            (void)sink_->Publish(record);
            hasPublished_ = true;
            lastPublishedMs_ = nowMs;
        }
        catch (...)
        {
        }

        return Unit{};
    }
}
