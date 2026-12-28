# Disclaimer / 免责声明

> **English** · [简体中文](#user-content-zh-cn)

<a id="en"></a>
## English

**This repository is provided for non-commercial personal study, UI/SDK development, and simulator experimentation only. Use entirely at your own risk.**

- **What this repository contains**: The open-source UI layer (`ui/`), public Host-to-App ABI (`sdk/`), font-baking utilities (`tools/`), and a standalone desktop simulator (`sim/`). It contains **no** proprietary vehicle firmware, **no** platform drivers, **no** installation tooling, and **no** flashing utilities.
- **Closed-source host runtime**: On target hardware, UI applications run inside an isolated process boundary hosted by the closed-source **Nimo Core** runtime (not included in this repository). Compiling or running the desktop simulator does not interact with vehicle hardware.
- **No warranty**: The software is provided "as is", without warranty of any kind, express or implied, including merchantability, fitness for a particular purpose, correctness, or safety.
- **Do not operate test builds while driving**: Any experimentation on vehicle hardware must take place only while stationary, in park, in a safe environment. Modifying in-vehicle systems may affect vehicle safety, warranty, and regulatory compliance — all responsibility rests with the user.
- **Licensing**: See [LICENSE](LICENSE) (PolyForm Noncommercial License 1.0.0 for `ui/`, `sim/`, `tools/`), [sdk/LICENSE](sdk/LICENSE) (MIT License for `sdk/`), and trademark notices in [README.md](README.md).
- **Third-party trademarks & non-affiliation**: *Porsche*, *PCM*, *BOSE*, *Burmester*, and other referenced product names are trademarks or registered trademarks of their respective owners and are used strictly for descriptive compatibility identification. This project is an independent community effort and is not affiliated with, sponsored by, or endorsed by Dr. Ing. h.c. F. Porsche AG or Harman International.

---

<a id="zh-cn"></a>
## 简体中文

**本仓库仅用于非商业性的个人学习、UI/SDK 应用层开发与桌面模拟器试验，使用者自行承担全部风险。**

- **本仓库包含内容**：开源应用层界面代码（`ui/`）、公开宿主通信 ABI（`sdk/`）、字库/图标烘焙工具（`tools/`）以及独立桌面模拟器（`sim/`）。仓库中**不包含**任何原厂固件、车机底层驱动、系统安装程序或刷写工具。
- **闭源宿主运行时边界**：在实机上，应用层运行于独立进程边界内，由闭源宿主 **Nimo Core** 负责硬件驱动、安全仲裁与开机品牌显示（本仓库不含该闭源运行时）。在桌面端编译运行模拟器不会触碰任何车辆硬件。
- **无担保声明**：本软件按“现状”提供，不作任何明示或暗示担保（包括适销性、特定用途适用性、正确性或无害性）。
- **禁止在行车过程中试验**：任何针对车机硬件的测试必须在车辆静止、驻车且场地安全的前提下进行。调整车载系统可能影响车辆安全、保修与合规性，全部责任由使用者自行承担。
- **许可说明**：`ui/`、`sim/`、`tools/` 适用 [LICENSE](LICENSE)（PolyForm Noncommercial 1.0.0 协议），`sdk/` 适用 [sdk/LICENSE](sdk/LICENSE)（MIT 协议），品牌标识归属见 [README.zh-CN.md](README.zh-CN.md)。
- **第三方商标与非官方关联声明**：*Porsche（保时捷）*、*PCM*、*BOSE*、*Burmester（柏林之声）* 等相关产品名称均为各自权利人的商标或注册商标，仅用于客观指明硬件适配范围。本项目为独立社区技术项目，与保时捷股份公司（Dr. Ing. h.c. F. Porsche AG）及哈曼国际（Harman International）无任何隶属、合作或官方背书关系。
