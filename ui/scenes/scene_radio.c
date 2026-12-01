/*
 * scene_radio.c — 场景: 收音机(**沿用旧布局** + V3 风格)
 * 用户 2026-08-26 定: radio 保留旧版面(频率大字左上 + 调谐尺中间 + 6 预设卡横排底部),
 *   只把风格换成 V3(纯黑底 · V3 调色板 · 红色点睛代替旧的橙色)。不套 V3 设计稿那个右侧网格版式。
 * 纪律不变: freq<0 不画(不许假渲染) · 空槽明说"空" · AM 用整数格式(不套 FM 的除1000) ·
 *   命中=绘制常量 · RDS 台名拿不到不留位置。
 */
#ifndef SCENE_RADIO_C
#define SCENE_RADIO_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"
#include "v3_icons.h"


#define FM_LO 87500
#define FM_HI 108000
static int g_preset_sel = 0;
/* ★2026-09-20 长按存台。**700ms** —— 比触摸层 200ms 的轮询节流大得多,
 * 否则抬起可能整个被跳过, 表现是"长按有时不生效"。 */
#define HOLD_MS 700u
static int      g_hold_idx = -1;     /* 正在按住哪个预设卡, -1=没有 */
static unsigned g_hold_t0  = 0;
/* ★2026-09-23 长按进度条要**跟着时间长**。原来整个按住期间没人标脏: 按下那一帧 w=0 画不出来,
 * 之后只有按下反馈熄灭(250ms)那次整页重画把它画成约 1/4 长, 然后一直停在那儿直到抬手 ——
 * 用户看到的是一条不动的短红线, 分不清"还要按多久"。⇒ 按住期间由 radio_anim_ms 按 RADIO_HOLD_ANIM_MS
 * 标脏(只重画进度条那一条, radio_anim_rect), 画满一次就停。 */
#define RADIO_HOLD_ANIM_MS 50
static int      g_hold_full = 0;     /* 这次按住的进度条已经画满过 ⇒ 动画停 */
static void radio_hold_reset(void){ g_hold_idx = -1; g_hold_t0 = 0; g_hold_full = 0; }

/* 旧布局坐标(原样保留) */
#define SCALE_X 56
#define SCALE_Y 231
#define SCALE_W (SCR_W - 112)
#define PC_W  108
#define PC_H  74
#define PC_GAP 12
#define PC_Y  317
#define PC_X0 ((SCR_W - (6*PC_W + 5*PC_GAP))/2)
/* ★2026-09-23 触摸按下反馈编号(shell_press.h; Will: 触摸必须有反馈, 改背景色即可)。
 * 预设卡 i = RDP_PRESET0 + i; 调谐尺没有底色 ⇒ 按下时在命中区后面垫一块圆角底; 搜台键 = RDP_SEEK0 + k。 */
enum { RDP_PRESET0 = 1, RDP_SCALE = 7, RDP_SEEK0 = 8 };

/* ★2026-09-20 搜台按钮 —— **台架实测无效, 已关掉**。见 RADIO_SEEK_WORKS。
 * 尺寸/间距按图标实际大小排, 不手写像素。 */
/* Seek buttons disabled when tuner seek capability is off. */
#define RADIO_SEEK_WORKS 0
#define SK_D   64                      /* 按钮直径 */
#define SK_CY  150                     /* 与大频率的墨迹中段对齐 */
#define SK_CX2 (SCR_W - 56 - SK_D/2)   /* 向上搜: 最右 */
#define SK_CX1 (SK_CX2 - SK_D - 16)    /* 向下搜 */

/* 频率画成 "101.7" 大字。返回结束 x */
/* ⚠️ 第 4 个参数现在是 **sc16**(字阶 token), 不再是"几倍"。
 * 原来传的是 gfx_text 的 scale=3 —— 那条路是 SC16(3)=48, 回推 72px, 纯属巧合地
 * 和新的 FS_BIG 对上了; 但"3 倍"这个说法在收了字阶之后没有意义了。 */
