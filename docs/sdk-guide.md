# SDK & Simulator Developer Guide

> **English** · [简体中文](sdk-guide.zh-CN.md) · [Back to README](../README.md)

## 1. Writing a Custom Scene

See [`sdk/examples/scene_hello.c`](../sdk/examples/scene_hello.c) for a complete, minimal example (`SCENE_HELLO`).

Every scene defines a `static const PcmScene` descriptor and registers it at startup via `shell_register()`:

1. **Include the UI primitives**:
   - `ui/scenes/gfx.c` for clipped primitives (`gfx_rrect`, `gfx_rrect_ring`, `gfx_circle`, `gfx_text_s`, `gfx_text_cy`, `gfx_icon`).
   - `ui/scenes/v3_theme.h` for palette tokens (`V3_CARD`, `V3_CARD2`, `V3_LINE`, `V3_INK`, `V3_SEC`, `V3_MUT`, `V3_RED`) and font scale tokens (`FS_FOOT`, `FS_BODY`, `FS_TITLE`, `FS_NUM`, `FS_BIG`).
   - `ui/sys/shell_draw.c` and `ui/sys/pcm_shell.c` for chrome (`v3_chrome_b`), press feedback (`PRESS_ACT`, `shell_press_on`), and navigation (`shell_goto`, `shell_back`).
2. **Respect color-macro rules**:
   - Color tokens such as `V3_RED` expand to three comma-separated channels (`r,g,b`). Never put them inside a ternary `cond ? V3_RED : V3_MUT`; use `if / else` instead.
   - Reserve `V3_GREEN` / `V3_GREEN_BG` exclusively for phone call / answer controls.
3. **Respect the capability contract**:
   - Check `ui/sys/pcm_caps.h` and use the `pcm_*()` accessors (`pcm_clock`, `pcm_bt_link`, `pcm_shuffle`, `pcm_repeat`) in `ui/sys/pcm_sys.h` so unavailable data is omitted cleanly rather than fabricated.

---

## 2. Building & Running in the Simulator

```bash
# Build standard simulator
./sim/build.sh

# Build simulator with the SDK example scene ("hello")
./sim/build.sh --with-hello

# Launch directly on the "hello" scene and dump a single PPM frame
STUDIO_SCENE=hello STUDIO_DUMP_PPM=/tmp/hello.ppm ./build/pcm_next_sim

# Or run interactively with the browser console (http://localhost:8770)
./build/pcm_next_sim &
python3 sim/sim_server.py
```

Environment variables supported by `sim/sim_main.c`:
- `STUDIO_SCENE`: Initial scene ID (`source`, `btplay`, `radio`, `aux`, `phone`, `settings`, or `hello`).
- `STUDIO_LANG`: Initial language (`en` default, or `zh` for Simplified Chinese).
- `NIMO_FONT` / `NIMO_FONT_KO`: Optional paths to baked `.fnt` font blobs (defaults to `fonts/studio_v3.fnt` and `fonts/studio_v3_ko.fnt`).
- `STUDIO_DUMP_PPM`: Render a complete frame to a PPM file and exit `0`.

---

## 3. Baking Multi-Strike Fonts & Icons

Because compiled `.fnt` files are large binary artifacts, they are excluded from Git and generated locally via `tools/bake_v3.sh`:

1. Obtain `NotoSansSC-var.ttf` and `NotoSansKR-var.ttf` (SIL Open Font License).
2. Run:
   ```bash
   NOTO_SC_TTF=/path/to/NotoSansSC-var.ttf \
   NOTO_KR_TTF=/path/to/NotoSansKR-var.ttf \
   ./tools/bake_v3.sh
   ```
3. `bake_v3.sh` bakes strikes matching `v3_theme.h` (`12`, `16@450`, `24@450`, `40:ascii@450`, `72:digits@450`), appends the distance-field UI icons via `tools/bake_icons.py`, generates the Hangul supplement `fonts/studio_v3_ko.fnt`, and verifies 4-byte strike alignment and `STUDIO_FONT_CAP` bounds (`ui/sys/font_cap.h`).
