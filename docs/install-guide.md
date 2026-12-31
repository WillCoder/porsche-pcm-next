# PCM Next `v2.137.6` Installation & Upgrade Guide

> **English** · [简体中文](install-guide.zh-CN.md) · [EULA](../EULA.md) · [Disclaimer](../DISCLAIMER.md)

> [!CAUTION]
> **Read Before Installing — Flashing & Beta Risk Warning**
>
> 1. **Internal flash write / brick risk**: Installing writes to your PCM 3.1 unit's internal flash memory. Power loss, battery voltage drop, shifting into reverse (`R`), unplugging the USB drive, or an unexpected hardware/storage fault mid-write can render the head unit **unbootable** and require professional recovery or hardware replacement.
> 2. **Public beta status**: Preflight gating, VIN license verification, on-device stock `CHN400 4.76` synthesis (~83 s on 594 MHz SH-4 bench), ASK/BOSE car-mode cold boot, D1 rollback readiness, and BOSE on-vehicle road + reversing camera (RVC) validation have passed, while broader multi-vehicle ASK/BOSE field validation is still ongoing. **Do not install if you cannot accept beta risk.**
> 3. **Mandatory precautions**: Park in **`P`** with stable power (a 12V battery maintainer is strongly recommended, or idling safely outdoors). Never turn ignition off, cut accessory power, engage **`R`**, or unplug the USB drive during installation or rollback. **Never test while driving.**
> 4. **Warranty & sole responsibility**: Modifying head-unit software may affect factory/extended warranty or dealer service. Provided strictly **"AS IS"** under [EULA.md](../EULA.md) and [DISCLAIMER.md](../DISCLAIMER.md) — **all risk and responsibility rest solely with you.** Keep the USB drive holding your pre-install backup in a safe place for D1 factory rollback.

## 1. Compatibility Matrix (`v2.137.6`)

Check your head-unit version before starting: **`INFO` → `Option` → `System Version`**.

| Item | Requirement | Status |
|---|---|---|
| Vehicle Models | **2012–2016 911 (991.1) / Boxster (981) / Cayman (981)** (`PCMS02` · `IFS_9X1` MOPF) | ✅ Supported |
| Head Unit | Porsche PCM 3.1 (800×480) | ✅ Supported |
| Region / Firmware | **China `CHN400` software version `4.76` (`IFS_9X1`)** | ✅ Supported (exact match required) |
| Audio System | **Standard / ASK** | ✅ Supported |
| Audio System | **BOSE** | ✅ Supported |
| Other `CHN400 4.76` Models | **Panamera 970 (`IFS_G1_E2`), Cayenne 958 (`IFS_G1_E2`), Macan (`IFS_MACAN`), 997.2 / 987.2 (`PCMS01`)** | ❌ Not supported (blocked read-only before any write) |
| Audio System | **Burmester** | ❌ Not supported (blocked read-only before any write) |
| Other Regions / Versions | Non-`CHN400` or version ≠ `4.76` | ❌ Not supported (blocked read-only before any write) |

> **Honest Beta Note**: Preflight checks, VIN license verification, full 594 MHz SH-4 on-device stock `CHN400 4.76` synthesis (~83 s, 59 MB free RAM headroom), hardened runtime boot under ASK & BOSE car modes, factory rollback (D1) readiness, and BOSE on-vehicle road + NTSC reversing camera (RVC) verification have passed. `v2.137.6` is a public beta intended to collect broader multi-vehicle validation across unmodified stock `CHN400 4.76` ASK and BOSE vehicles.

---

## 2. Zero-OEM Synthesis & Safety Design

- **Zero OEM firmware binaries**: The release archive does **not** redistribute any Porsche/Harman firmware images. On-device, the installer verifies your vehicle's unmodified stock `CHN400 4.76` backup and synthesizes target images locally.
- **Factory rollback (D1)**: Pre-install backups are created and kept on both the unit and the USB drive so you can return to stock cleanly.
- **Safety invariants**: License validation never disables reversing camera/PDC, volume/mute controls, phone call accept/hangup, or factory rollback.

---

## 3. Fresh Installation (Stock `CHN400 4.76` Vehicles)

