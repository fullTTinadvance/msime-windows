# 交互式皮肤模块（P2.5，实验性）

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
- P3–P6 待后续开发；本模块不包含打字变速、字数养成、时间感应或点击交互。
- 上游合入前应审查格式、线程和性能，移除 Fork 专用 CI 改动，准备原创/可再分发演示素材，不提交付费皮肤。
