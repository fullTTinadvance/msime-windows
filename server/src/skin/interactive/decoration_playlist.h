#pragma once

#include <chrono>
#include <cstddef>
#include <random>

// Pure per-decoration scheduling policy. No window, keyboard or renderer dependencies.
class DecorationPlaylist
{
  public:
    using Clock = std::chrono::steady_clock;
    struct Sample
    {
        std::size_t index = 0;
        Clock::time_point epoch{};
        Clock::time_point deadline{};
    };

    explicit DecorationPlaylist(unsigned seed = std::random_device{}()) : random_(seed)
    {
    }

    void Configure(std::size_t count, bool random, int minMs, int maxMs)
    {
        count_ = count;
        shuffle_ = random;
        minMs_ = minMs;
        maxMs_ = maxMs;
        started_ = false;
        sample_ = {};
    }

    const Sample &Update(Clock::time_point now)
    {
        if (!started_)
        {
            started_ = true;
            Start(now);
        }
        else if (now >= sample_.deadline)
        {
            if (count_ > 1)
            {
                // Draw from all other indices, so adjacent actions never repeat.
                if (shuffle_)
                {
                    std::uniform_int_distribution<std::size_t> next(0, count_ - 2);
                    const auto index = next(random_);
                    sample_.index = index >= sample_.index ? index + 1 : index;
                }
                else
                {
                    sample_.index = (sample_.index + 1) % count_;
                }
            }
            // After a hidden window or suspend, do not replay missed transitions.
            Start(now);
        }
        return sample_;
    }

  private:
    void Start(Clock::time_point now)
    {
        sample_.epoch = now;
        std::uniform_int_distribution<int> interval(minMs_, maxMs_);
        sample_.deadline = now + std::chrono::milliseconds(interval(random_));
    }

    std::mt19937 random_;
    std::size_t count_ = 1;
    bool shuffle_ = false;
    bool started_ = false;
    int minMs_ = 3000;
    int maxMs_ = 3000;
    Sample sample_;
};

