# Application Capabilities & Rendering Rules

> **English** · [简体中文](capabilities.zh-CN.md) · [Back to README](../README.md)

## 1. Capability Contract (`ui/sys/pcm_caps.h`)

The UI layer treats hardware and transport limits as compile-time constants rather than prose assumptions:

- **Enabled (`1`)**: `CAP_PLAY_PAUSE`, `CAP_NEXT_PREV`, `CAP_SHUFFLE_REPEAT`, `CAP_TRACK_TEXT`, `CAP_REMOTE_RESUME`, `CAP_FULLSCREEN_OVERLAY`, `CAP_PARTIAL_REDRAW`, `CAP_READ_INPUT`, `CAP_PHONE_HANGUP`, `CAP_CALL_STATE`, `CAP_PHONE_DIAL`, `CAP_PIM_CONTACTS`, `CAP_CALL_HISTORY`.
- **Disabled (`0`)**: `CAP_SEEK`, `CAP_ALBUM_ART`, `CAP_LYRICS`, `CAP_FAVORITE_SYNC`, `CAP_AUDIO_SPECTRUM`, `CAP_BROWSE_LIBRARY`, `CAP_TRACK_INDEX`, `CAP_PHONE_BATTERY`, `CAP_AUX_DETECT`, `CAP_RDS_NAME`, `CAP_CALL_DURATION`, `CAP_NUMBER_TYPE_LABEL`, `CAP_CONTACT_PHOTO`.

Compile-time `#if` / `#error` guards in `ui/sys/pcm_caps.h` and `ui/scenes/scene_phone.c` block accidental re-introduction of unsupported elements (such as synthetic audio spectrum bars or fabricated album art).

---

## 2. Unreliable Data Discipline (`ui/sys/pcm_sys.h`)

Fields prefixed with `u_` may be unavailable depending on phone model, transport state, or host readiness:

- Always read them via the typed accessors (`pcm_clock`, `pcm_bt_link`, `pcm_battery`, `pcm_track_index`, `pcm_shuffle`, `pcm_repeat`, `pcm_freq_am`).
- When an accessor returns `0`, the scene **must omit** that UI element rather than drawing zeros, empty icons, or guessed values.

---

## 3. RGBA5551 Ordered Dithering & Typography (`ui/scenes/gfx.c`)

- **Ordered Bayer Dithering**: `RGBA5551` provides 5 bits (32 levels) per RGB channel. `gfx_pack_d()` applies an 8×8 screen-coordinate Bayer matrix before quantization so subtle dark gradients remain smooth without banding.
- **Strike Snapping**: `gfx_sc()` snaps font requests within `GFX_SNAP_PX` (`1 px`) directly to baked strike sizes (`12`, `16`, `24`, `40`, `72`) to prevent blurry resampling, and uses `gfx_text_lim_e()` (`GFX_ELL_AUTO`) for UTF-8-aware truncation with script-appropriate ellipsis (`...` vs `…`).
- **Built-in Fallback**: When no `.fnt` blob is loaded in the simulator, `gfx.c` renders via `GFX_ASCII_5X7` so developers can inspect layouts immediately after cloning.

---

## 4. Phonebook Sorting & Grouping (`ui/sys/phone_model.c`, `ui/sys/pinyin_gb.h`)

- Zero-libc C89 implementation (`pbm_build`) supporting:
  - Latin (`A–Z`), Simplified/Traditional Chinese Pinyin sorting (backed by `ui/sys/pinyin_gb.h` generated from `tools/charsets/pinyin_extra.txt`), and Korean Hangul initial-consonant grouping (`ㄱ–ㅎ`, folding tense consonants into plain groups).
  - Adaptive single-page or two-page letter index grid (`pbm_lg_layout`).
  - Double-buffered read-only view snapshots (`pbv_acquire` / `pbv_release`) and session call-trip tracking (`phone_trip.c`).
