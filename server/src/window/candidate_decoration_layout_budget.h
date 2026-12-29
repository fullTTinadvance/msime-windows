#pragma once

#include <algorithm>

namespace CandidateDecorationLayout
{
// Preserve the requested proportions when decoration reserve cannot fit.
// The caller allocates the opaque text card first.
inline void FitPadding(float &first, float &second, float available)
{
    const float total = first + second;
    if (total > available && total > 0.0f)
    {
        const float ratio = (std::max)(0.0f, available) / total;
        first *= ratio;
        second *= ratio;
    }
}

inline float ContentWidth(float normalHostWidth, float shadowWidth, float minimumCardWidth,
                          float workWidth)
{
    return (std::min)(workWidth, (std::max)(minimumCardWidth, normalHostWidth - shadowWidth));
}
} // namespace CandidateDecorationLayout

