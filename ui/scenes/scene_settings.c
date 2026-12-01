/*
 * scene_settings.c — Settings Scene (Master-Detail Layout)
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 */
#ifndef SCENE_SETTINGS_C
#define SCENE_SETTINGS_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"
#include "v3_icons.h"


/* ‹ 返回按钮(右上角, 跟 source 页设置齿轮同坐标, 进/出对称) */
/* 返回箭头的命中区 —— 位置由 v3_chrome 统一画在左上角(V3_TOP_X 一带), 这里跟着它。 */
#define BACK_CX (V3_TOP_X + 12)
#define BACK_CY V3_TOP_CY
#define BACK_HIT 20

/* ── 分类(左栏)── */
enum { CAT_SYSTEM, CAT_DISPLAY, CAT_SOUND, CAT_BT, CAT_PARK, CAT_VEHICLE, CAT_STATUS, NCAT };
enum { CATK_SYSTEM, CATK_STATUS, CATK_DISPLAY, CATK_SOUND, CATK_BT, CATK_VEHICLE, CATK_PARK, CATK_SOON };
typedef struct { int name; int hint; int kind; } SetCat;
static const SetCat CATS[NCAT] = {
    { STR_CAT_SYSTEM,   STR_HINT_SYSTEM,   CATK_SYSTEM   },
    { STR_CAT_DISPLAY,  STR_HINT_DISPLAY,  CATK_DISPLAY  },
    { STR_CAT_SOUND,    STR_HINT_SOUND,    CATK_SOUND    },
    { STR_BLUETOOTH,    STR_HINT_BTCAT,    CATK_BT       },
    { STR_CAT_PARK,     STR_HINT_PARK,     CATK_PARK     },
    { STR_CAT_VEHICLE,  STR_HINT_VEHICLE,  CATK_VEHICLE  },
    { STR_CAT_STATUS,   STR_HINT_STATUS,   CATK_STATUS   },
};
static int g_cat = 0;                       /* Selected category */
/* 硬键直达分类(Will 2026-09-23: "SOUND 直接切到声音设置, INFO 切状态, CAR 切车辆")。-1 = 这个键不管分类。
 *   从别的页按: 外壳先换到设置页再把同一个键补发过来(pcm_navigation.h pcm_key_redeliver);
 *   已经在设置页: 场景优先, 键直接进 settings_event。两条路都落到 settings_event 里同一行。 */
static int settings_key_cat(int key){
    switch(key){
        case K_SOUND: return CAT_SOUND;
        case K_INFO:  return CAT_STATUS;
        case K_CAR:   return CAT_VEHICLE;
        default:      return -1;
    }
}

/* 左栏几何 */
#define RAIL_X   36
#define RAIL_W   244
#define RAIL_Y0  78
#define RAIL_H   42
#define RAIL_STEP 44
#define RAIL_Y(i) (RAIL_Y0 + (i)*RAIL_STEP)

/* 右详情几何 */
#define DET_X    300
#define DET_W    (SCR_W-300-36)
#define DROW_H   54
#define DROW_STEP 64
#define DROW_Y0  162
#define DROW_Y(i) (DROW_Y0 + (i)*DROW_STEP)
/* ★2026-09-21 **一屏最多 4 行 —— 这是框架约束, 不是建议**(Will 定)。
 * 几何上第 5 行落在 y=418..472, 而页脚钉死在 y=446 ⇒ **静默压在页脚上**,
 * 屏幕上看不出是"放不下", 只看出"页脚被切了一半" —— 最坏的一种失败。
 * 行数不够就**分页**(照抄"车辆"页那套: 右旋钮 / 点页脚左右半边), 别加第 5 行。
 * 🚨 本仓库的教训: 写在注释里拦不住(今天已抓到三条"注释说已修好、实际没有"),
 *   所以下面 det_card() 里有一道**真的会开火**的闸。 */
#define DROW_MAX 4

/* ★2026-09-23 触摸按下反馈(Will: "触摸必须有反馈, 改背景色就可以了") —— 共享件 sys/shell_press.h。
 * 本页的按下编号(场景内唯一, 从 1 起)。命中判定里 PRESS_ACT(编号)(按下时只点亮, 抬起才往下执行), 画底色时 shell_press_on(编号)。
 * 只在**真会做事**的命中上 mark(禁用行/只读行/模态外的空白点击不 mark —— 亮了反而像能点)。 */
enum {
    SP_RAIL      = 1,    /* + 分类下标 0..NCAT-1 */
    SP_ROW       = 16,   /* + 详情行 0..3(整行卡片: 语言/时间/恢复出厂/开关行/设备行/车型) */
    SP_DEC       = 24,   /* + 行: 滑块 [-] */
    SP_INC       = 32,   /* + 行: 滑块 [+] */
    SP_FOOT_PREV = 40,   /* 页脚左半边(上一页) */
    SP_FOOT_NEXT,        /* 页脚右半边(下一页) */
    SP_BTBTN,            /* 蓝牙第 4 行全宽按钮(添加设备 / 停止) */
    SP_SHEET     = 48,   /* + k: 设备操作卡三键 */
    SP_RESET     = 56,   /* + k: 恢复出厂卡两键 */
    SP_PAIR_NO   = 88,   /* 配对框 [取消] */
    SP_PAIR_OK           /* 配对框 [配对] */
};

/* V3 开关: 48×27 圆角胶囊 + 21 圆钮(保留: 蓝牙/车辆类开关行将复用) */
static void set_switch(int x, int y, int on){
    gfx_rrect(x, y, 48, 27, 13, on?226:36, on?6:45, on?42:59);
    if(on) gfx_circle(x+24+10, y+13, 10, 255,255,255);
    else   gfx_circle(x+3+10,  y+13, 10, 124,136,160);
}

static int src_name_id(int src){
    if(src==SRC_BT) return STR_BLUETOOTH;
    if(src==SRC_FM) return STR_RADIO;
    if(src==SRC_AUX) return STR_AUX;
    return STR_STATUS;
}

/* 一个详情卡(空), 返回内容基线 y */
/* 行号闸 —— 越界就**又喊又画**, 不许静默。返回 0 = 别画。 */
static int det_row_ok(int i){
    static int yelled = 0;
    if(i >= 0 && i < DROW_MAX) return 1;
    if(!yelled){ yelled = 1;
        plat_log("‼️ [设置页] 有人画了第 5 行 —— 一屏最多 4 行(第 5 行会压在页脚上)。请改成分页。\n"); }
    gfx_rect(DET_X, 446, DET_W, 3, V3_RED);      /* 屏幕上也必须看得见 */
    return 0;
}
static void det_card(int y){
    /* 按下态: 行号由 y 反算(所有行卡都画在 DROW_Y(i) 上); 只改底色, 描边不动 */
    int i = (y - DROW_Y0) / DROW_STEP;
    if(y >= DROW_Y0 && (y - DROW_Y0) % DROW_STEP == 0 && shell_press_on(SP_ROW + i))
         gfx_rrect(DET_X, y, DET_W, DROW_H, 12, V3_PRESSED(V3_CARD));
    else gfx_rrect(DET_X, y, DET_W, DROW_H, 12, V3_CARD);
    gfx_rrect_ring(DET_X, y, DET_W, DROW_H, 12, V3_LINE, 255);
}
static void det_toggle_row(int i, int name, int on){
    int y; if(!det_row_ok(i)) return;
    y=DROW_Y(i); det_card(y);
    gfx_text_cy(DET_X+18, y+DROW_H/2, T(name), FS_BODY, V3_INK);
    set_switch(DET_X+DET_W-48-16, y+(DROW_H-27)/2, on);
}
static void det_val_row(int i, int name, const char *val, int r,int g,int b){
    int y; if(!det_row_ok(i)) return;
    y=DROW_Y(i); det_card(y);
    gfx_text_cy(DET_X+18, y+DROW_H/2, T(name), FS_BODY, V3_INK);
    gfx_text_cy(DET_X+DET_W-18-gfx_text_w_s(val,FS_FOOT), y+DROW_H/2, val, FS_FOOT, r,g,b);
}