static int radio_draw_freq(int x, int y, int khz, int sc16, int r, int g, int b){
    char buf[12];
    int mhz=khz/1000, dec=(khz%1000)/100, p=0;
    if(mhz>=100) buf[p++]=(char)('0'+(mhz/100)%10);
    buf[p++]=(char)('0'+(mhz/10)%10); buf[p++]=(char)('0'+mhz%10);
    buf[p++]='.'; buf[p++]=(char)('0'+dec); buf[p]=0;
    return gfx_text_s(x, y, buf, sc16, r,g,b);
}

static void radio_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    int i, freq=st->freq_khz; (void)t_ms;
    gfx_target(fb);
    v3_chrome_b(st, T(STR_RADIO), FS_FOOT, 1);   /* ★2026-09-20 画出返回箭头 */

    /* FM · 立体声 眉标(频率上方) */
    { char eb[24]; int n=0; const char *fm="FM · "; const char *ste=T(STR_STEREO);
      while(fm[n]){ eb[n]=fm[n]; n++; } { int j=0; while(ste[j]&&n<22){eb[n++]=ste[j++];} } eb[n]=0;
      gfx_text_s(56, 87, eb, FS_FOOT, V3_MUT); }

    /* 大频率 + 单位。freq<0 = 还没读到 -> 不画 0.0 */
    if(freq > 0){
        /* ★2026-09-19 大数字 y=109, 3 倍字号 ⇒ 墨迹底(基线)在 y+62 一带(实测 118..171)。
         * "MHz" 原来画在 y+40, 墨迹底 144 —— 比数字基线**高 27px**, 浮在数字中间。
         * 排版上单位应当**坐在数字的基线上**。⇒ 用 gfx_text_cy 按大写字高摆,
         * 中心 = 数字基线 - 半个大写字高, 这样不管字号怎么改都跟着走。 */
        /* ★2026-09-19 单位坐在大数字的**基线**上, 不是浮在中间。
         * 原来手写 y+40 ⇒ 实测比数字基线高 27px。基线由字库度量算(gfx_cap_bottom),
         * 两边同一个 sc16 口径 ⇒ 以后改字号也不会再错位。 */
        int x = radio_draw_freq(56, 109, freq, FS_BIG, V3_INK);
        gfx_text_base(x + 14, gfx_cap_bottom(109, FS_BIG), "MHz", FS_BODY, V3_SEC);
    } else {
        gfx_text_s(56, 129, T(STR_READING), FS_TITLE, V3_MUT);
    }

    /* Optional seek buttons (controlled by RADIO_SEEK_WORKS) */
#if RADIO_SEEK_WORKS
    {   int i2;
        for(i2 = 0; i2 < 2; i2++){
            int cx = i2 ? SK_CX2 : SK_CX1;
            if(shell_press_on(RDP_SEEK0 + i2)) gfx_rrect(cx - SK_D/2, SK_CY - SK_D/2, SK_D, SK_D, SK_D/2, V3_PRESSED(V3_CARD));
            else                               gfx_rrect(cx - SK_D/2, SK_CY - SK_D/2, SK_D, SK_D, SK_D/2, V3_CARD);
            gfx_rrect_ring(cx - SK_D/2, SK_CY - SK_D/2, SK_D, SK_D, SK_D/2, V3_LINE, 255);
            gfx_icon(cx, SK_CY, i2 ? ICON_NEXT : ICON_PREV, V3_SEC);
        }
        gfx_text_s(SK_CX1 - gfx_text_w_s(T(STR_SEEK), FS_FOOT) - 18,
                   SK_CY - 8, T(STR_SEEK), FS_FOOT, V3_MUT);
    }
