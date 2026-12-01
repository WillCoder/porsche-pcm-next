/*
 * scene_btplay.c — 场景: 蓝牙播放(V3 设计, 无专辑封面 -> 左律动条)
 * 规格见 v3-studio-port-spec-2026-08-25 的 ②。
 * 纪律: 无封面(AVRCP拿不到) · 进度条不可拖 · 曲名拿不到走等待页(不许假渲染) ·
 *   传输键命中=绘制常量(CTL_XS) · 上/下曲走 CMD_NEXT/PREV(真机 mme_button 18) · 律动条随播放动/停。
 */
#ifndef SCENE_BTPLAY_C
#define SCENE_BTPLAY_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"
#include "v3_icons.h"


/* 左律动框 */
#define BTA_X 32
#define BTA_Y 84
#define BTA_W 300
#define BTA_H 300
/* 右信息左边界 */
#define PIX 372
/* 传输键: [372, 760] 五键均分, 播放键居中(index 2) */
#define CTL_CY 416
static const int CTL_XS[5] = { 396, 481, 566, 651, 736 };
#define CTL_HALF 42
/* ★2026-09-23 触摸按下反馈(shell_press.h; Will: 触摸必须有反馈, 改背景色即可)。
 * 传输键 i 的编号 = BTP_CTL0 + i。播放键是红色实心圆 ⇒ 按下压暗(V3_PRESSED_SOLID);
 * 其余四个是纯图标 ⇒ 按下时在后面垫一块和播放键同大(r=31)的圆底, 不压邻键(键距 85)。 */
#define BTP_CTL0 1
#define CTL_PAD_R 31
static void bt_ctl_pad(int i){
    if(i != 2 && shell_press_on(BTP_CTL0 + i)) gfx_circle(CTL_XS[i], CTL_CY, CTL_PAD_R, V3_PRESSED(V3_CARD));
}

static int bt_has_track(const PcmState *st){ return st->title[0] != 0; }
/* 右栏文字块的垂直可用区: 上=NOW PLAYING 下沿, 下=进度条(332)上方留 12 */
#define BT_INFO_TOP 128
#define BT_INFO_BOT 320
#define BT_LINE_H   44              /* 曲名行高 */
#define BT_DY_ART   56              /* 曲名末行 -> 艺人 */
#define BT_DY_ALB   88              /* 曲名末行 -> 专辑 */

/* 🔴 2026-09-19 **原来这里是一排随播放态跳动的"频谱条", 已删。**
 *
 * `pcm_caps.h` 的 `CAP_AUDIO_SPECTRUM = 0` 白纸黑字写着:
 *   「蓝牙音频**直接进 DSP**, SH4 主控只做控制面, 摸不到采样。
 *     任何"波形""频谱""律动"都是合成的。合成的装饰可以做, 但**不能画成像是真音频**
 *     (2026-08-14: 波形进度条因此被撤 —— 它形状上就在暗示'这是这首歌的音频')。」
 * 旧实现**两条都踩了**: 形状是频谱分析仪, 而且**只在 play_state==PLAYING 时才跳**
 * ⇒ 同一个已经做过的决定, 换个形状又做回来了。
 *
 * ⇒ 换成**由曲名派生**的生成图案(gfx_art_tile, 同一首歌恒定同一张)。
 *   它是装饰, 出处是**曲名**不是音频, 不存在"这是你的声音"那种暗示。
 *   顺带: AVRCP 1.3 里根本没有封面(CAP_ALBUM_ART=0), 这个位置永远不会有真封面。 */
static int bt_art_seed(const PcmState *st){
    int i, h = 5381;                     /* djb2: 同一首歌恒定同一张图 */
    for(i = 0; i < 96 && st->title[i]; i++) h = ((h << 5) + h) + (unsigned char)st->title[i];
    if(h < 0) h = -h;
    return h ? h : 1;
}
static void bt_art(const PcmState *st, unsigned t){
    (void)t;                             /* ⚠️ 故意不随时间变 —— 一动就又在暗示"它跟着音乐" */
    /* gain 是 /256 的增益: 100 ≈ 39%, 太暗几乎看不见。256 = 原样, 这里给 300 提一点。
     * 它是纯黑底上的唯一色块, 亮一点才撑得住版式左半边。 */
    gfx_art_tile(BTA_X+1, BTA_Y+1, BTA_W-2, BTA_H-2, bt_art_seed(st), 20, 300);
}

