#include "tests/includes/test_framework.h"
#include "skin/interactive/animation_runtime.h"
#include "window/candidate_decoration_layout_budget.h"

using namespace std::chrono_literals;
using namespace InteractiveSkin;

namespace
{
struct RuntimeScope
{
    RuntimeScope()
    {
        SetEnabled(true);
        ConfigureKeys({8, 13, 65});
        ConfigureSpeed(true);
        ResetKeys();
    }
    ~RuntimeScope()
    {
        ConfigureSpeed(false);
        ConfigureKeys({});
        SetEnabled(true);
    }
};
DecorationAnimation Dance()
{
    DecorationAnimation d;
    d.speedPaths = {L"dance"};
    d.speedRates = {1.0, 1.5, 3.0};
    d.speedThresholds = {9, 26};
    d.speedInterrupts = {{{8}, L"delete", 500}, {{13}, L"enter", 500, true}};
    return d;
}
}

TEST_CASE(module_toggle_and_compile_switch)
{
    RuntimeScope scope;
    auto d = Dance();
    const auto t = Clock::time_point{} + 100s;
    if constexpr (kCompiled)
    {
        REQUIRE(Enabled());
        REQUIRE(d.Resolve(t, true).has_value());
        SetEnabled(false);
        REQUIRE(!Enabled());
        NoteKey(8);
        REQUIRE(!d.Resolve(t, true));
        REQUIRE(!DecorationKeyEvents::Active().Latest({8}));
        SetEnabled(true);
        ConfigureSpeed(true);
        const auto frame = d.Resolve(t + 100ms, true);
        REQUIRE(frame && frame->path && *frame->path == L"dance");
    }
    else
    {
        REQUIRE(!Enabled());
        NoteKey(8);
        REQUIRE(!d.Resolve(t, true));
        REQUIRE_EQ(Activity().Count(t, 4000, 5000), 0u);
    }
}

TEST_CASE(interrupt_repeat_and_reset_between_frames)
{
    RuntimeScope scope;
    if constexpr (kCompiled)
    {
        auto d = Dance();
        const auto t = Clock::time_point{} + 100s;
        DecorationKeyEvents::Active().Note(8, t);
        const auto first = d.Resolve(t, true);
        REQUIRE(first && first->path && *first->path == L"delete");
        REQUIRE_EQ(first->epoch, t);
        DecorationKeyEvents::Active().Note(8, t + 80ms);
        REQUIRE((d.Resolve(t + 80ms, true)->epoch) == (t));
        // Reset and receive another key before the next render.
        ResetKeys();
        DecorationKeyEvents::Active().Note(8, t + 160ms);
        const auto fresh = d.Resolve(t + 160ms, true);
        REQUIRE(fresh && fresh->path && *fresh->path == L"delete");
        REQUIRE_EQ(fresh->epoch, t + 160ms);
        DecorationKeyEvents::Active().Note(13, t + 200ms);
        REQUIRE((*d.Resolve(t + 200ms, true)->path) == (std::wstring(L"enter")));
        DecorationKeyEvents::Active().Note(13, t + 240ms);
        REQUIRE((d.Resolve(t + 240ms, true)->epoch) == (t + 240ms));
        REQUIRE((*d.Resolve(t + 740ms, true)->path) == (std::wstring(L"dance")));
    }
}

TEST_CASE(speed_phase_and_idle_are_bounded)
{
    RuntimeScope scope;
    if constexpr (kCompiled)
    {
        auto d = Dance();
        const auto t = Clock::time_point{} + 100s;
        REQUIRE((d.Resolve(t, true)->rate) == (1.0));
        for (int i = 0; i < 26; ++i)
            Activity().Note(t + 100ms);
        const auto fast = d.Resolve(t + 100ms, true);
        REQUIRE_EQ(fast->rate, 3.0);
        REQUIRE_EQ(*fast->elapsedMs, 100.0);
        REQUIRE((*d.Resolve(t + 200ms, true)->elapsedMs) == (400.0));
        REQUIRE((d.Resolve(t + 5100ms, true)->rate) == (1.0));
        REQUIRE_EQ(Activity().Count(t + 5100ms, 4000, 5000), 0u);
    }
}

TEST_CASE(daily_window_midnight_and_idle)
{
    REQUIRE(InDailyWindow(1439, 1260, 480));
    REQUIRE(InDailyWindow(0, 1260, 480));
    REQUIRE(!InDailyWindow(480, 1260, 480));
    REQUIRE(!MatchesTimeRule(1080, 1080, 1140, 29999, 30000));
    REQUIRE(MatchesTimeRule(1080, 1080, 1140, 30000, 30000));
    REQUIRE(!InDailyWindow(1140, 1080, 1140));
}

TEST_CASE(random_playlist_avoids_repeat_and_missed_transitions)
{
    DecorationPlaylist p(123);
    p.Configure(7, true, 100, 100);
    const auto t = Clock::time_point{} + 100s;
    auto previous = p.Update(t).index;
    for (int i = 1; i <= 50; ++i)
    {
        const auto next = p.Update(t + i * 100ms);
        REQUIRE(next.index < 7);
        REQUIRE(next.index != previous);
        previous = next.index;
    }
    const auto later = p.Update(t + 10h);
    REQUIRE_EQ(later.epoch, t + 10h);
    REQUIRE_EQ(later.deadline, t + 10h + 100ms);
}

TEST_CASE(decoration_padding_preserves_content_budget)
{
    using namespace CandidateDecorationLayout;
    REQUIRE_EQ(ContentWidth(960.0f, 64.0f, 180.0f, 1918.0f), 896.0f);
    float top = 320.0f, bottom = 80.0f;
    FitPadding(top, bottom, 200.0f);
    REQUIRE_EQ(top, 160.0f);
    REQUIRE_EQ(bottom, 40.0f);
    FitPadding(top, bottom, -10.0f);
    REQUIRE_EQ(top, 0.0f);
    REQUIRE_EQ(bottom, 0.0f);
}

