/*
 * scene_source.c — 场景: 音源切换页(V3 设计, 保时捷 MIB3 科技风, 纯黑底)。两页: 第 1 页音源, 第 2 页 电话/通讯录/设置。
 *
 * V3 规格见记忆 v3-studio-port-spec-2026-08-25 的 ①。三卡统一网格:
 *   图标(左上) / 名字 / 类型 / 底部脚注(k+v, 上分隔线) + 选中卡红左边 + "正在播放"角标。
 *
 * 保留全部结构性纪律(和旧版一致, 别丢):
 *   - 命中区与绘制**共用同一组常量**(CARD_X/Y/W/H) —— 版式一改两边一起动
 *   - 表里存**文案 id 不是字符串**(T() 每帧现查 -> 换语言当场生效)
 *   - **不做焦点框/选中态**, 高亮唯一理由 = "这个源正在用"
 *   - 点卡 = 真切源(CMD_SET_SOURCE), **必须看返回值**, 失败弹提示
 *   - **不许假渲染**: 脚注拿不到的值(曲名/频率)就退化显示, 不编占位
 *   - 开机自检: 绘制中心必须落进自己的命中区
 */
#ifndef SCENE_SOURCE_C
#define SCENE_SOURCE_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"
#include "v3_icons.h"

/* px -> gfx_text_s 的 1/16 定点缩放(基准字 24px) */

/* 三卡: V3 精确坐标。
 * ★2026-09-23 两页(Will 09-22: "3 张卡片不够, 做成可翻页的, 电阻屏不适合滑动, 右旋钮可以滑到隔壁页";
 *   09-23: "把电话, 通讯录, 设置, 都作为卡片放第二页"; "下方布置几个类似 Android 那种点, 提示有几页, 点也可以触摸")。
 *   卡片编号 0..NCARD-1 连续: 0..2 = 音源(SRC_CARDS), 3..5 = 入口(NAV_CARDS); 编号 / PG_N = 所在页。
 *   翻页: 右旋钮逐张移焦点, 走过一页的最后一张自然翻到下一页; 触摸点底部的页点(电阻屏不做滑动)。
 *   SOURCE 键 = 回第 1 页; 从电话页 / 设置页按返回回来 = 还停在第 2 页(g_page 跨进出页保留)。 */
#define SC_N     3                  /* 音源卡张数(第 1 页) */
#define PG_N     3                  /* 每页几张 */
#define NPAGE    2
#define NCARD    (PG_N*NPAGE)
#define CARD_W   236
#define CARD_H   336                /* ★2026-09-23 344 -> 336: 给页点让出真机够得着的位置(见下面页点那段) */
#define CARD_GAP 16
#define CARD_X0  28
#define CARD_Y   80
#define CARD_X(i) (CARD_X0 + ((i) % PG_N)*(CARD_W+CARD_GAP))   /* 按页内位置排, 两页共用一组格子 */
/* 页点: 卡片下沿以下。
 * 🚨 真机触摸只到 y≈441(plat_pcm.c read_touch 的实机标定: 右下 ≈ (785,441); 电话页规格也因此把命中区都限在 y≤440)。
 *   第一版把点画在 452、命中区紧贴卡片下沿 424 —— 真机上点不着点, 稍偏一点就落到中间那张卡(第 1 页 = 收音机, 会切源)。
 *   ⇒ 卡片缩 8px(下沿 416), 点画在 438(够得着), 命中区从 424 起: 和卡片之间留 8px 死区(同电话页规格 HIT_GAP)。
 *   (中间试过卡片 320 / 点 422: Will "dot 下面的 padding 太多, 减少一点, 这个地方按的时候也不多" ⇒ 点往下挪到 438。)
 *   命中区宽 = 以点为中心 SDOT_HIT, 两点之间按中线分 —— 电阻屏点不准, 目标要大。 */