/* int -> 十进制字符串(免 libc) */
static void itods(int v, char *b){ int n=0,j,c=0; char t[12]; if(v<0){v=0;}
    if(v==0)t[c++]='0'; while(v){t[c++]=(char)('0'+v%10);v/=10;} for(j=c-1;j>=0;j--)b[n++]=t[j]; b[n]=0; }

/* ── 滑块 widget(右侧: [-] 轨道/填充/白钮 [+] 值)。触摸只点 [-]/[+], 不做拖(纪律: 触摸友好) ── */
#define SL_R       (DET_X+DET_W-18)
#define SL_BTN_W   28
#define SL_PLUS_X  (SL_R-68)
#define SL_TRK_X   (SL_R-186)
#define SL_TRK_W   110
#define SL_MINUS_X (SL_R-222)
static int slider_btn(int x){                 /* -1无 / 0减 / 1加 */
    if(x>=SL_MINUS_X && x<SL_MINUS_X+SL_BTN_W) return 0;
    if(x>=SL_PLUS_X  && x<SL_PLUS_X+SL_BTN_W)  return 1;
    return -1;
}
/* mid>=0: 值显示 (val-mid) 带符号(+/-/0); mid<0: 显示原值 */
static void det_slider_row_val(int i, int name, int val, int maxv, int mid){
    int y=DROW_Y(i), cy=y+DROW_H/2;
    if(val<0)val=0; if(val>maxv)val=maxv;
    det_card(y);
    gfx_text_cy(DET_X+18, cy, T(name), FS_BODY, V3_INK);
    if(shell_press_on(SP_DEC + i)) gfx_rrect(SL_MINUS_X, cy-14, SL_BTN_W, 28, 8, V3_PRESSED(V3_CARD2));
    else                           gfx_rrect(SL_MINUS_X, cy-14, SL_BTN_W, 28, 8, V3_CARD2);   /* [-] */
    gfx_rect(SL_MINUS_X+8, cy-1, SL_BTN_W-16, 2, V3_INK);
    gfx_rrect(SL_TRK_X, cy-3, SL_TRK_W, 6, 3, V3_LINE);            /* 轨道 */
    { int fw=SL_TRK_W*val/(maxv?maxv:1); if(fw<0)fw=0; if(fw>SL_TRK_W)fw=SL_TRK_W;
      if(fw>0) gfx_rrect(SL_TRK_X, cy-3, fw, 6, 3, V3_RED);
      gfx_circle(SL_TRK_X+fw, cy, 7, 255,255,255); }
    if(shell_press_on(SP_INC + i)) gfx_rrect(SL_PLUS_X, cy-14, SL_BTN_W, 28, 8, V3_PRESSED(V3_CARD2));
    else                           gfx_rrect(SL_PLUS_X, cy-14, SL_BTN_W, 28, 8, V3_CARD2);    /* [+] */
    gfx_rect(SL_PLUS_X+8, cy-1, SL_BTN_W-16, 2, V3_INK);
    gfx_rect(SL_PLUS_X+SL_BTN_W/2-1, cy-7, 2, 14, V3_INK);
    { char b[8]; int v=(mid>=0)?(val-mid):val;
      if(mid<0) itods(v,b);
      else if(v==0){ b[0]='0'; b[1]=0; }
      else if(v>0){ b[0]='+'; itods(v,b+1); }
      else { b[0]='-'; itods(-v,b+1); }
      gfx_text_cy(SL_R-gfx_text_w_s(b,FS_FOOT), cy, b, FS_FOOT, V3_SEC); }
}
static void det_slider_row(int i, int name, int cfgkey, int maxv, int mid){
    det_slider_row_val(i, name, plat_cfg_get(cfgkey), maxv, mid);
}
/* 昼夜 3-way(自动/白天/夜间), tap 循环 */
static void det_daynight_row(int i){
    int y=DROW_Y(i), cy=y+DROW_H/2, cur=plat_cfg_get(CFG_DAYNIGHT), k, x;
    int opt[3]={STR_AUTO,STR_DAY,STR_NIGHT}, ws[3], wtot=0, wsep=gfx_text_w_s("  ",FS_FOOT);
    det_card(y);
    gfx_text_cy(DET_X+18, cy, T(STR_DAYNIGHT), FS_BODY, V3_INK);
    for(k=0;k<3;k++){ ws[k]=gfx_text_w_s(T(opt[k]),FS_FOOT); wtot+=ws[k]; if(k)wtot+=wsep; }
    x=SL_R-wtot;
    for(k=0;k<3;k++){ int on=(cur==k);
      gfx_text_cy(x, cy, T(opt[k]), FS_FOOT, on?255:106, on?255:115, on?255:131);
      x+=ws[k]+wsep; }
}
static void det_row_disabled(int i, int name, int note);   /* 定义在下面 */
static int  snd_pages(void);                               /* 定义在下面(声音页分几页) */
/* 用户拨了滑块 ⇒ 四项一起发(帧本来就是四项一帧); 和 plat_amp_sound_apply 的区别是**全平也发**——
 * 用户从 +3 拨回 0 当然要生效。 */
static void plat_amp_sound_apply_now(void){
    plat_amp_sound_set(plat_cfg_get(CFG_BASS)-6, plat_cfg_get(CFG_TREBLE)-6,
                       plat_cfg_get(CFG_BALANCE)-6, plat_cfg_get(CFG_FADER)-6);
}
static void det_display(void){
    if(plat_brightness_supported()){
        int v = plat_cfg_get(CFG_BRIGHTNESS), rb = 0;
        if(plat_brightness_readback(&rb)) v = rb;
        det_slider_row_val(0, STR_BRIGHTNESS, v, 12, -1);
    } else det_row_disabled(0, STR_BRIGHTNESS, STR_NOT_WIRED);
    if(plat_display_dark_supported()) det_val_row(1, STR_SCREEN_OFF, T(STR_SCREEN_OFF_SUB), V3_SEC);
    else                              det_row_disabled(1, STR_SCREEN_OFF, STR_NOT_WIRED);
    det_row_disabled(2, STR_DAYNIGHT, STR_NO_CONSUMER);
}
/* 🚨 **未接通的控件专用画法。**
 * 用在"结构是真的、但写路径还没打通"的项上: 画出来让人知道这台车有这个设置,
 * 但**灰掉 + 明写"尚未接通" + 点了不发命令**。
 * 为什么不干脆不画: 那样用户不知道这台车到底有没有这个功能, 只能去猜。
 * 为什么不画成能用的样子: 那是"看着能调、其实没用", 本项目最讨厌的一类
 * (电话页的挂断键、AUX 的"已连接"、四个 EQ 滑块, 都是这个形状)。 */
static void det_row_disabled(int i, int name, int note){
    int y=DROW_Y(i), cy=y+DROW_H/2;
    det_card(y);
    gfx_text_cy(DET_X+18, cy, T(name), FS_BODY, V3_MUT);
    { const char *v=T(note); int w=gfx_text_w_s(v,FS_FOOT);
      gfx_text_cy(DET_X+DET_W-18-w, cy, v, FS_FOOT, V3_MUT); }
}
static void det_soon(void);
static int g_veh_page = 0;
#define VEH_PAGES 5
static const struct { int sect; int row[4]; } VEH[VEH_PAGES] = {
    { STR_CAR_LIGHT,   { STR_CAR_OUTLIGHT, STR_CAR_INLIGHT,  STR_CAR_LRDRIVE,  0 } },
    { STR_CAR_REVOPT,  { STR_CAR_MIRLOW,   STR_CAR_MIRFOLD,  STR_CAR_BLIND,    0 } },
    { STR_CAR_SECTLOCK,{ STR_CAR_LOCKING,  STR_CAR_DOORLOCK, STR_CAR_RELOCK,   STR_CAR_ENTRY } },
    { STR_CAR_WIPER,   { STR_CAR_RAIN,     STR_CAR_REARWIPE, 0,                0 } },
    { STR_CAR_AIRCON,  { STR_CAR_ACSTYLE,  STR_CAR_VENT,     STR_CAR_CENTVENT, STR_CAR_AIRCIRC } },
};
static void det_pagefoot_src(int page, int npages, int src){
    const char *v=T(STR_CAR_SRC);
    if(npages > 1){
        if(shell_press_on(SP_FOOT_PREV)) gfx_rrect(DET_X, 438, DET_W/2-4, 34, 10, V3_PRESSED(V3_CARD));
        if(shell_press_on(SP_FOOT_NEXT)) gfx_rrect(DET_X+DET_W/2+4, 438, DET_W/2-4, 34, 10, V3_PRESSED(V3_CARD));
    }
    if(src) gfx_text_s(DET_X+4, 446, v, FS_FOOT, V3_MUT);
    if(npages <= 1) return;
    { char pg[8]; int n=0;
      pg[n++]=(char)('1'+page); pg[n++]='/'; pg[n++]=(char)('0'+npages); pg[n]=0;
      gfx_text_s(DET_X+DET_W-4-gfx_text_w_s(pg,FS_FOOT), 446, pg, FS_FOOT, V3_MUT); }
}
static void det_pagefoot(int page, int npages){ det_pagefoot_src(page, npages, 1); }
static void det_vehicle(void){
    int i;
    for(i = 0; i < 4; i++)
        if(VEH[g_veh_page].row[i])
            det_row_disabled(i, VEH[g_veh_page].row[i], STR_NOT_WIRED);
    det_pagefoot_src(g_veh_page, VEH_PAGES, 0);
}

