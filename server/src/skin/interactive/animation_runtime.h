#pragma once

#include "skin/interactive/decoration_key_events.h"
#include "skin/interactive/decoration_playlist.h"

#include <optional>
#include <string>
#include <vector>

namespace InteractiveSkin
{
inline constexpr bool kCompiled = DecorationKeyEvents::kCompiled;
using Clock = DecorationKeyEvents::Clock;

inline bool Enabled() noexcept
{
    if constexpr (!kCompiled)
        return false;
    return DecorationKeyEvents::Active().Enabled();
}

inline void SetEnabled(bool enabled)
{
    if constexpr (kCompiled)
        DecorationKeyEvents::Active().SetEnabled(enabled);
}

inline void ConfigureKeys(const std::vector<unsigned> &keys)
{
    if constexpr (kCompiled)
        DecorationKeyEvents::Active().Configure(keys);
}

inline void ResetKeys()
{
    if (Enabled())
        DecorationKeyEvents::Active().Reset();
}

inline void NoteKey(unsigned key)
{
    if (Enabled())
        DecorationKeyEvents::Active().Note(key, Clock::now());
}

// No rendering, IPC or configuration dependencies. The host consumes this
// decision using its ordinary image cache and animation timer.
struct DecorationAnimation
{
    struct Frame
    {
        const std::wstring *path = nullptr;
        Clock::time_point epoch{};
        Clock::time_point deadline{};
    };

    std::vector<std::wstring> animationPaths;
    std::optional<DecorationPlaylist> playlist;
    std::vector<unsigned> triggerKeys;
    std::wstring triggerPath;
    int triggerDurationMs = 0;

    std::optional<Frame> Resolve(Clock::time_point now, bool animationsEnabled)
    {
        if (!animationsEnabled || !Enabled())
            return std::nullopt;
        if (!triggerKeys.empty())
        {
            Frame frame;
            frame.deadline = now + std::chrono::milliseconds(50);
            const auto start = DecorationKeyEvents::Active().Latest(triggerKeys);
            if (DecorationKeyEvents::Playing(start, now, triggerDurationMs))
            {
                frame.path = &triggerPath;
                frame.epoch = *start;
                const auto end = *start + std::chrono::milliseconds(triggerDurationMs);
                if (end < frame.deadline)
                    frame.deadline = end;
            }
            return frame;
        }
        if (playlist && !animationPaths.empty())
        {
            const auto &sample = playlist->Update(now);
            return Frame{&animationPaths[sample.index], sample.epoch, sample.deadline};
        }
        return std::nullopt;
    }
};
} // namespace InteractiveSkin