#define SDOT_CY    438
#define SDOT_R     4
#define SDOT_GAP   24                /* 相邻两点圆心距 */
#define SDOT_HIT   80                /* 最外侧点向外伸出的命中宽度 ×2; 相邻两点之间按中线分 ⇒ 两页时每点约 52px 宽 */
#define SDOT_Y0    (CARD_Y + CARD_H + 8)
#define SDOT_X(k)  (SCR_W/2 + (2*(k) - (NPAGE-1)) * SDOT_GAP / 2)
static int g_page = 0;

typedef struct {
    int label;     /* STR_* 名字 */
    int icon;      /* 0=蓝牙 1=收音机 2=AUX */
    int src;       /* SRC_* -> CMD_SET_SOURCE */
    /* Legacy routing/takeover constants remain in pcm_sys.h for compatibility; new code should not rely on them. */
    int subkey;    /* STR_* 类型副标题 */
    int footk;     /* STR_* 脚注键 */
} SrcCard;

static const SrcCard SRC_CARDS[SC_N] = {
    { STR_BLUETOOTH, 0, SRC_BT,  STR_HINT_BT,  STR_TRACK    },
    { STR_RADIO,     1, SRC_FM,  STR_RADIO,    STR_CUR_FREQ },
    { STR_AUX,       2, SRC_AUX, STR_AUX_SUB,  STR_STATUS   },
};
/* 第 2 页: 入口卡。点了只换页, **不切源**。副标题是功能说明(静态), 不画拿不到的实时数据。 */
typedef struct {
    int label;          /* STR_* 名字 */
    int icon;           /* ICON_* 34px */
    int sub;            /* STR_* 副标题 */
    const char *scene;  /* 去哪一页 */
    int intent;         /* INTENT_*: 进页后落在哪(0 = 那一页自己的默认) */
} NavCard;
static const NavCard NAV_CARDS[NCARD - SC_N] = {
    { STR_PHONE_TITLE,     ICON_HANDSET_L,    STR_SRC_PHONE_SUB, "phone",    INTENT_NONE           },
    { STR_PH_TAB_CONTACTS, ICON_SRC_CONTACTS, STR_SRC_CON_SUB,   "phone",    INTENT_PHONE_CONTACTS },
    { STR_SETTINGS,        ICON_SRC_SETTINGS, STR_SRC_SET_SUB,   "settings", INTENT_NONE           },
};

/* ★★2026-09-18 右旋钮选卡片(Will: "旋转切换卡片焦点(不是真切), 按压确认")。
 *
 * 焦点是**盲操作**的东西 —— 开车的人不能低头找手指点哪儿, 但转旋钮数格子可以。
 * 所以焦点的规矩是:
 *   · 初值 -1 = **不画焦点框**。纯触摸用的人永远看不见它, 界面保持干净。
 *   · 一转旋钮才出现, 起点取"当前正在用的那个源", 而不是傻傻的 0 ——
 *     用户的心理起点就是他现在在听的东西。
 *   · **转动不切源**, 只挪框; 按下右旋钮(RDDS_PUSH -> K_OK)才真切。
 *     这条是 Will 明确要的, 也是对的: 转过头会经过 AUX, 真切的话每经过一格就掐一次声音。
 *   · 进页面就清成 -1(source_enter), 免得上次留下的框误导人。
 *   · 不回绕。到头就停 —— 回绕在盲操作里会让人转过头而不自知。 */


/* ---- 图标(矢量距离场, 免字库), 画在卡内左上 (cx,cy) 中心 ---- */
/* 音源卡图标。🖼️ 2026-09-20 手搓的三张(蓝牙符文/收音机/AUX 插头)全换成烤好的图片 ——
 * 原来是 gfx_shape 折线 + 一堆 gfx_blend 循环堆出来的, 几何全写在调用点上。
 * 现在只剩一张码位查找表。改图标去 tools/bake_icons.py。 */