static void det_park(void){
    det_toggle_row(0, STR_PK_AUTO, plat_cfg_get(CFG_PDC_AUTO));
    det_toggle_row(1, STR_PK_RVC,  plat_cfg_get(CFG_RVC_VIDEO));
    det_row_disabled(2, STR_PK_PDC,  STR_NOT_WIRED);
    det_row_disabled(3, STR_PK_GRID, STR_NOT_WIRED);
}

/* 只读信息行(值是真读出来的, 不是设置项) */
static void det_row_info(int i, int name, const char *val){
    int y=DROW_Y(i), cy=y+DROW_H/2;
    det_card(y);
    gfx_text_cy(DET_X+18, cy, T(name), FS_BODY, V3_INK);
    { int w=gfx_text_w_s(val,FS_FOOT);
      gfx_text_cy(DET_X+DET_W-18-w, cy, val, FS_FOOT, V3_RED); }
}

/* Sound settings page (4 rows per page). */
static int g_snd_page = 0;

/* 只读状态行: 左=名字, 右=[开/关](真值) + 原因(灰)。读不到就整行禁用。 */
static void det_snd_state(int i, int name, int have, int on, int reason){
    int y, cy;
    if(!det_row_ok(i)) return;
    if(!have){ det_row_disabled(i, name, reason); return; }
    y=DROW_Y(i); cy=y+DROW_H/2;
    det_card(y);
    gfx_text_cy(DET_X+18, cy, T(name), FS_BODY, V3_INK);
    { const char *rs=T(reason), *vs=T(on?STR_ON:STR_OFF);
      int wr=gfx_text_w_s(rs,FS_FOOT), wv=gfx_text_w_s(vs,FS_FOOT);
      int x=DET_X+DET_W-18-wr;
      gfx_text_cy(x, cy, rs, FS_FOOT, V3_MUT);
      x -= gfx_text_w_s("  ",FS_FOOT)+wv;
      if(on) gfx_text_cy(x, cy, vs, FS_FOOT, V3_INK);
      else   gfx_text_cy(x, cy, vs, FS_FOOT, V3_SEC); }
}
/* 只读数值行(音调四档): 右=数值(真值) + 原因 */
static void det_snd_val(int i, int name, int have, int v, int reason){
    char b[8]; int n=0;
    if(!det_row_ok(i)) return;
    if(!have){ det_row_disabled(i, name, reason); return; }
    if(v<0){ b[n++]='-'; v=-v; }
    itods(v, b+n);
    { int y=DROW_Y(i), cy=y+DROW_H/2;
      const char *rs=T(reason);
      int wr=gfx_text_w_s(rs,FS_FOOT), wv=gfx_text_w_s(b,FS_FOOT), x;
      det_card(y);
      gfx_text_cy(DET_X+18, cy, T(name), FS_BODY, V3_INK);
      x=DET_X+DET_W-18-wr; gfx_text_cy(x, cy, rs, FS_FOOT, V3_MUT);
      x-=gfx_text_w_s("  ",FS_FOOT)+wv; gfx_text_cy(x, cy, b, FS_FOOT, V3_INK); }
}

static int snd_pages(void){
    int t = plat_amp_type();
    if(t >= 2) return 2;          /* External amplifier: Effects / Tone */
    return 1;                     /* Built-in amplifier: Tone only */
}

static int      g_bsnd_opt_val[PCM_BSND_COUNT];
static unsigned g_bsnd_opt_ms[PCM_BSND_COUNT];
static int bsnd_ui_val(unsigned param, int readback){
    unsigned now = plat_now_ms();
    if(param >= PCM_BSND_COUNT) return readback;
    if(g_bsnd_opt_ms[param]){
        if(readback == g_bsnd_opt_val[param] || (now - g_bsnd_opt_ms[param]) >= 1500u){
            g_bsnd_opt_ms[param] = 0u;
            return readback;
        }
        return g_bsnd_opt_val[param];
    }
    return readback;
}
static void bsnd_ui_commit(unsigned param, int val){
    unsigned now = plat_now_ms();
    if(param >= PCM_BSND_COUNT) return;
    if(plat_bose_sound_set(param, val)){
        g_bsnd_opt_val[param] = val;
        g_bsnd_opt_ms[param] = now ? now : 1u;
    }
}
static void det_sound(void){
    int t = plat_amp_type(), np = snd_pages();
    int bose_ctl = (t == 2 && plat_bose_sound_supported());
    PcmSndRead sr;
    int have = (plat_amp_snd_read(&sr) == 0 && sr.valid);
    if(g_snd_page >= np) g_snd_page = 0;

    if(np > 1 && g_snd_page == 0){
        if(t == 2){
            if(bose_ctl && have && sr.have_surround)
                det_toggle_row(0, STR_SND_SURROUND, bsnd_ui_val(PCM_BSND_SURROUND, sr.surround ? 1 : 0));
            else
                det_snd_state(0, STR_SND_SURROUND, have && sr.have_surround, sr.surround, STR_SND_EXTAMP);
            if(bose_ctl && have && sr.have_preset)
                det_toggle_row(1, STR_SND_LINEAR, bsnd_ui_val(PCM_BSND_LINEAR, sr.preset ? 1 : 0));
            else
                det_snd_state(1, STR_SND_LINEAR, have && sr.have_preset, sr.preset, STR_SND_EXTAMP);
            if(bose_ctl && have && sr.have_pilot)
                det_toggle_row(2, STR_SND_PILOT, bsnd_ui_val(PCM_BSND_PILOT, sr.audiopilot ? 1 : 0));
            else
                det_snd_state(2, STR_SND_PILOT, have && sr.have_pilot, sr.audiopilot, STR_SND_EXTAMP);
            det_row_disabled(3, STR_SND_LOUDNESS, STR_SND_NOAMP);
        } else {
            det_row_disabled(0, STR_SND_SMOOTH, STR_SND_EXTAMP);
            det_row_disabled(1, STR_SND_ANALOG, STR_SND_EXTAMP);
            det_row_disabled(2, STR_SND_COND,   STR_SND_EXTAMP);
            det_snd_state(3, STR_SND_51, have && sr.have_surround, sr.surround, STR_SND_EXTAMP);
        }
        det_pagefoot_src(0, np, 0);
        return;
    }

    if(plat_amp_sound_supported()){
        det_slider_row(0, STR_BASS,    CFG_BASS,    12, 6);
        det_slider_row(1, STR_TREBLE,  CFG_TREBLE,  12, 6);
        det_slider_row(2, STR_BALANCE, CFG_BALANCE, 12, 6);
        det_slider_row(3, STR_FADER,   CFG_FADER,   12, 6);
    } else if(bose_ctl && have){
        det_slider_row_val(0, STR_BASS,    bsnd_ui_val(PCM_BSND_BASS,    sr.bass)    + 6, 12, 6);
        det_slider_row_val(1, STR_TREBLE,  bsnd_ui_val(PCM_BSND_TREBLE,  sr.treble)  + 6, 12, 6);
        det_slider_row_val(2, STR_BALANCE, bsnd_ui_val(PCM_BSND_BALANCE, sr.balance) + 6, 12, 6);
        det_slider_row_val(3, STR_FADER,   bsnd_ui_val(PCM_BSND_FADER,   sr.fader)   + 6, 12, 6);
    } else {
        det_snd_val(0, STR_BASS,    have, sr.bass,    STR_SND_EXTAMP);
        det_snd_val(1, STR_TREBLE,  have, sr.treble,  STR_SND_EXTAMP);
        det_snd_val(2, STR_BALANCE, have, sr.balance, STR_SND_EXTAMP);
        det_snd_val(3, STR_FADER,   have, sr.fader,   STR_SND_EXTAMP);
    }
    if(np > 1) det_pagefoot_src(1, np, 0);
}

