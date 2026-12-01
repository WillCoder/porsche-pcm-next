/*
 * nimo_sim_host.c — Standalone POSIX/macOS Host Simulator Backend for PCM Next UI
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 *
 * Implements the UI-to-host contract (ui/sys/pcm_sys.h and ui/sys/phone_vm.h)
 * with synthetic media, radio, Bluetooth, and phonebook/call fixtures so
 * UI scenes and SDK examples can run and be tested offline without hardware.
 */
#ifndef NIMO_SIM_HOST_C
#define NIMO_SIM_HOST_C

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>

#include "../ui/sys/pcm_sys.h"
#include "../ui/sys/phone_vm.h"
#include "../ui/sys/phone_model.c"

#ifndef SIM_RUNDIR
#define SIM_RUNDIR "/tmp/pcm_next_sim"
#endif

static u16_      g_sim_fb[SCR_W * SCR_H];
static PcmState  g_sim_st;
static int       g_sim_cfg[CFG_N];
static int       g_sim_presets[6] = { 88700, 95500, 98500, 101700, 103900, 0 };
static int       g_sim_dark = 0;
static int       g_sim_yield = 0;
static int       g_sim_mute_saved_vol = 18;
static unsigned  g_sim_t0_ms = 0;
static int       g_sim_t0_set = 0;

/* Event queue & file tailing */
static off_t     g_ev_off = 0;
static char      g_phone_dial_buf[CALL_STRLEN];

/* Bluetooth simulation state */
#define SIM_BT_MAX 4
static struct {
    char addr[13];
    char name[40];
    int  conn;
} g_sim_bt[SIM_BT_MAX] = {
    { "0A1B2C3D4E5F", "Demo Phone",      1 },
    { "112233445566", "Passenger Phone", 0 }
};
static int      g_sim_bt_n = 2;
static int      g_sim_bt_disc = 0;
static unsigned g_sim_bt_list_gen = 1;
static unsigned g_sim_bt_conn_gen = 1;
static unsigned g_sim_bt_pair_done_gen = 0;
static int      g_sim_pair_pending = 0;
static unsigned g_sim_pair_gen = 0;

/* CallList + summary ring */
static PcmCallList g_sim_cl;
static PcmCallSum  g_sim_sum[CALLSUM_N];
static unsigned    g_sim_sum_head = 0;
static unsigned    g_sim_rx_cnt = 0;
static off_t       g_sim_call_mtime = 0;

/* PhoneView double buffer */
static PbView   g_sim_pbv[2];
static int      g_sim_pbv_cur = 0;
static int      g_sim_pbv_depth = 0;
static char     g_sim_seen_addr[13] = "0A1B2C3D4E5F";
static char     g_sim_seen_wm[20]   = "2026-11-30 09:00:00";

static unsigned sim_raw_ms(void){
    struct timeval tv;
    gettimeofday(&tv, 0);
    return (unsigned)(tv.tv_sec * 1000u + (unsigned)(tv.tv_usec / 1000u));
}

unsigned plat_now_ms(void){
    unsigned now = sim_raw_ms();
    if(!g_sim_t0_set){ g_sim_t0_ms = now; g_sim_t0_set = 1; }
    return now - g_sim_t0_ms;
}

void plat_log(const char *s){
    if(s && *s){ fputs(s, stderr); fflush(stderr); }
}

const char *plat_name(void){ return "sim"; }
int plat_can_animate(void){ return 1; }
int plat_is_yield(void){ return g_sim_yield; }
void plat_take_screen(void){ g_sim_yield = 0; }

