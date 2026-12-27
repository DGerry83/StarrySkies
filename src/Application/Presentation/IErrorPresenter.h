#pragma once

#include "../Persistence/Result.h"

namespace StarrySkies
{
    class IErrorPresenter
    {
    public:
        virtual ~IErrorPresenter() = default;

        virtual Unit Notify(const Error& error) noexcept = 0;
    };
}
