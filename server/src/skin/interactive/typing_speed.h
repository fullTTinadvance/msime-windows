#pragma once

#include <array>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

namespace InteractiveSkin
{
using SpeedClock = std::chrono::steady_clock;

// Bounded aggregate counts in 100ms buckets; no key identity, text or event history.
class TypingActivity
{
  public:
    void Configure(bool active)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (active_ != active)
        {
            active_ = active;
            Clear();
        }
    }
    void Reset()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        Clear();
    }
    void Note(SpeedClock::time_point now)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!active_)
            return;
        const auto tick = Tick(now);
        auto &bucket = buckets_[Index(tick)];
        if (bucket.tick != tick)
            bucket = {tick, 0};
        if (bucket.count < 10000)
            ++bucket.count;
        last_ = now;
    }
    long long IdleMilliseconds(SpeedClock::time_point now)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!active_)
            return 0;
        if (!idleBaseline_)
            idleBaseline_ = now;
        const auto since = last_.value_or(*idleBaseline_);
        return now >= since ? std::chrono::duration_cast<std::chrono::milliseconds>(now - since).count() : 0;
    }
    unsigned Count(SpeedClock::time_point now, int windowMs, int idleMs)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!active_ || !last_ || now < *last_ ||
            now - *last_ >= std::chrono::milliseconds(idleMs))
            return 0;
        const auto tick = Tick(now);
        const auto cutoff = Tick(now - std::chrono::milliseconds(windowMs));
        unsigned count = 0;
        for (const auto &bucket : buckets_)
            if (bucket.tick > cutoff && bucket.tick <= tick)
                count += bucket.count;
        return count;
    }
  private:
    static constexpr std::size_t kBuckets = 101;
    struct Bucket
    {
        std::int64_t tick = 0;
        unsigned count = 0;
    };
    static std::int64_t Tick(SpeedClock::time_point t)
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(t.time_since_epoch()).count() / 100;
    }
    static std::size_t Index(std::int64_t tick)
    {
        return static_cast<std::size_t>((tick % static_cast<std::int64_t>(kBuckets) +
            static_cast<std::int64_t>(kBuckets)) % static_cast<std::int64_t>(kBuckets));
    }
    void Clear()
    {
        buckets_.fill(Bucket{});
        last_.reset();
        idleBaseline_.reset();
    }
    std::mutex mutex_;
    bool active_ = false;
    std::array<Bucket, kBuckets> buckets_{};
    std::optional<SpeedClock::time_point> last_;
    std::optional<SpeedClock::time_point> idleBaseline_;
};

inline TypingActivity &Activity()
{
    static TypingActivity activity;
    return activity;
}

inline bool IsTypingKey(unsigned key)
{
    return (key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9') ||
           key == 0x08 || key == 0x0D;
}

inline std::size_t SpeedLevel(unsigned count, const std::vector<unsigned> &thresholds)
{
    return static_cast<std::size_t>(std::upper_bound(thresholds.begin(), thresholds.end(), count) -
                                    thresholds.begin());
}

// Integrate elapsed time using the previous rate, then adopt the new rate.
// This preserves the current frame at a speed transition instead of restarting.
class PlaybackPhase
{
  public:
    double Update(SpeedClock::time_point now, double rate, bool restart = false)
    {
        if (!last_ || restart)
            elapsedMs_ = 0.0;
        else if (now > *last_)
            elapsedMs_ += std::chrono::duration<double, std::milli>(now - *last_).count() * rate_;
        last_ = now;
        rate_ = rate;
        return elapsedMs_;
    }
    void Reset()
    {
        last_.reset();
        elapsedMs_ = 0.0;
        rate_ = 1.0;
    }
  private:
    std::optional<SpeedClock::time_point> last_;
    double elapsedMs_ = 0.0;
    double rate_ = 1.0;
};
} // namespace InteractiveSkin