static void sim_cstr(char *dst, size_t cap, const char *src){
    size_t i = 0;
    if(!cap) return;
    if(src) while(src[i] && i + 1 < cap){ dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void sim_build_phone_view(void){
    static const PimContact C_FX[] = {
        { 1, "Alex Chen",       1, { "5550101" },                   1, 0 },
        { 2, "\xe9\x99\x88\xe9\xbb\x98", 2, { "5550112", "5550199" }, 2, 0 }, /* 陈默 */
        { 3, "\xe6\x9e\x97\xe7\x9f\xa5\xe8\xa1\x8c", 1, { "5550134" }, 1, 0 }, /* 林知行 */
        { 4, "\xe8\x8b\x8f\xe6\x99\xb4", 1, { "5550148" },          1, 0 }, /* 苏晴 */
        { 5, "Sam Taylor",      1, { "5550175" },                   1, 0 },
        { 6, "\xea\xb9\x80\xeb\xaf\xbc\xec\x88\x98", 1, { "5550188" }, 1, 0 }  /* 김민수 */
    };
    static const PimCall L_FX[] = {
        { 101, PIM_DIR_MISSED, 8, "\xe9\x99\x88\xe9\xbb\x98", "5550112", "2026-11-30 09:42:10", 0, 0 },
        { 102, PIM_DIR_IN,     4, "Alex Chen",               "5550101", "2026-11-30 08:15:00", 0, 0 },
        { 103, PIM_DIR_OUT,    2, "\xe8\x8b\x8f\xe6\x99\xb4", "5550148", "2026-11-29 19:30:22", 0, 0 },
        { 104, PIM_DIR_MISSED, 8, "",                        "5550163", "2026-11-29 14:05:11", 0, 0 }
    };
    PbBuildIn in;
    memset(&in, 0, sizeof in);
    in.gen = 1;
    in.src_addr = g_sim_bt[0].addr;
    in.ok_c = 1;
    in.ok_l = 1;
    in.fin_known = 1;
    in.fin = PB_SYNC_C | PB_SYNC_MC | PB_SYNC_RC | PB_SYNC_DC;
    in.dbm_c = 1;
    in.dbm_l = 14;
    in.c = C_FX;
    in.nc = (int)(sizeof C_FX / sizeof C_FX[0]);
    in.l = L_FX;
    in.nl = (int)(sizeof L_FX / sizeof L_FX[0]);

    int nxt = 1 - g_sim_pbv_cur;
    pbm_build(&g_sim_pbv[nxt], &in, 0);
    g_sim_pbv_cur = nxt;
}

static void sim_cfg_defaults(void){
    int i;
    for(i = 0; i < CFG_N; i++) g_sim_cfg[i] = 0;
    g_sim_cfg[CFG_TAKEOVER_BT]    = 1;
    g_sim_cfg[CFG_TAKEOVER_FM]    = 1;
    g_sim_cfg[CFG_TAKEOVER_AUX]   = 1;
    g_sim_cfg[CFG_LANG]           = 0; /* English default */
    g_sim_cfg[CFG_BRIGHTNESS]     = 7;
    g_sim_cfg[CFG_DAYNIGHT]       = 0;
    g_sim_cfg[CFG_BASS]           = 7;
    g_sim_cfg[CFG_TREBLE]         = 6;
    g_sim_cfg[CFG_BALANCE]        = 6;
    g_sim_cfg[CFG_FADER]          = 6;
    g_sim_cfg[CFG_BT_AUTOCONNECT] = 1;
    g_sim_cfg[CFG_PDC_AUTO]       = 1;
    g_sim_cfg[CFG_CAR_TYPE]       = 99;
    g_sim_cfg[CFG_LAST_SRC]       = SRC_BT;
    g_sim_cfg[CFG_RVC_VIDEO]      = 1;
}

int plat_init(void){
    mkdir(SIM_RUNDIR, 0755);
    unlink(SIM_RUNDIR "/events");
    g_ev_off = 0;

    sim_cfg_defaults();
    {
        const char *lg = getenv("STUDIO_LANG");
        if(lg && (lg[0] == 'z' || lg[0] == '1')) g_sim_cfg[CFG_LANG] = 1;
    }

    memset(&g_sim_st, 0, sizeof g_sim_st);
    g_sim_st.volume       = 18;
    g_sim_st.muted        = 0;
    g_sim_st.source       = SRC_BT;
    g_sim_st.play_state   = PLAY_PLAYING;
    g_sim_st.pos_ms       = 74000;
    g_sim_st.dur_ms       = 234000;
    sim_cstr(g_sim_st.title,  sizeof g_sim_st.title,  "Midnight Drive");
    sim_cstr(g_sim_st.artist, sizeof g_sim_st.artist, "Nimo Synth");
    sim_cstr(g_sim_st.album,  sizeof g_sim_st.album,  "PCM Next Demo");
    sim_cstr(g_sim_st.genre,  sizeof g_sim_st.genre,  "Electronic");
    sim_cstr(g_sim_st.device, sizeof g_sim_st.device, "Demo Phone");
    g_sim_st.u_battery    = BATT_NONE;
    g_sim_st.u_bt_link    = 1;
    g_sim_st.u_shuffle    = 0;
    g_sim_st.u_repeat     = 2;
    g_sim_st.freq_khz     = 98500;
    g_sim_st.u_freq_am_khz = -1;
    g_sim_st.u_hour       = 9;
    g_sim_st.u_minute     = 41;
    g_sim_st.ignition     = 1;
    {
        int i;
        for(i = 0; i < 6; i++){
            g_sim_st.preset_freq[i] = g_sim_presets[i];
            g_sim_st.preset_band[i] = g_sim_presets[i] ? 1 : 0;
        }
    }

    memset(&g_sim_cl, 0, sizeof g_sim_cl);
    g_sim_cl.valid = 1;
    g_sim_cl.gen   = 1;
    sim_build_phone_view();
    (void)plat_now_ms();
    return 0;
}

void plat_shutdown(void){}

u16_ *plat_framebuf(void){ return g_sim_fb; }

static void sim_write_ppm(const char *path){
    char tmp[320];
    FILE *f;
    unsigned char row[SCR_W * 3];
    int y, x;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if(!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for(y = 0; y < SCR_H; y++){
        for(x = 0; x < SCR_W; x++){
            u16_ p = g_sim_fb[y * SCR_W + x];
            unsigned r5 = (p >> 11) & 31u;
            unsigned g5 = (p >> 6)  & 31u;
            unsigned b5 = (p >> 1)  & 31u;
            row[x * 3 + 0] = (unsigned char)((r5 << 3) | (r5 >> 2));
            row[x * 3 + 1] = (unsigned char)((g5 << 3) | (g5 >> 2));
            row[x * 3 + 2] = (unsigned char)((b5 << 3) | (b5 >> 2));
        }
        fwrite(row, 1, sizeof row, f);
    }
    fclose(f);
    rename(tmp, path);
}

void plat_present(void){
    sim_write_ppm(SIM_RUNDIR "/frame.ppm");
}

int plat_poll_event(PcmEvent *ev){
    FILE *f = fopen(SIM_RUNDIR "/events", "r");
    char line[128];
    if(!f) return 0;
    if(fseek(f, g_ev_off, SEEK_SET) != 0){ fclose(f); return 0; }
    while(fgets(line, sizeof line, f)){
        int t = 0, w = 0, a = 0, x = 0, y = 0;
        g_ev_off = ftell(f);
        if(sscanf(line, "%d %d %d %d %d", &t, &w, &a, &x, &y) >= 1 && t != EV_NONE){
            ev->type = t; ev->which = w; ev->arg = a; ev->x = x; ev->y = y;
            fclose(f);
            return 1;
        }
    }
    fclose(f);
    return 0;
}

static void sim_json_str(const char *js, const char *key, char *out, size_t cap){
    char pat[64];
    const char *p, *q;
    size_t n = 0;
    snprintf(pat, sizeof pat, "\"%s\"", key);
    p = strstr(js, pat);
    if(!p) return;
    p = strchr(p + strlen(pat), ':');
    if(!p) return;
    while(*p == ':' || *p == ' ' || *p == '\t') p++;
    if(*p != '"') return;
    p++;
    q = p;
    while(*q && *q != '"' && n + 1 < cap){
        if(*q == '\\' && q[1]) q++;
        out[n++] = *q++;
    }
    out[n] = 0;
}

static void sim_json_int(const char *js, const char *key, int *out){
    char pat[64];
    const char *p;
    snprintf(pat, sizeof pat, "\"%s\"", key);
    p = strstr(js, pat);
    if(!p) return;
    p = strchr(p + strlen(pat), ':');
    if(!p) return;
    while(*p == ':' || *p == ' ' || *p == '\t') p++;
    if(*p == '-' || (*p >= '0' && *p <= '9')) *out = atoi(p);
}

static void sim_poll_overrides(void){
    static time_t last_state_mt = 0;
    struct stat st;
    if(stat(SIM_RUNDIR "/state.json", &st) == 0 && st.st_mtime != last_state_mt){
        char buf[4096];
        FILE *f = fopen(SIM_RUNDIR "/state.json", "rb");
        last_state_mt = st.st_mtime;
        if(f){
            size_t n = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
            buf[n] = 0;
            sim_json_int(buf, "volume", &g_sim_st.volume);
            sim_json_int(buf, "muted", &g_sim_st.muted);
            sim_json_int(buf, "source", &g_sim_st.source);
            sim_json_int(buf, "play_state", &g_sim_st.play_state);
            sim_json_int(buf, "pos_ms", &g_sim_st.pos_ms);
            sim_json_int(buf, "dur_ms", &g_sim_st.dur_ms);
            sim_json_int(buf, "freq_khz", &g_sim_st.freq_khz);
            sim_json_int(buf, "u_bt_link", &g_sim_st.u_bt_link);
            sim_json_int(buf, "u_shuffle", &g_sim_st.u_shuffle);
            sim_json_int(buf, "u_repeat", &g_sim_st.u_repeat);
            sim_json_str(buf, "title", g_sim_st.title, sizeof g_sim_st.title);
            sim_json_str(buf, "artist", g_sim_st.artist, sizeof g_sim_st.artist);
            sim_json_str(buf, "album", g_sim_st.album, sizeof g_sim_st.album);
            sim_json_str(buf, "genre", g_sim_st.genre, sizeof g_sim_st.genre);
            sim_json_str(buf, "device", g_sim_st.device, sizeof g_sim_st.device);
        }
    }
    if(stat(SIM_RUNDIR "/sim_call", &st) == 0 && st.st_mtime != g_sim_call_mtime){
        char buf[256];
        FILE *f = fopen(SIM_RUNDIR "/sim_call", "r");
        g_sim_call_mtime = st.st_mtime;
        if(f){
            size_t n = fread(buf, 1, sizeof buf - 1, f);
            fclose(f);
            buf[n] = 0;
            if(strncmp(buf, "nostate", 7) == 0){
                g_sim_cl.valid = 0;
                g_sim_cl.gen++;
            } else {
                int cst = atoi(buf);
                char *ln1 = strchr(buf, '\n');
                memset(g_sim_cl.state, 0, sizeof g_sim_cl.state);
                g_sim_cl.valid = 1;
                g_sim_cl.gen++;
                if(cst > 0 && cst <= 6){
                    g_sim_cl.state[0] = (unsigned char)cst;
                    if(ln1 && ln1[1]){
                        char *ln2 = strchr(ln1 + 1, '\n');
                        if(ln2) *ln2 = 0;
                        sim_cstr(g_sim_cl.number[0], CALL_STRLEN, ln1 + 1);
                        if(ln2 && ln2[1]){
                            char *ln3 = strchr(ln2 + 1, '\n');
                            if(ln3) *ln3 = 0;
                            sim_cstr(g_sim_cl.name[0], CALL_STRLEN, ln2 + 1);
                        } else {
                            g_sim_cl.name[0][0] = 0;
                        }
                    }
                }
                g_sim_rx_cnt++;
                {
                    PcmCallSum *sm = &g_sim_sum[g_sim_sum_head % CALLSUM_N];
                    int k;
                    sm->gen = g_sim_cl.gen;
                    sm->valid = (unsigned char)g_sim_cl.valid;
                    for(k = 0; k < CALL_SLOTS; k++){
                        sm->state[k] = g_sim_cl.state[k];
                        sm->name_trunc[k] = g_sim_cl.name_trunc[k];
                        sim_cstr(sm->number[k], CALL_STRLEN, g_sim_cl.number[k]);
                        sim_cstr(sm->name[k], CALL_STRLEN, g_sim_cl.name[k]);
                    }
                    g_sim_sum_head++;
                }
            }
        }
    }
}

void plat_read_state(PcmState *st){
    static unsigned last_ms = 0;
    unsigned now = plat_now_ms();
    sim_poll_overrides();
    if(g_sim_st.source == SRC_BT && g_sim_st.play_state == PLAY_PLAYING && last_ms){
        unsigned dt = now - last_ms;
        if(dt < 2000u){
            g_sim_st.pos_ms += (int)dt;
            if(g_sim_st.dur_ms > 0 && g_sim_st.pos_ms >= g_sim_st.dur_ms) g_sim_st.pos_ms = 0;
        }
    }
    last_ms = now;
    *st = g_sim_st;
}

int plat_command(int cmd, int arg){
    switch(cmd){
        case CMD_PLAY:
            g_sim_st.play_state = PLAY_PLAYING;
            return 0;
        case CMD_PAUSE:
            g_sim_st.play_state = PLAY_PAUSED;
            return 0;
        case CMD_NEXT:
        case CMD_PREV:
            g_sim_st.pos_ms = 0;
            sim_cstr(g_sim_st.title, sizeof g_sim_st.title,
                     cmd == CMD_NEXT ? "Coastal Highway" : "Midnight Drive");
            return 0;
        case CMD_SET_VOLUME:
            if(arg < 0) arg = 0;
            if(arg > 40) arg = 40;
            g_sim_st.volume = arg;
            g_sim_st.muted = 0;
            return 0;
        case CMD_VOL_STEP:
            g_sim_st.volume += arg;
            if(g_sim_st.volume < 0) g_sim_st.volume = 0;
            if(g_sim_st.volume > 40) g_sim_st.volume = 40;
            g_sim_st.muted = 0;
            return 0;
        case CMD_SET_SOURCE:
            if(arg == SRC_BT || arg == SRC_FM || arg == SRC_AUX){
                g_sim_st.source = arg;
                return 0;
            }
            return -1;
        case CMD_TUNE:
            if(arg >= 87500 && arg <= 108000){ g_sim_st.freq_khz = arg; return 0; }
            return -1;
        case CMD_TUNE_STEP:
            g_sim_st.freq_khz += arg * 100;
            if(g_sim_st.freq_khz < 87500) g_sim_st.freq_khz = 108000;
            if(g_sim_st.freq_khz > 108000) g_sim_st.freq_khz = 87500;
            return 0;
        case CMD_SET_SHUFFLE:
            g_sim_st.u_shuffle = (arg != 0);
            return 0;
        case CMD_SET_REPEAT:
            g_sim_st.u_repeat = (arg >= 0 && arg <= 2) ? arg : 0;
            return 0;
        case CMD_PHONE_DIAL:
            if(!g_phone_dial_buf[0]) return -1;
            g_sim_cl.valid = 1;
            g_sim_cl.gen++;
            g_sim_cl.state[0] = CALL_DIALLING;
            sim_cstr(g_sim_cl.number[0], CALL_STRLEN, g_phone_dial_buf);
            g_sim_cl.name[0][0] = 0;
            return 0;
        case CMD_PHONE_ACCEPT:
            if(g_sim_cl.state[0] == CALL_RINGING){
                g_sim_cl.state[0] = CALL_ACTIVE;
                g_sim_cl.gen++;
            }
            return 0;
        case CMD_PHONE_HANGUP:
            g_sim_cl.state[0] = CALL_IDLE;
            g_sim_cl.gen++;
            return 0;
        default:
            return -1;
    }
}

int plat_preset_get(int i){
    if(i < 0 || i >= 6) return 0;
    return g_sim_presets[i];
}
void plat_preset_set(int i, int khz){
    if(i < 0 || i >= 6) return;
    g_sim_presets[i] = khz;
    g_sim_st.preset_freq[i] = khz;
    g_sim_st.preset_band[i] = khz ? 1 : 0;
}

void plat_phone_set_number(const char *num){
    sim_cstr(g_phone_dial_buf, sizeof g_phone_dial_buf, num);
}
int plat_phone_calls(PcmCallList *out){
    if(!out) return 0;
    *out = g_sim_cl;
    return g_sim_cl.valid;
}
int plat_phone_active_slot(const PcmCallList *cl){
    int i;
    if(!cl || !cl->valid) return -1;
    for(i = 0; i < CALL_SLOTS; i++) if(cl->state[i] != CALL_IDLE) return i;
    return -1;
}
unsigned plat_phone_gen(void){ return g_sim_cl.gen; }

int plat_bt_count(void){ return g_sim_bt_n; }
const char *plat_bt_dev_name(int i){ return (i >= 0 && i < g_sim_bt_n) ? g_sim_bt[i].name : ""; }
int plat_bt_dev_connected(int i){ return (i >= 0 && i < g_sim_bt_n) ? g_sim_bt[i].conn : 0; }
int plat_bt_discoverable(void){ return g_sim_bt_disc; }
unsigned plat_bt_list_gen(void){ return g_sim_bt_list_gen; }
unsigned plat_bt_pair_done_gen(void){ return g_sim_bt_pair_done_gen; }
int plat_bt_ready(void){ return 1; }
int plat_bt_pair_pending(void){ return g_sim_pair_pending; }
unsigned plat_bt_pair_gen(void){ return g_sim_pair_gen; }
const char *plat_bt_pair_name(void){ return "New Device"; }
int plat_bt_pair_code(void){ return 482910; }
int plat_bt_scan(int on){ g_sim_bt_disc = on ? 1 : 0; return 0; }
void plat_bt_pair_initiate(void){}
void plat_bt_pair_confirm(int accept, unsigned generation){
    (void)accept; (void)generation;
    g_sim_pair_pending = 0;
    g_sim_bt_pair_done_gen++;
}
void plat_bt_connect(int i){
    int k;
    if(i < 0 || i >= g_sim_bt_n) return;
    for(k = 0; k < g_sim_bt_n; k++) g_sim_bt[k].conn = (k == i);
    sim_cstr(g_sim_st.device, sizeof g_sim_st.device, g_sim_bt[i].name);
    g_sim_bt_conn_gen++;
    g_sim_bt_list_gen++;
}
void plat_bt_disconnect(int i){
    if(i < 0 || i >= g_sim_bt_n) return;
    g_sim_bt[i].conn = 0;
    g_sim_st.device[0] = 0;
    g_sim_bt_conn_gen++;
    g_sim_bt_list_gen++;
}
void plat_bt_forget(int i){
    int k;
    if(i < 0 || i >= g_sim_bt_n) return;
    for(k = i; k + 1 < g_sim_bt_n; k++) g_sim_bt[k] = g_sim_bt[k + 1];
    g_sim_bt_n--;
    g_sim_bt_conn_gen++;
    g_sim_bt_list_gen++;
}

int plat_cfg_get(int key){
    if(key < 0 || key >= CFG_N) return 0;
    return g_sim_cfg[key];
}
void plat_cfg_set(int key, int val){
    if(key < 0 || key >= CFG_N) return;
    g_sim_cfg[key] = val;
}
void plat_cfg_reset(void){
    sim_cfg_defaults();
}

int plat_mute_state(void){ return g_sim_st.muted; }
void plat_mute_toggle(void){
    if(!g_sim_st.muted){
        g_sim_mute_saved_vol = g_sim_st.volume;
        g_sim_st.muted = 1;
        g_sim_st.volume = 0;
    } else {
        g_sim_st.muted = 0;
        g_sim_st.volume = g_sim_mute_saved_vol;
    }
}

int plat_brightness_supported(void){ return 1; }
int plat_brightness_set(int v){
    if(v < 0) v = 0;
    if(v > 12) v = 12;
    g_sim_cfg[CFG_BRIGHTNESS] = v;
    return 0;
}
int plat_brightness_readback(int *val){
    if(val) *val = g_sim_cfg[CFG_BRIGHTNESS];
    return 1;
}
int plat_display_dark_supported(void){ return 1; }
int plat_display_is_dark(void){ return g_sim_dark; }
int plat_display_set_dark(int on){ g_sim_dark = on ? 1 : 0; return 1; }
int plat_display_wake(void){
    if(!g_sim_dark) return 0;
    g_sim_dark = 0;
    return 1;
}

int plat_amp_type(void){ return 1; }
int plat_amp_is_external(void){ return 0; }
int plat_amp_snd_read(PcmSndRead *out){
    if(!out) return -1;
    memset(out, 0, sizeof *out);
    out->valid   = 1;
    out->bass    = g_sim_cfg[CFG_BASS] - 6;
    out->treble  = g_sim_cfg[CFG_TREBLE] - 6;
    out->balance = g_sim_cfg[CFG_BALANCE] - 6;
    out->fader   = g_sim_cfg[CFG_FADER] - 6;
    return 0;
}
int plat_amp_sound_supported(void){ return 1; }
int plat_amp_sound_set(int bass, int treble, int balance, int fader){
    g_sim_cfg[CFG_BASS]    = bass + 6;
    g_sim_cfg[CFG_TREBLE]  = treble + 6;
    g_sim_cfg[CFG_BALANCE] = balance + 6;
    g_sim_cfg[CFG_FADER]   = fader + 6;
    return 0;
}
int plat_amp_sound_apply(void){ return 0; }
int plat_bose_sound_supported(void){ return 0; }
int plat_bose_sound_set(unsigned param, int val){ (void)param; (void)val; return 0; }
int plat_bose_sound_apply_all(const int vals[7]){ (void)vals; return 0; }

/* PhoneView / PhoneTrip host hooks */
const PbView *pbv_acquire(void){
    g_sim_pbv_depth++;
    return &g_sim_pbv[g_sim_pbv_cur];
}
void pbv_release(void){
    if(g_sim_pbv_depth > 0) g_sim_pbv_depth--;
}
unsigned plat_pbv_gen(void){ return g_sim_pbv[g_sim_pbv_cur].gen; }
void plat_pbv_calls_mark(unsigned *gen, unsigned *epoch){
    if(gen)   *gen = g_sim_pbv[g_sim_pbv_cur].gen;
    if(epoch) *epoch = g_sim_pbv[g_sim_pbv_cur].epoch_l;
}
int pbv_check_released(const char *where){
    if(g_sim_pbv_depth != 0){
        plat_log("pbv_check_released: unreleased view at ");
        plat_log(where ? where : "?");
        plat_log("\n");
        g_sim_pbv_depth = 0;
        return 0;
    }
    return 1;
}
int plat_bt_connected(PbBtDev *out, int max){
    int i, n = 0;
    for(i = 0; i < g_sim_bt_n && n < max; i++){
        if(g_sim_bt[i].conn){
            sim_cstr(out[n].addr, 13, g_sim_bt[i].addr);
            sim_cstr(out[n].name, 40, g_sim_bt[i].name);
            n++;
        }
    }
    return n;
}
unsigned plat_bt_conn_gen(void){ return g_sim_bt_conn_gen; }
int plat_pim_sess_addr(char out[13]){
    sim_cstr(out, 13, g_sim_bt[0].addr);
    return 1;
}
int plat_pim_seen_get(char addr[13], char wm[20]){
    sim_cstr(addr, 13, g_sim_seen_addr);
    sim_cstr(wm, 20, g_sim_seen_wm);
    return WM_OK;
}
void plat_pim_seen_set(const char addr[13], const char wm[20]){
    sim_cstr(g_sim_seen_addr, 13, addr);
    sim_cstr(g_sim_seen_wm, 20, wm);
}
int plat_pim_postsync_on(void){ return 0; }
int plat_phone_sum_read(unsigned *cursor, PcmCallSum *out, int *lost){
    if(!cursor || !out) return 0;
    if(lost) *lost = 0;
    if(*cursor >= g_sim_sum_head) return 0;
    if(g_sim_sum_head - *cursor > CALLSUM_N){
        *cursor = g_sim_sum_head - CALLSUM_N;
        if(lost) *lost = 1;
    }
    *out = g_sim_sum[*cursor % CALLSUM_N];
    (*cursor)++;
    return 1;
}
unsigned plat_phone_rx_count(void){ return g_sim_rx_cnt; }
int plat_phone_link(void){ return -1; }
int plat_phone_calls_fresh(PcmCallList *out){ return plat_phone_calls(out); }

#endif /* NIMO_SIM_HOST_C */
