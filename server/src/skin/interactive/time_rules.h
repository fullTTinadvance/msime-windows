#pragma once

#include <chrono>
#include <ctime>

namespace InteractiveSkin
{
// Civil time selects daily rules; monotonic time measures idle duration.
inline int LocalMinute()
{
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    if (::localtime_s(&local, &now) != 0)
        return -1;
#else
    if (!::localtime_r(&now, &local))
        return -1;
#endif
    return local.tm_hour * 60 + local.tm_min;
}

inline bool InDailyWindow(int minute, int start, int end)
{
    if (minute < 0 || minute >= 1440 || start < 0 || start >= 1440 ||
        end < 0 || end > 1440 || start == end)
        return false;
    return start < end ? minute >= start && minute < end
                       : minute >= start || minute < end;
}

inline bool MatchesTimeRule(int minute, int start, int end, long long idleMs, int requiredIdleMs)
{
    return InDailyWindow(minute, start, end) && idleMs >= requiredIdleMs;
}
} // namespace InteractiveSkin

