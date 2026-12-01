# 架构说明：双层宿主 / 应用分离设计

> [English](architecture.md) · **简体中文** · [返回 README](../README.zh-CN.md)

## 1. 设计目标

PCM Next 通过明确的进程边界，将**闭源车机宿主（`Nimo Core`）**与**开源表现及应用层（`PCM Next App / UI SDK`）**彻底解耦：

1. **故障隔离**：社区主题或自定义界面进程若出现异常退出、越界或渲染卡顿，仅重启 UI 客户端进程，`Nimo Core` 保持存活并立即接管画面，回退到内置最小安全界面。
2. **安全仲裁归属宿主**：倒车/驻车让屏、来电优先接管、硬键全局路由与硬件看门狗均由 `Nimo Core` 独占负责。
3. **开机品牌归属宿主**：开机画面（`Powered by Nimo Studio`）及最低保底展示窗口归 `Nimo Core` 独占；在 `NIMO_HOST_FLAG_BOOT_LOCKED` 标志生效期间，应用层提交的帧不予上屏。
4. **应用层与车机底层零耦合**：所有页面仅依赖 `ui/sys/pcm_sys.h`（外部插件对照 `sdk/nimo_sdk.h`），绝不直接链接车机私有库或打开底层设备节点。

---

## 2. 公开 ABI 与共享内存边界（`sdk/nimo_sdk.h`）

宿主与应用之间通过带版本号的结构体契约通信（`NIMO_SDK_ABI_VERSION`、`abi_version`、`struct_size`）：

- **帧缓冲通道（`NimoShmHeader`）**：
  - 分辨率：`NIMO_FB_W × NIMO_FB_H`（`800 × 480`），16 位 `RGBA5551` 格式（`NIMO_FB_BYTES = 768000`）。
  - 局部脏矩形：`dirty_x0`、`dirty_y0`、`dirty_x1`、`dirty_y1` 支持在开启 `CAP_PARTIAL_REDRAW` 时只搬运变化区域。
  - 帧同步：应用递增 `frame_seq`，宿主消费后更新 `ack_seq`。
- **只读状态快照（`NimoStateSnapshot`）**：
  - 向应用层提供当前音量 `volume`、静音 `muted`、音源 `source`（`NimoSource`）、播放状态 `play_state`（`NimoPlayState`）、进度 `pos_ms`/`dur_ms`、曲目元数据（`title`、`artist`、`album`、`genre`、`device`）、收音频率（`freq_fm_khz`、`freq_am_khz`）、时钟（`hour`、`minute`）以及链路/模式状态（`bt_link`、`shuffle`、`repeat`）。
- **事件与高层语义指令（`NimoEventType`、`NimoCommandId`、`NimoHostApi`）**：
  - 宿主向应用派发抽象输入事件（`NIMO_EV_ROTARY`、`NIMO_EV_KEY_DOWN/UP`、`NIMO_EV_TOUCH_DOWN/UP/MOVE`）；
  - 应用向宿主发送高层语义指令（`NIMO_CMD_PLAY`、`NIMO_CMD_PAUSE`、`NIMO_CMD_NEXT`、`NIMO_CMD_PREV`、`NIMO_CMD_VOL_STEP`、`NIMO_CMD_SET_SOURCE`、`NIMO_CMD_TUNE`、`NIMO_CMD_TUNE_STEP`、`NIMO_CMD_PHONE_*`）。

---

## 3. UI 外壳与场景生命周期（`ui/sys/pcm_shell.c`）

所有内置页面与第三方场景统一实现 `PcmScene` 接口：

- `id`：唯一场景标识（如 `"source"`、`"btplay"`、`"hello"`）。
- `enter()` / `leave()`：可选的进出生命周期回调（可用于几何自检或重置焦点）。
- `render(fb, st, t_ms)`：必需的渲染入口，向 `fb` 绘制 `RGBA5551` 像素。
- `on_event(ev, st)`：可选输入处理函数，消费事件返回 `1`。
- `anim_ms(st)` / `anim_rect(st, x0, y0, x1, y1)`：可选局部动画刷新周期与脏矩形声明。
- `banner_who` / `shows_pos`：可选来电横幅姓名查询钩子与每秒播放进度重绘标记。

触摸交互采用「按下试探高亮 + 抬起核验执行」两阶段机制（`shell_touch_down`、`shell_touch_up`、`PRESS_ACT`），确保按下反馈与抬起生效命中完全同一目标。
