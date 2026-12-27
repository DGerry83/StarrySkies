#pragma once

#include "../../Core/Catalog/Catalog.h"
#include "../Persistence/Result.h"

#include <optional>

namespace StarrySkies
{
    class IUiPreview
    {
    public:
        IUiPreview() = default;
        virtual ~IUiPreview() = default;

        IUiPreview(const IUiPreview&) = delete;
        IUiPreview& operator=(const IUiPreview&) = delete;
        IUiPreview(IUiPreview&&) = delete;
        IUiPreview& operator=(IUiPreview&&) = delete;

        virtual Result<Unit> ShowPreview(const Catalog& catalog) = 0;
        virtual Result<Unit> RevertPreview(const Catalog& previousCatalog) = 0;
        virtual Unit ShowProgress(std::optional<double> progress) noexcept = 0;
    };
}
