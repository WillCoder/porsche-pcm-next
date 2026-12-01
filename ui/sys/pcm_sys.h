/*
 * pcm_sys.h — PCM Next UI-to-Host Platform Interface
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 * Application scenes and the UI shell depend only on this header and
 * platform-agnostic sys/ modules. Two backends implement this interface:
 *   - Standalone POSIX/macOS simulator (sim/nimo_sim_host.c)
 *   - Closed-source Nimo Core SH-4 host runtime (distributed separately)
 *
 * Pixel format: 800x480 RGBA5551 (R[15:11], G[10:6], B[5:1], A[0]).
 */
#ifndef PCM_SYS_H
#define PCM_SYS_H

#include "pcm_caps.h"

typedef unsigned short u16_;
typedef unsigned char  u8_;

#define SCR_W 800
#define SCR_H 480

/* ================= Input Events ================= */
enum {
    EV_NONE = 0,
    EV_ROTARY,        /* arg = +1 / -1 per detent, which = KNOB_* */
    EV_KEY_DOWN,      /* arg = K_* */
    EV_KEY_UP,
    EV_TOUCH_DOWN,    /* x, y */
    EV_TOUCH_UP,
    EV_TOUCH_MOVE
};

enum { KNOB_VOLUME = 0, KNOB_TUNE = 1 };

enum {
    K_MEDIA = 1, K_RADIO, K_NAV, K_PHONE, K_INFO, K_CAR, K_SETUP,
    K_BACK, K_OK, K_UP, K_DOWN, K_LEFT, K_RIGHT,
    K_PREV, K_NEXT, K_PLAY,
    K_SOURCE,
    K_SOUND,
    K_OPTION,
    K_MAP,
    K_TEL_UP,
    K_TEL_DOWN,
    K_MUTE,
    K_EJECT
};

typedef struct {
    int type;         /* EV_* */
    int which;        /* KNOB_* / reserved */
    int arg;          /* Rotary delta / key code */
    int x, y;         /* Touch coordinates */
} PcmEvent;

/* ================= Host State Snapshot ================= */
enum { SRC_NONE = 0, SRC_BT, SRC_FM, SRC_AUX, SRC_CD, SRC_USB, SRC_NAVI };
enum { PLAY_STOP = 0, PLAY_PLAYING, PLAY_PAUSED };
enum { BATT_NONE = 0, BATT_CRITICAL, BATT_WARNING, BATT_NORMAL, BATT_FULL, BATT_EXTERNAL };

typedef struct {
    /* Audio */
    int  volume;              /* 0..40 */
    int  muted;
    int  source;              /* SRC_* */

    /* Media playback */
    int  play_state;          /* PLAY_* */
    int  pos_ms, dur_ms;
    char title[96];           /* UTF-8 */
    char artist[64];
    char album[80];
    char genre[40];
    char device[48];
    int  u_trk_cur, u_trk_total;
    int  u_battery;           /* BATT_* */
    int  u_bt_link;           /* 1=connected, 0=disconnected, -1=unknown */
    int  u_shuffle, u_repeat; /* -1=unknown */
    int  u_avs_busy;
    unsigned u_avs_nack;

    /* Radio */
    int  freq_khz;            /* FM kHz, e.g. 98500 */
    char station[32];

    /* System */
    int  u_hour, u_minute;    /* -1=unknown */
    int  ignition;

    /* Tuner AM & Presets */
    int  u_freq_am_khz;       /* AM kHz, -1=unknown */
    int  preset_freq[9];
    int  preset_band[9];      /* 1=FM, 2=AM, 0=empty */
} PcmState;

/* ================= Unreliable Field Accessors ================= */
/* Returns 0 when unavailable (UI must omit rather than fabricate), 1 when valid. */
static int pcm_clock(const PcmState *s, int *h, int *m){
    if(s->u_hour < 0 || s->u_minute < 0) return 0;
    *h = s->u_hour; *m = s->u_minute; return 1;
}
static int pcm_bt_link(const PcmState *s, int *on){
    if(s->u_bt_link < 0) return 0;
    *on = s->u_bt_link; return 1;
}
static int pcm_battery(const PcmState *s, int *lvl){
    if(s->u_battery == BATT_NONE) return 0;
    *lvl = s->u_battery; return 1;
}
static int pcm_track_index(const PcmState *s, int *cur, int *total){
    if(s->u_trk_cur <= 0 || s->u_trk_total <= 0) return 0;
    *cur = s->u_trk_cur; *total = s->u_trk_total; return 1;
}
static int pcm_shuffle(const PcmState *s, int *v){
    if(s->u_shuffle < 0) return 0;
    *v = s->u_shuffle; return 1;
}
static int pcm_repeat(const PcmState *s, int *v){
    if(s->u_repeat < 0) return 0;
    *v = s->u_repeat; return 1;
}
static int pcm_freq_am(const PcmState *s, int *khz){
    if(s->u_freq_am_khz < 0) return 0;
    *khz = s->u_freq_am_khz; return 1;
}

/* ================= Shell Overlay ================= */
enum { OV_NONE = 0, OV_GAUGE, OV_TOAST };
typedef struct {
    int  kind;
    int  val, maxval;
    int  icon;
    char text[48];
    unsigned t0;
    int  fade_in, hold, fade_out;
} ShellOverlay;
extern ShellOverlay g_ov;

