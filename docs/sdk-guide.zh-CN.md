# SDK 与模拟器开发指南

> [English](sdk-guide.md) · **简体中文** · [返回 README](../README.zh-CN.md)

## 1. 编写自定义场景

仓库自带一个极简可运行示例：[`sdk/examples/scene_hello.c`](../sdk/examples/scene_hello.c)（`SCENE_HELLO`）。

每个场景通过定义 `static const PcmScene` 描述符，并在入口处调用 `shell_register()` 注册到外壳：

1. **引入基础绘图与外壳头文件**：
   - `ui/scenes/gfx.c`：带裁剪边界的绘制原语（`gfx_rrect`、`gfx_rrect_ring`、`gfx_circle`、`gfx_text_s`、`gfx_text_cy`、`gfx_icon`）。
   - `ui/scenes/v3_theme.h`：主题调色板（`V3_CARD`、`V3_CARD2`、`V3_LINE`、`V3_INK`、`V3_SEC`、`V3_MUT`、`V3_RED`）与字阶常量（`FS_FOOT`、`FS_BODY`、`FS_TITLE`、`FS_NUM`、`FS_BIG`）。
   - `ui/sys/shell_draw.c` 与 `ui/sys/pcm_shell.c`：统一页框 `v3_chrome_b`、触摸按下反馈（`PRESS_ACT`、`shell_press_on`）以及导航栈（`shell_goto`、`shell_back`）。
2. **遵守颜色宏语法约束**：
   - `V3_RED` 等颜色宏会展开为三个逗号分隔的分量（`r,g,b`），**切勿**直接写进三元表达式 `cond ? V3_RED : V3_MUT`，请改用 `if / else`。
   - `V3_GREEN` 与 `V3_GREEN_BG` 仅用于通话呼叫/接听按钮。
3. **遵守能力契约与非伪造渲染规则**：
   - 先查阅 `ui/sys/pcm_caps.h`，并通过 `ui/sys/pcm_sys.h` 的 `pcm_*()` 访问器读取可能缺失的字段（`pcm_clock`、`pcm_bt_link`、`pcm_shuffle`、`pcm_repeat`）；当数据不可用时直接省略对应元素，不要绘制虚假默认值。

---

## 2. 构建并运行独立模拟器

```bash
# 构建标准模拟器
./sim/build.sh

# 编入 SDK 示例场景 ("hello")
./sim/build.sh --with-hello

# 直接以 "hello" 场景渲染一帧到 PPM 并退出
STUDIO_SCENE=hello STUDIO_DUMP_PPM=/tmp/hello.ppm ./build/pcm_next_sim

# 或启动交互式模拟器与浏览器控制台（访问 http://localhost:8770）
./build/pcm_next_sim &
python3 sim/sim_server.py
```

`sim/sim_main.c` 支持的环境变量：
- `STUDIO_SCENE`：启动默认进入的场景 ID（`source`、`btplay`、`radio`、`aux`、`phone`、`settings` 或 `hello`）。
- `STUDIO_LANG`：初始界面语言（默认 `en`，传 `zh` 切换简体中文）。
- `NIMO_FONT` / `NIMO_FONT_KO`：可选外部 `.fnt` 字库路径（默认查找 `fonts/studio_v3.fnt` 与 `fonts/studio_v3_ko.fnt`）。
- `STUDIO_DUMP_PPM`：完成完整渲染后导出单帧 PPM 图片并退出 `0`。

---

## 3. 烘焙多字阶字库与图标

大体积 `.fnt` 二进制字库不纳入 Git 跟踪，可通过 `tools/bake_v3.sh` 在本地按需生成：

1. 准备遵循 SIL Open Font License 的 `NotoSansSC-var.ttf` 与 `NotoSansKR-var.ttf`。
2. 执行烘焙脚本：
   ```bash
   NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf \
   NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf \
   ./tools/bake_v3.sh
   ```
3. `bake_v3.sh` 会按 `v3_theme.h` 的五档字阶（`12`、`16@450`、`24@450`、`40:ascii@450`、`72:digits@450`）光栅化基础字库，调用 `tools/bake_icons.py` 追加距离场抗锯齿图标，生成韩文补充字库 `fonts/studio_v3_ko.fnt`，并校验 4 字节对齐与 `STUDIO_FONT_CAP`（`ui/sys/font_cap.h`）上限。