#endif

    /* 频段刻度尺(V3 风格: line 底 + mut 刻度 + 红指针/红预设点) */
    {
        int pos = freq > 0 ? (freq - FM_LO) * SCALE_W / (FM_HI - FM_LO) : -1;
        if(pos > SCALE_W) pos = SCALE_W;
        /* 按下反馈: 垫在整条尺(命中区 y±24)后面, 刻度/数字/指针都画在它上面 */
        if(shell_press_on(RDP_SCALE)) gfx_rrect(SCALE_X - 12, SCALE_Y - 26, SCALE_W + 24, 56, 12, V3_PRESSED(V3_CARD));
        gfx_pill(SCALE_X, SCALE_Y, SCALE_W, 3, V3_LINE);
        for(i=88000;i<=108000;i+=1000){
            int x = SCALE_X + (i-FM_LO)*SCALE_W/(FM_HI-FM_LO);
            int big=((i/1000)%5==0), hgt=big?12:6, k;
            for(k=0;k<hgt;k++) gfx_blend(x, SCALE_Y-4-k, 106,115,131, big?220:130);
            if(big){ char b[6]; int p=0, mh=i/1000;
                if(mh>=100) b[p++]=(char)('0'+(mh/100)%10);
                b[p++]=(char)('0'+(mh/10)%10); b[p++]=(char)('0'+mh%10); b[p]=0;
                gfx_text_s(x - gfx_text_w_s(b,FS_FOOT)/2, SCALE_Y+10, b, FS_FOOT, V3_MUT); }
        }
        /* 预设台标记(红点)。★2026-09-20 改读 **studio 自持表** ——
         * 原来红点读原厂表、下面的卡片读自持表, **同一屏两个预设来源**,
         * 长按存了台之后刻度尺上不会多出红点, 看着像存失败了。 */
        for(i=0;i<6;i++){ int k=plat_preset_get(i);
            if(k<=0) continue;
            gfx_circle(SCALE_X + (k-FM_LO)*SCALE_W/(FM_HI-FM_LO), SCALE_Y+1, 3, V3_RED); }
        /* 当前指针(红) */
        if(pos >= 0){ int x=SCALE_X+pos, k;
            for(k=-16;k<=8;k++) gfx_blend(x, SCALE_Y+k, 226,6,42, 255);
            for(k=-16;k<=8;k++) gfx_blend(x+1, SCALE_Y+k, 226,6,42, 150);
            gfx_circle(x, SCALE_Y-18, 5, V3_RED); }
    }

    /* 6 预设卡横排(V3 风格: card 底 + line 边; on=card2 + 红左条) */
    for(i=0;i<6;i++){
        int x=PC_X0+i*(PC_W+PC_GAP);
        int khz=plat_preset_get(i);           /* ★ studio 自持, 不读原厂那张表(见 pcm_sys.h) */
        int on=(khz>0 && khz==freq);
        int prs=shell_press_on(RDP_PRESET0 + i);   /* 按下反馈: 只提亮底色, 红条/描边照旧 */
        if(on){ if(prs) gfx_rrect(x, PC_Y, PC_W, PC_H, 14, V3_PRESSED(V3_CARD2));
                else    gfx_rrect(x, PC_Y, PC_W, PC_H, 14, V3_CARD2);
                gfx_rect(x, PC_Y+12, 3, PC_H-24, V3_RED); }
        else  { if(prs) gfx_rrect(x, PC_Y, PC_W, PC_H, 14, V3_PRESSED(V3_CARD));
                else    gfx_rrect(x, PC_Y, PC_W, PC_H, 14, V3_CARD);
                gfx_rrect_ring(x, PC_Y, PC_W, PC_H, 14, V3_LINE, 255); }
        { char n[4]; n[0]='P'; n[1]=(char)('0'+i+1); n[2]=0;
          gfx_text_s(x+16, PC_Y+10, n, FS_FOOT, V3_MUT); }
        /* ★2026-09-20 长按中: 画一道进度条, 让用户知道"再按一下就存了" ——
         * 没有反馈的长按和坏掉的按钮长得一模一样。 */
        if(g_hold_idx == i && g_hold_t0){
            unsigned el = plat_now_ms() - g_hold_t0;
            int w = (int)(el * (unsigned)(PC_W - 32) / HOLD_MS);
            if(w >= PC_W - 32){ w = PC_W - 32; g_hold_full = 1; }
            if(w > 0) gfx_rect(x + 16, PC_Y + PC_H - 10, w, 3, V3_RED);
        }
        if(0){   /* 自持表只存 FM(值域门在 plat_preset_set), 原厂 AM 槽那段不再适用 */
            char b[8]; int p2=0, v=khz;
            if(v>=1000) b[p2++]=(char)('0'+v/1000);
            b[p2++]=(char)('0'+(v/100)%10); b[p2++]=(char)('0'+(v/10)%10); b[p2++]=(char)('0'+v%10); b[p2]=0;
            /* AM 槽在 FM 页永远点不动(见 radio_event) ⇒ 画成明确的禁用态 */
            /* 和隔壁 FM 槽同字号 —— 并排放着一个 24px 一个 16px, 一眼就看出不对 */
            gfx_text_s(x+16, PC_Y+34, b, FS_TITLE, V3_MUT);
            gfx_text_s(x+16+gfx_text_w_s(b,FS_TITLE)+5, PC_Y+44, "AM", FS_FOOT, V3_MUT);
        }
        /* 🚨 2026-09-19 修回归: 我把 radio_draw_freq 的第 4 参数从 scale 改成 sc16 时
         *    漏了这个调用点。`1` 原来是 SC16(1)=16 -> 24px, 改完变成 sc16=1 -> **1px**,
         *    于是六个 FM 预设的频率**一个像素都画不出来**(gfx_text_w_s 返回 0)。
         *    编译通过、所有 lint 通过、只有屏幕上少了东西。恢复成原来的 24px 档。 */
        else if(khz>0) radio_draw_freq(x+16, PC_Y+34, khz, FS_TITLE, on?242:170, on?245:180, on?249:194);
        else           gfx_text_s(x+16, PC_Y+36, T(STR_EMPTY), FS_BODY, V3_MUT);
    }
}