static void btplay_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    char sbtitle[64]; int n=0; const char *dev;
    gfx_target(fb);
    /* 标题: "Bluetooth · 设备名" */
    { const char *bt="BLUETOOTH"; while(bt[n]&&n<20){sbtitle[n]=bt[n];n++;}
      dev=st->device[0]?st->device:0;
      if(dev){ const char *sep=" \xC2\xB7 "; int q=0; while(sep[q]){sbtitle[n++]=sep[q++];}
        { int j=0; while(dev[j]&&n<60){sbtitle[n++]=dev[j++];} } } sbtitle[n]=0; }
    v3_chrome_b(st, sbtitle, FS_FOOT, 1);        /* ★2026-09-20 画出返回箭头 */

    /* 左律动框: 底 + 边 */
    gfx_rrect(BTA_X, BTA_Y, BTA_W, BTA_H, 20, 15,20,29);
    gfx_rrect_ring(BTA_X, BTA_Y, BTA_W, BTA_H, 20, V3_LINE, 255);

    if(!bt_has_track(st)){
        /* Waiting state: evaluate active UI source from st->source */
        const char *m = (st->source != SRC_BT) ? T(STR_BT_WRONG)
                      : (st->device[0] ? T(STR_BT_IDLE) : T(STR_BT_CONNECT));
        bt_art(st, t_ms);
        gfx_text_s(PIX, 200, T(STR_BT_TITLE), FS_TITLE, V3_INK);
        gfx_text_lim_s(PIX, 250, m, FS_BODY, SCR_W-40-PIX, V3_SEC);
        /* 等待页不画传输键, 但命中区照样收(btplay_event 不看曲名) ⇒ 按下了也要看得见: 五个都垫圆底 */
        { int i; for(i=0;i<5;i++)
            if(shell_press_on(BTP_CTL0 + i)) gfx_circle(CTL_XS[i], CTL_CY, CTL_PAD_R, V3_PRESSED(V3_CARD)); }
        return;
    }

    /* 生成图案(由曲名派生, **不是音频**) */
    bt_art(st, t_ms);
    /* 律动框脚注 */
    /* Transport codec badge */
    gfx_text_s(BTA_X+30, BTA_Y+BTA_H-44, "A2DP \xC2\xB7 SBC", FS_FOOT, V3_SEC);
    /* ★2026-09-19 播放态小标记: **画出来**, 不用字形。
     * 原来用 U+25B6(▶) —— **字库里没有这个字形**, 绘字函数画了占位方框,
     * 屏幕上就是右下角那个莫名其妙的红色小方块, 摆了很久没人发现
     * (缺字形现在会在日志里报一次, 见 gfx.c)。 */
    /* 播放态小标记: 和传输键走同一套图标(离线画好的图片), 不再手搓几何。 */
    gfx_icon(BTA_X+BTA_W-34, BTA_Y+BTA_H-39,
             st->play_state==PLAY_PLAYING ? ICON_PAUSE_S : ICON_PLAY_S, V3_RED);

    /* 右信息 */
    gfx_circle(PIX+3, 110, 3, V3_RED);
    gfx_text_s(PIX+12, 104, "NOW PLAYING", FS_FOOT, V3_MUT);
    /* ★2026-09-19 曲名从 FS_NUM 降到 FS_TITLE。
     * 40px 下这一栏(约 395px)只放得下 9 个汉字, "我爱他 (我爱他轰轰烈烈最疯狂)" 一上来就被截,
     * 而**曲名是这一页的主体内容**, 截掉的信息比大字号换来的气势值钱。
     * 30px 在 800×480、约 70cm 观看距离下依然很清楚(比正文 15px 大一倍)。 */
    /* 曲名最多两行。右栏中间本来空着近 100px, 与其留白不如把第二行放进去。
     * ★2026-09-19 【整块垂直居中】而不是顶对齐。
     *   顶对齐时: 一行曲名下面空 ~85px, 两行只空 ~40px —— 同一个页面两种留白,
     *   换首歌就变一次版, 看上去像没排过。居中后一行/两行、有/无艺人四种组合呼吸一致。
     * 🚨 行数必须用 gfx_text_wrap2_n 量, 不能在这里再写一遍宽度判断 ——
     *   两处规则一旦分岔, 版面会按 1 行算高度、按 2 行画。 */
    {   char al[96]; int m = 0; const char *a = st->album, *g = st->genre;
        int max_w = SCR_W-40-PIX, ln, h, y0, ylast;
        /* 专辑 · 流派: 先拼好, 因为块高要把它算进去 */
        if(a[0]){ int j=0; while(a[j]&&m<60){al[m++]=a[j++];} }
        if(a[0]&&g[0]){ al[m++]=' ';al[m++]=(char)0xC2;al[m++]=(char)0xB7;al[m++]=' '; }
        if(g[0]){ int j=0; while(g[j]&&m<94){al[m++]=g[j++];} } al[m]=0;

        ln = gfx_text_wrap2_n(st->title, FS_TITLE, max_w);
        h  = (ln-1)*BT_LINE_H + 34;                        /* 只有曲名 */
        if(st->artist[0]) h = (ln-1)*BT_LINE_H + BT_DY_ART + 24;
        if(al[0])         h = (ln-1)*BT_LINE_H + BT_DY_ALB + 18;
        y0 = BT_INFO_TOP + (BT_INFO_BOT - BT_INFO_TOP - h)/2;
        if(y0 < BT_INFO_TOP) y0 = BT_INFO_TOP;             /* 放不下就顶对齐, 不往上爬去压 NOW PLAYING */

        gfx_text_wrap2_s(PIX, y0, st->title, FS_TITLE, max_w, BT_LINE_H, V3_INK);
        ylast = y0 + (ln-1)*BT_LINE_H;
        if(st->artist[0]) gfx_text_lim_s(PIX, ylast+BT_DY_ART, st->artist, FS_BODY, max_w, V3_SEC);
        if(al[0])         gfx_text_lim_s(PIX, ylast+BT_DY_ALB, al,        FS_BODY, max_w, V3_MUT);
    }

    /* 进度条 372..760 top 332 */
    { int px=PIX, pw=SCR_W-40-PIX, py=332;
      int pos=st->pos_ms/1000, dur=st->dur_ms/1000;
      int fw = (dur>0) ? pos*pw/dur : 0; if(fw<0)fw=0; if(fw>pw)fw=pw;
      gfx_rect(px, py, pw, 5, 26,34,48);
      if(dur>0) gfx_rect(px, py, fw, 5, V3_RED);
      gfx_circle(px+fw, py+2, 6, 255,255,255);
      /* 时间(mono) */
      { char a[8],b[8]; int j;
        #define MMSS(buf,s) do{ int _s=(s)<0?0:(s); int mm=_s/60,ss=_s%60; int _n=0; \
          if(mm>=10)buf[_n++]=(char)('0'+mm/10); buf[_n++]=(char)('0'+mm%10); buf[_n++]=':'; \
          buf[_n++]=(char)('0'+ss/10); buf[_n++]=(char)('0'+ss%10); buf[_n]=0; }while(0)
        MMSS(a,pos); MMSS(b,dur); (void)j;
        gfx_text_s(px, py+16, a, FS_FOOT, V3_MUT);
        gfx_text_s(px+pw-gfx_text_w_s(b,FS_FOOT), py+16, b, FS_FOOT, V3_MUT);
        #undef MMSS
      }
    }

    /* 传输键: shuffle prev [play] next repeat —— 全用实心图标, 干净利落 */
    /* 🔴 2026-09-19 **访问器返回 0 = 没有这个值, 不是"关"。**
     *   原来写 `int sh=0; pcm_shuffle(st,&sh);` —— 返回 0 时 sh 留 0, 下面 `on=(sh>0)` 判成"关",
     *   于是一台**不报随机状态**的手机, 屏幕上会画出一个明确的"随机=关"图标。
     *   那正是 pcm_sys.h 里造这组访问器要防的事(它的注释白纸黑字写着"你**必须**处理这个分支")。
     *   ⇒ 拿不到就**整个图标不画**。少一个图标比画一个错的强。 */
    { int i, sh=0, rp=0;
      int has_sh = pcm_shuffle(st,&sh), has_rp = pcm_repeat(st,&rp);
      for(i=0;i<5;i++){
        int cx=CTL_XS[i], cy=CTL_CY;
        if(i==2){ /* 播放/暂停: 62 红圆 + 白图标 */
            if(shell_press_on(BTP_CTL0 + 2)) gfx_circle(cx, cy, 31, V3_PRESSED_SOLID(V3_RED));
            else                             gfx_circle(cx, cy, 31, V3_RED);
            gfx_icon(cx, cy, st->play_state==PLAY_PLAYING ? ICON_PAUSE : ICON_PLAY, 255,255,255);
        } else {
            int on, cp;
            bt_ctl_pad(i);                       /* 按下垫底(只在按下态时画; 随机/重复不知道 / 在途时根本不会被点亮, 见 btplay_event) */
            if((i==0 && !has_sh) || (i==4 && !has_rp)) continue;   /* 拿不到 -> 不画 */
            on = (i==0&&sh>0) || (i==4&&rp>0);
            cp = (i==0) ? ICON_SHUFFLE : (i==1) ? ICON_PREV : (i==3) ? ICON_NEXT : ICON_REPEAT;
            /* ★2026-09-24 单曲循环(重复 = 1)= Material repeat_one(循环框里一个 1), 和列表循环(2)区分 —— 和手机上一样。
             *   字库比程序旧(没有这个图标)时退回 v2.86 的画法: 循环图标 + 右边一个红 "1", 不让图标凭空消失。 */
            { int one = (i == 4 && rp == 1), one_icon = one && gfx_icon_glyph(ICON_REPEAT_ONE);
              if(one_icon) cp = ICON_REPEAT_ONE;
              /* 开=红; 关=中性浅灰(比旧的深灰亮, 图标才看得清) */
              if(on) gfx_icon(cx, cy, cp, V3_RED);
              else   gfx_icon(cx, cy, cp, 196,204,216);
              if(one && !one_icon) gfx_text_cy(cx + gfx_icon_w(cp)/2 + 3, cy + 6, "1", FS_FOOT, V3_RED); }
        }
      }
    }
}

