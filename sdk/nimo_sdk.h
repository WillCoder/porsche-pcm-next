/*
 * nimo_sdk.h — PCM Next Public Host-to-App ABI (v1)
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Nimo Studio (WillCoder)
 *
 * This header defines the clean process-boundary contract between:
 *   1. Closed-source Nimo Core (host runtime: hardware/vehicle drivers,
 *      boot splash ownership, safety arbitration, watchdog, fallback UI)
 *   2. Open-source PCM Next App / UI SDK (scenes, themes, custom pages,
 *      and the standalone host simulator)
 *
 * Design invariants:
 *   - Fixed 800x480 RGBA5551 framebuffer shared via zero-copy SHM (768,000 bytes).
 *   - No hardware addresses, driver symbols, or platform-private paths.
 *   - Versioned structs (abi_version + struct_size) for forward compatibility.
 */
#ifndef NIMO_SDK_H
#define NIMO_SDK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NIMO_SDK_ABI_VERSION  1u
#define NIMO_SHM_MAGIC        0x4E494D4Fu  /* 'NIMO' */

#define NIMO_FB_W             800
#define NIMO_FB_H             480
#define NIMO_FB_BPP           2
#define NIMO_FB_BYTES         (NIMO_FB_W * NIMO_FB_H * NIMO_FB_BPP)  /* 768000 */

/* Host arbitration flags exposed to the UI process (read-only) */
#define NIMO_HOST_FLAG_YIELDED      (1u << 0)  /* Priority vehicle UI active */
#define NIMO_HOST_FLAG_BOOT_LOCKED  (1u << 1)  /* Boot splash window active */
#define NIMO_HOST_FLAG_ANIM_OK      (1u << 2)  /* Host allows transitions */

/*
 * Shared-memory header placed ahead of the 800x480 RGBA5551 pixel buffer.
 * The UI process renders into pixels[] and sets dirty_* + frame_seq;
 * Nimo Core composites/presents pixels[] when boot window & priority
 * arbitration allow display ownership.
 */
typedef struct {
    uint32_t magic;            /* NIMO_SHM_MAGIC */
    uint32_t abi_version;      /* NIMO_SDK_ABI_VERSION */
    uint32_t struct_size;      /* sizeof(NimoShmHeader) */
    uint32_t host_flags;       /* NIMO_HOST_FLAG_* */
    uint32_t frame_seq;        /* Monotonic counter incremented on UI commit */
    uint32_t ack_seq;          /* Last frame_seq consumed by Nimo Core */
    int32_t  dirty_x0;         /* Inclusive dirty rectangle [x0, x1) */
    int32_t  dirty_y0;         /* Inclusive dirty rectangle [y0, y1) */
    int32_t  dirty_x1;
    int32_t  dirty_y1;
    uint32_t reserved[6];
} NimoShmHeader;

/* High-level audio sources */
typedef enum {
    NIMO_SRC_NONE = 0,
    NIMO_SRC_BT   = 1,
    NIMO_SRC_FM   = 2,
    NIMO_SRC_AUX  = 3,
    NIMO_SRC_CD   = 4,
    NIMO_SRC_USB  = 5,
    NIMO_SRC_NAVI = 6
} NimoSource;

/* Playback state */
typedef enum {
    NIMO_PLAY_STOP    = 0,
    NIMO_PLAY_PLAYING = 1,
    NIMO_PLAY_PAUSED  = 2
} NimoPlayState;

/* Abstract input events delivered from host to UI */
typedef enum {
    NIMO_EV_NONE       = 0,
    NIMO_EV_ROTARY     = 1,
    NIMO_EV_KEY_DOWN   = 2,
    NIMO_EV_KEY_UP     = 3,
    NIMO_EV_TOUCH_DOWN = 4,
    NIMO_EV_TOUCH_UP   = 5,
    NIMO_EV_TOUCH_MOVE = 6
} NimoEventType;

/* High-level semantic commands sent from UI to host */
typedef enum {
    NIMO_CMD_PLAY         = 1,
    NIMO_CMD_PAUSE        = 2,
    NIMO_CMD_NEXT         = 3,
    NIMO_CMD_PREV         = 4,
    NIMO_CMD_SET_VOLUME   = 5,
    NIMO_CMD_SET_SOURCE   = 6,
    NIMO_CMD_TUNE_KHZ     = 7,
    NIMO_CMD_SET_SHUFFLE  = 8,
    NIMO_CMD_SET_REPEAT   = 9,
    NIMO_CMD_VOL_STEP     = 10,
    NIMO_CMD_PHONE_DIAL   = 11,
    NIMO_CMD_PHONE_ACCEPT = 12,
    NIMO_CMD_PHONE_HANGUP = 13,
    NIMO_CMD_TUNE_STEP    = 14,
    NIMO_CMD_RADIO_SEEK   = 15
} NimoCommandId;

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;
    int32_t  volume;           /* 0..40 */
    int32_t  muted;            /* 0/1 */
    int32_t  source;           /* NimoSource */
    int32_t  play_state;       /* NimoPlayState */
    int32_t  pos_ms;
    int32_t  dur_ms;
    char     title[96];        /* UTF-8 */
    char     artist[64];       /* UTF-8 */
    char     album[80];        /* UTF-8 */
    char     genre[40];        /* UTF-8 */
    char     device[48];       /* UTF-8 */
    int32_t  freq_fm_khz;      /* e.g. 98500 = 98.5 MHz */
    int32_t  freq_am_khz;      /* -1 when unavailable */
    int32_t  hour;             /* 0..23, -1 when unavailable */
    int32_t  minute;           /* 0..59, -1 when unavailable */
    int32_t  bt_link;          /* 1=connected, 0=disconnected, -1=unknown */
    int32_t  shuffle;          /* -1=unknown, 0=off, 1=all */
    int32_t  repeat;           /* -1=unknown, 0=off, 1=track, 2=all */
    uint32_t reserved[8];
} NimoStateSnapshot;

/* Versioned callback table for standalone UI plugins/apps */
typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;
    uint16_t *(*framebuf)(void);
    void      (*present_rect)(int x0, int y0, int x1, int y1);
    int       (*poll_event)(int *type, int *which, int *arg, int *x, int *y);
    void      (*read_state)(NimoStateSnapshot *out);
    int       (*send_command)(int cmd, int arg);
    uint32_t  (*now_ms)(void);
    void      (*log_line)(const char *utf8_line);
} NimoHostApi;

#ifdef __cplusplus
}
#endif

#endif /* NIMO_SDK_H */
