#pragma once
#include <chrono>
#include <cstdint>
#include <limits>

namespace tars
{
// Process-local elapsed time only. Never serialize these values.
struct TC_SteadyClock
{
    static int64_t ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    static int64_t seconds() { return ms() / 1000; }

    // Convert legacy absolute wall deadlines once, at insertion.
    static int64_t deadline(uint64_t wallDeadline, uint64_t wallNow)
    {
        const int64_t now = ms();
        if (wallDeadline <= wallNow)
            return now;
        const auto delta = wallDeadline - wallNow;
        const auto limit = (std::numeric_limits<int64_t>::max)();
        return delta > uint64_t(limit - now) ? limit : now + int64_t(delta);
    }
};
}