> Already running PCM Next `v2.137.5`? Skip straight to **[Section 4 — Upgrading from `v2.137.5` via USB Hot-Update](#4-upgrading-from-v21375-via-usb-hot-update-zero-flash-writes)**.

### Step 1 — Download & Verify the Full Release Archive

Download from [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases):
- `pcm-next-v2.137.6-usb.zip` (`25,155,823` bytes)
- `SHA256SUMS.txt` (`5,002` bytes)

Verify the archive SHA-256 before copying to USB:

```bash
# macOS / Linux
shasum -a 256 pcm-next-v2.137.6-usb.zip
# Expected:
# d862bc7dd876771feadd51b7e3eb35a65b30a18b75be4a232e724d730e07e8e6
```

On Windows PowerShell:

```powershell
Get-FileHash pcm-next-v2.137.6-usb.zip -Algorithm SHA256
```

### Step 2 — Obtain Your Free VIN-Bound `license.pfr` (224 bytes)

1. Open the self-service **[VIN License Portal](https://pcm-next-license.nimo-studio.workers.dev)** (or local `portal/index.html`).
2. Enter your 17-character Porsche VIN (`WP0` / `WP1`).
   - Your browser computes `SHA-256("PCMNEXT-VIN-V1:" || UPPER_17_VIN)` **locally**.
   - **Your plaintext VIN never leaves your device and is never stored inside `license.pfr`.**
3. Click **Download `license.pfr`** to get your free 224-byte `license.pfr` in seconds. (If needed, you may also copy the 64-char `vin_hash` and use the **Beta License Request** issue template — **never post your plaintext VIN in a public issue.**)
4. Save the issued 224-byte `license.pfr` file.

### Step 3 — Prepare the FAT32 USB Drive

1. Format a USB flash drive (≥ 4 GB recommended) as **FAT32**.
2. Extract **all contents** of `pcm-next-v2.137.6-usb.zip` to the **USB root directory** (so `copie_scr.sh` is directly at the root, not inside an extra subfolder).
3. Copy your `license.pfr` (224 bytes) to the **same USB root directory** alongside `copie_scr.sh`.

```text
<USB Root>/
├── copie_scr.sh
├── license.pfr
├── README.txt
├── THIRD_PARTY_NOTICES.txt
├── PCMFORGE_FRONTEND_20261013_133000/
├── PCMFORGE_INSTALL_20261013_133000/
└── PCMFORGE_RELEASE/
```

### Step 4 — Install on the Vehicle

1. Park on level ground, place the transmission in **`P`**, and keep **stable vehicle power** (do not engage `R`, do not interrupt power, do not remove the USB drive during installation).
2. Insert the USB drive into the PCM 3.1 USB port.
3. Wait for the on-screen EN/中文 installer prompts and follow the instructions carefully.
4. After completion, **keep this USB drive in a safe place** — it holds your vehicle's pre-install backup used for factory rollback (D1).

---

## 4. Upgrading from `v2.137.5` via USB Hot-Update (Zero Flash Writes)

If your unit is **already running PCM Next `v2.137.5`**, you do **not** need to re-flash or re-download `license.pfr`:

1. Download `pcm-next-v2.137.6-hot-update.zip` (`428,803` bytes) from [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) and verify SHA-256:
   ```bash
   shasum -a 256 pcm-next-v2.137.6-hot-update.zip
   # Expected:
   # 26a12e129cdd26ab18daf65bc675302e828cc33a674de1a40f270ca3da922099
   ```
2. Prepare a **clean FAT32 USB drive** (keep your original pre-install D1 backup USB stored safely) and extract all archive contents to the USB root:
   ```text
   <USB Root>/
   ├── README.txt
   ├── THIRD_PARTY_NOTICES.txt
   └── PCMFORGE_FIRMWARE/
       ├── studio
       └── studio-update.pfr
   ```
3. With the vehicle parked in **`P`** and booted into PCM Next, insert the USB drive.
4. An on-screen USB update banner will appear; the unit verifies the Ed25519 signature and your persisted VIN license, updates the application binary with **zero internal flash writes**, and automatically restarts into **`v2.137.6`** within ~5–10 seconds.

---

## 5. Factory Rollback (D1)

If you want to restore your PCM 3.1 back to stock `CHN400 4.76`:
- Keep the vehicle parked in `P` with stable power and follow the on-screen restore / D1 entry flow using the same installer & pre-install backup stored on the unit and USB drive.
- Never force-interrupt power during restoration.

---

## 6. Read-Only Preflight Errors (Zero Writes Performed)

All preflight checks run **before** any firmware write. If any check blocks installation, no flash write occurs (`FLASH_WRITTEN=0`):

| Reason | Meaning | What to Check |
|---|---|---|
| `LICENSE_MISSING` | `license.pfr` not found in USB root | Ensure `license.pfr` is placed next to `copie_scr.sh` at USB root |
| `LICENSE_INVALID` | Signature invalid or VIN hash mismatch | Confirm exact 224-byte file and verify your 17-character VIN when generating `vin_hash` |
| `UNSUPPORTED_AMP` | Burmester or missing/conflicting amplifier marker | `v2.137.6` supports pure **Standard/ASK** and **BOSE** only |
| `UNSUPPORTED_FIRMWARE` | Firmware is not unmodified stock `CHN400 4.76` (`IFS_9X1` `MOPF_9x1`), or vehicle is an unsupported `CHN400 4.76` branch (Panamera 970 / Cayenne 958 `IFS_G1_E2`, Macan `IFS_MACAN`, or 997.2/987.2 `PCMS01`) | Confirm vehicle is **2012–2016 911 (991.1) / Boxster (981) / Cayman (981)** on unmodified stock `CHN400 4.76` |

Need help or hit an issue? Open a [Beta Feedback Issue](https://github.com/WillCoder/porsche-pcm-next/issues/new?template=beta-feedback.yml) (remember: never post your plaintext VIN publicly).
