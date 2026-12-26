#pragma once

#include "Application/Persistence/IClock.h"

namespace StarrySkies
{
    class MonotonicClock final : public IClock
    {
    public:
        double NowMilliseconds() const override;
    };
}