/* 命中: 传输键 5 个 */
static int ctl_hit(int x,int y){
    int i;
    if(y<CTL_CY-CTL_HALF || y>=CTL_CY+CTL_HALF) return -1;
    for(i=0;i<5;i++) if(x>=CTL_XS[i]-CTL_HALF && x<CTL_XS[i]+CTL_HALF) return i;
    return -1;
}

static int btplay_event(const PcmEvent *ev, const PcmState *st){
    /* ⛔ v2.99 删掉了本页自己处理硬键 ◀◀ ▶▶ ⏯: 页面先吃掉这三个键, 就绕过了外壳(pcm_shell.c 媒体键全局处理)
     *   的"音源不是蓝牙不发 / 有通话不发"两道闸 —— 09-26 验收脚本 F-1 实测: 响铃时在本页按 ▶▶ 照样发 NEXT,
     *   手机那首被暂停的歌会被切走。外壳那份行为相同(NEXT / PREV / 按播放态切 PLAY-PAUSE), 所以这里一律不接,
     *   交给外壳。回归门: 导航 media-keys 用真的本页(dev/tests/studio_navigation_harness.c)。
     *   屏上的传输键(触摸)仍在下面自己处理 —— 那是用户明确点的播放控件。 */
    if(ev->type==EV_TOUCH_DOWN){
        int k=ctl_hit(ev->x,ev->y);
        if(k<0) return 0;
        /* ★2026-09-24 随机/重复的状态不知道(图标也没画): 不亮、不执行 —— 原来会把"不知道"当成"关", 一点就发"开" */
        { int v; if((k == 0 && !pcm_shuffle(st,&v)) || (k == 4 && !pcm_repeat(st,&v))) return 1;
          /* 有随机/重复的请求在排队或在途: 这一下平台层会拒, 所以也不点亮(v2.85: 先判能不能执行再点亮) */
          if((k == 0 || k == 4) && st->u_avs_busy) return 1; }
        PRESS_ACT(BTP_CTL0 + k);                 /* 按下只亮, 抬起才执行(外壳在抬起时补交) */
        switch(k){
            case 0: { int v; plat_command(CMD_SET_SHUFFLE,(pcm_shuffle(st,&v)&&v>0)?0:1); } return 1;
            case 1: plat_command(CMD_PREV,0); return 1;
            case 2: plat_command(st->play_state==PLAY_PLAYING?CMD_PAUSE:CMD_PLAY,0); return 1;
            case 3: plat_command(CMD_NEXT,0); return 1;
            /* 重复: 开着(单曲 / 全部 / 分组)⇒ 关; 关着 ⇒ 1 = **单曲循环**(原厂 REPEAT_FILE; 写 2 就成了列表循环) */
            case 4: { int v; plat_command(CMD_SET_REPEAT,(pcm_repeat(st,&v)&&v>0)?0:1); } return 1;
        }
    }
    return 0;
}

