#include "tests/includes/test_framework.h"

#include "skin/candidate_skin_catalog.h"
#include "skin/interactive/animation_runtime.h"
#include "skin/interactive/progression_store.h"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace
{
constexpr const char *kManifestHead = R"(schema_version = 2
id = "art"
name = "Art"
version = "1.0.0"
base = "canvas"

[supports]
layouts = ["horizontal", "vertical"]
themes = ["dark", "light"]
)";

std::filesystem::path WriteSkin(const std::wstring &leaf, const std::string &window)
{
    namespace fs = std::filesystem;
    const fs::path skins_root = fs::temp_directory_path() /
                                (L"msime-skin-decoration-layout-" + std::to_wstring(GetCurrentProcessId())) / leaf /
                                L"skins";
    std::error_code ec;
    fs::remove_all(skins_root, ec);
    fs::create_directories(skins_root / L"art" / L"assets", ec);
    REQUIRE(!ec);
    for (const wchar_t *image : {L"assets\\dec.png", L"assets\\other.png"})
    {
        std::ofstream file(skins_root / L"art" / image, std::ios::binary | std::ios::trunc);
    }
    std::ofstream manifest(skins_root / L"art" / L"skin.toml", std::ios::binary | std::ios::trunc);
    manifest << kManifestHead << "[candidate_window]\n" << window;
    return skins_root;
}

void RemoveSkin(const std::filesystem::path &root)
{
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
}

bool LoadFails(const std::wstring &leaf, const std::string &window)
{
    const auto root = WriteSkin(leaf, window);
    std::string error;
    const bool failed = !CandidateSkinCatalog::Load(root, "art", &error).has_value() && !error.empty();
    RemoveSkin(root);
    return failed;
}
} // namespace