/* ── 蓝牙流程页(真数据来自 plat_bt_*, 不许假渲染): 设备列表 + 添加设备(可发现) + SSP 配对确认框。
 *    列表/连接态 = plat_bt_count/name/connected; 添加设备 = plat_bt_scan(可发现);
 *    收到 SSP 配对请求 = plat_bt_pair_pending → 模态框显数字码, tap 配对 = plat_bt_pair_confirm。 ── */
static void cat_icon(int cat, int cx, int cy, int r, int g, int b);   /* 前置声明(定义在下方 rail 图标处) */
#define BT_PER_PAGE 3
enum { BTV_LIST=0, BTV_SCAN };
static int g_bt_view = BTV_LIST;
static int g_bt_page = 0;
static unsigned g_bt_scan_pd0 = 0;
static int bt_pages(void){ int n = plat_bt_count(); return n <= BT_PER_PAGE ? 1 : (n + BT_PER_PAGE - 1) / BT_PER_PAGE; }
static void det_device_row(int i, const char *name, int connected){
    int y=DROW_Y(i), cy=y+DROW_H/2; det_card(y);
    cat_icon(CAT_BT, DET_X+26, cy, connected?226:124, connected?6:136, connected?42:160);
    gfx_text_cy(DET_X+50, cy, name, FS_BODY, V3_INK);
    { const char *s=connected?T(STR_CONNECTED):T(STR_BT_TAP_CONN);
      int w=gfx_text_w_s(s,FS_FOOT), sx=DET_X+DET_W-18-w;
      if(connected){ gfx_circle(sx-11, cy-1, 3, V3_RED); gfx_text_cy(sx, cy, s, FS_FOOT, V3_RED); }
      else gfx_text_cy(sx, cy, s, FS_FOOT, V3_MUT); }
}
/* 按钮(位于 row ridx, 可指定 x 与宽): accent=红底白字, 否则卡片描边。 */
static void bt_btn_rect(int ridx, int bx, int bw, int label, int accent){
    int y=DROW_Y(ridx), pr=shell_press_on(SP_BTBTN);
    if(accent){ if(pr) gfx_rrect(bx, y, bw, DROW_H, 12, V3_PRESSED_SOLID(V3_RED));
                else   gfx_rrect(bx, y, bw, DROW_H, 12, V3_RED); }
    else { if(pr) gfx_rrect(bx, y, bw, DROW_H, 12, V3_PRESSED(V3_CARD2));
           else   gfx_rrect(bx, y, bw, DROW_H, 12, V3_CARD2);
           gfx_rrect_ring(bx, y, bw, DROW_H, 12, V3_LINE, 255); }
    { const char *s=T(label); int w=gfx_text_w_s(s,FS_BODY), tx=bx+(bw-w)/2, ty=y+DROW_H/2;
      if(accent) gfx_text_cy(tx,ty,s,FS_BODY, 255,255,255); else gfx_text_cy(tx,ty,s,FS_BODY, V3_INK); }
}
static void bt_btn(int ridx, int label, int accent){
    bt_btn_rect(ridx, DET_X, DET_W, label, accent);
}
static void det_bt_pagebar(int page, int np){
    int by=DROW_Y(4), cy=by+DROW_H/2;
    int px=DET_X+252, nx=DET_X+400, pw=64;
    char pg[16], b1[8], b2[8]; int k=0, j;
    if(shell_press_on(SP_FOOT_PREV)) gfx_rrect(px, by, pw, DROW_H, 12, V3_PRESSED(V3_CARD2));
    else                             gfx_rrect(px, by, pw, DROW_H, 12, V3_CARD);
    gfx_rrect_ring(px, by, pw, DROW_H, 12, V3_LINE, 255);
    if(page > 0) gfx_text_cy(px+(pw-gfx_text_w_s("<",FS_BODY))/2, cy, "<", FS_BODY, V3_INK);
    else         gfx_text_cy(px+(pw-gfx_text_w_s("<",FS_BODY))/2, cy, "<", FS_BODY, V3_MUT);
    itods(page + 1, b1); itods(np, b2);
    for(j=0;b1[j];j++) pg[k++]=b1[j]; pg[k++]='/'; for(j=0;b2[j];j++) pg[k++]=b2[j]; pg[k]=0;
    gfx_text_cy(DET_X+316+(84-gfx_text_w_s(pg,FS_FOOT))/2, cy, pg, FS_FOOT, V3_SEC);
    if(shell_press_on(SP_FOOT_NEXT)) gfx_rrect(nx, by, pw, DROW_H, 12, V3_PRESSED(V3_CARD2));
    else                             gfx_rrect(nx, by, pw, DROW_H, 12, V3_CARD);
    gfx_rrect_ring(nx, by, pw, DROW_H, 12, V3_LINE, 255);
    if(page < np - 1) gfx_text_cy(nx+(pw-gfx_text_w_s(">",FS_BODY))/2, cy, ">", FS_BODY, V3_INK);
    else              gfx_text_cy(nx+(pw-gfx_text_w_s(">",FS_BODY))/2, cy, ">", FS_BODY, V3_MUT);
}
static void det_bt(void){
    if(g_bt_view==BTV_SCAN && (!plat_bt_discoverable() || plat_bt_pair_done_gen()!=g_bt_scan_pd0))
        g_bt_view=BTV_LIST;
    if(g_bt_view==BTV_SCAN){
        int y=DROW_Y(0); det_card(y);
        gfx_text_cy(DET_X+18, y+DROW_H/2, T(STR_BT_DISCOVER), FS_FOOT, V3_SEC);
        gfx_circle(DET_X+DET_W-26, y+DROW_H/2, 5, V3_RED);   /* 可发现指示点 */
        bt_btn(4, STR_BT_STOP, 0);
        return;
    }
    /* Auto-connect toggle + paired devices list + Add Device button */
    det_toggle_row(0, STR_BT_AUTOCONN, plat_cfg_get(CFG_BT_AUTOCONNECT));
    { int n=plat_bt_count(), np=bt_pages(), start, i, r=1;
      if(g_bt_page >= np) g_bt_page = np - 1;
      if(g_bt_page < 0)   g_bt_page = 0;
      start = g_bt_page * BT_PER_PAGE;
      if(n<=0){ int y=DROW_Y(1); det_card(y);
        gfx_text_cy(DET_X+18, y+DROW_H/2, T(plat_bt_ready() ? STR_BT_NODEV : STR_BT_CONNECT), FS_FOOT, V3_MUT); }
      else for(i=start; i<n && r<=BT_PER_PAGE; i++,r++)
        det_device_row(r, plat_bt_dev_name(i), plat_bt_dev_connected(i));
      if(np > 1){
        bt_btn_rect(4, DET_X, 240, STR_BT_ADDDEV, 1);
        det_bt_pagebar(g_bt_page, np);
      } else {
        bt_btn(4, STR_BT_ADDDEV, 1);
      }
    }
}

/* ── 设备操作卡(模态): 点某个已配对设备 → [连接/断开] [忘记] [取消]。
 *    iPhone 式: 忘记设备是有后果的动作(下次要重新配对), 不能是列表上一个误触就发出去的按钮,
 *    所以它藏在这张卡里, 而且卡上明写后果。g_bt_sheet = 选中的设备下标, -1 = 没开。 ── */
