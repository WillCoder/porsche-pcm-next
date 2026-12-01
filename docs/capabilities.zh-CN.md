# 应用层能力契约与渲染规范

> [English](capabilities.md) · **简体中文** · [返回 README](../README.zh-CN.md)

## 1. 能力契约（`ui/sys/pcm_caps.h`）

UI 层把系统边界固化为编译期常量，而非仅靠注释口头约定：

- **已启用（`1`）**：`CAP_PLAY_PAUSE`、`CAP_NEXT_PREV`、`CAP_SHUFFLE_REPEAT`、`CAP_TRACK_TEXT`、`CAP_REMOTE_RESUME`、`CAP_FULLSCREEN_OVERLAY`、`CAP_PARTIAL_REDRAW`、`CAP_READ_INPUT`、`CAP_PHONE_HANGUP`、`CAP_CALL_STATE`、`CAP_PHONE_DIAL`、`CAP_PIM_CONTACTS`、`CAP_CALL_HISTORY`。
- **明确禁用（`0`）**：`CAP_SEEK`、`CAP_ALBUM_ART`、`CAP_LYRICS`、`CAP_FAVORITE_SYNC`、`CAP_AUDIO_SPECTRUM`、`CAP_BROWSE_LIBRARY`、`CAP_TRACK_INDEX`、`CAP_PHONE_BATTERY`、`CAP_AUX_DETECT`、`CAP_RDS_NAME`、`CAP_CALL_DURATION`、`CAP_NUMBER_TYPE_LABEL`、`CAP_CONTACT_PHOTO`。

`ui/sys/pcm_caps.h` 与 `ui/scenes/scene_phone.c` 内置编译期 `#if` / `#error` 守卫，直接拦截伪造音频频谱或无数据源字段的误用。

---

## 2. 不可靠字段访问纪律（`ui/sys/pcm_sys.h`）

带 `u_` 前缀的字段可能随手机型号或链路状态暂时缺失：

- 场景须统一通过访问器读取（`pcm_clock`、`pcm_bt_link`、`pcm_battery`、`pcm_track_index`、`pcm_shuffle`、`pcm_repeat`、`pcm_freq_am`）。
- 访问器返回 `0` 时，页面**必须省略对应元素**，不得绘制伪造默认值或占位图标。

---

## 3. RGBA5551 有序抖动与排版引擎（`ui/scenes/gfx.c`）

- **8×8 有序抖动**：`RGBA5551` 每个颜色通道仅 5 位（32 级色阶），`gfx_pack_d()` 按屏幕坐标查 8×8 Bayer 矩阵后再量化，消除暗背景渐变色带。
- **字阶贴档**：`gfx_sc()` 在 `GFX_SNAP_PX`（`1 px`）容差内直接贴合预烘焙字阶（`12`、`16`、`24`、`40`、`72`），避免文字发糊；`gfx_text_lim_e()`（`GFX_ELL_AUTO`）按 UTF-8 字符边界截断并自动匹配拉丁 `...` 或中文 `…`。
- **免字库兜底**：模拟器未加载外部 `.fnt` 字库时，自动切换至内置 `GFX_ASCII_5X7` 渲染英文界面，确保仓库拉取后零配置即可编译预览。

---

## 4. 通讯录排序与分组模型（`ui/sys/phone_model.c`、`ui/sys/pinyin_gb.h`）

- 无标准库依赖的纯 C89 模型构建器（`pbm_build`），支持：
  - 英文（`A–Z`）、简繁汉字拼音排序（依托 `ui/sys/pinyin_gb.h`）及韩文谚文初声 14 组归类（`ㄱ–ㅎ`，紧音归入对应平音）。
  - 自适应单页/双页字母索引网格（`pbm_lg_layout`）。
  - 双缓冲只读视图快照（`pbv_acquire` / `pbv_release`）与当次行程通话观察器（`phone_trip.c`）。
