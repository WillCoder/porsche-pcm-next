# PCM Next (`porsche-pcm-next`)

**Open-source UI layer, SDK ABI v1, and standalone simulator for Porsche PCM 3.1 (800×480)**

> **English** · [简体中文](README.zh-CN.md) · [Install Guide](docs/install-guide.md) · [EULA](EULA.md) · [Disclaimer](DISCLAIMER.md)
>
> **Status**: Open UI layer, `nimo_sdk.h` ABI v1, and standalone desktop simulator are live in this repository. Prebuilt **Nimo Core** target release **`v2.137.6`** (closed-source runtime + zero-OEM installer + hot-update upgrade) is distributed separately via [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) under [EULA.md](EULA.md).

---

## Public Beta Release (`v2.137.6`)

> [!WARNING]
> **Flashing & Beta Risk**: Fresh installation writes to PCM 3.1 internal flash memory. Power loss, voltage drop, engaging `R`, or unplugging the USB drive mid-write can render the unit unbootable (brick risk). This public beta has passed SH-4 bench and BOSE real-vehicle verification while broader multi-vehicle `CHN400 4.76` validation is ongoing — install only while parked in **`P`** with stable power (12V maintainer recommended), keep the backup USB drive safe, and never test while driving. Provided **"AS IS"** at your own risk; see [DISCLAIMER.md](DISCLAIMER.md) and [EULA.md](EULA.md).