static void src_icon(int cx, int cy, int kind, int r, int g, int b){
    static const int CP[3] = { ICON_SRC_BT, ICON_SRC_RADIO, ICON_SRC_AUX };
    if(kind < 0 || kind > 2) return;
    gfx_icon(cx, cy, CP[kind], r,g,b);
}

/* 脚注的值(不许假渲染): 拿不到就给退化文案, 不编 */
static void src_footval(char *out, int cap, int i, const PcmState *st){
    out[0]=0;
    if(i==0){                                  /* 蓝牙: 曲名·歌手 */
        if(st->source==SRC_BT && st->title[0]){
            int n=0; const char *t=st->title;
            while(t[n] && n<cap-1){ out[n]=t[n]; n++; } out[n]=0;
        } else { const char *d=st->device[0]?st->device:"—"; int n=0;
            while(d[n] && n<cap-1){ out[n]=d[n]; n++; } out[n]=0; }
    } else if(i==1){                           /* 收音机: 频率 */
        if(st->freq_khz>0){ int khz=st->freq_khz; int mhz=khz/1000, dec=(khz%1000)/100;
            /* "91.5 MHz" */
            int n=0; char tmp[16]; int m=mhz,ci=0,j;
            if(m==0) tmp[ci++]='0'; else { char rev[8]; int rc=0; while(m){rev[rc++]=(char)('0'+m%10);m/=10;} for(j=rc-1;j>=0;j--) tmp[ci++]=rev[j]; }
            tmp[ci++]='.'; tmp[ci++]=(char)('0'+dec); tmp[ci++]=' '; tmp[ci++]='M'; tmp[ci++]='H'; tmp[ci++]='z'; tmp[ci]=0;
            while(tmp[n] && n<cap-1){ out[n]=tmp[n]; n++; } out[n]=0;
        } else { out[0]='-'; out[1]=0; }
    } else {                                   /* AUX */
        /* 🔴 2026-09-19 原来这里恒写"已连接" —— 硬编码字面量, 我们**观测不到 AUX 插没插**。
         *   诚实的做法是什么都不写(脚注键"状态"也跟着不画, 见调用处)。 */
        out[0] = 0;
    }
}

/* ⚙️ 设置入口 ★2026-09-23 Will: "设置按钮从 source 可以拿掉了, 通过按 OPTION 拉起" ⇒ 标题右边的齿轮删了,
 *   设置页只从硬键进: OPTION / SETUP(停在上次的分类), SOUND / INFO / CAR(直达 声音 / 状态 / 车辆)。
 *   见 pcm_navigation.h pcm_key_scene + pcm_shell.c shell_global_key + scene_settings.c settings_key_cat。 */
#define ACCENT_W 4          /* 正在播放卡左侧红条宽度 */
/* Focus glow parameters shared with shell_draw.c v3_focus_glow(). */
/* 右旋钮焦点。-1 = 没有(进页面、或刚摸过屏)。
 * 🔑 Will 2026-09-22: **旋钮选中要保留**, 要改的是它长什么样。
 *   (记忆 no-focus-ring-touch-only-2026-08-14 那条"不做旋钮选中"已被本次对话作废。) */
static int g_focus = -1;
/* ★2026-09-24 Will: "右旋钮拧动在卡片的 focus, 没有操作的话, 3 秒让 focus 消失吧"。
 *   "操作" = 右旋钮转动 / 按下(音量旋钮和别的硬键不碰焦点, 不算)。从最后一次算起 3 秒没动就收掉光晕。
 *   收掉时**记住停在哪张**: 3 秒很短(看一眼路就过去了), 再转一格应该在原处重新亮出来,
 *   而不是被拽回"正在播放"那张 —— 那样用户会以为自己转过头了。
 *   摸屏 / 进页面 / SOURCE 键 = 换了一套心智, 连位置一起忘掉。
 *   到点由外壳每拍调的 source_anim_ms 判(它返回 1 = 这一拍重画一次把光晕擦掉)。 */
