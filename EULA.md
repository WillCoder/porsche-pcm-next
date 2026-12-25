# Nimo Core & Installer End-User License Agreement (EULA) / 最终用户许可协议

> **English** · [简体中文](#user-content-zh-cn)

<a id="en"></a>
## English

This End-User License Agreement ("EULA") governs the closed-source **Nimo Core** target runtime, prebuilt **PCM Next** installer release packages distributed via GitHub Releases (e.g., `pcm-next-*-usb.zip`), and VIN-bound `license.pfr` license files provided by **Nimo Studio (WillCoder)**.

Open-source components inside this repository remain governed by their own licenses (see the **Licensing Matrix** below).

### 1. License Grant (Personal, Non-Commercial Use)

Subject to your compliance with this EULA, Nimo Studio grants you a free, revocable, non-exclusive, non-transferable license to download, install, and run the official prebuilt PCM Next release package and a validly issued `license.pfr` **strictly for personal, non-commercial use on your own Porsche PCM 3.1 vehicle**.

### 2. Restrictions

You may **not**:

1. **Commercial use or redistribution**: Sell, resell, rent, sublicense, bundle with hardware, offer paid installation services, or redistribute prebuilt installer archives, release blobs, or `license.pfr` files on any third-party platform or marketplace.
2. **Branding removal**: Strip, obscure, replace, or bypass the `Powered by Nimo Studio` boot splash or any official attribution displayed by Nimo Core.
3. **Binary modification or extraction**: Modify, tamper with, statically extract assets from, or repackage the closed-source runtime or installer binaries, or create unauthorized derivative distribution packages from them.
4. **License transfer or sharing**: Share, publish, clone, or reuse a VIN-bound `license.pfr` across vehicles other than the vehicle whose VIN hash it was issued for.

### 3. Licensing Matrix

| Component | Scope | License |
|---|---|---|
| Public SDK | `sdk/nimo_sdk.h`, `sdk/examples/` | **MIT** ([sdk/LICENSE](sdk/LICENSE)) |
| Open UI Layer & Simulator | `ui/`, `sim/`, `tools/` | **PolyForm Noncommercial 1.0.0** ([LICENSE](LICENSE)) |
| **Nimo Core** Runtime & Installer Releases | Prebuilt `pcm-next-*-usb.zip` & `license.pfr` | **This EULA** (Proprietary Free-for-Personal-Use) |
| Trademarks & Branding | **Nimo Studio**, **PCM Next**, boot artwork | **All Rights Reserved** |

Bundled font files (`studio_v3.fnt`, `studio_v3_ko.fnt`) in release packages are derived from **Noto Sans SC / Noto Sans KR** under the **SIL Open Font License 1.1** (full text included in `THIRD_PARTY_NOTICES.txt` inside the release archive).

### 4. Safety & "AS IS" Warranty Disclaimer

- **No warranty**: The software and release packages are provided **"AS IS"**, without warranty of any kind, express or implied, including merchantability, fitness for a particular purpose, correctness, or compatibility with every vehicle configuration.
- **Stationary installation only**: Always install or roll back while parked in **`P`** with stable power. Never engage reverse gear (`R`), unplug the USB drive, cut power, or operate test builds while driving.
- **Limitation of liability**: Nimo Studio is not liable for vehicle downtime, warranty impact, data loss, hardware damage, or regulatory issues resulting from installation or use. All risk and responsibility rest with the user. See also [DISCLAIMER.md](DISCLAIMER.md).

### 5. Termination & Updates

This license terminates automatically if you breach any restriction above. Nimo Studio may update this EULA for future releases; continued download or installation of new releases constitutes acceptance of the updated terms.

---

<a id="zh-cn"></a>
## 简体中文

本《最终用户许可协议》（以下简称“EULA”）适用于由 **Nimo Studio（WillCoder）** 通过 GitHub Releases 提供的闭源 **Nimo Core** 目标运行时、预构建 **PCM Next** 安装发行包（例如 `pcm-next-*-usb.zip`）以及绑定车辆 VIN 哈希的 `license.pfr` 授权文件。

本仓库中的开源源码部分仍适用各自对应的开源协议（见下方**许可矩阵**）。

### 1. 授权范围（仅限个人非商业使用）

在遵守本 EULA 前提下，Nimo Studio 授予您一项免费、可撤销、非独占、不可转让的许可，允许您仅在**本人拥有的保时捷 PCM 3.1 车辆上，出于个人非商业目的**下载、安装并使用官方预构建发行包与合法签发的 `license.pfr`。

### 2. 禁止行为

您**不得**从事以下任何行为：

1. **商业使用或二次分发**：出售、转售、出租、转授权、随硬件搭售、提供付费代装/代刷服务，或在任何第三方平台、网盘、交易市场重新分发安装压缩包、发行组件或 `license.pfr` 文件。
2. **去除或篡改品牌标识**：移除、遮挡、替换或绕过 Nimo Core 开机阶段的 `Powered by Nimo Studio` 品牌画面及官方署名。
3. **二进制修改与提取**：对闭源运行时或安装器二进制执行修改、篡改、静态提取素材或重新封装为非官方衍生发行包。
4. **跨车共享或转让授权**：公开、复制、转让或将绑定单车 VIN 哈希的 `license.pfr` 用于其他车辆。

### 3. 许可矩阵

| 组成部分 | 范围 | 适用协议 |
|---|---|---|
| 公开 SDK | `sdk/nimo_sdk.h`、`sdk/examples/` | **MIT**（[sdk/LICENSE](sdk/LICENSE)） |
| 开源 UI 层与模拟器 | `ui/`、`sim/`、`tools/` | **PolyForm Noncommercial 1.0.0**（[LICENSE](LICENSE)） |
| **Nimo Core** 运行时与安装发行包 | 预构建 `pcm-next-*-usb.zip` 及 `license.pfr` | **本 EULA**（专有免费个人使用许可） |
| 商标与品牌标识 | **Nimo Studio**、**PCM Next**、开机品牌图 | **All Rights Reserved**（保留全部权利） |

发行包内附带的字库文件（`studio_v3.fnt`、`studio_v3_ko.fnt`）源自 **Noto Sans SC / Noto Sans KR**，适用 **SIL Open Font License 1.1**（完整许可文本随发行包 `THIRD_PARTY_NOTICES.txt` 一并提供）。

### 4. 安全与免责声明

- **按现状提供**：软件及发行包均按“现状（AS IS）”提供，不作任何明示或暗示担保（包括适销性、特定用途适用性、准确性及与所有车型配置的完全兼容性）。
- **仅限静止驻车操作**：安装与回退均须在车辆挂入 **`P` 挡**、供电稳定且环境安全时进行；严禁在挂 `R` 挡、拔出 U 盘、断电或行车过程中操作。
- **责任自负**：因安装或使用产生的任何车辆停机、保修影响、数据丢失、硬件损伤或合规问题，均由使用者自行承担。详见 [DISCLAIMER.md](DISCLAIMER.md)。

### 5. 终止与更新

如违反上述任何条款，本授权自动终止。Nimo Studio 可随后续版本更新本 EULA，下载或安装新版本即视为接受更新后的条款。