- **Compatibility**: **2012–2016 911 (991.1) / Boxster (981) / Cayman (981)** · Porsche PCM 3.1 (800×480) · **China `CHN400 4.76` (`IFS_9X1`)** · ✅ **Standard / ASK** & ✅ **BOSE** · ❌ **Panamera 970, Cayenne 958, Macan, 997.2/987.2, Burmester**, and other regions/versions are currently not supported (blocked read-only before any write).
- **What's New in `v2.137.6`**: Restores full-screen NTSC reversing camera (RVC) framing and active viewport alignment (eliminating vertical compression and bottom-edge wraparound on rear-view camera vehicles), plus expanded release binary symbol/section stripping.
- **Highlights**: Updated 800×480 UI (Source / BT Audio / Radio / AUX / Phone / Settings), instrument cluster (Kombi MFD) track & 5 Hz compass display, boot splash & mute control, **zero-OEM on-device synthesis**, and dual-backup factory rollback (D1).
- **Fresh Install (Stock `CHN400 4.76`, 3 steps)**:
  1. Download `pcm-next-v2.137.6-usb.zip` & `SHA256SUMS.txt` from [GitHub Releases](https://github.com/WillCoder/porsche-pcm-next/releases) and verify SHA-256.
  2. Open the self-service **[VIN License Portal](https://pcm-next-license.nimo-studio.workers.dev)** (computes your 64-char `vin_hash` locally in your browser; plaintext VIN never leaves your device) to download your free 224-byte `license.pfr` immediately. (Backup option: [portal/index.html](portal/index.html) + [Beta License Request](https://github.com/WillCoder/porsche-pcm-next/issues/new?template=beta-license-request.yml).)
  3. Extract the zip to a **FAT32** USB root, place `license.pfr` alongside `copie_scr.sh`, and install while parked in **`P`** with stable power.
- **Upgrade from `v2.137.5` (Zero-Flash USB Hot-Update)**:
  - Download `pcm-next-v2.137.6-hot-update.zip` (`428,803` bytes), extract `PCMFORGE_FIRMWARE/` to a **clean FAT32 USB root** (keep your D1 backup USB stored safely; no new `license.pfr` is needed), and plug it into your booted PCM Next unit while parked in **`P`**. The update completes in ~5–10 seconds with zero flash writes and restarts into `v2.137.6` automatically.
- Full guide & troubleshooting: **[docs/install-guide.md](docs/install-guide.md)** · **[EULA.md](EULA.md)**

---

## Screenshots (Standalone Simulator)

| Source Selection | Bluetooth Audio |
|---|---|
| ![Source Scene](images/01-sim-source.png) | ![Bluetooth Playback Scene](images/02-sim-btplay.png) |

| Phone (Recents / Contacts / Keypad) | Settings (Master-Detail) |
|---|---|
| ![Phone Scene](images/03-sim-phone.png) | ![Settings Scene](images/04-sim-settings.png) |

---

## Architecture Overview

PCM Next uses a strict **dual-layer host/app split** so community developers can build custom themes, pages, and plugins freely without coupling to proprietary vehicle internals or risking vehicle safety subsystems:

```text
┌────────────────────────────────────────────────────────────────────┐
│  Open-Source App / UI Layer (This Repository)                      │
│  · ui/scenes/   Built-in UI pages (Source, BT, Radio, Phone, ...)  │
│  · ui/sys/      Platform-independent shell, i18n, phone model      │
│  · sdk/         Clean versioned ABI (nimo_sdk.h) + scene_hello.c   │
│  · sim/         Standalone POSIX/macOS simulator & browser console │
└───────────────────┬───────────────────────────────▲────────────────┘
                    │ 800×480 RGBA5551 SHM (768 KB) │ State Snapshot + Events
                    │ + High-Level Semantic IPC     │
┌───────────────────▼───────────────────────────────┴────────────────┐
│  Closed-Source Host Runtime: Nimo Core (Not Included Here)         │
│  · Exclusive boot splash ownership ("Powered by Nimo Studio")      │
│  · Vehicle platform drivers, audio/telephony transport & safety    │
│  · Priority arbitration (parking/camera yield, incoming call)      │
│  · Watchdog & minimal safe fallback UI if an app process exits     │
└────────────────────────────────────────────────────────────────────┘
```

Read more:
- [docs/architecture.md](docs/architecture.md) — Dual-process boundary, `NimoShmHeader`, and safety isolation
- [docs/sdk-guide.md](docs/sdk-guide.md) — Writing custom scenes, baking fonts, and running the simulator
- [docs/capabilities.md](docs/capabilities.md) — App-layer capability contract and rendering rules

---

## Repository Layout

```text
porsche-pcm-next/
├── sdk/
│   ├── LICENSE                  # MIT License for SDK headers & examples
│   ├── nimo_sdk.h               # Public Host-to-App ABI v1 (SHM + IPC structs)
│   └── examples/
│       └── scene_hello.c        # Minimal interactive custom scene example
├── ui/
│   ├── sys/                     # Platform-independent shell, i18n, caps, phone model
│   └── scenes/                  # V3 RGBA5551 renderer, theme tokens, built-in scenes
├── sim/
│   ├── nimo_sim_host.c          # Standalone POSIX/macOS host backend with fixtures
│   ├── sim_main.c               # Simulator entry point
│   ├── sim_server.py            # Zero-dependency browser console (localhost:8770)
│   └── build.sh                 # One-command simulator build script
├── tools/
│   ├── bake_font.py             # Multi-strike grayscale .fnt rasterizer
│   ├── bake_icons.py            # Distance-field icon rasterizer
│   ├── bake_v3.sh               # Reproducible V3 font + icon baking recipe
│   └── charsets/                # Frozen Traditional/CJK Pinyin lookup tables
├── docs/                        # English primary docs + .zh-CN.md translations
├── portal/                      # Browser-local VIN-hash generator for free license.pfr requests
├── .github/ISSUE_TEMPLATE/      # Beta license request & feedback templates
├── EULA.md                      # Personal non-commercial EULA for prebuilt Nimo Core releases
└── images/                      # Simulator screenshots
```

---

## Quick Start (Standalone Simulator)

Prerequisites: a C compiler (`cc`) with `libm`, and Python 3 (for the browser console).

1. **Build the simulator** (works immediately with zero external fonts using the built-in 5×7 ASCII fallback):
   ```bash
   ./sim/build.sh
   ```
   Or build with the SDK example scene (`SCENE_HELLO`) enabled:
   ```bash
   ./sim/build.sh --with-hello
   ```

2. **Run a headless frame check or interactive preview**:
   ```bash
   # Render one frame to PPM and exit
   STUDIO_SCENE=btplay STUDIO_DUMP_PPM=/tmp/pcm_next_preview.ppm ./build/pcm_next_sim

   # Or start interactive simulator + browser console (http://localhost:8770)
   ./build/pcm_next_sim &
   python3 sim/sim_server.py
   ```

3. **Optional: Bake full CJK / Japanese / Korean fonts**:
   Large binary `.fnt` font files are not committed to Git. Provide `NotoSansSC-var.ttf` and `NotoSansKR-var.ttf` (SIL OFL) and run:
   ```bash
   NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf \
   NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf \
   ./tools/bake_v3.sh
   ```
   The simulator automatically picks up `fonts/studio_v3.fnt` and `fonts/studio_v3_ko.fnt` (or paths set via `NIMO_FONT` / `NIMO_FONT_KO`).

---

## Licensing & Brand Notice

| Scope | License | Notes |
|---|---|---|
| `sdk/` (`sdk/nimo_sdk.h`, `sdk/examples/`) | **MIT** ([sdk/LICENSE](sdk/LICENSE)) | Permissive license for third-party plugins, apps, and host adapters |
| `ui/`, `sim/`, `tools/` | **PolyForm Noncommercial 1.0.0** ([LICENSE](LICENSE)) | Free for personal study, community sharing, and non-commercial use; **commercial use or resale is prohibited** |
| **Nimo Core** host runtime & installer | Proprietary Free-for-Personal-Use ([EULA.md](EULA.md)) | Distributed separately as hardened release archives; commercial use, stripping boot branding (`Powered by Nimo Studio`), or binary extraction is prohibited |
| **Nimo Studio** / **PCM NEXT** marks | All Rights Reserved | Code access does not grant trademark or official-branding rights |

> **Third-Party Trademarks & Non-Affiliation**: *Porsche*, *PCM*, *BOSE*, *Burmester*, and other vehicle or audio product names are trademarks or registered trademarks of their respective owners and are used solely to describe hardware compatibility. **PCM Next / Nimo Studio** is an independent enthusiast project and is **not** affiliated with, sponsored by, or endorsed by Dr. Ing. h.c. F. Porsche AG or Harman International.

---

## Credits

Designed, engineered, and maintained by **Nimo Studio (WillCoder)** in collaboration with **ChatGPT** and **Gemini**.
