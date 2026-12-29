#pragma once

#include "skin/interactive/decoration_key_events.h"
#include "skin/interactive/decoration_playlist.h"
#include "skin/interactive/typing_speed.h"
#include "skin/interactive/time_rules.h"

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
    {
        DecorationKeyEvents::Active().SetEnabled(enabled);
        if (!enabled)
            Activity().Configure(false);
    }
}

inline void ConfigureKeys(const std::vector<unsigned> &keys)
{
    if constexpr (kCompiled)
        DecorationKeyEvents::Active().Configure(keys);
}

inline void ConfigureSpeed(bool active)
{
    if constexpr (kCompiled)
        Activity().Configure(active && Enabled());
}

inline void ResetKeys()
{
    if (Enabled())
    {
        DecorationKeyEvents::Active().Reset();
        Activity().Reset();
    }
}

inline void NoteKey(unsigned key)
{
    if (Enabled())
    {
        const auto now = Clock::now();
        DecorationKeyEvents::Active().Note(key, now);
        if (IsTypingKey(key))
            Activity().Note(now);
    }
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
        std::optional<double> elapsedMs;
        double rate = 1.0;
    };

    std::vector<std::wstring> animationPaths;
    std::optional<DecorationPlaylist> playlist;
    std::vector<unsigned> triggerKeys;
    std::wstring triggerPath;
    int triggerDurationMs = 0;
    int speedWindowMs = 4000;
    int speedIdleMs = 5000;
    std::vector<unsigned> speedThresholds;
    std::vector<double> speedRates;
    std::vector<std::wstring> speedPaths;
    struct SpeedInterrupt
    {
        std::vector<unsigned> keys;
        std::wstring path;
        int durationMs = 0;
        bool restartOnRepeat = false;
    };
    std::optional<std::size_t> activeInterrupt;
    std::optional<std::uint64_t> interruptGeneration;
    std::optional<Clock::time_point> lastInterruptEvent;
    Clock::time_point interruptEpoch{};
    std::vector<SpeedInterrupt> speedInterrupts;
    struct TimeRule
    {
        int startMinute = 0;
        int endMinute = 0;
        int idleMs = 0;
        std::wstring path;
    };
    std::vector<TimeRule> timeRules;
    std::optional<std::size_t> lastRule;
    Clock::time_point ruleEpoch{};
    std::optional<Frame> ResolveTime(Clock::time_point now, int minute)
    {
        if (timeRules.empty())
            return std::nullopt;
        const auto idle = Activity().IdleMilliseconds(now);
        const auto deadline = now + std::chrono::milliseconds(250);
        for (std::size_t i = 0; i < timeRules.size(); ++i)
        {
            const auto &rule = timeRules[i];
            if (MatchesTimeRule(minute, rule.startMinute, rule.endMinute, idle, rule.idleMs))
            {
                if (!lastRule || *lastRule != i)
                    ruleEpoch = now;
                lastRule = i;
                return Frame{&rule.path, ruleEpoch, deadline};
            }
        }
        lastRule.reset();
        return Frame{nullptr, now, deadline};
    }
    PlaybackPhase phase;
    std::optional<std::size_t> lastSpeedImage;

    std::optional<Frame> Resolve(Clock::time_point now, bool animationsEnabled)
    {
        if (!animationsEnabled || !Enabled())
        {
            phase.Reset();
            lastSpeedImage.reset();
            lastRule.reset();
            activeInterrupt.reset();
            interruptGeneration.reset();
            lastInterruptEvent.reset();
            return std::nullopt;
        }
        const auto timed = timeRules.empty() ? std::nullopt : ResolveTime(now, LocalMinute());
        if (!speedRates.empty() && !speedPaths.empty())
        {
            const auto level = SpeedLevel(Activity().Count(now, speedWindowMs, speedIdleMs), speedThresholds);
            const auto image = speedPaths.size() == 1 ? 0 : level;
            const double rate = speedRates[level];
            const bool changed = lastSpeedImage && *lastSpeedImage != image;
            const double elapsed = phase.Update(now, rate, changed);
            lastSpeedImage = image;
            const SpeedInterrupt *active = nullptr;
            std::optional<Clock::time_point> latest;
            // Read all action timestamps under one lock. A reset/client
            // switch between renders must never carry the previous action's epoch.
            if (!speedInterrupts.empty())
            {
                const auto snapshot = DecorationKeyEvents::Active().ReadSnapshot();
                if (!interruptGeneration || *interruptGeneration != snapshot.generation)
                {
                    activeInterrupt.reset();
                    lastInterruptEvent.reset();
                    interruptGeneration = snapshot.generation;
                }
                for (const auto &interrupt : speedInterrupts)
                {
                    const auto start = snapshot.Latest(interrupt.keys);
                    if (start && (!latest || *start > *latest))
                    {
                        latest = start;
                        active = &interrupt;
                    }
                }
            }
            // A later interrupt supersedes an earlier one; do not resume older actions.
            if (active && DecorationKeyEvents::Playing(latest, now, active->durationMs))
            {
                const auto duration = std::chrono::milliseconds(active->durationMs);
                const auto index = static_cast<std::size_t>(active - speedInterrupts.data());
                // Repeated keys extend the active interval, but do not rewind the
                // image clock unless the skin explicitly requests restart.
                if (active->restartOnRepeat || !activeInterrupt || *activeInterrupt != index ||
                    !lastInterruptEvent || *latest < *lastInterruptEvent ||
                    *latest >= *lastInterruptEvent + duration)
                    interruptEpoch = *latest;
                activeInterrupt = index;
                lastInterruptEvent = latest;
                const auto end = *latest + duration;
                return Frame{&active->path, interruptEpoch, (std::min)(end, now + std::chrono::milliseconds(50))};
            }
            activeInterrupt.reset();
            lastInterruptEvent.reset();
            if (timed && timed->path)
                return timed;
            return Frame{&speedPaths[image], now, now + std::chrono::milliseconds(50), elapsed, rate};
        }
        if (timed)
            return timed;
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

