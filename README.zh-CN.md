# PCM Next（`porsche-pcm-next`）

**面向保时捷 PCM 3.1（800×480）的开源应用层 UI、SDK ABI v1 与独立桌面模拟器**

> [English](README.md) · **简体中文** · [免责声明](DISCLAIMER.md)
>
> **当前状态**：本仓库公开应用层 UI 源码、`nimo_sdk.h` ABI v1 契约、字库烘焙工具以及独立桌面模拟器。闭源宿主运行时 **Nimo Core** 与安装链路单独维护，**不包含**在本公开仓库中。

---

## 独立模拟器实景截图

| 音源选择页 | 蓝牙播放页 |
|---|---|
| ![音源页](images/01-sim-source.png) | ![蓝牙播放页](images/02-sim-btplay.png) |

| 电话页（最近通话 · 通讯录 · 拨号键盘） | 设置页（二级主从布局） |
|---|---|
| ![电话页](images/03-sim-phone.png) | ![设置页](images/04-sim-settings.png) |

---

## 整体架构

PCM Next 采用严格的 **「闭源宿主 + 开源应用层」双进程隔离架构**，既让社区开发者自由开发主题、自定义页面与插件，又守住底层车机驱动、安装链路与行车安全仲裁边界：

```text
┌────────────────────────────────────────────────────────────────────┐
│  开源应用层（本仓库）                                                │
│  · ui/scenes/   内置页面（音源 / 蓝牙 / 收音机 / AUX / 电话 / 设置）   │
│  · ui/sys/      平台无关外壳、多语言表、通讯录与行程纯逻辑模型          │
│  · sdk/         干净的版本化公开 ABI（nimo_sdk.h）与示例场景           │
│  · sim/         独立 POSIX/macOS 模拟器与浏览器控制台                 │
└───────────────────┬───────────────────────────────▲────────────────┘
                    │ 800×480 RGBA5551 共享内存       │ 只读状态快照 + 抽象事件
                    │ (768 KB) + 轻量高层语义 IPC     │
┌───────────────────▼───────────────────────────────┴────────────────┐
│  闭源核心宿主：Nimo Core（不包含在本仓库）                            │
│  · 开机画面独占权（Powered by Nimo Studio）                          │
│  · 全部车机底层驱动、音视频与蓝牙/电话传输协议                        │
│  · 安全优先仲裁（倒车/驻车让屏、来电接管）                            │
│  · 看门狗保活与异常时的内置最小安全兜底页                              │
└────────────────────────────────────────────────────────────────────┘
```

延伸阅读：
- [docs/architecture.zh-CN.md](docs/architecture.zh-CN.md) — 双进程边界、`NimoShmHeader` 与安全隔离设计
- [docs/sdk-guide.zh-CN.md](docs/sdk-guide.zh-CN.md) — 编写自定义场景、烘焙字库与使用浏览器模拟器
- [docs/capabilities.zh-CN.md](docs/capabilities.zh-CN.md) — 应用层能力契约、非伪造渲染与排序渲染规则

---

## 仓库目录

```text
porsche-pcm-next/
├── sdk/
│   ├── LICENSE                  # SDK 头文件与示例适用 MIT 协议
│   ├── nimo_sdk.h               # 公开宿主-应用 ABI v1（SHM 与 IPC 结构定义）
│   └── examples/
│       └── scene_hello.c        # 极简可交互自定义场景示例
├── ui/
│   ├── sys/                     # 平台无关外壳、i18n 文案、能力契约、电话数据模型
│   └── scenes/                  # RGBA5551 软绘原语、V3 主题色阶、内置场景
├── sim/
│   ├── nimo_sim_host.c          # 带合成演示数据的 POSIX/macOS 模拟后端
│   ├── sim_main.c               # 模拟器入口
│   ├── sim_server.py            # 零依赖 Python 浏览器控制台（localhost:8770）
│   └── build.sh                 # 一键构建模拟器脚本
├── tools/
│   ├── bake_font.py             # 多字阶灰度字模烘焙脚本（.fnt）
│   ├── bake_icons.py            # 距离场圆润图标烘焙脚本
│   ├── bake_v3.sh               # V3 字体与图标一键烘焙配方
│   └── charsets/                # 繁简对照与多音字拼音冻结表
├── docs/                        # 英文主文档及对应 .zh-CN.md 译本
└── images/                      # 模拟器截图
```

---

## 快速开始（独立模拟器）

环境依赖：标准 C 编译器（`cc`）与 `libm`；浏览器控制台需要 Python 3。

1. **构建模拟器**（无外部 `.fnt` 字库时自动启用内建 5×7 ASCII 兜底字模，零配置即可运行英文界面）：
   ```bash
   ./sim/build.sh
   ```
   如需同时编入 SDK 示例场景（`SCENE_HELLO`）：
   ```bash
   ./sim/build.sh --with-hello
   ```

2. **离线截帧检查或启动交互式浏览器预览**：
   ```bash
   # 渲染单帧为 PPM 并退出
   STUDIO_SCENE=btplay STUDIO_DUMP_PPM=/tmp/pcm_next_preview.ppm ./build/pcm_next_sim

   # 或启动交互式模拟器 + 浏览器控制台（访问 http://localhost:8770）
   ./build/pcm_next_sim &
   python3 sim/sim_server.py
   ```

3. **可选：烘焙完整中日韩字库**：
   大体积二进制 `.fnt` 字库文件不提交进 Git。准备 `NotoSansSC-var.ttf` 与 `NotoSansKR-var.ttf`（SIL OFL）后运行：
   ```bash
   NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf \
   NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf \
   ./tools/bake_v3.sh
   ```
   模拟器会自动读取 `fonts/studio_v3.fnt` 与 `fonts/studio_v3_ko.fnt`（也可通过环境变量 `NIMO_FONT` / `NIMO_FONT_KO` 指定路径）。

---

## 许可协议与品牌声明

| 范围 | 适用协议 | 说明 |
|---|---|---|
| `sdk/`（`sdk/nimo_sdk.h`、`sdk/examples/`） | **MIT**（[sdk/LICENSE](sdk/LICENSE)） | 宽松许可，鼓励第三方编写插件、自定义页面与适配层 |
| `ui/`、`sim/`、`tools/` | **PolyForm Noncommercial 1.0.0**（[LICENSE](LICENSE)） | 允许个人学习、社区二开与免费非商业分享；**严禁用于任何商业售卖或搭售** |
| **Nimo Core** 宿主运行时与安装链路 | 专有免费个人使用许可（EULA） | 仅以加固后的发行产物形式另行提供，禁止商业分发、禁止剥离开机品牌标识（`Powered by Nimo Studio`）或进行二进制拆解 |
| **Nimo Studio** / **PCM NEXT** 标识 | **All Rights Reserved** | 代码开放不授予官方商标或品牌授权 |

---

## 署名与致谢

本项目由 **Nimo Studio（WillCoder）** 主导设计、工程实现与维护，并由 **ChatGPT** 与 **Gemini** 协同参与研发。