static int g_bt_sheet = -1;
#define SHEET_W 460
#define SHEET_H 232
#define SHEET_X ((SCR_W-SHEET_W)/2)
#define SHEET_Y ((SCR_H-SHEET_H)/2-8)
#define SHEET_BTN_H 46
#define SHEET_BTN_W ((SHEET_W-24*2-14*2)/3)
#define SHEET_BTN_Y (SHEET_Y+SHEET_H-SHEET_BTN_H-22)
#define SHEET_BTN_X(k) (SHEET_X+24+(k)*(SHEET_BTN_W+14))
static void sheet_btn(int k, int label, int accent){
    int x=SHEET_BTN_X(k), pr=shell_press_on(SP_SHEET + k);
    if(accent){ if(pr) gfx_rrect(x, SHEET_BTN_Y, SHEET_BTN_W, SHEET_BTN_H, 12, V3_PRESSED_SOLID(V3_RED));
                else   gfx_rrect(x, SHEET_BTN_Y, SHEET_BTN_W, SHEET_BTN_H, 12, V3_RED); }
    else { if(pr) gfx_rrect(x, SHEET_BTN_Y, SHEET_BTN_W, SHEET_BTN_H, 12, V3_PRESSED(V3_CARD));
           else   gfx_rrect(x, SHEET_BTN_Y, SHEET_BTN_W, SHEET_BTN_H, 12, V3_CARD);
           gfx_rrect_ring(x, SHEET_BTN_Y, SHEET_BTN_W, SHEET_BTN_H, 12, V3_LINE, 255); }
    { const char *s=T(label); int w=gfx_text_w_s(s,FS_BODY), tx=x+(SHEET_BTN_W-w)/2, ty=SHEET_BTN_Y+SHEET_BTN_H/2;
      if(accent) gfx_text_cy(tx,ty,s,FS_BODY, 255,255,255); else gfx_text_cy(tx,ty,s,FS_BODY, V3_INK); }
}
static void bt_device_sheet(void){
    int d=g_bt_sheet, conn;
    if(d<0 || d>=plat_bt_count()){ g_bt_sheet=-1; return; }
    conn=plat_bt_dev_connected(d);
    gfx_rrect(SHEET_X,SHEET_Y,SHEET_W,SHEET_H,18, V3_CARD2);
    gfx_rrect_ring(SHEET_X,SHEET_Y,SHEET_W,SHEET_H,18, V3_LINE,255);
    cat_icon(CAT_BT, SHEET_X+34, SHEET_Y+40, conn?226:170, conn?6:180, conn?42:194);
    gfx_text_cy(SHEET_X+56, SHEET_Y+40, plat_bt_dev_name(d), FS_TITLE, V3_INK);
    { const char *s=T(conn?STR_CONNECTED:STR_BT_TAP_CONN);
      if(conn) gfx_text_s(SHEET_X+56, SHEET_Y+66, s, FS_FOOT, V3_RED);
      else     gfx_text_s(SHEET_X+56, SHEET_Y+66, s, FS_FOOT, V3_MUT); }
    gfx_text_s(SHEET_X+24, SHEET_Y+108, T(STR_BT_FORGET_Q), FS_FOOT, V3_SEC);
    sheet_btn(0, conn?STR_BT_DISCONN:STR_BT_DOCONN, 1);
    sheet_btn(1, STR_BT_FORGET, 0);
    sheet_btn(2, STR_CANCEL, 0);
}
/* 返回 1 = 事件被卡吃掉 */
static int bt_device_sheet_event(const PcmEvent *ev){
    int d=g_bt_sheet, k;
    if(d<0) return 0;
    if(ev->type!=EV_TOUCH_DOWN) return 1;
    if(ev->y>=SHEET_BTN_Y && ev->y<SHEET_BTN_Y+SHEET_BTN_H)
        for(k=0;k<3;k++) if(ev->x>=SHEET_BTN_X(k) && ev->x<SHEET_BTN_X(k)+SHEET_BTN_W){
            PRESS_ACT(SP_SHEET + k);      /* 卡随即关闭 = 动作即换视图 */
            if(k==0){ if(plat_bt_dev_connected(d)) plat_bt_disconnect(d); else plat_bt_connect(d); }
            else if(k==1) plat_bt_forget(d);
            g_bt_sheet=-1; return 1;
        }
    return 1;   /* 模态: 卡外一律吞掉(点空白不关, 免得误触把卡关了还以为动作发了) */
}

/* ── 恢复出厂确认卡(模态, 两键)。和设备卡同一套几何。g_reset_sheet = 1 开着。 ── */
static int g_reset_sheet = 0;
#define SHEET2_BTN_W ((SHEET_W-24*2-14)/2)
#define SHEET2_BTN_X(k) (SHEET_X+24+(k)*(SHEET2_BTN_W+14))
static void reset_sheet(void){
    int k;
    gfx_rrect(SHEET_X,SHEET_Y,SHEET_W,SHEET_H,18, V3_CARD2);
    gfx_rrect_ring(SHEET_X,SHEET_Y,SHEET_W,SHEET_H,18, V3_RED,255);
    gfx_text_s(SHEET_X+24, SHEET_Y+26, T(STR_RESET), FS_TITLE, V3_INK);
    gfx_text_s(SHEET_X+24, SHEET_Y+88, T(STR_RESET_Q), FS_FOOT, V3_SEC);
    for(k=0;k<2;k++){
        int x=SHEET2_BTN_X(k), accent=(k==0), pr=shell_press_on(SP_RESET + k);
        if(accent){ if(pr) gfx_rrect(x, SHEET_BTN_Y, SHEET2_BTN_W, SHEET_BTN_H, 12, V3_PRESSED_SOLID(V3_RED));
                    else   gfx_rrect(x, SHEET_BTN_Y, SHEET2_BTN_W, SHEET_BTN_H, 12, V3_RED); }
        else { if(pr) gfx_rrect(x, SHEET_BTN_Y, SHEET2_BTN_W, SHEET_BTN_H, 12, V3_PRESSED(V3_CARD));
               else   gfx_rrect(x, SHEET_BTN_Y, SHEET2_BTN_W, SHEET_BTN_H, 12, V3_CARD);
               gfx_rrect_ring(x, SHEET_BTN_Y, SHEET2_BTN_W, SHEET_BTN_H, 12, V3_LINE, 255); }
        { const char *s=T(accent?STR_RESET_DO:STR_CANCEL); int w=gfx_text_w_s(s,FS_BODY);
          int tx=x+(SHEET2_BTN_W-w)/2, ty=SHEET_BTN_Y+SHEET_BTN_H/2;
          if(accent) gfx_text_cy(tx,ty,s,FS_BODY, 255,255,255); else gfx_text_cy(tx,ty,s,FS_BODY, V3_INK); }
    }
}
static int reset_sheet_event(const PcmEvent *ev){
    if(!g_reset_sheet) return 0;
    if(ev->type!=EV_TOUCH_DOWN) return 1;
    if(ev->y>=SHEET_BTN_Y && ev->y<SHEET_BTN_Y+SHEET_BTN_H){
        if(ev->x>=SHEET2_BTN_X(0) && ev->x<SHEET2_BTN_X(0)+SHEET2_BTN_W){ PRESS_ACT(SP_RESET + 0); plat_cfg_reset(); g_reset_sheet=0; return 1; }
        if(ev->x>=SHEET2_BTN_X(1) && ev->x<SHEET2_BTN_X(1)+SHEET2_BTN_W){ PRESS_ACT(SP_RESET + 1); g_reset_sheet=0; return 1; }
    }
    return 1;
}