static int radio_event(const PcmEvent *ev, const PcmState *st){
    /* Right rotary knob tunes in 100 kHz steps (delta coalesced by host). */
    if(ev->type==EV_ROTARY && ev->which==KNOB_TUNE){
        plat_command(CMD_TUNE_STEP, ev->arg);
        return 1;
    }
    /* ★2026-09-20 抬起才动作 */
    if(ev->type == EV_TOUCH_UP){
        int idx = g_hold_idx; unsigned t0 = g_hold_t0;
        radio_hold_reset();
        if(shell_touch_cancelled()) return idx >= 0;   /* 按下之后换了页 / 来电面板进出: 这一下作废, 不选台不存台 */
        if(idx >= 0 && t0){
            if(plat_now_ms() - t0 >= HOLD_MS){
                /* 长按 = 把**当前频率**存进这一格。freq<0 = 还没读到, 不存假值。 */
                if(st->freq_khz > 0) plat_preset_set(idx, st->freq_khz);
            } else if(plat_preset_get(idx) > 0){
                g_preset_sel = idx;
                plat_command(CMD_TUNE, plat_preset_get(idx));
            }
            return 1;
        }
        return 0;
    }
    if(ev->type == EV_TOUCH_DOWN){
        int i;
        /* ★2026-09-23 外壳改成"按下只点亮(试探), 抬起时在按下坐标上补交一次才执行"。
         *   预设卡本来就是"按下记时刻、抬起判短按/长按"(上面的 EV_TOUCH_UP 分支) ⇒
         *   试探那一下照旧开始按住计时; 补交的那一下对预设卡什么都不做(吃掉) —— 否则它会把按住计时清零,
         *   紧接着的抬起就永远判成短按, 长按存台再也存不进去。 */
        if(!shell_press_probe()){
            for(i=0;i<6;i++){ int x=PC_X0+i*(PC_W+PC_GAP);
                if(ev->x>=x && ev->x<x+PC_W && ev->y>=PC_Y && ev->y<PC_Y+PC_H) return 1; }
        }
        /* 新的按下 = 上一次触摸已经结束(抬起丢了也一样): 先作废旧的按住, 否则点别处之后再抬起,
         * 会拿很久以前的 t0 判成长按、把当前台存进那个旧槽。
         * (shell_press_probe()==2 是外壳抬起时的纯命中测试: 只点亮, 不碰按住计时。) */
        else if(shell_press_probe() == 1) radio_hold_reset();
        /* 搜台(先判, 它在预设卡之外的区域) */
#if RADIO_SEEK_WORKS
        {   int k2;
            for(k2 = 0; k2 < 2; k2++){
                int cx = k2 ? SK_CX2 : SK_CX1;
                if(ev->x >= cx - SK_D/2 && ev->x < cx + SK_D/2 &&
                   ev->y >= SK_CY - SK_D/2 && ev->y < SK_CY + SK_D/2){
                    PRESS_ACT(RDP_SEEK0 + k2);
                    plat_command(CMD_RADIO_SEEK, k2 ? 1 : -1);
                    return 1;
                }
            }
        }
#endif
        for(i=0;i<6;i++){
            int x=PC_X0+i*(PC_W+PC_GAP);
            if(ev->x>=x && ev->x<x+PC_W && ev->y>=PC_Y && ev->y<PC_Y+PC_H){
                /* ★2026-09-20 按下只记时刻, **动作留到抬起再判**(短按=调过去 / 长按=存当前台)。
                 * 按下就动作的话, 长按会先触发一次短按动作, 用户看到的是"存之前先跳了一下"。 */
                if(shell_press_probe() == 1){
                    g_hold_idx = i; g_hold_t0 = plat_now_ms(); g_hold_full = 0;
                    if(!g_hold_t0) g_hold_t0 = 1;
                }
                shell_press_mark(RDP_PRESET0 + i);   /* 按下就亮(动作仍在抬起时判短按/长按) */
                return 1;
            }
            if(0){
                /* ★2026-09-19 AM 槽 / 空槽: 吃掉这一下但**什么都不发**。
                 * 卡片已经画成禁用态(下面 radio_draw_freq 那几行), 修掉的是
                 * "看着能点、点了没反应"这种会骗人的控件。 */
                if(st->preset_freq[i]>0 && st->preset_band[i]==1){
                    g_preset_sel=i;
                    plat_command(CMD_TUNE, st->preset_freq[i]);
                }
                return 1;
            }
        }
        /* 点刻度尺 -> 调到那个频率 */
        if(ev->y>=SCALE_Y-24 && ev->y<=SCALE_Y+24 && ev->x>=SCALE_X && ev->x<=SCALE_X+SCALE_W){
            int f = FM_LO + (ev->x-SCALE_X)*(FM_HI-FM_LO)/SCALE_W;
            PRESS_ACT(RDP_SCALE);
            plat_command(CMD_TUNE, (f/100)*100);
            return 1;
        }
    }
    return 0;
}

