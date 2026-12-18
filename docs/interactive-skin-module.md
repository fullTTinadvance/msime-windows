# 交互式皮肤模块（实验性扩展）

## 目标与边界

将 P1 随机/顺序播放、P2 按键触发从候选窗绘制逻辑中分离。模块为 Server 内置的 C++ 源码模块，不是可独立安装的 DLL，不引入浏览器、脚本执行器或全局键盘钩子。现阶段不更改 TSF 协议，不收集输入文本、不持久化按键事件。付费皮肤素材不属于此仓库。

- `server/src/skin/interactive/decoration_playlist.h`：每个挂件的独立播放时钟。
- `decoration_key_events.h`：仅绑定键的临时最近触发时间，互斥保护；关闭模块时清除。
- `animation_runtime.h`：配置、事件入口和每个挂件的动画决策。
- 皮肤目录解析仍由 CandidateSkinCatalog 负责；候选窗只消费动画决策，通过现有 DeviceResources 取帧及调度。旧的 V1/V2 配置保持原有路径；扩展字段仍为实验性 V2 字段，不宣称已纳入上游规范。

## 启用与关闭

默认开启，保持 P1/P2 测试用户的行为。完整构建的 Server CMake 选项为：

```
-DMSIME_ENABLE_INTERACTIVE_SKINS=ON
-DMSIME_ENABLE_INTERACTIVE_SKINS=OFF
```

OFF 编译仍接受合法的扩展皮肤配置，但不启用交互调度或记录皮肤键事件，设置页不显示交互开关。普通 APNG/GIF 和默认 image 仍按原有逻辑绘制。

ON 编译可以在设置的候选窗外观页切换「交互式皮肤动画」，或修改现有配置的：

```toml
[appearance]
interactive_skins = false
```

配置变更走现有配置刷新机制，候选窗的皮肤指纹包含启用状态。关闭后清除最近触发时间，不产生额外的 50ms 按键刷新或播放列表截止时间，普通动图依旧播放。再次启用时重新套用挂件配置。

## P1 示例

```toml
[[candidate_window.decorations]]
image = "assets/idle.png"
width_dip = 48
height_dip = 48
[candidate_window.decorations.animation]
mode = "random"
interval_ms = [3000, 10000]
images = ["assets/action1.png", "assets/action2.png"]
```

images 是不含默认 image 的替代图片列表；默认图也参加随机/顺序调度。sequential 模式按顺序播放；interval_ms 两端相同时为固定间隔。切换按时钟而非自然播放结束。

## P2 示例

```toml
[[candidate_window.decorations]]
image = "assets/idle.png"
width_dip = 48
height_dip = 48
[candidate_window.decorations.animation]
mode = "keypress"
keys = ["A", "B"]
trigger_image = "assets/jump.png"
duration_ms = 500
```

只使用 Server 已接收的输入法按键；敏感字段、无界面场景以及 Ctrl/Alt 快捷键沿用 P2 的排除规则。只接受 A-Z、0-9、ENTER、BACKSPACE、SPACE。重复触发重置该挂件的时钟。duration_ms 需与素材时长匹配，目前不是自动读取动图长度。英文直通按键不保证覆盖。

## 验证与后续

- 运行 Server 的现有测试套件，含配置解析、开关回归与模板迁移用例。
- 分别验证 ON/OFF 构建；ON 下用合规自制素材检查随机、按键、关闭、再次启用，关闭时普通动画继续。
- 实机验证重启后开关状态、主题/布局变更、快速输入、敏感字段、旧皮肤和性能。
- P5 字数养成已按需求取消；P6 采用角色默认开放的通用设置，挂件点击交互暂缓。
- 上游合入前应审查格式、线程和性能，移除 Fork 专用 CI 改动，准备原创/可再分发演示素材，不提交付费皮肤。

## P3：打字速度感应