#define FOCUS_IDLE_MS 3000u
static unsigned g_focus_t = 0;       /* 最后一次右旋钮操作的时刻 */
static int g_focus_mem = -1;         /* 超时收起时停在哪张; -1 = 没有 */
static void src_focus_set(int f){ g_focus = f; g_focus_t = plat_now_ms(); g_focus_mem = -1; }
static void src_focus_clear(void){ g_focus = -1; g_focus_mem = -1; }
static int src_focus_start(const PcmState *st){
    int i;
    for(i=0;i<SC_N;i++) if(SRC_CARDS[i].src==st->source) return i;   /* 从正在用的那张起 */
    return 0;
}
/* ★2026-09-23 触摸按下反馈编号(shell_press.h; Will: 触摸必须有反馈, 改背景色即可)。
 * 卡片 i 的编号 = SRCP_CARD0 + i(i = 0..NCARD-1); 页点 k = SRCP_DOT0 + k(垫一块圆角底)。 */
enum { SRCP_CARD0 = 2, SRCP_DOT0 = 2 + NCARD };

/* 第 2 页的入口卡: 和音源卡同一套卡片版式(图标 / 名字 / 副标题), 没有"正在播放", 没有脚注。 */
static void nav_card_draw(int j, int x, int y, int foc, int pressed){
    if(foc) v3_focus_glow(x, y, CARD_W, CARD_H, 18);
    if(pressed) gfx_rrect(x, y, CARD_W, CARD_H, 18, V3_PRESSED(V3_CARD));
    else        gfx_rrect(x, y, CARD_W, CARD_H, 18, V3_CARD);
    gfx_rrect_ring(x, y, CARD_W, CARD_H, 18, V3_LINE, 255);
    gfx_icon(x+48, y+48, NAV_CARDS[j].icon, V3_INK);
    gfx_text_s(x+26, y+84, T(NAV_CARDS[j].label), FS_TITLE, V3_INK);
    gfx_text_lim_s(x+26, y+126, T(NAV_CARDS[j].sub), FS_BODY, CARD_W-50, V3_SEC);
}
/* 页点(Android 式): 当前页白, 其余灰; 按下的那个点垫一块圆角底。 */
static void src_dots(void){
    int k;
    for(k = 0; k < NPAGE; k++){
        int x = SDOT_X(k);
        if(shell_press_on(SRCP_DOT0 + k)) gfx_rrect(x - 16, SDOT_CY - 14, 32, 28, 10, V3_PRESSED(V3_CARD));
        if(k == g_page) gfx_circle(x, SDOT_CY, SDOT_R, V3_INK);
        else            gfx_circle(x, SDOT_CY, SDOT_R, V3_MUT);
    }
}
/* 页点命中: 返回页号, 没点中 -1。相邻两点之间按中线分, 两端各伸出 SDOT_HIT/2。 */
static int src_dot_hit(int x, int y){
    int k;
    if(y < SDOT_Y0 || y >= SCR_H) return -1;
    for(k = 0; k < NPAGE; k++){
        int l = (k == 0)         ? SDOT_X(k) - SDOT_HIT/2 : (SDOT_X(k-1) + SDOT_X(k)) / 2;
        int r = (k == NPAGE - 1) ? SDOT_X(k) + SDOT_HIT/2 : (SDOT_X(k) + SDOT_X(k+1)) / 2;
        if(x >= l && x < r) return k;
    }
    return -1;
}