static void det_header(void){
    int veh = (CATS[g_cat].kind==CATK_VEHICLE);
    int isnd = (CATS[g_cat].kind==CATK_SOUND);
    int sub = veh ? VEH[g_veh_page].sect
            : (isnd && snd_pages() > 1) ? (g_snd_page == 0 ? STR_SND_EFFECT : STR_SND_TONE)
            : CATS[g_cat].hint;
    gfx_text_s(DET_X, 88, T(CATS[g_cat].name), FS_TITLE, V3_INK);
    gfx_rect(DET_X, 122, 40, 2, V3_RED);
    if(veh)                          gfx_text_s(DET_X, 132, T(sub), FS_FOOT, V3_RED);
    else if(isnd && snd_pages() > 1) gfx_text_s(DET_X, 132, T(sub), FS_FOOT, V3_RED);
    else                             gfx_text_s(DET_X, 132, T(sub), FS_FOOT, V3_SEC);
    if(isnd){
        int t = plat_amp_type();
        const char *a = T(t==1?STR_AMP_ASK : t==2?STR_AMP_BOSE : t==3?STR_AMP_BURM : STR_AMP_UNK);
        int x = DET_X + gfx_text_w_s(T(sub), FS_FOOT) + gfx_text_w_s("  \xc2\xb7  ", FS_FOOT);
        gfx_text_s(DET_X + gfx_text_w_s(T(sub), FS_FOOT), 132, "  \xc2\xb7  ", FS_FOOT, V3_MUT);
        gfx_text_s(x, 132, T(STR_AMP), FS_FOOT, V3_MUT);
        gfx_text_s(x + gfx_text_w_s(T(STR_AMP), FS_FOOT) + gfx_text_w_s(" ", FS_FOOT),
                   132, a, FS_FOOT, V3_SEC);
    }
}

static void det_system(const PcmState *st){
    { int y=DROW_Y(0); det_card(y);
      int cur=plat_cfg_get(CFG_LANG);
      const char *zh=lang_name(LANG_ZH), *en=lang_name(LANG_EN);
      int wzh=gfx_text_w_s(zh,FS_FOOT), wsep=gfx_text_w_s(" / ",FS_FOOT), wen=gfx_text_w_s(en,FS_FOOT);
      int xz=DET_X+DET_W-18-(wzh+wsep+wen), xs=xz+wzh, xe=xs+wsep, ty=y+DROW_H/2;
      gfx_text_cy(DET_X+18, y+DROW_H/2, T(STR_LANGUAGE), FS_BODY, V3_INK);
      gfx_text_cy(xz,ty,zh,FS_FOOT, cur==LANG_ZH?255:106, cur==LANG_ZH?255:115, cur==LANG_ZH?255:131);
      gfx_text_cy(xs,ty," / ",FS_FOOT,V3_MUT);
      gfx_text_cy(xe,ty,en,FS_FOOT, cur==LANG_EN?255:106, cur==LANG_EN?255:115, cur==LANG_EN?255:131);
    }
    det_row_disabled(1, STR_UNITS, STR_NO_CONSUMER);
    { int y=DROW_Y(2), h, m, w, wv; char b[6]; det_card(y);
      gfx_text_cy(DET_X+18, y+DROW_H/2, T(STR_DATETIME), FS_BODY, V3_INK);
      if(pcm_clock(st,&h,&m)){ b[0]=(char)('0'+h/10); b[1]=(char)('0'+h%10); b[2]=':'; b[3]=(char)('0'+m/10); b[4]=(char)('0'+m%10); b[5]=0; }
      else { b[0]='-'; b[1]='-'; b[2]=':'; b[3]='-'; b[4]='-'; b[5]=0; }
      w=gfx_text_w_s(T(STR_CLK_FROM_CAR),FS_FOOT); wv=gfx_text_w_s(b,FS_FOOT);
      gfx_text_cy(DET_X+DET_W-18-w, y+DROW_H/2, T(STR_CLK_FROM_CAR), FS_FOOT, V3_MUT);
      gfx_text_cy(DET_X+DET_W-18-w-12-wv, y+DROW_H/2, b, FS_FOOT, V3_SEC); }
    { int y=DROW_Y(3); det_card(y);
      gfx_text_cy(DET_X+18, y+DROW_H/2, T(STR_RESET), FS_BODY, V3_INK);
      gfx_icon(DET_X+DET_W-24, y+DROW_H/2, ICON_CHEVRON, V3_SEC); }
}

static void det_status(const PcmState *st){
    int mx=DET_X, my=160, mw=DET_W, mh=272;
    int rowy=my+24, step=(mh-32)/5;
    char b[16];
    gfx_rrect(mx,my,mw,mh,14, V3_CARD);
    gfx_rrect_ring(mx,my,mw,mh,14, V3_LINE, 255);
    #define SR(lbl, drawval) do{ gfx_text_s(mx+20, rowy, T(lbl), FS_FOOT, V3_MUT); drawval; \
        gfx_rect(mx+20, rowy+26, mw-40, 1, 26,33,44); rowy+=step; }while(0)
    SR(STR_VERSION, ({ const char *v="v" STUDIO_VER;
        gfx_text_s(mx+mw-20-gfx_text_w_s(v,FS_FOOT), rowy, v, FS_FOOT, V3_INK); }));
    SR(STR_BT_LINK, ({ int lk; int has = pcm_bt_link(st,&lk);
        const char *v = has ? T(lk ? STR_LK_ON : STR_LK_OFF) : T(STR_LK_UNK);
        int vx = mx+mw-20-gfx_text_w_s(v,FS_FOOT);
        if(has && lk) gfx_text_s(vx, rowy, v, FS_FOOT, V3_RED);
        else          gfx_text_s(vx, rowy, v, FS_FOOT, V3_MUT); }));
    SR(STR_CUR_SOURCE, ({ const char *v=T(src_name_id(st->source));
        gfx_text_s(mx+mw-20-gfx_text_w_s(v,FS_FOOT), rowy, v, FS_FOOT, V3_RED); }));
    SR(STR_VOLUME, ({ char v[6]; int n=0,k; itods(st->volume<0?0:st->volume,v);
        for(k=0;v[k];k++)b[n++]=v[k]; b[n++]=' ';b[n++]='/';b[n++]=' ';b[n++]='4';b[n++]='0';b[n]=0;
        gfx_text_s(mx+mw-20-gfx_text_w_s(b,FS_FOOT), rowy, b, FS_FOOT, V3_INK); }));
    { int yd = plat_is_yield();
      const char *v = T(yd ? STR_YIELDED : STR_ACTIVE);
      int w = gfx_text_w_s(v,FS_FOOT);
      gfx_text_s(mx+20, rowy, T(STR_TK_STATE), FS_FOOT, V3_MUT);
      if(!yd) gfx_circle(mx+mw-20-w-10, rowy+7, 3, V3_RED);
      if(yd) gfx_text_s(mx+mw-20-w, rowy, v, FS_FOOT, V3_MUT);
      else   gfx_text_s(mx+mw-20-w, rowy, v, FS_FOOT, V3_RED); }
    #undef SR
}

static void det_soon(void){
    int cy=(162+440)/2;
    const char *s=T(STR_SOON);      int w =gfx_text_w_s(s,FS_BODY);
    const char *h=T(STR_SOON_HINT); int wh=gfx_text_w_s(h,FS_FOOT);
    /* 虚框占位 */
    gfx_rrect_ring(DET_X, 160, DET_W, 440-160, 14, V3_LINE, 160);
    gfx_text_cy(DET_X+(DET_W-w)/2, cy, s, FS_BODY, V3_SEC);
    gfx_text_cy(DET_X+(DET_W-wh)/2, cy,  h, FS_FOOT, V3_MUT);
}

/* 分类图标(rail左, 18px, 中心 cx,cy)。复用音源页 BT符文/齿轮风格 + 简洁几何。 */
/* 分类图标。🖼️ 2026-09-20 七张手搓图(滑块/显示器/均衡条/蓝牙/摄像头/车/i)全换成图片。
 * 原来 40 行几何堆在这儿, 其中"车"那张还要靠两次 gfx_circle 叠加挖空轮子。 */
static void cat_icon(int cat, int cx, int cy, int r, int g, int b){
    static const int CP[NCAT] = {
        ICON_CAT_SYSTEM, ICON_CAT_DISPLAY, ICON_CAT_SOUND, ICON_CAT_BT,
        ICON_CAT_PARK,   ICON_CAT_VEHICLE, ICON_CAT_STATUS };
    if(cat < 0 || cat >= NCAT) return;
    gfx_icon(cx, cy, CP[cat], r,g,b);
}

