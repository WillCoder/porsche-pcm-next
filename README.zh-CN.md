# PCM Next（`porsche-pcm-next`）

**面向保时捷 PCM 3.1（800×480）的开源应用层 UI、SDK ABI v1 与独立桌面模拟器**

> [English](README.md) · **简体中文** · [安装指南](docs/install-guide.zh-CN.md) · [用户协议 EULA](EULA.md) · [免责声明](DISCLAIMER.md)
>
> **当前状态**：本仓库公开应用层 UI 源码、`nimo_sdk.h` ABI v1 契约、字库烘焙工具以及独立桌面模拟器。预构建 **Nimo Core** 车机发行版 **`v2.137.6`**（闭源运行时 + 零原厂固件安装器 + 免重刷热更升级包）通过 [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) 另行免费提供，适用 [EULA.md](EULA.md)。

---

## 公开测试版（`v2.137.6`）

> [!WARNING]
> **刷写与测试版风险提示**：首次全新安装会改写 PCM 3.1 内部闪存（Flash），写入期间断电、电压骤降、挂 `R` 挡或拔盘存在**变砖风险**。本版本已完成 SH-4 台架与 BOSE 实车验证，原厂 `CHN400 4.76` 多车样本公开验证仍在进行中——请仅在 **`P` 挡稳定供电**（建议外接电瓶稳压电源）下操作，妥善保存备份 U 盘，严禁行车途中测试。软件按“现状（AS IS）”提供，风险自负，详见 [DISCLAIMER.md](DISCLAIMER.md) 与 [EULA.md](EULA.md)。

- **支持范围**：**2012–2016 款 911 (991.1) / Boxster (981) / Cayman (981)** · Porsche PCM 3.1（800×480）· **中规 `CHN400 4.76`（`IFS_9X1` 分支）** · ✅ **标准音响 / ASK** 与 ✅ **BOSE** · ❌ **Panamera 970、Cayenne 958、Macan、早期 997.2/987.2、Burmester（柏林之声）** 及其他区域/版本目前暂不支持（写前只读拦截，零刷写风险）。
- **`v2.137.6` 更新重点**：修复倒车影像（RVC）NTSC 有效画幅与视口对齐（消除原厂后视摄像头画面纵向压缩与底部卷绕错位），并补齐发行组件符号表与节区加固剥离。
- **核心特性**：全新 800×480 UI（音源 / 蓝牙 / 收音机 / AUX / 电话 / 设置）、仪表副屏（Kombi MFD）曲目与 5 Hz 指南针显示、开机画面与静音控制、**零原厂镜像本地合成**、双备份原厂回退（D1）。
- **全新安装（原厂 `CHN400 4.76` 首次刷入，三步完成）**：
  1. 前往 [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) 下载 `pcm-next-v2.137.6-usb.zip` 与 `SHA256SUMS.txt` 并核对 SHA-256。
  2. 打开在线自助领码页 **[VIN License Portal](https://pcm-next-license.nimo-studio.workers.dev)**（浏览器本地计算 64 位 `vin_hash`，明文 VIN 绝不离开设备）免费一键下载 224 字节 `license.pfr`。（备用通道：[portal/index.html](portal/index.html) + [Beta 授权申领模板](https://github.com/WillCoder/porsche-pcm-next/issues/new?template=beta-license-request.yml)。）
  3. 解压全部内容至 **FAT32** U 盘根目录，将 `license.pfr` 放在 `copie_scr.sh` 同级，挂 **`P` 挡**保持供电完成安装。
- **已装 `v2.137.5` 车主免重刷热更升级（零 Flash 擦写）**：
  - 下载轻量热更包 `pcm-next-v2.137.6-hot-update.zip`（`428,803` 字节），将其中的 `PCMFORGE_FIRMWARE/` 解压至一支**干净的 FAT32 U 盘根目录**（原含安装前备份的 D1 备份 U 盘请继续妥善留存，无需重新下载 `license.pfr`），车辆挂 **`P` 挡**并在已进入 PCM Next 界面的状态下插入 U 盘，约 5–10 秒即可自动热更重启至 `v2.137.6`。
- 完整指南与排障：**[docs/install-guide.zh-CN.md](docs/install-guide.zh-CN.md)** · **[EULA.md](EULA.md)**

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
├── portal/                      # 浏览器本地 VIN 哈希生成页（免费领码入口）
├── .github/ISSUE_TEMPLATE/      # Beta 授权申领与问题反馈模板
├── EULA.md                      # 预构建 Nimo Core 发行包个人非商业 EULA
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
| **Nimo Core** 宿主运行时与安装链路 | 专有免费个人使用许可（[EULA.md](EULA.md)） | 仅以加固后的发行产物形式另行提供，禁止商业分发、禁止剥离开机品牌标识（`Powered by Nimo Studio`）或进行二进制提取 |
| **Nimo Studio** / **PCM NEXT** 标识 | **All Rights Reserved** | 代码开放不授予官方商标或品牌授权 |

> **第三方商标与非官方关联声明**：文中提及的 *Porsche（保时捷）*、*PCM*、*BOSE*、*Burmester（柏林之声）* 等车型与音响名称均为其各自权利人的商标或注册商标，仅用于客观说明硬件兼容范围。**PCM Next / Nimo Studio** 系独立车主社区研发项目，与保时捷股份公司（Dr. Ing. h.c. F. Porsche AG）及哈曼国际（Harman International）不存在任何隶属、赞助或官方授权关系。

---

## 署名与致谢

本项目由 **Nimo Studio（WillCoder）** 主导设计、工程实现与维护，并由 **ChatGPT** 与 **Gemini** 协同参与研发。