static void source_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    int i; (void)t_ms;
    gfx_target(fb);
    /* V3: 纯黑底 */
    gfx_rect(0,0,SCR_W,SCR_H, V3_BG);

    /* 四角 HUD 角标 */
    { int L=V3_HUD_LEN, ins=V3_HUD_INSET, tp=V3_HUD_TOP, bt=SCR_H-V3_HUD_BOT;
      int j;
      for(j=0;j<L;j++){ gfx_px(ins+j,tp,V3_HUD); gfx_px(ins,tp+j,V3_HUD);
                        gfx_px(SCR_W-ins-j,tp,V3_HUD); gfx_px(SCR_W-ins,tp+j,V3_HUD);
                        gfx_px(ins+j,bt,V3_HUD); gfx_px(ins,bt-j,V3_HUD);
                        gfx_px(SCR_W-ins-j,bt,V3_HUD); gfx_px(SCR_W-ins,bt-j,V3_HUD); } }
    /* 红 rail(标题下划线) */
    gfx_rect(V3_RAIL_X, V3_RAIL_Y, V3_RAIL_W, V3_RAIL_H, V3_RED);
    /* 状态栏右侧(音量+时钟)复用共享绘制; 左标题自己画(V3 大标题) */
    shell_statusbar(st, SCR_W-30, V3_SEC);   /* V3: 右组贴右边(right 30) */
    /* ★2026-09-19 标题/版本**全部落在共享中心线 V3_TOP_CY**, 按大写字高居中。
     * 之前是手调 y 常量(标题 16 / 齿轮 25 / 版本 20), 中文下碰巧齐, **英文下齿轮比标题高 4.5px**
     * —— 因为拉丁字母和汉字的垂直度量不一样, 同一个 y 画出来的墨迹位置就不同。
     * ⇒ 手调常量在多语言下必错, 只能按字高算。 */
    gfx_text_cy(V3_TOP_X, V3_TOP_CY, T(STR_SOURCE), FS_BODY, V3_INK);   /* 版本号由外壳画在右下角 */

    src_dots();
    for(i = g_page*PG_N; i < g_page*PG_N + PG_N; i++){
        int x=CARD_X(i), y=CARD_Y;
        int active;
        char fv[80];
        if(i >= SC_N){ nav_card_draw(i - SC_N, x, y, i == g_focus, shell_press_on(SRCP_CARD0 + i)); continue; }
        active=(SRC_CARDS[i].src==st->source);

        /* 卡片: 选中=card2 底 + 红左边; 否则 card 底 + line 描边 */
        /* ★2026-09-22 选中卡: 卡底 + 左侧红条。
         * 红条是**直的**(右边缘钉在 x+ACCENT_W), 只有左边缘被卡片圆角裁掉 ——
         * 所以它上下几乎跑满整卡, 到圆角处自然收窄消失, 和卡片边缘严丝合缝。
         * ⛔ 旧写法 `gfx_rect(x,y+18,4,CARD_H-36)`: 为躲圆角上下各内缩 18px, 出来是一段
         *   两头齐平、离卡片边还差一截的悬空直线。
         * ⛔ 也别用"两个圆角矩形错开"那招: 那会把整条线**跟着圆角平移**, 线是弯的, 很丑。 */
        {
            int foc = (i == g_focus);
            /* ⛔ 这里不能写 `active ? V3_CARD2 : V3_CARD` —— 颜色宏展开成 `r,g,b`
             *   三个逗号参数, 三元会静默画错色。build.sh 有 lint 拦这个(2026-09-22 拦到我一次)。 */
            /* 焦点(右旋钮停在这张) = **卡片外圈一层冷白光晕**(Will 2026-09-22 拍板)。
             *
             * 走到这一版的两次弯路, 都留着当反面教材:
             *   ⛔ v1: 卡**外面** 4px 套一圈白环(还叠两层) —— 最右那张的外环被屏幕边缘切掉,
             *          还和四角 HUD 角标打架, 看着就是个调试矩形。
             *   ⛔ v2: 改成把卡片**自己那圈描边点亮加粗** —— 切不掉了, 但它**还是个框**。
             *          Will: "太丑了"。矫枉过正: 我只解决了"被切掉", 没解决"它是个框"。
             *
             * ✅ v3: 光晕。同心圆角环, alpha 随距离二次衰减 —— 和 overlay 的投影**同一套做法**
             *        (shell_draw.c 那 10 圈), 所以不引入新东西, 也不需要高斯模糊。
             *        卡片尺寸固定 ⇒ 这是纯粹的画环, 成本有上限; 而且焦点只在旋钮转动时变,
             *        不是每帧都画。
             *
             * 🔑 **为什么是冷白不是红**: 红已经被"正在播放"占了(左红条 + 右上红点)。
             *    焦点再用红, 一张红着的卡就分不清是"在播"还是"旋钮停这儿" —— 车里扫一眼更分不清。
             *    冷白(V3_FOCUS)和红各管一件事。
             *
             * ⚠️ 光晕画在**卡片填充之前** —— 它是卡"底下透出来"的光, 不是描在卡上的边。
             *    顺序反了就又变成一圈框了。 */
            /* (1 - k/N)^2 衰减: 贴着卡边最亮, 往外很快化开。线性衰减试过, 外缘会留一圈能看出边界的"雾墙"。
             * ★2026-09-23 抽进 shell_draw.c(电话页共用); 改前改后五页截图逐像素对拍 0 差异。 */
            if(foc) v3_focus_glow(x, y, CARD_W, CARD_H, 18);
            /* ★Will 2026-09-22: **卡片本身不改颜色**, 焦点只靠外圈光晕。
             * ⇒ 底色仍是两档(正在播放 / 普通), 和没有焦点时一模一样;
             *   光晕因此要**自己扛全部信号**, 参数比"光晕+提亮"那版更亮更宽一点。 */
            /* 按下反馈(shell_press.h): 只把底色提亮一档, 描边/红条/光晕照旧 */
            if(shell_press_on(SRCP_CARD0 + i)){
                if(active) gfx_rrect(x,y,CARD_W,CARD_H,18, V3_PRESSED(V3_CARD2));
                else       gfx_rrect(x,y,CARD_W,CARD_H,18, V3_PRESSED(V3_CARD));
            }
            else if(active) gfx_rrect(x,y,CARD_W,CARD_H,18, V3_CARD2);
            else            gfx_rrect(x,y,CARD_W,CARD_H,18, V3_CARD);
            if(!active) gfx_rrect_ring(x, y, CARD_W, CARD_H, 18, V3_LINE, 255);
            /* 红条**最后画** —— 焦点环和它都贴在卡片左边线上, 谁后画谁在上。
             * "正在播放"比"光标停在这儿"是更强的信号, 所以让红压白, 不是白压红。
             * (顺序反了的现象很细: 红条最外面一两像素被描边吃掉, 看着像红条变窄了。) */
            if(active) gfx_rrect_lstrip(x,y,CARD_W,CARD_H,18,ACCENT_W, V3_RED);
        }

        /* 图标(左上 26,28 区, 中心约 +48,+48) */
        src_icon(x+48, y+48, SRC_CARDS[i].icon,
                 active?226:242, active?6:245, active?42:249);

        /* "正在播放"角标(仅选中): 红点 + 文字, 右上 */
        if(active){
            int tw=gfx_text_w_s(T(STR_NOW_PLAYING),FS_FOOT);
            gfx_circle(x+CARD_W-tw-24, y+32, 3, V3_RED);
            gfx_text_s(x+CARD_W-tw-16, y+26, T(STR_NOW_PLAYING), FS_FOOT, V3_RED);
        }
        /* 名字 26px */
        gfx_text_s(x+26, y+84, T(SRC_CARDS[i].label), FS_TITLE, V3_INK);
        /* 类型副标题 15px sec: 蓝牙=设备·A2DP / 收音机=FM·立体声 / AUX=3.5mm 音频输入 */
        { char sub[64]; int sn=0;
          if(i==0){ const char *d=st->device[0]?st->device:"Bluetooth"; int j=0;
                    while(d[j]&&sn<40){sub[sn++]=d[j++];}
                    { const char *a=" · A2DP"; int q=0; while(a[q]&&sn<62){sub[sn++]=a[q++];} } sub[sn]=0; }
          else if(i==1){ const char *fm="FM · "; int j=0; while(fm[j]){sub[sn++]=fm[j++];}
                    { const char *st2=T(STR_STEREO); int q=0; while(st2[q]&&sn<62){sub[sn++]=st2[q++];} } sub[sn]=0; }
          else { const char *a=T(STR_AUX_INPUT); int j=0; while(a[j]&&sn<62){sub[sn++]=a[j++];} sub[sn]=0; }
          gfx_text_lim_s(x+26, y+126, sub, FS_BODY, CARD_W-50, V3_SEC); }

        /* 脚注: 上分隔线 + 键(mono风格小字 mut) + 值(ink) */
        { int fy=y+CARD_H-72;
          src_footval(fv,sizeof fv,i,st);
          /* 值拿不到就**整个脚注都不画**(连标签一起)。只留一个"状态:"后面空着
           * 比什么都不画更糟 —— 它看起来像"读到了一个空值"。 */
          if(fv[0]){
              gfx_rect(x+26, fy, CARD_W-50, 1, active?58:35, active?32:44, active?40:58);
              gfx_text_s(x+26, fy+14, T(SRC_CARDS[i].footk), FS_FOOT, V3_MUT);
              gfx_text_lim_s(x+26, fy+34, fv, FS_BODY, CARD_W-50, V3_INK);
          } }

        /* 🔴 2026-09-19 删掉右下角那个"原厂"角标(Will 指出)。
         * 它是 coexist 时代的产物: 那时一个音源可以"由原厂 HMI 管"或"由 studio 接管",
         * 角标标的是前者。**全替换之后原厂 HMI 根本不存在了** ——
         * 屏幕上说"原厂"是在指一个已经没有的东西, 比不写更糟。
         * (CFG_TAKEOVER_* 这组标志同理, 见下面 SRC_CARDS 里那条注释。) */
    }
}