static void settings_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    int i; (void)t_ms;
    gfx_target(fb);
    /* ★2026-09-19 返回箭头交给 v3_chrome 画在**左上角**。
     * 之前它写死在 SCR_W-290(猜状态栏宽度), 状态栏一加图标就被压在音量条上;
     * 我又把它推到状态栏左边 —— 结果推到了**屏幕正中央**, 更怪。
     * 返回键的位置是产品语义, 不该跟着别的组件漂。 */
    v3_chrome_b(st, T(STR_SETTINGS), FS_FOOT, 1);

    /* ── 左: 分类栏 ── */
    for(i=0;i<NCAT;i++){
        int y=RAIL_Y(i), sel=(i==g_cat);
        int ir=sel?242:170, ig=sel?245:180, ib=sel?249:194;   /* V3_INK vs V3_SEC(显式;三元+逗号宏会展开错) */
        if(sel){
            if(shell_press_on(SP_RAIL + i)) gfx_rrect(RAIL_X, y, RAIL_W, RAIL_H, 12, V3_PRESSED(V3_CARD2));
            else                            gfx_rrect(RAIL_X, y, RAIL_W, RAIL_H, 12, V3_CARD2);
            gfx_rect(RAIL_X, y+9, 3, RAIL_H-18, V3_RED);          /* 红左条 */
        } else if(shell_press_on(SP_RAIL + i))                    /* 未选项没有底色: 按下垫一块 */
            gfx_rrect(RAIL_X, y, RAIL_W, RAIL_H, 12, V3_PRESSED(V3_CARD));
        cat_icon(i, RAIL_X+18, y+RAIL_H/2, ir,ig,ib);
        gfx_text_cy(RAIL_X+40, y+RAIL_H/2, T(CATS[i].name), FS_BODY, ir,ig,ib);
        /* › 尖角(选中隐藏, 未选弱显) */
        if(!sel) gfx_icon(RAIL_X+RAIL_W-20, y+RAIL_H/2, ICON_CHEVRON, V3_MUT);
    }

    /* ── 右: 详情 ── */
    det_header();
    switch(CATS[g_cat].kind){
        case CATK_SYSTEM:   det_system(st);   break;
        case CATK_STATUS:   det_status(st);   break;
        case CATK_DISPLAY:  det_display();    break;
        case CATK_SOUND:    det_sound();      break;
        case CATK_BT:       det_bt();         break;
        case CATK_VEHICLE:  det_vehicle();    break;
        case CATK_PARK:     det_park();       break;
        default:            det_soon();       break;
    }
    /* 设备操作卡。★v2.107 SSP 配对确认框挪进外壳(全局浮层, 画在页面之上); 框在的时候操作卡不画(和原来一样) */
    if(CATS[g_cat].kind==CATK_BT){
        if(!plat_bt_pair_pending() && g_bt_sheet>=0) bt_device_sheet();
    }
    if(CATS[g_cat].kind==CATK_SYSTEM){ if(g_reset_sheet) reset_sheet(); }
}

/* 命中 */
static int rail_hit(int x,int y){
    int i; if(x<RAIL_X || x>=RAIL_X+RAIL_W) return -1;
    for(i=0;i<NCAT;i++){ int ry=RAIL_Y(i); if(y>=ry && y<ry+RAIL_H) return i; }
    return -1;
}
static int drow_hit(int x,int y){
    int i; if(x<DET_X || x>=DET_X+DET_W) return -1;
    for(i=0;i<DROW_MAX;i++){ int ry=DROW_Y(i); if(y>=ry && y<ry+DROW_H) return i; }
    return -1;
}

