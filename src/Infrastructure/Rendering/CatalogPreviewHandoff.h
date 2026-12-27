#pragma once

#include "Application/Presentation/IUiPreview.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>

namespace StarrySkies
{
    class CatalogPreviewHandoff final : public IUiPreview
    {
    public:
        enum class Kind : std::uint8_t
        {
            Show = 0,
            Revert = 1
        };

        struct PendingRequest
        {
            Kind RequestKind{Kind::Show};
            Catalog CatalogValue{};
            std::uint64_t Sequence{0};
        };

        CatalogPreviewHandoff() = default;
        ~CatalogPreviewHandoff() override;

        CatalogPreviewHandoff(const CatalogPreviewHandoff&) = delete;
        CatalogPreviewHandoff& operator=(const CatalogPreviewHandoff&) = delete;
        CatalogPreviewHandoff(CatalogPreviewHandoff&&) = delete;
        CatalogPreviewHandoff& operator=(CatalogPreviewHandoff&&) = delete;

        Result<Unit> ShowPreview(const Catalog& catalog) override;
        Result<Unit> RevertPreview(const Catalog& previousCatalog) override;
        Unit ShowProgress(std::optional<double> progress) noexcept override;

        bool ConsumePending(PendingRequest& out) noexcept;
        std::optional<double> GetProgress() const noexcept;
        void Shutdown() noexcept;
        bool IsShutdown() const noexcept;

    private:
        Result<Unit> Enqueue(Kind kind, const Catalog& catalog);

        std::atomic<bool> shutdown_{false};
        mutable std::mutex mutex_{};
        bool hasPending_{false};
        PendingRequest pending_{};
        std::uint64_t nextSequence_{0};
        std::optional<double> progress_{};
    };
}