/* 命中: 与绘制共用 CARD_X/Y/W/H。返回**页内位置** 0..PG_N-1(卡片编号 = g_page*PG_N + 位置)。 */
static int src_card_hit(int x,int y){
    int i;
    if(y<CARD_Y || y>=CARD_Y+CARD_H) return -1;
    for(i=0;i<PG_N;i++){ int cx=CARD_X(i); if(x>=cx && x<cx+CARD_W) return i; }
    return -1;
}

static void src_pick(int i, const PcmState *st){
    /* Send source switch command to host and navigate to target scene. */
    (void)st;
    plat_command(CMD_SET_SOURCE, SRC_CARDS[i].src);
    const char *pg = pcm_source_scene(SRC_CARDS[i].src);
    if(pg) shell_goto(pg);
}

/* 第 2 页入口卡: 只换页(带进页意图), 不切源 */
static void nav_pick(int j){
    shell_goto_intent(NAV_CARDS[j].scene, NAV_CARDS[j].intent);
}
static void card_pick(int i, const PcmState *st){
    if(i < SC_N) src_pick(i, st);
    else         nav_pick(i - SC_N);
}
/* 旋钮第一次出焦点落在哪: 第 1 页 = 正在用的音源; 第 2 页 = 这一页第一张(别把人拽回第 1 页)。
 * 刚超时收起过 ⇒ 就在收起的那张(见 g_focus_mem)。 */
