# Architecture: Dual-Layer Host / App Split

> **English** · [简体中文](architecture.zh-CN.md) · [Back to README](../README.md)

## 1. Design Goals

PCM Next separates the **closed-source vehicle host (`Nimo Core`)** from the **open-source presentation & application layer (`PCM Next App / UI SDK`)** across an explicit process boundary:

1. **Fault Isolation**: An application-layer crash, invalid memory write, or slow frame in a community theme/scene restarts only the UI client process while `Nimo Core` stays alive and switches to a minimal safe fallback screen.
2. **Safety Arbitration Ownership**: Reversing camera / parking overlay yield, incoming call takeover, hardware key emergency routing, and watchdog supervision live exclusively inside `Nimo Core`.
3. **Boot Branding Ownership**: The boot splash screen (`Powered by Nimo Studio`) and minimum boot display window are owned by `Nimo Core`. While `NIMO_HOST_FLAG_BOOT_LOCKED` is set, client framebuffer submissions are not displayed.
4. **Zero Hardware Coupling in UI Code**: Scenes include only `ui/sys/pcm_sys.h` (and `sdk/nimo_sdk.h` for external plugins). They never link proprietary target libraries or open system device nodes directly.

---

## 2. ABI & Shared-Memory Boundary (`sdk/nimo_sdk.h`)

The Host-to-App contract uses versioned structures (`NIMO_SDK_ABI_VERSION`, `abi_version`, `struct_size`):

- **Framebuffer Transport (`NimoShmHeader`)**:
  - Resolution: `NIMO_FB_W × NIMO_FB_H` (`800 × 480`), 16-bpp `RGBA5551` (`NIMO_FB_BYTES = 768000`).
  - Partial Redraw Metadata: `dirty_x0`, `dirty_y0`, `dirty_x1`, `dirty_y1` allow `Nimo Core` to transfer only modified scanlines when `CAP_PARTIAL_REDRAW` is active.
  - Synchronization: Monotonic `frame_seq` (updated by UI) and `ack_seq` (updated by host).
- **State Snapshot (`NimoStateSnapshot`)**:
  - Read-only snapshot covering `volume`, `muted`, `source` (`NimoSource`), `play_state` (`NimoPlayState`), `pos_ms`/`dur_ms`, track metadata (`title`, `artist`, `album`, `genre`, `device`), tuner frequency (`freq_fm_khz`, `freq_am_khz`), wall clock (`hour`, `minute`), and link/mode flags (`bt_link`, `shuffle`, `repeat`).
- **Events & High-Level Commands (`NimoEventType`, `NimoCommandId`, `NimoHostApi`)**:
  - Input flows host → UI (`NIMO_EV_ROTARY`, `NIMO_EV_KEY_DOWN/UP`, `NIMO_EV_TOUCH_DOWN/UP/MOVE`).
  - Semantic actions flow UI → host (`NIMO_CMD_PLAY`, `NIMO_CMD_PAUSE`, `NIMO_CMD_NEXT`, `NIMO_CMD_PREV`, `NIMO_CMD_VOL_STEP`, `NIMO_CMD_SET_SOURCE`, `NIMO_CMD_TUNE`, `NIMO_CMD_TUNE_STEP`, `NIMO_CMD_PHONE_*`).

---

## 3. UI Shell & Scene Lifecycle (`ui/sys/pcm_shell.c`)

All built-in and custom scenes conform to `PcmScene`:

- `id`: Unique scene string identifier (e.g., `"source"`, `"btplay"`, `"hello"`).
- `enter()` / `leave()`: Optional lifecycle hooks (used for geometry self-checks or resetting transient focus).
- `render(fb, st, t_ms)`: Required draw entry point writing `RGBA5551` pixels into `fb`.
- `on_event(ev, st)`: Optional handler returning `1` when an event is consumed.
- `anim_ms(st)` / `anim_rect(st, x0, y0, x1, y1)`: Optional partial-redraw interval and dirty-rectangle provider.
- `banner_who` / `shows_pos`: Optional incoming-call name lookup hook and per-second playback-progress redraw flag.

Touch interaction uses a two-phase press-probe and release-commit flow (`shell_touch_down`, `shell_touch_up`, `PRESS_ACT`) so press highlighting and release execution always evaluate the exact same target widget.
