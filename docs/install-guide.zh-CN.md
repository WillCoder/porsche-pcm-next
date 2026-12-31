# PCM Next `v2.137.6` 安装、热更升级与回退指南

> [English](install-guide.md) · **简体中文** · [用户协议 EULA](../EULA.md) · [免责声明](../DISCLAIMER.md)

> [!CAUTION]
> **安装前必读 — 刷写与 Beta 风险提示**
>
> 1. **写 Flash / 变砖风险**：安装过程会改写 PCM 3.1 车机内部闪存（Flash）。写入期间若发生**断电、电瓶电压骤降、挂入 `R` 挡、拔出 U 盘或突发硬件/存储故障**，可能导致车机**无法开机（变砖）**，并需专业恢复或更换硬件。
> 2. **公开测试版状态**：写前预检门控、VIN 授权验签、594 MHz SH-4 台架原厂 `CHN400 4.76` 完整本地合成（约 83 秒）、ASK/BOSE 车机模式冷启、D1 回退就绪校验及 BOSE 实车路测与倒车影像（RVC）画幅验证均已通过，但**多车样本的 ASK/BOSE 实车公开验证仍在进行中**。**若无法接受测试版风险，请暂勿安装。**
> 3. **强制操作要求**：全程须停稳挂 **`P` 挡**并保持**供电稳定**（强烈建议外接 12V 电瓶稳压充电机，或在室外安全怠速）；安装与回退过程中**严禁熄火断电、挂 `R` 挡或拔出 U 盘**，**严禁在行车途中测试**。
> 4. **保修与责任自负**：修改车机软件可能影响原厂/延保质保或售后检测。本版本按“现状（AS IS）”提供，适用 [EULA.md](../EULA.md) 与 [DISCLAIMER.md](../DISCLAIMER.md)，**全部风险与后果由使用者自行承担**。请务必妥善保存内含安装前备份的 U 盘以便执行 D1 回退原厂。

## 1. 支持矩阵（`v2.137.6`）

安装前请先在车机上核对版本：**`INFO` → `Option` → `System Version`（系统版本）**。

| 项目 | 要求 | 当前状态 |
|---|---|---|
| 适配车型 | **2012–2016 款 911 (991.1) / Boxster (981) / Cayman (981)**（`PCMS02` · `IFS_9X1` 分支） | ✅ 支持 |
| 车机平台 | Porsche PCM 3.1（800×480） | ✅ 支持 |
| 区域 / 固件版本 | **中规 `CHN400` 软件版本 `4.76`（`IFS_9X1`）** | ✅ 支持（需精确匹配） |
| 功放配置 | **标准音响 / ASK** | ✅ 支持 |
| 功放配置 | **BOSE** | ✅ 支持 |
| 其他 `CHN400 4.76` 车型 | **Panamera 970（`IFS_G1_E2`）、Cayenne 958（`IFS_G1_E2`）、Macan（`IFS_MACAN`）、早期 997.2 / 987.2（`PCMS01`）** | ❌ 暂不支持（写前只读拦截） |
| 功放配置 | **Burmester（柏林之声）** | ❌ 暂不支持（写前只读拦截） |
| 其他区域 / 其他版本 | 非 `CHN400` 或版本 ≠ `4.76` | ❌ 暂不支持（写前只读拦截） |

> **诚实测试说明**：写前预检门控、VIN 授权验签、594 MHz SH-4 原厂 `CHN400 4.76` 完整镜像本地合成（约 83 秒，峰值余量 59 MB RAM）、ASK 与 BOSE 车机模式下的加固运行时冷启、出厂回退（D1）就绪校验及 BOSE 实车路测与 NTSC 倒车影像（RVC）画幅对齐均已通过。`v2.137.6` 属于公开测试版，用于进一步收集更多未改动原厂 `CHN400 4.76` ASK/BOSE 实车的体验反馈。

---

## 2. 零原厂镜像合成与安全设计

- **零原厂固件分发**：本发行压缩包**不包含**任何保时捷/哈曼原厂固件二进制；安装时在车机本地核验本车原厂 `CHN400 4.76` 备份后动态合成目标镜像。
- **完整出厂回退（D1）**：安装前会建立并保留车机本地 + U 盘双重备份，支持回退至原厂状态。
- **安全不变量**：授权校验绝不会阻断倒车影像/雷达（PDC）、音量/静音键、蓝牙来电接挂或出厂回退能力。

---

## 3. 全新安装步骤（原厂 `CHN400 4.76` 首次刷入）

