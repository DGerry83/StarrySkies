#pragma once

namespace StarrySkies
{
    class IClock
    {
    public:
        virtual ~IClock() = default;

        virtual double NowMilliseconds() const = 0;
    };
}