```toml
[[candidate_window.decorations]]
image = "assets/dance.apng"
width_dip = 100
height_dip = 100
[candidate_window.decorations.animation]
mode = "typing_speed"
window_ms = 4000
idle_reset_ms = 5000
thresholds = [9, 26]
rates = [1.0, 1.5, 3.0]
interrupts = [
    { key = "ENTER", image = "assets/enter.apng", duration_ms = 1000 },
    { key = "BACKSPACE", image = "assets/backspace.apng", duration_ms = 1500 },
]
```

- `window_ms` 为 100–10000 的 100ms 整数倍；`idle_reset_ms` 不小于窗口且不超过 60000。
- `thresholds` 为严格递增的按键次数（1–1000，至多 7 个）。`rates` 比阈值多一个，0.25–4 倍速。
- 可选 `level_images` 与阈值等长；第一档使用默认 image，其他档使用对应替代图。省略时始终播放同一素材，并通过独立累积相位保持变速连续。
- 可选 `interrupts` 最多 8 个键，各键唯一，持续 50–10000ms。最新触发优先，超时恢复速度动画。同一特殊动作连续触发默认延长截止时间而不重置播放相位；可在各 interrupt 表中显式设置 `repeat = "restart"` 恢复逐次重播，或 `repeat = "continue"` 使用默认行为。P2 的独立 keypress 挂件行为不变。普通字母不会主动中断尚未结束的特殊动画。
- 统计仅使用输入法 Server 已接受的字母、数字、回车、退格按键（按键事件，而非搜狗的原始释放事件）；使用 100ms 分桶的近似滑动窗口，正常情况下每帧或至多约 50ms 复查档位。无全局键盘监听，无文本或历史键序列，无持久化。
- 切换到不含速度挂件的皮肤、禁用交互模块或原有敏感字段/客户端切换清理逻辑会停止或清理计数。关闭后沿用默认 image 的普通动图播放。
- 不同速度挂件共用聚合计数，但每个具有独立播放相位。Windows 渲染采样及下一帧截止时间按实际播放倍率换算。换图时重启该图自身播放相位。
- P3 新增 `typing_speed.h`、配置校验、速度档位与特殊动作测试。P4 时段感应见下节；不包含 P5 持久化字数余额；英文直通输入仍不保证覆盖。实际帧率受系统定时器、渲染刷新率和源动图限制。


## P4：本地时段、空闲与每日限时提醒

```toml
[[candidate_window.decorations]]
image = "assets/default.png"
width_dip = 100
height_dip = 100
[candidate_window.decorations.animation]
mode = "schedule"
time_rules = [
    { start_minute = 1080, end_minute = 1140, idle_ms = 30000, image = "assets/offwork.png" },
    { start_minute = 1260, end_minute = 480, image = "assets/night.png" },
]
```

- 每个挂件最多 32 条规则，按声明顺序取首个匹配项。起始分钟 0–1439，结束分钟 0–1440；区间左闭右开，开始大于结束时跨午夜，起止相同非法。0–1440 表示全天。未匹配则使用默认图。
- `idle_ms` 可选，0–86400000；未指定等同 0。仅统计现有 IME 接受的输入事件，使用单调时钟。无历史键序列或文本。无输入记录时从首次空闲规则评估起算；关闭模块或现有敏感字段/客户端切换清理逻辑会重置空闲状态。
- `typing_speed` 也可添加相同的 `time_rules`，优先级为当前有效特殊按键动画 > 首条匹配时段规则 > 打字速度动画。规则退出恢复 P3 播放相位；换规则启动独立图像时钟。无规则命中时 schedule 使用默认图。
- 时间规则读取 Windows 本地系统时间，不依赖网络；候选窗显示时最多约 250ms 复查（动画帧可能更频繁）。规则只控制已有挂件，不在候选窗隐藏时主动弹窗，也不全局监听键盘。休眠、切换时区、系统时钟变化后下一次绘制重新计算。
- 下班提醒可用 1080–1140（18:00–19:00）和 30000ms 空闲条件。输入使提醒消失，到期退出。任意时段可通过 manifest 调整；专用设置 UI 和手动模式见 P6；兑换存档已取消。
- 开发版证书导入脚本增加 UTF-8 BOM，以兼容 Windows PowerShell 5.1。新电脑先核对同一 build 的证书与安装器，管理员 PowerShell 运行 `import-dev-trust.ps1`；不关闭 UAC 或防护软件。每次 build 证书可能变化。此为测试机工作流，不自动植入系统信任。