static void btplay_enter(void){
    int i;
    for(i=0;i<5;i++) if(ctl_hit(CTL_XS[i], CTL_CY)!=i)
        { plat_log("‼️ [蓝牙页V3] 自检失败: 传输键绘制/命中区不一致\n"); break; }
}

/* 🔴 2026-09-24: 这里原来有 bt_anim_ms(播放时每 50ms 要一次重画)+ bt_anim_rect(音柱那一块)。
 *   09-18 音柱删了, 这两个钩子没一起删 —— 播放中每 50ms 把封面那块重画一遍, 而封面图案每画一次
 *   在台架上 ≈100ms(见 gfx.c gfx_art_tile 的缓存注释): studio 吃掉约 85% CPU, 串口 9 级命令轮不到,
 *   09-24 台架上被别的负载一压就撞了 5 秒看门狗。页面上已经没有按帧动的东西了 ⇒ 不要动画。
 *   进度条 / 时间照旧靠外壳"播放位置秒变 ⇒ 整页重画"(pcm_shell.c 2a), 一秒一次。 */

static const PcmScene SCENE_BTPLAY = {
    "btplay", STR_BT_TITLE, btplay_enter, 0, btplay_render, btplay_event,
    0, 0,
    0,          /* banner_who */
    1           /* shows_pos: 进度条 + 时间, 播放位置秒变就要整页重画 */
};

#endif /* SCENE_BTPLAY_C */
