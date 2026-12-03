#pragma once

#include <array>
#include <bitset>
#include <chrono>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

// Only selected skin bindings are retained, as volatile last-trigger timestamps.
// No text, key sequence, log, file or global keyboard hook.
namespace DecorationKeyEvents
{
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
    void Configure(const std::vector<unsigned> &keys)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        keys_.reset();
        last_.fill(std::nullopt);
        for (const auto key : keys)
            if (key > 0 && key < keys_.size()) keys_.set(key);
    }

    void Reset()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        last_.fill(std::nullopt);
    }

    void Note(unsigned key, Time now)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (key > 0 && key < keys_.size() && keys_.test(key))
            last_[key] = now;
    }

    std::optional<Time> Latest(const std::vector<unsigned> &keys)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::optional<Time> latest;
        for (const auto key : keys)
            if (key > 0 && key < last_.size() && keys_.test(key) && last_[key] &&
                (!latest || *last_[key] > *latest))
                latest = last_[key];
        return latest;
    }

  private:
    std::mutex mutex_;
    std::bitset<256> keys_;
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
