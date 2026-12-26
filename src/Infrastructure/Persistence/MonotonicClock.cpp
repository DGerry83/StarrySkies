#include "MonotonicClock.h"

#include <chrono>

namespace StarrySkies
{
    double MonotonicClock::NowMilliseconds() const
    {
        const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
        return std::chrono::duration<double, std::milli>(elapsed).count();
    }
}