/* ================= Host Interface ================= */
int   plat_init(void);
void  plat_shutdown(void);

u16_ *plat_framebuf(void);
void  plat_present(void);
int   plat_poll_event(PcmEvent *ev);
void  plat_read_state(PcmState *st);

enum {
    CMD_PLAY = 1,
    CMD_PAUSE,
    CMD_NEXT,
    CMD_PREV,
    CMD_SET_VOLUME,
    CMD_SET_SOURCE,
    CMD_TUNE,
    CMD_SET_SHUFFLE,
    CMD_SET_REPEAT,
    CMD_VOL_STEP,
    CMD_PHONE_DIAL,
    CMD_PHONE_ACCEPT,
    CMD_PHONE_HANGUP,
    CMD_TUNE_STEP,
    CMD_RADIO_SEEK
};
int  plat_command(int cmd, int arg);

int  plat_preset_get(int i);
void plat_preset_set(int i, int khz);
void plat_take_screen(void);
int  plat_is_yield(void);

/* ================= Telephony & Bluetooth ================= */
void plat_phone_set_number(const char *num);

#define CALL_SLOTS      8
#define CALL_STRLEN     24
#define CALL_IDLE       0
#define CALL_RINGING    1
#define CALL_DIALLING   2
#define CALL_ALERTING   3
#define CALL_ACTIVE     4
#define CALL_ON_HOLD    5
#define CALL_WAITING    6

typedef struct {
    int  valid;
    unsigned gen;
    unsigned char state[CALL_SLOTS];
    char number[CALL_SLOTS][CALL_STRLEN];
    char name  [CALL_SLOTS][CALL_STRLEN];
    unsigned char name_trunc[CALL_SLOTS];
} PcmCallList;

int      plat_phone_calls(PcmCallList *out);
int      plat_phone_active_slot(const PcmCallList *cl);
unsigned plat_phone_gen(void);

int         plat_bt_count(void);
const char *plat_bt_dev_name(int i);
int         plat_bt_dev_connected(int i);
int         plat_bt_discoverable(void);
unsigned    plat_bt_list_gen(void);
unsigned    plat_bt_pair_done_gen(void);
int         plat_bt_ready(void);
int         plat_bt_pair_pending(void);
unsigned    plat_bt_pair_gen(void);
const char *plat_bt_pair_name(void);
int         plat_bt_pair_code(void);
int         plat_bt_scan(int on);
void        plat_bt_pair_initiate(void);
void        plat_bt_pair_confirm(int accept, unsigned generation);
void        plat_bt_connect(int i);
void        plat_bt_disconnect(int i);
void        plat_bt_forget(int i);

/* ================= Persistent Configuration ================= */
enum {
    CFG_TAKEOVER_BT = 0,
    CFG_TAKEOVER_FM,
    CFG_TAKEOVER_AUX,
    CFG_LANG,
    CFG_BRIGHTNESS,
    CFG_DAYNIGHT,
    CFG_BASS,
    CFG_TREBLE,
    CFG_BALANCE,
    CFG_FADER,
    CFG_BT_AUTOCONNECT,
    CFG_PDC_AUTO,
    CFG_CAR_TYPE,
    CFG_CAR_ROOF,
    CFG_LAST_SRC,
    CFG_RVC_VIDEO,
    CFG_N
};

int  plat_cfg_get(int key);
void plat_cfg_set(int key, int val);
void plat_cfg_reset(void);

int  plat_mute_state(void);
void plat_mute_toggle(void);

/* ================= Display & Audio Readback ================= */
typedef struct {
    int valid;
    int balance, bass, treble, fader;     /* -6..+6 */
    int loudness, audiopilot, surround;   /* 0/1 */
    int gal_active, gal_level;
    int preset;                           /* 1=Linear, 0=EQ */
    int have_mute, have_pilot, have_surround, have_preset;
    int muted;
    int ann_level, ta_level;
} PcmSndRead;

int  plat_brightness_supported(void);
int  plat_brightness_set(int v);
int  plat_brightness_readback(int *val);
int  plat_display_dark_supported(void);
int  plat_display_is_dark(void);
int  plat_display_set_dark(int on);
int  plat_display_wake(void);

int  plat_amp_type(void);                 /* 0=unknown, 1=internal, 2=external-surround, 3=high-end */
int  plat_amp_is_external(void);
int  plat_amp_snd_read(PcmSndRead *out);
int  plat_amp_sound_supported(void);
int  plat_amp_sound_set(int bass, int treble, int balance, int fader);
int  plat_amp_sound_apply(void);

enum {
    PCM_BSND_BALANCE = 0,
    PCM_BSND_BASS = 1,
    PCM_BSND_FADER = 2,
    PCM_BSND_TREBLE = 3,
    PCM_BSND_LINEAR = 4,
    PCM_BSND_SURROUND = 5,
    PCM_BSND_PILOT = 6,
    PCM_BSND_COUNT = 7
};
int  plat_bose_sound_supported(void);
int  plat_bose_sound_set(unsigned param, int val);
int  plat_bose_sound_apply_all(const int vals[7]);

/* ================= Clock, Logging & Capabilities ================= */
unsigned    plat_now_ms(void);
void        plat_log(const char *s);
const char *plat_name(void);
int         plat_can_animate(void);

#endif /* PCM_SYS_H */