### P6 通用设置设计约束

- 不为单款皮肤硬编码设置页或执行第三方 HTML/JS。由皮肤清单声明可编辑字段、选项、范围、默认值、预览素材及标签；原生设置页按声明生成。
- 优先支持时间规则编辑/预览、自动/手动/随机模式、提醒开关、时间及空闲阈值、挂件尺寸、播放策略；不实现角色解锁和余额，角色直接开放。
- 用户覆盖配置按皮肤 ID 隔离，独立于发布者的 skin.toml，升级皮肤时保留兼容字段；未知或失效字段安全回退。设置预览不修改系统时钟，不修改原始素材。
- 下节为当前实现的设置接口；任意位置编辑、按键映射与候选窗点击仍待实现。


## P6：通用皮肤专属设置（首批）

P5 养成、字数余额和解锁全部取消，已撤回相关实现，原有统计模块不受影响。

```toml
[interactive_settings]
allow_scale = true

[[candidate_window.decorations]]
image = "assets/base.png"
width_dip = 100
height_dip = 100
settings_id = "main"
settings_label = "角色"
role_options = [
    { id = "cat-a", label = "角色 A", image = "assets/a.png" },
    { id = "cat-b", label = "角色 B", image = "assets/b.png" },
]

[candidate_window.decorations.animation]
mode = "schedule"
time_rules = [
    { start_minute = 480, end_minute = 540, image = "assets/a.png", settings_id = "morning", settings_label = "起床" },
]
```

- `allow_scale` 声明整体挂件缩放（50–200%），同步缩放自由挂件尺寸、相对偏移和外侧留白，不改变候选文字或面板大小。
- `role_options` 最多 32 个声明选项，使用安全稳定 ID 与本地已存在的图像。每个装饰的 `settings_id` 独立且唯一；选项 ID 不得为 auto/random。手动选中时替换该挂件默认图，定时/随机切换停止；typing_speed 仍保留速度感应及特殊动作/限时提醒，可在角色选项中声明同档数的 `rates` 覆盖。非速度/按键触发挂件支持随机模式。
- 每条时间规则可声明 settings_id 与 settings_label。同一规则 ID 可以跨挂件共享（起止时间、空闲阈值和标签必须一致），适用于提醒角色和表盘同步。用户可编辑起止分钟、空闲秒及启用状态，第一条匹配规则优先，未匹配则回到默认图。
- 原生设置页在「皮肤」当前皮肤下按声明显示控件；更改后沿用已有 skinCatalogRequest 刷新机制。没有声明的旧皮肤不增加控件。全部角色可直接选用。
- 用户覆盖存于数据目录的 `skin-settings/<skin-id>.toml`，不写入原皮肤包。加载时检查声明、边界和选项；失效字段回退默认。保存先写临时文件再替换。更新同 ID 皮肤可保留有效设置。compile OFF 不应用用户交互覆盖。
- 当前未实现候选窗挂件鼠标点击、自由位置编辑和任意配置表达式；仍不引入 HTML/JS 引擎。不上传私有皮肤素材。


### P6.1: settings input-target lifetime and decorated candidate layout