/* 换分类: 车辆/驻车/声音/蓝牙的页码、蓝牙设备卡、恢复出厂确认框一起归零(触摸左栏和硬键直达走同一个) */
static void settings_set_cat(int c){
    if(c < 0 || c >= NCAT) return;
    g_cat = c; g_veh_page = 0; g_snd_page = 0; g_bt_page = 0; g_bt_sheet = -1; g_reset_sheet = 0;
}
static int settings_event(const PcmEvent *ev, const PcmState *st){
    (void)st;
    if(ev->type==EV_KEY_DOWN){
        int c = settings_key_cat(ev->arg);
        if(c >= 0){
            if(CATS[g_cat].kind==CATK_BT && plat_bt_pair_pending()){ plat_log("[settings] pairing modal active\n"); return 1; }
            settings_set_cat(c); return 1;
        }
    }
    if(CATS[g_cat].kind==CATK_VEHICLE){
        if(ev->type==EV_ROTARY && ev->which==KNOB_TUNE){
            int p2 = g_veh_page + ev->arg;
            if(p2 < 0) p2 = 0;
            if(p2 >= VEH_PAGES) p2 = VEH_PAGES-1;
            g_veh_page = p2; return 1;
        }
        if(ev->type==EV_TOUCH_DOWN && ev->y>=436 && ev->x>=DET_X){
            if(ev->x < DET_X+DET_W/2){ PRESS_ACT(SP_FOOT_PREV); if(g_veh_page>0) g_veh_page--; }
            else                      { PRESS_ACT(SP_FOOT_NEXT); if(g_veh_page<VEH_PAGES-1) g_veh_page++; }
            return 1;
        }
    }
    if(CATS[g_cat].kind==CATK_SOUND && snd_pages() > 1){
        int np = snd_pages();
        if(ev->type==EV_ROTARY && ev->which==KNOB_TUNE){
            int p2 = g_snd_page + ev->arg;
            if(p2 < 0) p2 = 0;
            if(p2 >= np) p2 = np-1;
            g_snd_page = p2; return 1;
        }
        if(ev->type==EV_TOUCH_DOWN && ev->y>=436 && ev->x>=DET_X){
            if(ev->x < DET_X+DET_W/2){ PRESS_ACT(SP_FOOT_PREV); if(g_snd_page>0) g_snd_page--; }
            else                      { PRESS_ACT(SP_FOOT_NEXT); if(g_snd_page<np-1) g_snd_page++; }
            return 1;
        }
    }
    if(CATS[g_cat].kind==CATK_BT && g_bt_view==BTV_LIST && g_bt_sheet<0 && bt_pages()>1){
        int np = bt_pages();
        if(g_bt_page >= np) g_bt_page = np - 1;
        if(g_bt_page < 0)   g_bt_page = 0;
        if(ev->type==EV_ROTARY && ev->which==KNOB_TUNE){
            int p2 = g_bt_page + ev->arg;
            if(p2 < 0) p2 = 0;
            if(p2 >= np) p2 = np - 1;
            g_bt_page = p2; return 1;
        }
    }
    if(ev->type==EV_TOUCH_DOWN){
        if(CATS[g_cat].kind==CATK_SYSTEM && reset_sheet_event(ev)) return 1;   /* 模态优先于返回键 */
        if(ev->x>=BACK_CX-BACK_HIT && ev->x<BACK_CX+BACK_HIT &&
           ev->y>=BACK_CY-BACK_HIT && ev->y<BACK_CY+BACK_HIT){ PRESS_ACT(PRESS_ID_BACK); shell_back(); return 1; }
        /* ── 蓝牙: 添加设备 / 停止 与分页 bar 在 drow 4 行, drow_hit 不覆盖。★v2.107 配对确认框(模态, 吞所有点击)在外壳里先截 ── */
        if(CATS[g_cat].kind==CATK_BT){
            if(bt_device_sheet_event(ev)) return 1;
            { int by=DROW_Y(4), np=bt_pages();
              if(g_bt_page >= np) g_bt_page = np - 1;
              if(g_bt_page < 0)   g_bt_page = 0;
              if(ev->x>=DET_X && ev->x<DET_X+DET_W && ev->y>=by && ev->y<by+DROW_H){
                  if(g_bt_view==BTV_SCAN){ PRESS_ACT(SP_BTBTN); plat_bt_scan(0); g_bt_view=BTV_LIST; return 1; }
                  if(np > 1){
                      if(ev->x < DET_X+240){
                          PRESS_ACT(SP_BTBTN);
                          if(plat_bt_scan(1)==0){ g_bt_view=BTV_SCAN; g_bt_scan_pd0=plat_bt_pair_done_gen(); plat_bt_pair_initiate(); }
                          return 1;
                      }
                      if(ev->x >= DET_X+252 && ev->x < DET_X+316){ PRESS_ACT(SP_FOOT_PREV); if(g_bt_page>0) g_bt_page--; return 1; }
                      if(ev->x >= DET_X+400){ PRESS_ACT(SP_FOOT_NEXT); if(g_bt_page<np-1) g_bt_page++; return 1; }
                      return 1;
                  }
                  PRESS_ACT(SP_BTBTN);
                  if(plat_bt_scan(1)==0){ g_bt_view=BTV_SCAN; g_bt_scan_pd0=plat_bt_pair_done_gen();
                         plat_bt_pair_initiate(); /* ★点添加设备=车机主动发起配对(car-initiated) */ }
                  /* ★v2.105 没发出去(蓝牙 bring-up 在途 / GAP 打不开 / 预览没有蓝牙)⇒ 留在列表, 不切到"可被发现"(原来照切, 实际什么都没发) */
                  return 1; } }
        }
        int c=rail_hit(ev->x,ev->y);
        if(c>=0){ PRESS_ACT(SP_RAIL + c); settings_set_cat(c); return 1; }
        int r=drow_hit(ev->x,ev->y);
        if(r>=0){
            if(CATS[g_cat].kind==CATK_SYSTEM && r==0){
                PRESS_ACT(SP_ROW + 0);
                plat_cfg_set(CFG_LANG, (plat_cfg_get(CFG_LANG)+1)%LANG_N); return 1;
            }
            if(CATS[g_cat].kind==CATK_SYSTEM && r==3){ PRESS_ACT(SP_ROW + 3); g_reset_sheet=1; return 1; }
            /* Clock row (row 2) is read-only. */
            if(CATS[g_cat].kind==CATK_BT && g_bt_view==BTV_LIST){
                int np = bt_pages();
                if(g_bt_page >= np) g_bt_page = np - 1;
                if(g_bt_page < 0)   g_bt_page = 0;
                if(r==0){ PRESS_ACT(SP_ROW + 0); plat_cfg_set(CFG_BT_AUTOCONNECT, !plat_cfg_get(CFG_BT_AUTOCONNECT)); return 1; }
                /* 点设备行 → 开操作卡(连接/断开/忘记), 不再直接发连接 —— 忘记设备要有地方放 */
                { int idx = g_bt_page * BT_PER_PAGE + (r - 1);
                  if(r>=1 && r<=BT_PER_PAGE && idx>=0 && idx<plat_bt_count()){ PRESS_ACT(SP_ROW + r); g_bt_sheet=idx; return 1; } }
            }
            if(CATS[g_cat].kind==CATK_DISPLAY && r==0 && plat_brightness_supported()){
                int d=slider_btn(ev->x);
                if(d>=0){
                    int cur = plat_cfg_get(CFG_BRIGHTNESS), rb = 0, v;
                    if(plat_brightness_readback(&rb)) cur = rb;
                    PRESS_ACT(d ? SP_INC + 0 : SP_DEC + 0);
                    v = cur + (d ? 1 : -1);
                    if(v<0)v=0; if(v>12)v=12;
                    plat_cfg_set(CFG_BRIGHTNESS, v);
                    plat_brightness_set(v);
                }
                return 1;
            }
            if(CATS[g_cat].kind==CATK_DISPLAY && r==1 && plat_display_dark_supported()){
                PRESS_ACT(SP_ROW + 1);
                (void)plat_display_set_dark(1);
                return 1;
            }
            /* Tone sliders on the Tone page, or external amplifier effects toggles on page 0. */
            if(CATS[g_cat].kind==CATK_SOUND && snd_pages() > 1 && g_snd_page == 0
               && r>=0 && r<=2 && plat_amp_type()==2 && plat_bose_sound_supported()){
                PcmSndRead sr;
                int ok = (plat_amp_snd_read(&sr) == 0 && sr.valid), have_p = 0, cur_rb = 0;
                unsigned param = 0u;
                if(ok){
                    if(r == 0){ have_p = sr.have_surround; cur_rb = sr.surround ? 1 : 0; param = PCM_BSND_SURROUND; }
                    else if(r == 1){ have_p = sr.have_preset; cur_rb = sr.preset ? 1 : 0; param = PCM_BSND_LINEAR; }
                    else { have_p = sr.have_pilot; cur_rb = sr.audiopilot ? 1 : 0; param = PCM_BSND_PILOT; }
                }
                if(ok && have_p){
                    int nv = !bsnd_ui_val(param, cur_rb);
                    PRESS_ACT(SP_ROW + r);
                    bsnd_ui_commit(param, nv);
                }
                return 1;
            }
            if(CATS[g_cat].kind==CATK_SOUND && g_snd_page == snd_pages()-1
               && r>=0 && r<=3 && plat_amp_sound_supported()){
                static const int SK[4]={CFG_BASS, CFG_TREBLE, CFG_BALANCE, CFG_FADER};   /* 行号=下标 */
                int d=slider_btn(ev->x);
                if(d>=0){
                    int v;
                    PRESS_ACT(d ? SP_INC + r : SP_DEC + r);
                    v=plat_cfg_get(SK[r]) + (d?1:-1);
                    if(v<0) v=0; if(v>12) v=12;
                    if(v!=plat_cfg_get(SK[r])){ plat_cfg_set(SK[r], v); plat_amp_sound_apply_now(); }
                }
                return 1;
            }
            if(CATS[g_cat].kind==CATK_SOUND && snd_pages() > 1 && g_snd_page == 1
               && r>=0 && r<=3 && plat_amp_type()==2 && plat_bose_sound_supported()){
                static const unsigned BP[4]={PCM_BSND_BASS, PCM_BSND_TREBLE, PCM_BSND_BALANCE, PCM_BSND_FADER};
                PcmSndRead sr;
                if(plat_amp_snd_read(&sr) == 0 && sr.valid){
                    int d = slider_btn(ev->x);
                    if(d >= 0){
                        int rb = (r == 0) ? sr.bass : (r == 1) ? sr.treble : (r == 2) ? sr.balance : sr.fader;
                        int cur = bsnd_ui_val(BP[r], rb), nv;
                        PRESS_ACT(d ? SP_INC + r : SP_DEC + r);
                        if(cur < -6) cur = -6;
                        if(cur > 6)  cur = 6;
                        nv = cur + (d ? 1 : -1);
                        if(nv < -6) nv = -6;
                        if(nv > 6)  nv = 6;
                        if(nv != cur) bsnd_ui_commit(BP[r], nv);
                    }
                }
                return 1;
            }
            if(CATS[g_cat].kind==CATK_PARK && r==0){
                PRESS_ACT(SP_ROW + 0);
                plat_cfg_set(CFG_PDC_AUTO, !plat_cfg_get(CFG_PDC_AUTO)); return 1;
            }
            if(CATS[g_cat].kind==CATK_PARK && r==1){
                PRESS_ACT(SP_ROW + 1);
                plat_cfg_set(CFG_RVC_VIDEO, !plat_cfg_get(CFG_RVC_VIDEO)); return 1;
            }
        }
    }
    return 0;
}

static void settings_enter(void){
    int i,bad=0;
    for(i=0;i<NCAT;i++) if(rail_hit(RAIL_X+RAIL_W/2, RAIL_Y(i)+RAIL_H/2)!=i) bad=1;
    for(i=0;i<DROW_MAX;i++) if(drow_hit(DET_X+DET_W/2, DROW_Y(i)+DROW_H/2)!=i) bad=1;
    if(bad) plat_log("‼️ [设置页V3 分层] 自检失败: 绘制/命中区不一致\n");
}

static const PcmScene SCENE_SETTINGS = {
    "settings", STR_SETTINGS, settings_enter, 0, settings_render, settings_event
};

#endif /* SCENE_SETTINGS_C */
