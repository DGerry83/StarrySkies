#include "CatalogPreviewHandoff.h"

#include <utility>

namespace StarrySkies
{
    namespace
    {
        Error MakeHandoffError(ErrorCode code, const char* message)
        {
            Error error{};
            error.Code = code;
            error.Message = message;
            return error;
        }
    }

    CatalogPreviewHandoff::~CatalogPreviewHandoff()
    {
        Shutdown();
    }

    Result<Unit> CatalogPreviewHandoff::Enqueue(Kind kind, const Catalog& catalog)
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (shutdown_.load(std::memory_order_acquire))
            {
                return Result<Unit>::Failure(
                    MakeHandoffError(ErrorCode::Cancelled, "Preview handoff is shut down."));
            }

            pending_.CatalogValue = catalog;
            pending_.RequestKind = kind;
            ++nextSequence_;
            if (nextSequence_ == 0)
            {
                nextSequence_ = 1;
            }
            pending_.Sequence = nextSequence_;
            hasPending_ = true;
            return Result<Unit>::Success(Unit{});
        }
        catch (...)
        {
            return Result<Unit>::Failure(
                MakeHandoffError(ErrorCode::Unknown, "Preview handoff request failed."));
        }
    }

    Result<Unit> CatalogPreviewHandoff::ShowPreview(const Catalog& catalog)
    {
        return Enqueue(Kind::Show, catalog);
    }

    Result<Unit> CatalogPreviewHandoff::RevertPreview(const Catalog& previousCatalog)
    {
        return Enqueue(Kind::Revert, previousCatalog);
    }

    Unit CatalogPreviewHandoff::ShowProgress(std::optional<double> progress) noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!shutdown_.load(std::memory_order_acquire))
            {
                progress_ = progress;
            }
        }
        catch (...)
        {
        }
        return Unit{};
    }

    bool CatalogPreviewHandoff::ConsumePending(PendingRequest& out) noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (shutdown_.load(std::memory_order_acquire) || !hasPending_)
            {
                return false;
            }

            out.RequestKind = pending_.RequestKind;
            out.CatalogValue = std::move(pending_.CatalogValue);
            out.Sequence = pending_.Sequence;

            pending_.CatalogValue = Catalog{};
            pending_.Sequence = 0;
            hasPending_ = false;
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    std::optional<double> CatalogPreviewHandoff::GetProgress() const noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return progress_;
        }
        catch (...)
        {
            return std::nullopt;
        }
    }

    void CatalogPreviewHandoff::Shutdown() noexcept
    {
        try
        {
            std::lock_guard<std::mutex> lock(mutex_);
            shutdown_.store(true, std::memory_order_release);
            hasPending_ = false;
            pending_.CatalogValue = Catalog{};
            pending_.Sequence = 0;
            progress_.reset();
        }
        catch (...)
        {
            shutdown_.store(true, std::memory_order_release);
        }
    }

    bool CatalogPreviewHandoff::IsShutdown() const noexcept
    {
        return shutdown_.load(std::memory_order_acquire);
    }
}