- Before a live container replaces its child tree, clear the Window's cached hover, capture and focus targets that belong to that tree, and invalidate the scene's dirty layout path. This avoids stale references when catalog refresh arrives between rapid clicks. Removed controls do not receive a synthetic release.
- For a candidate scene with free decorations, preserve the normal content-width budget and add the actual frame/decoration reserve separately. Measure again at the final card width to account for wrapped preedit. Use the monitor work-area height instead of half-screen height for the decorated host, and avoid reapplying the half-screen clamp at placement.
- If the screen cannot fit the whole requested reserve, reduce reserve proportionally before compressing the text card; very large mascots can be cropped near the screen edge. Clip the card's content at its bounds as a final safeguard. Extremely long preedit or candidate pages larger than the entire screen still need separate overflow/pagination work; do not silently change candidate indexing.
- Ordinary skins without free decorations retain the existing host sizing policy. No changes to P5 cancellation or the input engine. Added regression tests for removed controls and the padding budget; Windows interaction and long-text visual regression still require device testing.


## P7: performance, isolation and focused regression checks

P6.1 device baseline: commit 43c9d6f2ea58a5002958c5fc08a6a7d7b48ffcb3, Dev build #115; user reported 12/12 focused checks passed. No new interaction or private skin assets in this stage.

- Still-image LRU: 64 entries rather than 4, with 32 MiB ordinary-image pixel budget per DeviceResources. A single oversized image remains displayable; this is not a hard process memory cap. The separate 64 MiB animation budget is unchanged. Both still-image byte accounting and cached entries are cleared on skin reload or target discard.
- Interrupt selection takes a consistent timestamp snapshot. A key-state generation changes on reset, binding configuration or enable-state change; an interrupt following a reset starts a new clock even if no frame was painted between the reset and the next key. No text/history storage is introduced.
- A user skin-settings file over 1 MiB is ignored in favor of defaults; syntax errors and invalid fields already fall back via the existing loader. This is a local configuration guard, not a complete sandbox for arbitrary image assets.
- Standalone tests compile real runtime headers twice, with MSIME_ENABLE_INTERACTIVE_SKINS=0 and =1. Dev build runs them with sanitizers on Linux; the normal Windows product build still defaults to ON. Manual workflow_dispatch with component=server (or all for an installer) and interactive_skins=false builds the complete Windows target with extensions disabled. Ordinary animated images remain supported. The runtime OFF test is not equivalent to a successful complete Windows OFF build.
- Remaining: measure cache hit rate and GPU/CPU memory under long-running Windows use; review combined animated working sets exceeding the animation budget; validate the full OFF build, high-DPI and multi-monitor placement, and malformed settings on Windows. Existing extreme whole-screen content overflow limitation remains. No changes to cancelled P5, no new click actions, no upstream PR.

Local focused test command:

```sh
cmake -S server/tests/interactive_skin -B build-skin-runtime -DMSIME_SKIN_TEST_SANITIZE=ON
cmake --build build-skin-runtime
ctest --test-dir build-skin-runtime --output-on-failure
```


### P7.1: preserve user skin overrides across upgrades

P7 device test: 11/13 confirmed; user reported role and time settings reset after an upgrade. The full installer cleaned unlisted data-directory entries in exclusively owned data directories, including the P6 `skin-settings` folder. The directory is now classified as user skin data and excluded from app_data payload copies. Shared-directory removal leaves nonempty skin folders alone. On data-directory relocation, copy overrides before other user data moves; refuse to overwrite a nonempty destination override folder or proceed on copy failure. Resolve conflicts (including a partial copy from a failed migration) by backing up both folders before retrying. Normal same-path upgrades do not run that copy. Packaging policy assertions were added to installer/tests/package-files.ps1. Existing deleted settings cannot be reconstructed by this change; back up the current overrides before testing the new installer. Full installer upgrade and relocation behavior still require Windows verification.


## P8：合并前审查（2026-12-07）

