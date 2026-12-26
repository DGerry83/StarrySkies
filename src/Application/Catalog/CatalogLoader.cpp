#include "CatalogLoader.h"

#include "../../Core/Catalog/CatalogValidator.h"

#include <utility>

namespace StarrySkies
{
    CatalogLoader::CatalogLoader(ICatalogRepository& repository) noexcept
        : repository_(&repository)
    {
    }

    CatalogLoadState CatalogLoader::Load(const std::filesystem::path& path)
    {
        Result<Catalog> loaded = repository_->Load(path);
        if (!loaded.HasValue())
        {
            Error error = loaded.Error();
            if (!error.Path.has_value())
            {
                error.Path = path;
            }
            state_.Status = CatalogState::Failed;
            state_.Error = std::move(error);
            return state_;
        }

        const ValidationResult validation = CatalogValidator::Validate(loaded.Value());
        if (!validation.IsValid())
        {
            const ValidationError& first = validation.Errors.front();
            Error error;
            error.Code = ErrorCode::InvalidArgument;
            error.Message = first.Message;
            error.Path = path;
            error.Field = first.Field;
            state_.Status = CatalogState::Failed;
            state_.Error = std::move(error);
            return state_;
        }

        Catalog published = std::move(loaded.Value());
        ++nextSequence_;
        if (nextSequence_ == 0)
        {
            ++nextSequence_;
        }
        published.Id = CatalogId{0, nextSequence_};

        state_.PreviousCatalog = state_.ActiveCatalog;
        state_.ActiveCatalog = std::move(published);
        state_.Error = std::nullopt;
        state_.Status = CatalogState::Ready;
        return state_;
    }
}