static int src_focus_first(const PcmState *st){
    if(g_focus_mem >= 0 && g_focus_mem / PG_N == g_page) return g_focus_mem;
    return g_page == 0 ? src_focus_start(st) : g_page*PG_N;
}
/* 外壳每拍调(pcm_shell.c 2b)。焦点亮着且 3 秒没操作 ⇒ 收起 + 要一次重画; 其余时候不要动画。 */
static int source_anim_ms(const PcmState *st){
    (void)st;
    if(g_focus >= 0 && plat_now_ms() - g_focus_t >= FOCUS_IDLE_MS){
        g_focus_mem = g_focus; g_focus = -1;
        return 1;
    }
    return 0;
}

static int source_event(const PcmEvent *ev, const PcmState *st){
    /* SOURCE 键(外壳回根之后交过来一次): 回第 1 页, 收焦点 */
    if(ev->type==EV_KEY_DOWN && ev->arg==K_SOURCE){ g_page = 0; src_focus_clear(); return 1; }
    /* 右旋钮转动 = 挪焦点, 跨页时跟着翻页。**不切源**(转过头会连着重连蓝牙/重调 FM, 比没反应更糟)。 */
    if(ev->type==EV_ROTARY && ev->which==KNOB_TUNE){
        int f = (g_focus < 0) ? src_focus_first(st) : g_focus + ev->arg;
        if(f < 0) f = 0;
        if(f >= NCARD) f = NCARD - 1;        /* 到头就停, 不回绕 */
        src_focus_set(f);
        g_page = f / PG_N;
        return 1;
    }
    /* 右旋钮按下 = 确认。没焦点时按一下先让焦点出来, 不直接切 ——
     * 盲操作里"按一下就切到不知道哪儿"比"按一下没反应"危险得多。 */
    if(ev->type==EV_KEY_DOWN && ev->arg==K_OK){
        if(g_focus < 0){ src_focus_set(src_focus_first(st)); g_page = g_focus / PG_N; return 1; }
        card_pick(g_focus, st);
        return 1;
    }
    /* 触摸一上来就把焦点收掉 —— 手指和旋钮是两套心智, 别让旧框留在屏上误导人。 */
    if(ev->type==EV_TOUCH_DOWN) src_focus_clear();
    if(ev->type==EV_TOUCH_DOWN){
        int i=src_card_hit(ev->x,ev->y), k;
        if(i>=0){ i += g_page*PG_N; PRESS_ACT(SRCP_CARD0 + i); card_pick(i,st); return 1; }
        k = src_dot_hit(ev->x, ev->y);
        if(k>=0){ PRESS_ACT(SRCP_DOT0 + k); g_page = k; return 1; }
    }
    return 0;
}

