#pragma once

#include "ICatalogRepository.h"
#include "../../Core/State/CatalogState.h"
#include "../Persistence/Result.h"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace StarrySkies
{
    struct CatalogLoadState
    {
        CatalogState Status{CatalogState::Loading};
        std::optional<Catalog> ActiveCatalog;
        std::optional<Catalog> PreviousCatalog;
        std::optional<StarrySkies::Error> Error;

        bool operator==(const CatalogLoadState&) const = default;
    };

    class CatalogLoader
    {
    public:
        explicit CatalogLoader(ICatalogRepository& repository) noexcept;

        CatalogLoadState Load(const std::filesystem::path& path);

    private:
        ICatalogRepository* repository_;
        std::uint64_t nextSequence_{0};
        CatalogLoadState state_{};
    };
}