> 若您的车机**已经安装并运行 PCM Next `v2.137.5`**，请直接跳至 **[第 4 节：已装 `v2.137.5` 免重刷 U 盘热更升级](#4-已装-v21375-免重刷-u-盘热更升级零-flash-擦写)**。

### 第 1 步：下载并校验整装发行包

前往 [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) 下载：
- `pcm-next-v2.137.6-usb.zip`（`25,155,823` 字节）
- `SHA256SUMS.txt`（`5,002` 字节）

拷入 U 盘前请校验 SHA-256：

```bash
# macOS / Linux
shasum -a 256 pcm-next-v2.137.6-usb.zip
# 期望值：
# d862bc7dd876771feadd51b7e3eb35a65b30a18b75be4a232e724d730e07e8e6
```

Windows PowerShell：

```powershell
Get-FileHash pcm-next-v2.137.6-usb.zip -Algorithm SHA256
```

### 第 2 步：免费获取本车 `license.pfr`（224 字节）

1. 打开在线自助领码页 **[VIN License Portal](https://pcm-next-license.nimo-studio.workers.dev)**（或本地打开 `portal/index.html`）。
2. 输入 17 位保时捷 VIN（`WP0` / `WP1`）。
   - 浏览器**仅在本地**计算 `SHA-256("PCMNEXT-VIN-V1:" || 大写17位VIN)`。
   - **明文 VIN 不会离开本设备，也不会写入 `license.pfr`。**
3. 点击 **生成并下载 `license.pfr`** 即可免费直接下载 224 字节授权文件。（如需备用申领方式，也可提交 64 位 `vin_hash` 至 **Beta License Request** Issue 模板，**切勿在公开 Issue 中粘贴明文 VIN。**）
4. 保存下载的 224 字节 `license.pfr`。

### 第 3 步：制作 FAT32 U 盘

1. 将 U 盘（建议 ≥ 4 GB）格式化为 **FAT32**。
2. 将 `pcm-next-v2.137.6-usb.zip` 的**全部内容**解压到 **U 盘根目录**（确保 `copie_scr.sh` 直接位于根目录，不要多套一层文件夹）。
3. 将 `license.pfr`（224 字节）放到**同一 U 盘根目录**（与 `copie_scr.sh` 同级）。

```text
<U盘根目录>/
├── copie_scr.sh
├── license.pfr
├── README.txt
├── THIRD_PARTY_NOTICES.txt
├── PCMFORGE_FRONTEND_20261013_133000/
├── PCMFORGE_INSTALL_20261013_133000/
└── PCMFORGE_RELEASE/
```

### 第 4 步：上车安装

1. 车辆停稳、挂入 **`P` 挡**，确保**供电稳定**（安装全程切勿挂 `R` 挡、断电或拔出 U 盘）。
2. 插入 U 盘至 PCM 3.1 USB 接口。
3. 等待车机弹出中/英文安装提示，按屏幕指示操作。
4. 安装完成后请**妥善保存该 U 盘**（内含用于 D1 回退的安装前备份）。

---

## 4. 已装 `v2.137.5` 免重刷 U 盘热更升级（零 Flash 擦写）

若车机**已安装 PCM Next `v2.137.5`**，无需重新刷写镜像，也无需重新下载 `license.pfr`：

1. 前往 [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) 下载 `pcm-next-v2.137.6-hot-update.zip`（`428,803` 字节）并核对 SHA-256：
   ```bash
   shasum -a 256 pcm-next-v2.137.6-hot-update.zip
   # 期望值：
   # 26a12e129cdd26ab18daf65bc675302e828cc33a674de1a40f270ca3da922099
   ```
2. 准备一支**干净的 FAT32 U 盘**（原含安装前备份的 D1 备份 U 盘请继续妥善保管，无需动用），将压缩包全部内容解压至 U 盘根目录：
   ```text
   <U盘根目录>/
   ├── README.txt
   ├── THIRD_PARTY_NOTICES.txt
   └── PCMFORGE_FIRMWARE/
       ├── studio
       └── studio-update.pfr
   ```
3. 车辆停稳挂入 **`P` 挡**，待车机正常开机进入 PCM Next 界面后插入该 U 盘。
4. 屏幕将弹出 USB 更新进度提示；车机自动核验 Ed25519 签名与首次安装时已持久化的本车 VIN 授权，**全程零内部 Flash 擦写**，约 5–10 秒完成后自动重启界面至 **`v2.137.6`**。

---

## 5. 回退原厂（D1）

如需恢复原厂 `CHN400 4.76`：
- 车辆静止挂 `P` 挡并保持供电，使用保留的同套安装器与车机/U 盘双备份进入 D1 回退流程。
- 回退过程中切勿断电或拔盘。

---

## 6. 写前只读拦截常见提示（未写入任何固件）

以下检查均发生在写入之前；触发阻断时不会修改任何固件区域（`FLASH_WRITTEN=0`）：

| 提示原因 | 含义 | 排查方式 |
|---|---|---|
| `LICENSE_MISSING` | U 盘根目录未找到 `license.pfr` | 确认 `license.pfr` 与 `copie_scr.sh` 位于同一根目录 |
| `LICENSE_INVALID` | 签名无效或 VIN 哈希不匹配 | 确认文件精确为 224 字节，并核对生成哈希时输入的 17 位 VIN |
| `UNSUPPORTED_AMP` | 检测到 Burmester 或缺失/冲突的功放标识 | `v2.137.6` 仅支持纯 **标准/ASK** 与 **BOSE** |
| `UNSUPPORTED_FIRMWARE` | 固件非未改动原厂 `CHN400 4.76`（`IFS_9X1` `MOPF_9x1`），或属于暂未开放的同版本分支（Panamera 970 / Cayenne 958 `IFS_G1_E2`、Macan `IFS_MACAN`、早期 997.2/987.2 `PCMS01`） | 确认车型为 **2012–2016 款 911 (991.1) / Boxster (981) / Cayman (981)** 且为未改动的原厂 `CHN400 4.76` |

反馈问题请提交 [Beta Feedback Issue](https://github.com/WillCoder/porsche-pcm-next/issues/new?template=beta-feedback.yml)（请勿在公开内容中附带明文 VIN）。