static void source_enter(void){
    int i,bad=0;
    src_focus_clear();               /* 进页面不带焦点, 转了旋钮才出现; 页码保留(从电话/设置返回还在第 2 页) */
    for(i=0;i<PG_N;i++){
        int cx=CARD_X(i)+CARD_W/2;
        if(src_card_hit(cx,CARD_Y+CARD_H/2)!=i) bad=1;
    }
    for(i=0;i<NPAGE;i++) if(src_dot_hit(SDOT_X(i), SDOT_CY) != i) bad=1;
    if(src_dot_hit(SCR_W/2, CARD_Y + CARD_H + 4) >= 0 || src_card_hit(CARD_X(1) + CARD_W/2, SDOT_Y0) >= 0) bad=1;   /* 死区 */
    if(bad) plat_log("‼️ [音源页V3] 自检失败: 绘制中心不在命中区 / 卡片和页点之间没有死区\n");
    /* 第 2 页卡片的图标只在新烤的字库里(studio_v3.fnt 不进 git): 只推了程序没推字库时这里会空着, 至少日志里要看得见 */
    { static int warned = 0;
      if(!warned && SF_ICONS >= 0 && (!gfx_icon_glyph(ICON_SRC_CONTACTS) || !gfx_icon_glyph(ICON_SRC_SETTINGS))){
          warned = 1; plat_log("‼️ [音源页] 字库里没有第 2 页的卡片图标 —— 字库比程序旧, studio_v3.fnt 要和程序一起推\n"); } }
}

static const PcmScene SCENE_SOURCE = {
    "source", STR_SOURCE, source_enter, 0, source_render, source_event, source_anim_ms
};

#endif /* SCENE_SOURCE_C */
