#pragma once

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace InteractiveSkin
{
inline constexpr std::int64_t kMaxCredit = 1000000000000LL;
inline bool ValidProgressId(const std::string &id)
{
    if (id.empty() || id.size() > 64)
        return false;
    for (const char ch : id)
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') ||
              ch == '_' || ch == '-' || ch == '.'))
            return false;
    return (id.front() >= 'a' && id.front() <= 'z') || (id.front() >= '0' && id.front() <= '9');
}

struct UnlockOffer
{
    std::string id;
    std::string label;
    std::int64_t cost = 0;
    // Zero means permanent. Positive values are wall-clock seconds from purchase.
    std::int64_t durationSeconds = 0;
};

struct ProgressionProfile
{
    std::string skinId;
    int charactersPerCredit = 1;
    bool readableOnly = true;
    std::vector<UnlockOffer> offers;
};

// The selected, validated skin publishes its opt-in profile to the stats thread.
// No I/O under this lock; no text or event history is passed through it.
class ProgressionSelection
{
  public:
    void Set(std::optional<ProgressionProfile> profile)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        profile_ = std::move(profile);
    }
    std::optional<ProgressionProfile> ForSkin(const std::string &skinId)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!profile_ || profile_->skinId != skinId)
            return std::nullopt;
        return profile_;
    }
  private:
    std::mutex mutex_;
    std::optional<ProgressionProfile> profile_;
};
inline ProgressionSelection &SelectedProgression()
{
    static ProgressionSelection selection;
    return selection;
}
} // namespace InteractiveSkin
