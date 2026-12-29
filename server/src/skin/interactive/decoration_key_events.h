#pragma once

#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

// Only selected skin bindings are retained, as volatile last-trigger timestamps.
// No text, key sequence, log, file or global keyboard hook.
#ifndef MSIME_ENABLE_INTERACTIVE_SKINS
#define MSIME_ENABLE_INTERACTIVE_SKINS 1
#endif

namespace DecorationKeyEvents
{
inline constexpr bool kCompiled = MSIME_ENABLE_INTERACTIVE_SKINS != 0;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;

inline unsigned ParseKey(std::string_view name)
{
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') ||
                             (name[0] >= '0' && name[0] <= '9')))
        return static_cast<unsigned>(name[0]);
    if (name == "BACKSPACE") return 0x08;
    if (name == "ENTER") return 0x0D;
    if (name == "SPACE") return 0x20;
    return 0;
}

class State
{
  public:
    bool Enabled() const noexcept
    {
        return enabled_.load(std::memory_order_relaxed);
    }

    void SetEnabled(bool enabled)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (enabled_.exchange(enabled) != enabled)
        {
            last_.fill(std::nullopt);
            ++generation_;
        }
    }

    void Configure(const std::vector<unsigned> &keys)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        keys_.reset();
        last_.fill(std::nullopt);
        ++generation_;
        for (const auto key : keys)
            if (key > 0 && key < keys_.size()) keys_.set(key);
    }

    void Reset()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        last_.fill(std::nullopt);
        ++generation_;
    }

    void Note(unsigned key, Time now)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (Enabled() && key > 0 && key < keys_.size() && keys_.test(key))
            last_[key] = now;
    }

    struct Snapshot
    {
        std::uint64_t generation = 0;
        std::array<std::optional<Time>, 256> last{};
        std::optional<Time> Latest(const std::vector<unsigned> &keys) const
        {
            std::optional<Time> latest;
            for (const auto key : keys)
                if (key > 0 && key < last.size() && last[key] && (!latest || *last[key] > *latest))
                    latest = last[key];
            return latest;
        }
    };

    Snapshot ReadSnapshot()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        Snapshot snapshot;
        snapshot.generation = generation_;
        if (Enabled())
            snapshot.last = last_;
        return snapshot;
    }

    std::optional<Time> Latest(const std::vector<unsigned> &keys)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!Enabled())
            return std::nullopt;
        std::optional<Time> latest;
        for (const auto key : keys)
            if (key > 0 && key < last_.size() && keys_.test(key) && last_[key] &&
                (!latest || *last_[key] > *latest))
                latest = last_[key];
        return latest;
    }

  private:
    std::atomic<bool> enabled_{true};
    std::mutex mutex_;
    std::bitset<256> keys_;
    std::uint64_t generation_ = 0;
    std::array<std::optional<Time>, 256> last_{};
};

inline State &Active()
{
    static State state;
    return state;
}

inline bool Playing(std::optional<Time> start, Time now, int durationMs)
{
    return start && now >= *start && now < *start + std::chrono::milliseconds(durationMs);
}
} // namespace DecorationKeyEvents