- 实机稳定基线：P7.1，Dev build #127，源码 7d401e07da148f26798a75b8b3f9a1c48a5b0690；同目录覆盖升级配置保留 6/6 通过。编译、独立运行时 ON/OFF 测试及 Windows 集成 CTest 均无失败；集成套件存在跳过项，不能宣称每个测试均已执行。
- 完整 Windows OFF 验证单独放在 `validation/interactive-skins-off`，从 P7.1 文档提交 2ee12da7e3475285531fdbb9158d99774f164ef5 建立。仅改变验证分支 CI 参数，跳过 TSF 和安装包重复构建；不覆盖日常使用的 ON 分支。待实际 CI 结果。
- 开关语义：编译 OFF 不应用个人交互覆盖；运行时 OFF 停止交互调度及输入计数，但已经应用的角色默认图、尺寸等个人外观覆盖可以继续保留。普通动图不依赖交互开关。
- 资源审查：本分支对初始上游基线的 44 个变更文件均为源码、配置、CI、测试或文档；净差异中无 PNG、APNG、GIF、SSF 或皮肤压缩包，也无 P5 余额模块。净差异检查不等价于完整历史扫描。正式提交前仍需逐提交检查，或仅从审查过的净差异创建干净分支。
- 上游基线 ca565ea47fc9411a7fd6a3d8a14c323970110a18；当前上游 develop ac23f1d11ea6075eaefdcdb600c7f95128cb077d，新增 20 个提交，19 个文件与本分支变更相交。尤其 #1708 引入 ComputeCandidateLayoutLimits、竖排高度比例和垂直分页；P6.1 的半屏预算、二次测量和裁剪策略不能直接替换上游新策略。优先使用上游布局/分页入口，再加入装饰空间预算，并重跑横竖排、长预编辑、200% 缩放及屏幕边缘测试。
- 建议在独立集成分支整理可审查提交：通用 UI 生命周期修复及测试；图片缓存与按预算取帧；交互运行时及配置解析；设置界面及升级保留；文档和原创/可再分发示例。Fork 专用 CI 及开发证书 BOM 修复不混入功能 PR（如需要可单独提出）。不要提交付费素材、P5 试验历史、私有配置或签名私钥。
- 仍需验证：完整 Windows OFF 构建结果、高 DPI/多显示器、换数据目录迁移、上游适配后的回归；没有执行上游合并或发起 PR。


### P8：v0.15.0 正式发布基线适配（2026-12-18）

- 私用集成分支固定上游发布 tag v0.15.0 对应提交 `2006607c6c127d3e16610cbea431b656cbd8dce7`，放弃追踪浮动 develop；P7.1 原分支 `feature/skin-animation-module` 保留于 `f35838e7bcfa2fc53151f4c5552fc122cbc0cbf5`。
- 与共同基线 `ca565ea47fc9411a7fd6a3d8a14c323970110a18` 比较，发布提交只变更 5 个词库管理/测试文件，与 P7.1 的 44 个净变更文件无重叠。集成分支从正式发布提交重建，保留 P7.1 审查过的净差异而非合入全部实验提交历史。无额外第三方皮肤素材。
- 正式 tag 的 version.txt 仍是 0.7.1；仅在 Fork 的 dev-build 工作流以 MSIME_DEV_BUILD_BASE_VERSION 指定 0.15.0 基线，保留 -dev 日期/提交后缀。不改官方 version.txt、发布工作流或 tag，防止误认成官方安装包。
- P7.1 的完整 Windows Server compile OFF 构建 #128 与 ON/OFF 独立运行时测试已通过（该次 TSF 和安装包未构建）。P8 需重新执行完整 ON 构建与 Windows Server OFF 构建，并进行系统 DPI、跨屏、配置保留、数据目录迁移及长时使用实机检查。
- Explorer.EXE 在多个 Windows 版本出现 ntdll.dll / 0xc0000005；当前进程检查证实 TSF DLL 已加载，但不能据此确认输入法导致崩溃。P7.1 的 44 个净变更路径和 v0.15.0 新增的 5 个变更路径均无 windows/ TSF 源码改动；不将切换基线视为崩溃修复。持续对照运行时 OFF、微软拼音与必要的故障调用堆栈调查。不在本次合并内引入未证实的 TSF 核心逻辑改动。