/* 进页清掉按住态: 按住时被切走(SOURCE 键 / 来电换页)的话抬起送给了别的页, 这里的按住永远不会结束,
 * 下次回来会看到一条停着的进度条, 而且下一次抬起会被判成长按。 */
static void radio_enter(void){ radio_hold_reset(); }

/* 按住期间: 每 RADIO_HOLD_ANIM_MS 重画一次, 直到进度条画满过一次(g_hold_full)。
 * 用"画满过"而不是"时间过了 HOLD_MS"当停止条件: 台架一拍慢的时候, 按时间停可能停在差几像素的那一帧上。 */
static int radio_anim_ms(const PcmState *st){
    (void)st;
    return (g_hold_idx >= 0 && g_hold_t0 && !g_hold_full) ? RADIO_HOLD_ANIM_MS : 0;
}
/* 只重画按住的那张卡的进度条那一条(和 radio_render 里 gfx_rect(x+16, PC_Y+PC_H-10, w, 3) 同一组常量)。 */
static int radio_anim_rect(const PcmState *st, int *x0, int *y0, int *x1, int *y1){
    int x;
    (void)st;
    if(g_hold_idx < 0 || g_hold_idx > 5) return 0;
    x = PC_X0 + g_hold_idx*(PC_W+PC_GAP);
    *x0 = x + 16; *x1 = x + PC_W - 16;
    *y0 = PC_Y + PC_H - 10; *y1 = PC_Y + PC_H - 7;
    return 1;
}

static const PcmScene SCENE_RADIO = {
    "radio", STR_RADIO, radio_enter, 0, radio_render, radio_event,
    radio_anim_ms, radio_anim_rect
};

#endif /* SCENE_RADIO_C */