TEST_CASE(candidate_skin_catalog_reads_decoration_layouts)
{
    const auto root = WriteSkin(L"layouts", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 120
height_dip = 140

[[candidate_window.decorations]]
image = "assets/other.png"
width_dip = 40
height_dip = 40
layouts = ["horizontal"]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE_EQ(package->freeDecorations.size(), static_cast<size_t>(2));
    // 不写 layouts 的挂件横竖都画。
    REQUIRE(package->freeDecorations[0].layouts.empty());
    REQUIRE_EQ(package->freeDecorations[1].layouts, std::vector<std::string>({"horizontal"}));
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_decoration_layouts)
{
    REQUIRE(LoadFails(L"unknown", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
layouts = ["diagonal"]
)"));
    REQUIRE(LoadFails(L"empty", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
layouts = []
)"));
}

TEST_CASE(candidate_skin_catalog_reads_vertical_outer_insets_override)
{
    const auto root = WriteSkin(L"outer", R"(
[candidate_window.outer_insets_dip]
top = 95
right = 8
bottom = 0
left = 0

[candidate_window.outer_insets_dip.vertical]
top = 0
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE(package->outerInsetsDip.has_value());
    REQUIRE_EQ(package->outerInsetsDip->top, 95.0);
    REQUIRE(package->outerInsetsDipVertical.has_value());
    // 竖排只覆盖写了的 top，其余沿用横排。
    REQUIRE_EQ(package->outerInsetsDipVertical->top, 0.0);
    REQUIRE_EQ(package->outerInsetsDipVertical->right, 8.0);
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_reads_content_insets_clamp_switch)
{
    const auto root = WriteSkin(L"clamp", R"(
[candidate_window.content_insets_dip]
left = 16
clamp_to_border = true

[candidate_window.content_insets_dip.vertical]
left = 10
clamp_to_border = false
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE(package->contentInsetsClampToBorder);
    REQUIRE(package->contentInsetsClampToBorderVertical.has_value());
    REQUIRE(!*package->contentInsetsClampToBorderVertical);
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_content_insets_clamp)
{
    REQUIRE(LoadFails(L"clamp-not-bool", "[candidate_window.content_insets_dip]\nleft = 10\nclamp_to_border = 1\n"));
    REQUIRE(LoadFails(L"clamp-not-bool-vertical",
                      "[candidate_window.content_insets_dip.vertical]\nleft = 10\nclamp_to_border = \"no\"\n"));
}

TEST_CASE(candidate_skin_catalog_reads_negative_preedit_margin)
{
    const auto root = WriteSkin(L"preedit", R"(
[candidate_window.vertical]
preedit_margin_dip = [-44, 0, 0, 0]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    // 负的上外边距把预编辑行推进卡片的内边距里，只影响竖排。
    REQUIRE(package->verticalGeometry.preeditMarginDip.has_value());
    REQUIRE_EQ(package->verticalGeometry.preeditMarginDip->top, -44.0);
    REQUIRE(!package->geometry.preeditMarginDip.has_value());
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_out_of_range_preedit_margin)
{
    REQUIRE(LoadFails(L"preedit-too-negative", "[candidate_window.vertical]\npreedit_margin_dip = [-501]\n"));
    REQUIRE(LoadFails(L"preedit-too-big", "[candidate_window.vertical]\npreedit_margin_dip = [501]\n"));
}

TEST_CASE(candidate_skin_catalog_reads_legacy_decoration_layouts)
{
    const auto root = WriteSkin(L"legacy-decoration-layouts", R"(
[candidate_window.decoration]
image = "assets/dec.png"
top_inset_dip = 40
width_dip = 120
layouts = ["vertical"]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    // 卡片上方那张老式装饰图也能限定排布；不写时横竖都画。
    REQUIRE_EQ(package->decorationLayouts, std::vector<std::string>({"vertical"}));
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_legacy_decoration_layouts)
{
    REQUIRE(LoadFails(L"legacy-decoration-layouts-bad",
                      "[candidate_window.decoration]\nimage = \"assets/dec.png\"\ntop_inset_dip = 40\n"
                      "width_dip = 120\nlayouts = [\"both\"]\n"));
    REQUIRE(LoadFails(L"legacy-decoration-layouts-empty",
                      "[candidate_window.decoration]\nimage = \"assets/dec.png\"\ntop_inset_dip = 40\n"
                      "width_dip = 120\nlayouts = []\n"));
}

TEST_CASE(candidate_skin_catalog_reads_vertical_min_width)
{
    const auto root = WriteSkin(L"min-width", R"(
[candidate_window.vertical]
min_width_dip = 200
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE(package->verticalGeometry.minWidthDip.has_value());
    REQUIRE_EQ(package->verticalGeometry.minWidthDip->value, 200.0);
    REQUIRE(!package->geometry.minWidthDip.has_value());
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_vertical_min_width)
{
    REQUIRE(LoadFails(L"min-width-negative", "[candidate_window.vertical]\nmin_width_dip = -1\n"));
    REQUIRE(LoadFails(L"min-width-too-big", "[candidate_window.vertical]\nmin_width_dip = 1001\n"));
    REQUIRE(LoadFails(L"min-width-not-number", "[candidate_window.vertical]\nmin_width_dip = \"wide\"\n"));
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_vertical_outer_insets)
{
    const std::string head = "[candidate_window.outer_insets_dip]\ntop = 10\n";
    REQUIRE(LoadFails(L"outer-not-table", head + "vertical = 4\n"));
    REQUIRE(LoadFails(L"outer-negative", head + "vertical = { left = -1 }\n"));
    REQUIRE(LoadFails(L"outer-too-big", head + "vertical = { top = 501 }\n"));
}

TEST_CASE(candidate_skin_catalog_reads_shared_min_width_em)
{
    // 共用表和 horizontal / vertical 子表的 min_width_dip 写法一致，都接受 "Nem"。
    const auto root = WriteSkin(L"shared-min-width-em", "min_width_dip = \"10em\"\n");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE(package->geometry.minWidthDip.has_value());
    REQUIRE(package->geometry.minWidthDip->em);
    REQUIRE_EQ(package->geometry.minWidthDip->value, 10.0);
    REQUIRE_EQ(package->minWidthDip, 0.0);
    RemoveSkin(root);

    const auto numeric = WriteSkin(L"shared-min-width-number", "min_width_dip = 240\n");
    const auto numericPackage = CandidateSkinCatalog::Load(numeric, "art", &error);
    REQUIRE(numericPackage.has_value());
    REQUIRE_EQ(numericPackage->minWidthDip, 240.0);
    RemoveSkin(numeric);

    REQUIRE(LoadFails(L"shared-min-width-bad", "min_width_dip = \"wide\"\n"));
    REQUIRE(LoadFails(L"shared-min-width-negative", "min_width_dip = -1\n"));
}

TEST_CASE(candidate_skin_catalog_reads_decoration_playlist)
{
    const auto root = WriteSkin(L"playlist", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "random"
interval_ms = [3000, 10000]
images = ["assets/other.png"]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    REQUIRE_EQ(package->freeDecorations.size(), static_cast<size_t>(1));
    const auto &dec = package->freeDecorations[0];
    REQUIRE(dec.animationRandom);
    REQUIRE_EQ(dec.animationImages, std::vector<std::string>({"assets/other.png"}));
    REQUIRE_EQ(dec.animationMinMs, 3000);
    REQUIRE_EQ(dec.animationMaxMs, 10000);
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_decoration_playlist)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
)";
    REQUIRE(LoadFails(L"playlist-mode", head + "interval_ms = [100, 100]\nimages = [\"assets/other.png\"]\n"));
    REQUIRE(LoadFails(L"playlist-range", head + "mode = \"random\"\ninterval_ms = [1000, 100]\nimages = [\"assets/other.png\"]\n"));
    REQUIRE(LoadFails(L"playlist-path", head + "mode = \"random\"\ninterval_ms = [100, 100]\nimages = [\"../other.png\"]\n"));
    REQUIRE(LoadFails(L"playlist-missing", head + "mode = \"sequential\"\ninterval_ms = [100, 100]\nimages = [\"assets/missing.png\"]\n"));
    REQUIRE(LoadFails(L"playlist-repeat", head + "mode = \"random\"\ninterval_ms = [100, 100]\nimages = [\"assets/dec.png\"]\n"));
}


TEST_CASE(candidate_skin_catalog_reads_keypress_decoration)
{
    const auto root = WriteSkin(L"keypress", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "keypress"
keys = ["A", "ENTER"]
trigger_image = "assets/other.png"
duration_ms = 600
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    const auto &dec = package->freeDecorations.at(0);
    REQUIRE_EQ(dec.triggerKeys, std::vector<unsigned>({65, 13}));
    REQUIRE_EQ(dec.triggerDurationMs, 600);
    REQUIRE_EQ(dec.triggerImage, std::string("assets/other.png"));
    RemoveSkin(root);
}

TEST_CASE(decoration_key_state_is_scoped_independent_and_retriggerable)
{
    using namespace DecorationKeyEvents;
    State state;
    const auto t = Clock::now();
    const auto later = t + std::chrono::milliseconds(200);
    state.Configure({65, 66});
    state.Note(67, t);
    REQUIRE(!state.Latest({67}));
    state.Note(65, t);
    REQUIRE(Playing(state.Latest({65}), later, 300));
    REQUIRE(!state.Latest({66}));
    state.Note(66, later);
    state.Note(65, later);
    REQUIRE(Playing(state.Latest({65}), t + std::chrono::milliseconds(400), 300));
    REQUIRE(Playing(state.Latest({66}), t + std::chrono::milliseconds(400), 300));
    REQUIRE(!Playing(state.Latest({65}), t + std::chrono::milliseconds(500), 300));
    state.Reset();
    REQUIRE(!state.Latest({65}));
    state.Configure({66});
    state.Note(65, later);
    REQUIRE(!state.Latest({65}));
}


TEST_CASE(candidate_skin_catalog_rejects_invalid_keypress_decoration)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "keypress"
)";
    REQUIRE(LoadFails(L"key-invalid", head + "keys = [\"UNKNOWN\"]\ntrigger_image = \"assets/other.png\"\nduration_ms = 500\n"));
    REQUIRE(LoadFails(L"key-duplicate", head + "keys = [\"A\", \"A\"]\ntrigger_image = \"assets/other.png\"\nduration_ms = 500\n"));
    REQUIRE(LoadFails(L"key-duration", head + "keys = [\"A\"]\ntrigger_image = \"assets/other.png\"\nduration_ms = 0\n"));
    REQUIRE(LoadFails(L"key-path", head + "keys = [\"A\"]\ntrigger_image = \"../other.png\"\nduration_ms = 500\n"));
    REQUIRE(LoadFails(L"key-missing", head + "keys = [\"A\"]\ntrigger_image = \"assets/missing.png\"\nduration_ms = 500\n"));
}


TEST_CASE(interactive_skin_module_toggle_preserves_idle_and_clears_key_state)
{
    using namespace std::chrono_literals;
    using namespace InteractiveSkin;
    DecorationAnimation trigger;
    trigger.triggerKeys = {65};
    trigger.triggerPath = L"jump";
    trigger.triggerDurationMs = 500;
    DecorationAnimation playlist;
    playlist.animationPaths = {L"idle", L"other"};
    playlist.playlist.emplace(123);
    playlist.playlist->Configure(2, true, 100, 100);
    // Restore process-local state even if a test assertion fails.
    struct Restore
    {
        ~Restore()
        {
            SetEnabled(true);
            ConfigureKeys({});
        }
    } restore;
    SetEnabled(true);
    ConfigureKeys({65});
    const auto start = Clock::now();
    if constexpr (kCompiled)
    {
        REQUIRE(Enabled());
        const auto idle = trigger.Resolve(start, true);
        REQUIRE(idle.has_value());
        REQUIRE(!idle->path);
        REQUIRE_EQ(idle->deadline, start + 50ms);
        NoteKey(65);
        const auto now = Clock::now();
        const auto jump = trigger.Resolve(now, true);
        REQUIRE(jump.has_value());
        REQUIRE(jump->path);
        REQUIRE_EQ(*jump->path, std::wstring(L"jump"));
        REQUIRE(!trigger.Resolve(now + 500ms, true)->path);
        REQUIRE(!trigger.Resolve(now, false));
        REQUIRE_EQ(*playlist.Resolve(now, true)->path, std::wstring(L"idle"));
        REQUIRE_EQ(*playlist.Resolve(now + 100ms, true)->path, std::wstring(L"other"));
        SetEnabled(false);
        NoteKey(65);
        REQUIRE(!Enabled());
        REQUIRE(!trigger.Resolve(now, true));
        REQUIRE(!playlist.Resolve(now, true));
        REQUIRE(!DecorationKeyEvents::Active().Latest({65}));
        SetEnabled(true);
        REQUIRE(!trigger.Resolve(Clock::now(), true)->path);
        NoteKey(65);
        REQUIRE(trigger.Resolve(Clock::now(), true)->path);
        ResetKeys();
        REQUIRE(!trigger.Resolve(Clock::now(), true)->path);
    }
    else
    {
        REQUIRE(!Enabled());
        NoteKey(65);
        REQUIRE(!trigger.Resolve(start, true));
        REQUIRE(!playlist.Resolve(start, true));
    }
}


TEST_CASE(candidate_skin_catalog_reads_typing_speed)
{
    const auto root = WriteSkin(L"typing-speed", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "typing_speed"
window_ms = 4000
idle_reset_ms = 5000
thresholds = [9, 26]
rates = [1.0, 1.5, 3.0]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    const auto &dec = package->freeDecorations.at(0);
    REQUIRE_EQ(dec.speedWindowMs, 4000);
    REQUIRE_EQ(dec.speedIdleMs, 5000);
    REQUIRE_EQ(dec.speedThresholds, std::vector<unsigned>({9, 26}));
    REQUIRE_EQ(dec.speedRates, std::vector<double>({1.0, 1.5, 3.0}));
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_typing_speed)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "typing_speed"
window_ms = 4000
idle_reset_ms = 5000
)";
    REQUIRE(LoadFails(L"speed-thresholds", head + "thresholds = [26, 9]\nrates = [1.0, 1.5, 3.0]\n"));
    REQUIRE(LoadFails(L"speed-rate", head + "thresholds = [9]\nrates = [1.0, 8.0]\n"));
    REQUIRE(LoadFails(L"speed-level-count", head + "thresholds = [9, 26]\nrates = [1.0, 1.5]\n"));
    REQUIRE(LoadFails(L"speed-image", head + "thresholds = [9]\nrates = [1.0, 1.5]\nlevel_images = [\"assets/missing.png\"]\n"));
}

TEST_CASE(typing_speed_counts_and_playback_phase)
{
    using namespace InteractiveSkin;
    using namespace std::chrono_literals;
    TypingActivity activity;
    const auto start = SpeedClock::time_point{} + 100s;
    activity.Note(start);
    REQUIRE_EQ(activity.Count(start, 4000, 5000), 0u);
    activity.Configure(true);
    for (int i = 0; i < 26; ++i)
        activity.Note(start + i * 100ms);
    REQUIRE_EQ(activity.Count(start + 2500ms, 4000, 5000), 26u);
    REQUIRE_EQ(SpeedLevel(8, {9, 26}), static_cast<std::size_t>(0));
    REQUIRE_EQ(SpeedLevel(9, {9, 26}), static_cast<std::size_t>(1));
    REQUIRE_EQ(SpeedLevel(26, {9, 26}), static_cast<std::size_t>(2));
    REQUIRE_EQ(activity.Count(start + 5000ms, 4000, 5000), 15u);
    REQUIRE_EQ(activity.Count(start + 7500ms, 4000, 5000), 0u);
    activity.Reset();
    REQUIRE_EQ(activity.Count(start + 2500ms, 4000, 5000), 0u);
    activity.Configure(false);
    activity.Note(start);
    REQUIRE_EQ(activity.Count(start, 4000, 5000), 0u);
    PlaybackPhase phase;
    REQUIRE_EQ(phase.Update(start, 1.0), 0.0);
    REQUIRE_EQ(phase.Update(start + 100ms, 3.0), 100.0);
    REQUIRE_EQ(phase.Update(start + 200ms, 0.5), 400.0);
    REQUIRE_EQ(phase.Update(start + 300ms, 1.0), 450.0);
    REQUIRE_EQ(phase.Update(start + 300ms, 1.0, true), 0.0);
}


TEST_CASE(candidate_skin_catalog_reads_typing_speed_images_and_interrupts)
{
    const auto root = WriteSkin(L"speed-interrupts", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "typing_speed"
window_ms = 4000
idle_reset_ms = 5000
thresholds = [9]
rates = [1.0, 1.5]
level_images = ["assets/other.png"]
interrupts = [{ key = "ENTER", image = "assets/other.png", duration_ms = 1000 }]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    const auto &dec = package->freeDecorations.at(0);
    REQUIRE_EQ(dec.speedImages, std::vector<std::string>({"assets/other.png"}));
    REQUIRE_EQ(dec.speedInterrupts.size(), static_cast<std::size_t>(1));
    REQUIRE_EQ(dec.speedInterrupts[0].key, 13u);
    REQUIRE_EQ(dec.speedInterrupts[0].durationMs, 1000);
    RemoveSkin(root);
}

TEST_CASE(typing_speed_runtime_preserves_phase_and_resumes_after_interrupt)
{
    using namespace InteractiveSkin;
    using namespace std::chrono_literals;
    struct Restore
    {
        ~Restore()
        {
            ConfigureSpeed(false);
            SetEnabled(true);
            ConfigureKeys({});
        }
    } restore;
    SetEnabled(true);
    ConfigureKeys({13, 8});
    ConfigureSpeed(true);
    DecorationAnimation decoration;
    decoration.speedPaths = {L"dance"};
    decoration.speedThresholds = {9, 26};
    decoration.speedRates = {1.0, 1.5, 3.0};
    decoration.speedInterrupts = {{{13}, L"enter", 1000}, {{8}, L"backspace", 500}};
    const auto t = Clock::time_point{} + 100s;
    if constexpr (kCompiled)
    {
        const auto first = decoration.Resolve(t, true);
        REQUIRE(first.has_value());
        REQUIRE_EQ(first->rate, 1.0);
        for (int i = 0; i < 26; ++i)
            Activity().Note(t + 100ms);
        const auto fast = decoration.Resolve(t + 100ms, true);
        REQUIRE(fast.has_value());
        REQUIRE_EQ(fast->rate, 3.0);
        REQUIRE_EQ(*fast->elapsedMs, 100.0);
        REQUIRE_EQ(*decoration.Resolve(t + 200ms, true)->elapsedMs, 400.0);
        DecorationKeyEvents::Active().Note(13, t + 210ms);
        REQUIRE_EQ(*decoration.Resolve(t + 210ms, true)->path, std::wstring(L"enter"));
        DecorationKeyEvents::Active().Note(8, t + 220ms);
        REQUIRE_EQ(*decoration.Resolve(t + 220ms, true)->path, std::wstring(L"backspace"));
        REQUIRE_EQ(*decoration.Resolve(t + 720ms, true)->path, std::wstring(L"dance"));
        const auto idle = decoration.Resolve(t + 5200ms, true);
        REQUIRE_EQ(idle->rate, 1.0);
        SetEnabled(false);
        REQUIRE(!decoration.Resolve(t + 5300ms, true));
        REQUIRE_EQ(Activity().Count(t + 5300ms, 4000, 5000), 0u);
    }
    else
    {
        REQUIRE(!decoration.Resolve(t, true));
    }
}


TEST_CASE(candidate_skin_catalog_reads_schedule_and_timed_override)
{
    const auto root = WriteSkin(L"schedule", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "schedule"
time_rules = [
    { start_minute = 1260, end_minute = 480, image = "assets/other.png" },
    { start_minute = 1080, end_minute = 1140, idle_ms = 30000, image = "assets/other.png" },
]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(error.empty());
    REQUIRE(package.has_value());
    const auto &rules = package->freeDecorations.at(0).timeRules;
    REQUIRE_EQ(rules.size(), static_cast<std::size_t>(2));
    REQUIRE_EQ(rules[0].startMinute, 1260);
    REQUIRE_EQ(rules[0].endMinute, 480);
    REQUIRE_EQ(rules[1].idleMs, 30000);
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_schedule)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "schedule"
)";
    REQUIRE(LoadFails(L"schedule-empty", head));
    REQUIRE(LoadFails(L"schedule-start", head + "time_rules = [{start_minute=1440, end_minute=60, image=\"assets/other.png\"}]\n"));
    REQUIRE(LoadFails(L"schedule-equal", head + "time_rules = [{start_minute=60, end_minute=60, image=\"assets/other.png\"}]\n"));
    REQUIRE(LoadFails(L"schedule-idle", head + "time_rules = [{start_minute=0, end_minute=1440, idle_ms=-1, image=\"assets/other.png\"}]\n"));
    REQUIRE(LoadFails(L"schedule-path", head + "time_rules = [{start_minute=0, end_minute=1440, image=\"../other.png\"}]\n"));
    REQUIRE(LoadFails(L"schedule-missing", head + "time_rules = [{start_minute=0, end_minute=1440, image=\"assets/missing.png\"}]\n"));
}

TEST_CASE(schedule_handles_midnight_and_idle_boundaries)
{
    using namespace InteractiveSkin;
    using namespace std::chrono_literals;
    REQUIRE(InDailyWindow(1260, 1260, 480));
    REQUIRE(InDailyWindow(0, 1260, 480));
    REQUIRE(!InDailyWindow(480, 1260, 480));
    REQUIRE(!InDailyWindow(1140, 1080, 1140));
    REQUIRE(InDailyWindow(1439, 0, 1440));
    REQUIRE(!MatchesTimeRule(1080, 1080, 1140, 29999, 30000));
    REQUIRE(MatchesTimeRule(1080, 1080, 1140, 30000, 30000));
    TypingActivity activity;
    const auto t = SpeedClock::time_point{} + 100s;
    activity.Configure(true);
    REQUIRE_EQ(activity.IdleMilliseconds(t), 0LL);
    REQUIRE_EQ(activity.IdleMilliseconds(t + 30s), 30000LL);
    activity.Note(t + 31s);
    REQUIRE_EQ(activity.IdleMilliseconds(t + 31s), 0LL);
    REQUIRE_EQ(activity.IdleMilliseconds(t + 61s), 30000LL);
    activity.Reset();
    REQUIRE_EQ(activity.IdleMilliseconds(t + 70s), 0LL);
    activity.Configure(false);
    REQUIRE_EQ(activity.IdleMilliseconds(t + 100s), 0LL);
}

TEST_CASE(schedule_runtime_uses_first_match_and_restarts_on_rule_change)
{
    using namespace InteractiveSkin;
    using namespace std::chrono_literals;
    struct Restore { ~Restore() { ConfigureSpeed(false); SetEnabled(true); } } restore;
    SetEnabled(true);
    ConfigureSpeed(true);
    Activity().Reset();
    DecorationAnimation dec;
    dec.timeRules = {{1080, 1140, 30000, L"offwork"}, {0, 1440, 0, L"daily"}};
    const auto t = Clock::time_point{} + 100s;
    if constexpr (kCompiled)
    {
        REQUIRE_EQ(*dec.ResolveTime(t, 1080)->path, std::wstring(L"daily"));
        auto reminder = dec.ResolveTime(t + 30s, 1080);
        REQUIRE_EQ(*reminder->path, std::wstring(L"offwork"));
        REQUIRE_EQ(reminder->epoch, t + 30s);
        REQUIRE_EQ(dec.ResolveTime(t + 31s, 1080)->epoch, t + 30s);
        Activity().Note(t + 32s);
        REQUIRE_EQ(*dec.ResolveTime(t + 32s, 1080)->path, std::wstring(L"daily"));
        REQUIRE_EQ(*dec.ResolveTime(t + 62s, 1080)->path, std::wstring(L"offwork"));
        REQUIRE_EQ(*dec.ResolveTime(t + 63s, 1140)->path, std::wstring(L"daily"));
        SetEnabled(false);
        REQUIRE(!dec.Resolve(t + 64s, true));
    }
}


TEST_CASE(typing_speed_interrupt_repeats_extend_without_rewind)
{
    using namespace InteractiveSkin;
    using namespace std::chrono_literals;
    struct Restore
    {
        ~Restore() { ConfigureKeys({}); ConfigureSpeed(false); SetEnabled(true); }
    } restore;
    SetEnabled(true);
    ConfigureKeys({8, 13});
    ConfigureSpeed(true);
    DecorationAnimation dec;
    dec.speedPaths = {L"dance"};
    dec.speedRates = {1.0};
    dec.speedInterrupts = {{{8}, L"delete", 500}, {{13}, L"enter", 500, true}};
    const auto t = Clock::time_point{} + 100s;
    if constexpr (kCompiled)
    {
        DecorationKeyEvents::Active().Note(8, t);
        REQUIRE_EQ(dec.Resolve(t, true)->epoch, t);
        for (int i = 1; i <= 20; ++i)
        {
            const auto now = t + i * 80ms;
            DecorationKeyEvents::Active().Note(8, now);
            const auto frame = dec.Resolve(now, true);
            REQUIRE_EQ(*frame->path, std::wstring(L"delete"));
            REQUIRE_EQ(frame->epoch, t);
        }
        REQUIRE_EQ(*dec.Resolve(t + 2099ms, true)->path, std::wstring(L"delete"));
        REQUIRE_EQ(*dec.Resolve(t + 2100ms, true)->path, std::wstring(L"dance"));
        DecorationKeyEvents::Active().Note(8, t + 2200ms);
        REQUIRE_EQ(dec.Resolve(t + 2200ms, true)->epoch, t + 2200ms);
        DecorationKeyEvents::Active().Note(13, t + 2300ms);
        REQUIRE_EQ(*dec.Resolve(t + 2300ms, true)->path, std::wstring(L"enter"));
        REQUIRE_EQ(dec.Resolve(t + 2300ms, true)->epoch, t + 2300ms);
        DecorationKeyEvents::Active().Note(13, t + 2400ms);
        REQUIRE_EQ(dec.Resolve(t + 2400ms, true)->epoch, t + 2400ms);
        ResetKeys();
        REQUIRE_EQ(*dec.Resolve(t + 2450ms, true)->path, std::wstring(L"dance"));
        DecorationKeyEvents::Active().Note(8, t + 2500ms);
        REQUIRE_EQ(dec.Resolve(t + 2500ms, true)->epoch, t + 2500ms);
        // A fresh event after a full inactive interval restarts, even if no
        // frame was rendered during that interval.
        DecorationKeyEvents::Active().Note(8, t + 3200ms);
        REQUIRE_EQ(dec.Resolve(t + 3200ms, true)->epoch, t + 3200ms);
    }
}

TEST_CASE(candidate_skin_catalog_interrupt_repeat_policy)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[candidate_window.decorations.animation]
mode = "typing_speed"
window_ms = 4000
idle_reset_ms = 5000
thresholds = [9]
rates = [1.0, 1.5]
)";
    const auto root = WriteSkin(L"repeat-policy", head +
        "interrupts = [{key=\"BACKSPACE\", image=\"assets/other.png\", duration_ms=500},"
        "{key=\"ENTER\", image=\"assets/other.png\", duration_ms=500, repeat=\"restart\"}]\n");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(package.has_value());
    REQUIRE(!package->freeDecorations[0].speedInterrupts[0].restartOnRepeat);
    REQUIRE(package->freeDecorations[0].speedInterrupts[1].restartOnRepeat);
    RemoveSkin(root);
    REQUIRE(LoadFails(L"repeat-invalid", head +
        "interrupts = [{key=\"BACKSPACE\", image=\"assets/other.png\", duration_ms=500, repeat=\"unknown\"}]\n"));
}


TEST_CASE(candidate_skin_catalog_reads_progression_profile)
{
    const auto root = WriteSkin(L"progression", R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[progression]
characters_per_credit = 2
count = "readable"
offers = [
    { id = "role-a", label = "Role A", cost = 10 },
    { id = "role-b", label = "Role B", cost = 5, duration_seconds = 60 },
]
)");
    std::string error;
    const auto package = CandidateSkinCatalog::Load(root, "art", &error);
    REQUIRE(package.has_value());
    REQUIRE(package->progression.has_value());
    const auto &profile = *package->progression;
    REQUIRE_EQ(profile.skinId, std::string("art"));
    REQUIRE_EQ(profile.charactersPerCredit, 2);
    REQUIRE(profile.readableOnly);
    REQUIRE_EQ(profile.offers.size(), static_cast<std::size_t>(2));
    REQUIRE_EQ(profile.offers[0].durationSeconds, 0LL);
    REQUIRE_EQ(profile.offers[1].durationSeconds, 60LL);
    RemoveSkin(root);
}

TEST_CASE(candidate_skin_catalog_rejects_invalid_progression_profile)
{
    const std::string head = R"(
[[candidate_window.decorations]]
image = "assets/dec.png"
width_dip = 10
height_dip = 10
[progression]
)";
    REQUIRE(LoadFails(L"progress-ratio", head + "characters_per_credit = 0\noffers = [{id=\"a\", label=\"A\", cost=1}]\n"));
    REQUIRE(LoadFails(L"progress-count", head + "characters_per_credit = 1\ncount=\"keys\"\noffers=[{id=\"a\", label=\"A\", cost=1}]\n"));
    REQUIRE(LoadFails(L"progress-cost", head + "characters_per_credit = 1\noffers=[{id=\"a\", label=\"A\", cost=-1}]\n"));
    REQUIRE(LoadFails(L"progress-id", head + "characters_per_credit = 1\noffers=[{id=\"../a\", label=\"A\", cost=1}]\n"));
    REQUIRE(LoadFails(L"progress-duration", head + "characters_per_credit = 1\noffers=[{id=\"a\", label=\"A\", cost=1, duration_seconds=-1}]\n"));
    REQUIRE(LoadFails(L"progress-duplicate", head + "characters_per_credit = 1\noffers=[{id=\"a\", label=\"A\", cost=1},{id=\"a\", label=\"A2\", cost=1}]\n"));
}

TEST_CASE(progression_store_preserves_balance_unlocks_and_isolation)
{
    using namespace InteractiveSkin;
    namespace fs = std::filesystem;
    const auto root = WriteSkin(L"progress-store", "");
    const auto db = root / L"skin-progress.sqlite3";
    ProgressionProfile a{"art", 2, true, {{"permanent", "Permanent", 10, 0}, {"temporary", "Temporary", 5, 60}}};
    ProgressionProfile b{"other", 1, true, a.offers};
    constexpr std::int64_t now = 1000;
    {
        auto store = ProgressionStore::Open(db);
        REQUIRE(store != nullptr);
        REQUIRE_EQ(store->Read("art")->balance, 0LL);
        REQUIRE(store->Redeem(a, "permanent", now) == RedeemResult::InsufficientBalance);
        REQUIRE(store->Earn(a, 21));
        REQUIRE_EQ(store->Read("art")->balance, 10LL);
        REQUIRE_EQ(store->Read("art")->remainder, 1LL);
        REQUIRE(store->Redeem(a, "permanent", now) == RedeemResult::Success);
        REQUIRE(store->Redeem(a, "permanent", now) == RedeemResult::AlreadyUnlocked);
        REQUIRE(store->Earn(a, 9));
        REQUIRE_EQ(store->Read("art")->balance, 5LL);
        REQUIRE(store->Redeem(a, "temporary", now) == RedeemResult::Success);
        REQUIRE(store->IsUnlocked("art", "temporary", now + 59));
        REQUIRE(!store->IsUnlocked("art", "temporary", now + 60));
        REQUIRE_EQ(store->Read("art")->balance, 0LL);
        REQUIRE(store->Earn(b, 15));
        REQUIRE_EQ(store->Read("other")->balance, 15LL);
        REQUIRE(!store->IsUnlocked("other", "permanent", now));
        REQUIRE(!store->Earn(a, -1));
        REQUIRE(store->Redeem(a, "not-listed", now) == RedeemResult::InvalidOffer);
    }
    {
        auto store = ProgressionStore::Open(db);
        REQUIRE(store != nullptr);
        REQUIRE(store->IsUnlocked("art", "permanent", now + 100000));
        REQUIRE(!store->IsUnlocked("art", "temporary", now + 60));
        REQUIRE_EQ(store->Read("art")->lifetimeCharacters, 30LL);
        REQUIRE_EQ(store->Read("other")->balance, 15LL);
        REQUIRE(store->Earn(a, 10));
        REQUIRE(store->Redeem(a, "temporary", now + 60) == RedeemResult::Success);
        REQUIRE(store->IsUnlocked("art", "temporary", now + 119));
        REQUIRE(!store->IsUnlocked("art", "temporary", now + 120));
        REQUIRE_EQ(store->Read("art")->balance, 0LL);
    }
    RemoveSkin(root);
}

TEST_CASE(progression_selection_only_exposes_current_opt_in_profile)
{
    using namespace InteractiveSkin;
    ProgressionSelection selection;
    REQUIRE(!selection.Snapshot());
    selection.Set(ProgressionProfile{"art", 1, true, {}});
    REQUIRE_EQ(selection.Snapshot()->skinId, std::string("art"));
    selection.Set(std::nullopt);
    REQUIRE(!selection.Snapshot());
}
