/*
 * shell_draw.c — 外壳自己的绘制: 场景转场 + 弹层(音量条/提示)
 *
 * 为什么单独一个文件: pcm_shell.c 要平台无关且不依赖绘图库(它只管调度);
 * 这里才用 gfx。include 顺序 = gfx.c -> shell_draw.c -> pcm_shell.c(场景文件里串起来)。
 */
#ifndef SHELL_DRAW_C
#define SHELL_DRAW_C

#include "../scenes/v3_theme.h"   /* 字阶 FS_* 和调色板的单一真源 */
#include "../scenes/ui.c"        /* 控件层(声明式行表) —— 见该文件顶部 */
#include "../scenes/v3_icons.h"  /* 图标码位 */
#include "shell_press.h"          /* ★2026-09-23 触摸按下反馈(全页面共用, Will: 触摸必须有反馈) */

/* 场景转场: 整屏压暗 a/255(a=255 全黑 -> 0 无影响) = 淡入 */
static void shell_fade_scene(u16_ *fb, int a){
    int i, n = SCR_W*SCR_H;
    if(a <= 0) return;
    if(a > 255) a = 255;
    for(i=0;i<n;i++){
        u16_ p = fb[i];
        int r=(p>>11)&31, g=(p>>6)&31, b=(p>>1)&31;
        int ia = 255 - a;
        r = GFX_DIV255(r*ia); g = GFX_DIV255(g*ia); b = GFX_DIV255(b*ia);
        fb[i] = (u16_)((r<<11)|(g<<6)|(b<<1)|1);
    }
}

/* ---- 弹层几何(顶部居中的胶囊) ---- */
#define OV_W   300
#define OV_H   64
#define OV_X   ((SCR_W - OV_W)/2)
#define OV_Y   ((SCR_H - OV_H)/2)    /* 居中 —— 配合背景压暗 = 标准车机"临时覆盖层"观感。
                                      * ⚠️ 早先试过塞顶部/底部"找空位": 800×480 根本没有不压东西的位置,
                                      *   压顶部盖设备芯片, 压底部盖播放键。正解是让场景给它让位。 */

/* 喇叭图标(矢量画, 免字库)。y = 图标顶部, 图标高 20。 */
/* 弹层里的喇叭。🖼️ 2026-09-20 换成烤好的图片(原来是两组循环 + 平方近似画圆弧)。 */
static void shell_icon_speaker(int x,int y,int muted,int r,int g,int b,int a){
    (void)a;   /* 图标贴图自带覆盖率; 弹层整体淡入由调用方的 alpha 控制 */
    gfx_icon(x + gfx_icon_w(ICON_SPEAKER)/2, y + 10,
             muted ? ICON_SPEAKER_MUTE : ICON_SPEAKER, r,g,b);
}

/* ============ 共用状态栏: 音量 + 时钟(右上角, 右对齐) ============
 * 🚨 为什么音量从"弹层"改成"常驻状态栏"(用户 2026-08-14 判断 + 实测机制):
 *   音量弹层活着的时候 `in_anim` 为真, 而外壳里局部重绘的条件带着 `!in_anim`
 *   ⇒ **整页重画**, 而且要持续弹层的整个生命周期(140+1200+320 = 1.66 秒)。
 *   台架实测: 蓝牙页渲染 43ms + 上屏 21ms, 一拍 64~89ms, 连续 20 多帧 ——
 *   唱片的转动变成一格一格, 整页 churn。用户描述是"拧音量画面会跳"。
 *   改成状态栏之后, 拧音量只是一次普通的状态变化 = **重画一帧**, 不是 1.7 秒连续重渲。
 * 📌 它只画不判: 音量拿不到(-1)就不画音量, 时钟拿不到就不画时钟 —— 不许编占位。
 * 返回它占了多宽(从 x_right 往左量), 调用方要往左排别的东西时用得上。 */
/* ============ 全局状态栏: 贯通一行 ============
 * 🎨 2026-08-14 用户连否两版才定的形态。前两版的错都在**结构**上, 不在配色:
 *   v1 "粗喇叭图标+裸数字" 塞进蓝牙页原有刊头 —— 把设备名挤成了 `Demo Ph⋯`(刊头本来就满了);
 *   v2 换成细条, 仍然是塞在原刊头里 —— 用户: "左右上下都不对齐, 丑爆了"。
 *   ⇒ 正解是**给它一整行**, 并且把对齐做成**共用常量**, 而不是每页各自手调 y 和边距。
 *     左边距 / 右边界 / 基线 / 高度全在下面这四个宏里, 页面只管"我在左边放什么"。
 * 📌 它只画不判: 音量拿不到不画音量, 时钟拿不到不画时钟 —— 不许编占位。 */
/* 🎨 三版才定的形态。前两版错在**结构**(往已经满了的刊头里塞东西), 这一版错在**分寸** ——
 *   拿 iOS/Android 状态栏的规矩对了一遍, 差的是这五条:
 *     ① 状态栏文字必须**明显小于正文**, 它该退到背景里, 不该跟内容抢注意力(我用了和正文一样的 24px)
 *     ② 真机状态栏**没有分隔线**; 加了线就从"状态栏"变成了"工具栏"
 *     ③ 图标高度统一对齐到**文字的字高**(我三个元素三个高度)
 *     ④ 间距是**固定节奏**: 组内窄、组间宽(我是 20/24/12/34 随手给的)
 *     ⑤ 整条要矮(我 64px 吃掉了 1/7 的屏)
 *   ⚠️ 唯一不照搬的是字号比例: iPhone 状态字约占屏高 1.8%, 换算到 480 高只有 8px ——
 *      车机是**一臂之外**看的, 照抄比例会不可读。所以取"比正文小一档"(18px vs 24px)。 */
/* Status bar geometry aligned on a single baseline and icon center line. */
/* 🚨 **这一行的对齐必须由基线定义, 不能靠"墨迹中心"**(2026-08-14 量出来才想明白):
 *   我先前拿 `SB_BASE = SB_MID - 9` 硬猜字形在行盒里的位置, 实测偏了 4.5px ——
 *   图标按中线画、文字按行盒画, 等于两套坐标系。
 *   而且"墨迹中心"本身就是错的基准: `Demo Phone` 的 p 有降部, 墨迹会往下拖,
 *   同一行不同内容会得到不同的"中心"。**真机状态栏对的是基线。**
 *   ⇒ 下面全部从字体度量(SFONT_ASC)算出来: 文字坐基线, 图标按**字高带**居中。 */
/* ★ 顶栏的**唯一中心线**。标题、版本号、音量、时钟、所有图标全对它。 */
#define V3_TOP_X   32      /* 左边距 */
#define V3_TOP_CY  27

#define SB_TXT   FS_BODY                   /* 状态栏 = 正文档(16px) */
/* 🔴🔴 2026-09-19 **整条状态栏原来有三条中心线**(实测墨迹):
 *     左标题 27 · 图标 30 · 右边的数字 33.5  —— 一行里三个基准, 看着就是乱的。
 *   两个根因叠在一起:
 *   ① `SB_ASC = SFONT_ASC * SB_TXT / 16` **单位就是错的**: SB_TXT 是相对 24px 名义
 *      口径的 sc16(=11), 而 SFONT_ASC 已经是**解析后那一档**的 ascent(16px 档 = 19)。
 *      两者不是一个口径, 乘起来得 13, 而真实 ascent 是 19 ⇒ 基线落在 40 而不是设计的 34。
 *   ② SFONT_ASC 是**可变全局**(跟着上一次 gfx_pick_strike 变)。状态栏是 v3_chrome
 *      第一个画的, 于是它继承的是**上一帧最后画的那个字号**。
 *      实测: 蓝牙标记在收音机页是 14×9, 别的页 14×7 —— 同一个控件, 不同页不同大小。
 *
 * ⇒ 整条状态栏统一到**一条中心线 SB_CY**, 而且不再有任何东西去读字体全局:
 *   文字走 gfx_text_cy(它内部先选档), 图标是烤好的固定尺寸图片。
 *   SB_CY 取 V3_TOP_CY —— 左标题本来就用它, 右半跟过去, 一行一条线。 */
#define SB_CY    V3_TOP_CY
/* ★ 这一行的**基线**。整条状态栏靠它定位, 上面的留白 = SB_BL - SB_ASC - (行顶到墨迹的距离)。
 * 🎨 2026-08-14 用户: "状态栏的内容还是要跟 top 留出 padding, 包括设置按钮"。
 *   原来 27 ⇒ 墨迹从 y=11 起, 只离屏幕上沿 11px, 顶着边。改成 34 ⇒ 墨迹从 ~18 起。 */
#define SB_ICY   SB_CY                     /* 图标中心 = 同一条线 */
#define SB_H     48                        /* 条高(含上方留白) */
#define SB_L     56
#define SB_R     744
#define SB_GAP   12                        /* 组内间距 */
#define SB_GRP   28                        /* 组间间距 */

/* 状态栏里画一段文字: **只给 x**, 纵向由 SB_CY 定 —— 调用方不许再手写 y。 */
static int sb_text(int x, const char *s, int r, int g, int b){
    return gfx_text_cy(x, SB_CY, s, SB_TXT, r, g, b);
}
static int sb_text_w(const char *s){ return gfx_text_w_s(s, SB_TXT); }

/* 画状态栏右半(音量 + 时钟)。左半由页面画在 (SB_L, SB_BASE), 用 SB_TXT 号。
 * 返回右半占了多宽。 */
static int shell_statusbar(const PcmState *st, int x_right, int r, int g, int b){
    int x = x_right;
    char bf[8]; int h, m, i;

    /* Phone link indicator (3-state: unknown=hidden, disconnected=outline, connected=solid+dot). */
    {   int lk;
        if(pcm_bt_link(st, &lk)){
            int cp = lk ? ICON_BT : ICON_BT_OFF;
            x -= gfx_icon_w(cp);
            gfx_icon(x + gfx_icon_w(cp)/2, SB_ICY, cp, r,g,b);
            if(lk) gfx_circle(x + gfx_icon_w(cp) + 3, SB_ICY - 5, 2, 226,6,42);
            x -= SB_GRP;
        }
    }

    if(pcm_clock(st, &h, &m)){
        bf[0]=(char)('0'+h/10); bf[1]=(char)('0'+h%10); bf[2]=':';
        bf[3]=(char)('0'+m/10); bf[4]=(char)('0'+m%10); bf[5]=0;
        x -= sb_text_w(bf);
        sb_text(x, bf, r,g,b);
        x -= SB_GRP;
    }
    /* 音量 = **小喇叭 + 细横条 + 数字**。
     *   喇叭给身份(一条裸横条读起来像进度条)、横条给一眼看出的量感、数字给精确值。
     * 🚨 数字用**固定宽度的槽**右对齐(按 "88" 的宽度), 不能按实际宽度排 ——
     *   否则音量从 9 跳到 10 的时候, 左边的横条和喇叭会跟着**整体位移**, 看起来像画面在抖。 */
    if(st->volume >= 0){
        /* 🚨 2026-08-17 用户实测: "拧音量的时候滚动条不动"。
         *   查下来**不是不动, 是一格只动 1 个像素** —— 条宽 40px 而量程是 0..40 格。
         *   而且实际可用区间约 4..20, 所以它永远只填到四成以内, 更看不出变化。
         *   ⇒ 加宽到 120px = **3px 一格**, 拧几下就明显。数字给精确值, 条给量感,
         *     两个都要能履行自己的职责。
         *   ⚠️ 别再往宽了改: 蓝牙页的设备名是按 `shell_statusbar` 的返回宽度算剩余空间的,
         *     这条越宽, 那边越早被截断(120px 时还剩约 372px, 够)。 */
        const int VW = 120, VH = 3;
        int slot = sb_text_w("88");
        int fill = st->volume > 40 ? VW : st->volume * VW / 40;
        int by = SB_ICY - VH/2;
        int k;
        char vb[4]; int p2 = 0, v = st->volume;
        if(v >= 10) vb[p2++] = (char)('0' + v/10);
        vb[p2++] = (char)('0' + v%10); vb[p2] = 0;

        x -= slot;                                  /* 数字: 固定槽内右对齐 */
        sb_text(x + slot - sb_text_w(vb), vb, r,g,b);
        x -= 10;
        x -= VW;                                    /* 横条 */
        for(i = 0; i < VW; i++) for(k = 0; k < VH; k++) gfx_blend(x+i, by+k, r,g,b, 65);
        /* V3: 音量填充用 sec 灰(#aab4c2), 不用旧的橙色 —— V3 只有 Guards Red 点睛, 其余灰阶。 */
        if(!(st->muted > 0))
            for(i = 0; i < fill; i++) for(k = 0; k < VH; k++)
                gfx_blend(x+i, by+k, 170,180,194, 235);
        x -= 10;
        {   int cp = (st->muted > 0) ? ICON_VOL_MUTE : ICON_VOL;    /* 静音: 形状就分得开 */
            x -= gfx_icon_w(cp);
            gfx_icon(x + gfx_icon_w(cp)/2, SB_ICY, cp, r,g,b); }
        x -= SB_GRP;
    }
    return x_right - x;
}

/* ── V3 页框: 纯黑底 + 四角 HUD + 红 rail + 状态栏右组 + 左标题。所有 V3 场景共用。 ──
 * title_sc16 = 1/16 定点字号(大标题 P1 用 12≈18px, 其余 9≈13px)。 */
#ifdef STUDIO_VER_FROZEN
#define STUDIO_VER STUDIO_VER_FROZEN
#else
#define STUDIO_VER "next-sdk"
#endif
/* 顶栏的三个几何常量 —— **一处定义, 所有页面共用**。
 * 以前每个页面自己写 32/16/25/27, 于是量出来中心差 2~4.5px, 两个页面的标题还不在同一高度。 */

#define V3_BACK_W  36      /* 有返回箭头时标题右移这么多 */
#define V3_SB_RIGHT (SCR_W-30)   /* 状态栏右组的右缘(= 770) */

/* 版本号("v" STUDIO_VER, FS_FOOT, 暗灰 110,120,134)。★2026-09-24 Will: "版本号改到右下角固定位置" ⇒
 *   外壳每页画完之后统一画在这里(pcm_shell.c 渲染处调 v3_version_corner), 页面自己不再画; 开机页除外(它不用字库)。
 *   位置: 右缘 x = SCR_W-36(右下 HUD 角标横臂从 770 起, 不碰), 中心 y = SCR_H-7 —— 屏幕最底一条,
 *   在设置页脚注 "1/5"(y ≤ 462)之下; 真机触摸只到 y≈441, 这里本来就没有可点的东西。 */
#define V3_VER_RX  (SCR_W - 36)
#define V3_VER_CY  (SCR_H - 7)
static void v3_version_corner(void){
    const char *v = "v" STUDIO_VER;
    gfx_text_cy(V3_VER_RX - gfx_text_w_s(v, FS_FOOT), V3_VER_CY, v, FS_FOOT, 110,120,134);
}

/* ── V3 页框的底层: 纯黑底 + 四角 HUD + 状态栏右组 + (可选)左上返回箭头。**不画标题、不画红 rail** ——
 *   电话页的顶栏是页签分段控件(规格 §4.1), 标题和 rail 由它自己画; 其余页面经 v3_chrome_b 叠标题。
 * ★返回**状态栏的真左边界 x**(= V3_SB_RIGHT − 右组宽度)。
 *   🚨 旧 v3_chrome_b 的注释写着"返回左边界", 实际返回的是 shell_statusbar 的**宽度** —— 当时全树没有
 *   调用点用这个返回值, 所以一直没人发现(2026-09-23 电话页要用它判"版本号放不放得下"时才查出来)。
 * 🚨 2026-09-19 血泪: 设置页的返回箭头写死在 `SCR_W-290`, 那是**猜**当时状态栏有多宽。
 *   今天状态栏加了个手机链路图标, 整条左移约 39px, 箭头当场被压在音量条上。
 *   写死坐标去猜另一个组件的边界, 迟早会撞 —— 让它自己报。 */
static int v3_chrome_frame(const PcmState *st, int back){
    int L=16, ins=14, tp=64, bt=SCR_H-12, j, sb_w;
    gfx_rect(0,0,SCR_W,SCR_H, 0,0,0);                 /* 纯黑 */
    for(j=0;j<L;j++){                                 /* 四角 HUD 角标 #2c3646 */
        gfx_px(ins+j,tp,44,54,70);       gfx_px(ins,tp+j,44,54,70);
        gfx_px(SCR_W-ins-j,tp,44,54,70); gfx_px(SCR_W-ins,tp+j,44,54,70);
        gfx_px(ins+j,bt,44,54,70);       gfx_px(ins,bt-j,44,54,70);
        gfx_px(SCR_W-ins-j,bt,44,54,70); gfx_px(SCR_W-ins,bt-j,44,54,70);
    }
    sb_w = shell_statusbar(st, V3_SB_RIGHT, 170,180,194);   /* 右组, 贴右 */
    /* ‹ 返回箭头: **左上角**。之前为了躲状态栏把它推到了屏幕中央 —— 那是错的,
     * 返回键的位置是产品语义, 不该跟着别的组件漂。 */
    if(back){
        /* 按下反馈: 箭头没有底色, 按下时垫一块圆角底(和卡片按下同一个颜色) */
        if(shell_press_on(PRESS_ID_BACK)) gfx_rrect(V3_TOP_X - 10, V3_TOP_CY - 20, 44, 40, 12, V3_PRESSED(V3_CARD));
        gfx_icon(V3_TOP_X + 12, V3_TOP_CY, ICON_BACK, 242,245,249);
    }
    return V3_SB_RIGHT - sb_w;
}
/* ★返回状态栏的真左边界(见 v3_chrome_frame)。全树调用点都不用这个返回值, 所以改它零风险。 */
static int v3_chrome_b(const PcmState *st, const char *title, int title_sc16, int back){
    int sb_left = v3_chrome_frame(st, back);
    int tx = V3_TOP_X + (back ? V3_BACK_W : 0);
    gfx_rect(tx, 51, 64, 2, 226,6,42);                /* 红 rail 跟着标题走(和状态栏/箭头/HUD 不相交, 先后无关) */
    /* ★2026-09-19 标题、版本号、返回箭头**全部落在同一条中心线 V3_TOP_CY**,
     * 而且按**大写字高**居中(gfx_text_cy) —— 手调 y 常量对不齐, 因为墨迹位置
     * 随字号和有没有降部变("Settings" 有 g, "Source" 没有)。 */
    gfx_text_cy(tx, V3_TOP_CY, title, title_sc16, 242,245,249);
    /* 版本号 ★2026-09-24 起由外壳画在右下角(v3_version_corner), 标题右边不再画 */
    return sb_left;
}
/* 旧签名: 不带返回箭头。已有调用点不用改。 */
static int v3_chrome(const PcmState *st, const char *title, int title_sc16){
    return v3_chrome_b(st, title, title_sc16, 0);
}

/* ══ Focus glow (rendered behind cards/buttons on rotary focus) ══════════════ */
#define GLOW_N 8
#define GLOW_A 210
static int v3_glow_a(int k){ int t = (GLOW_N - k)*255/GLOW_N, a = GLOW_A*t/255; return a*t/255; }
/* 卡片 / 药丸 / 分段控件: k = 8..1 同心圆角环, 逐环 alpha = v3_glow_a(k)。
 * ⚠️ 必须和 2026-09-23 之前 scene_source.c 里内联的那段**逐像素相同**(它现在就调这里; 改前改后截图对拍 0 差异)。 */
static void v3_focus_glow(int x, int y, int w, int h, int rad){
    int k;
    for(k = GLOW_N; k >= 1; k--)
        gfx_rrect_ring(x-k, y-k, w+2*k, h+2*k, rad+k, V3_FOCUS, v3_glow_a(k));
}
/* 圆形(数字键 / 字母格 / 主动作键)。
 * 🚨 r2 的做法是把圆当 rad=d/2 的圆角矩形套 8 个 1px 抗锯齿环 —— 环的覆盖率拆到相邻两个像素再互相叠,
 *   峰值只剩约 3/4, 外 3 圈乘上部分覆盖率后低于 RGBA5551 的量化台阶直接消失: 实测只剩 5px、峰值 (74,90,107),
 *   实心绿键上几乎看不见。
 * ⇒ 逐像素距离场: 每个像素 4×4 子采样(子像素中心 16x+4sx−6, 单位 1/16px), 平方距离和 9 个带边界
 *   B_k = (R16+16k)² 比较(R16 = 8d+8+16·gap ⇒ 光晕内缘在 d/2+0.5+gap 像素), 落在第 k 带取 v3_glow_a(k),
 *   16 个样本取平均。不开方、不用浮点、全 int(最大平方距离约 1.2M, 不会溢出)。
 * gap = 光晕内缘离圆边的像素数: 实心主动作键用 2(白光和绿/红之间隔一道纯黑, 光晕才分得出来), 其余 0。
 * 掩码按 (d, gap) 第一次用时算好缓存(每种约 1 万像素 × 16 样本), 之后每次只是按掩码混色。 */
#define V3_GLOW_MASK_W 95     /* 掩码最大边长: 2·(d/2+gap+GLOW_N+1)+1 ≤ 95 ⇒ d ≤ 72 且 gap ≤ 2 */
#define V3_GLOW_MASK_N 4      /* 本仓库只用 (64,0) (72,0) (72,2) 三种; 多一格余量 */
typedef struct { int d, gap, rr; unsigned char a[V3_GLOW_MASK_W * V3_GLOW_MASK_W]; } V3GlowMask;
static V3GlowMask g_v3_gm[V3_GLOW_MASK_N];
static int g_v3_ngm = 0;
static const V3GlowMask *v3_glow_mask(int d, int gap){
    int i, x, y, sx, sy, k, R16, rr, W, B[GLOW_N + 1];
    V3GlowMask *m;
    for(i = 0; i < g_v3_ngm; i++) if(g_v3_gm[i].d == d && g_v3_gm[i].gap == gap) return &g_v3_gm[i];
    rr = d/2 + gap + GLOW_N + 1; W = 2*rr + 1;
    if(g_v3_ngm >= V3_GLOW_MASK_N || d < 2 || gap < 0 || W > V3_GLOW_MASK_W) return 0;   /* 调用方不画光晕(自检会报) */
    m = &g_v3_gm[g_v3_ngm];
    R16 = 8*d + 8 + 16*gap;
    for(k = 0; k <= GLOW_N; k++) B[k] = (R16 + 16*k) * (R16 + 16*k);
    for(y = -rr; y <= rr; y++) for(x = -rr; x <= rr; x++){
        int acc = 0;
        for(sy = 0; sy < 4; sy++) for(sx = 0; sx < 4; sx++){
            int fx = 16*x + 4*sx - 6, fy = 16*y + 4*sy - 6, d2 = fx*fx + fy*fy;
            if(d2 <= B[0]) continue;
            for(k = 1; k <= GLOW_N; k++) if(d2 <= B[k]){ acc += v3_glow_a(k); break; }
        }
        m->a[(y + rr)*W + (x + rr)] = (unsigned char)(acc / 16);
    }
    m->d = d; m->gap = gap; m->rr = rr;
    g_v3_ngm++;                                        /* 填完才计数: 半张掩码永远不会被别人拿到 */
    return m;
}
/* 掩码里 (dx,dy) 处的 alpha(自检 / 像素断言用); 掩码建不出来 -1 */
static int v3_glow_mask_alpha(int d, int gap, int dx, int dy){
    const V3GlowMask *m = v3_glow_mask(d, gap); int W;
    if(!m) return -1;
    if(dx < -m->rr || dx > m->rr || dy < -m->rr || dy > m->rr) return 0;
    W = 2*m->rr + 1;
    return m->a[(dy + m->rr)*W + (dx + m->rr)];
}
/* 自检(规格 §3.2 像素断言的 alpha 部分): 圆形光晕在上下左右四个正方向上, 由内向外的逐像素 alpha 序列
 * 必须**逐个等于**卡片直边的序列 v3_glow_a(1..7) = 160,117,81,51,29,12,3; gap>0 时序列前面恰好 gap 个 0。
 * 返回不符合的方向数(0 = 通过)。卡片序列本身也钉死成字面量 —— 谁改了 GLOW_N / GLOW_A / 衰减, 这里就红。
 * 证伪: 换回 r2 的"8 个 1px 圆环"做法, 峰值只剩约 3/4, 这里必失败。 */
static int v3_glow_selfcheck(int d, int gap){
    static const unsigned char card_seq[7] = { 160, 117, 81, 51, 29, 12, 3 };
    int dir, j, bad = 0, s0 = d/2 + 1;
    for(j = 0; j < 7; j++) if(v3_glow_a(j + 1) != card_seq[j]) bad++;
    for(dir = 0; dir < 4; dir++){
        int dx = dir == 2 ? -1 : dir == 3 ? 1 : 0, dy = dir == 0 ? -1 : dir == 1 ? 1 : 0, ok = 1;
        for(j = 0; j < gap; j++) if(v3_glow_mask_alpha(d, gap, dx*(s0 + j), dy*(s0 + j)) != 0) ok = 0;
        for(j = 0; j < 7; j++) if(v3_glow_mask_alpha(d, gap, dx*(s0 + gap + j), dy*(s0 + gap + j)) != card_seq[j]) ok = 0;
        if(!ok) bad++;
    }
    return bad;
}
static void v3_focus_glow_circle(int cx, int cy, int d, int gap){
    const V3GlowMask *m = v3_glow_mask(d, gap); int x, y, W;
    if(!m || !gfx_hit(cx - m->rr, cy - m->rr, cx + m->rr + 1, cy + m->rr + 1)) return;
    W = 2*m->rr + 1;
    for(y = -m->rr; y <= m->rr; y++) for(x = -m->rr; x <= m->rr; x++){
        int a = m->a[(y + m->rr)*W + (x + m->rr)];
        if(a) gfx_blend(cx + x, cy + y, V3_FOCUS, a);
    }
}

/* 画弹层。a = 整体不透明度 0..255 */
/* ★2026-09-22 来电横幅 —— **任何页面**都要看得见, 不只是电话页。
 *
 * 为什么是横幅不是全屏弹窗(这是安全取舍, 不是省事):
 *   ① **绝不能盖住倒车影像/PDC**。挂在和 overlay 同一条绘制路径上 ⇒ 自动继承
 *      "studio 没盖屏就不画"的既有逻辑, 不需要另写一套让屏判断(另写一套 = 迟早漏一个分支)。
 *   ② **不抢输入**。横幅只显示, 不吃点击 —— 面板上本来就有实体接听/挂断键(TEL_UP/TEL_DOWN),
 *      开车的人按实体键比在屏幕上找一个突然冒出来的按钮安全得多。
 *      ⇒ shell_hit 不用改, 底下那一页该点什么还点什么。
 *   ③ 它**不淡出**。overlay 是"看一眼就走"的音量条/toast; 来电得一直在, 直到通话结束。
 *      所以不复用 ShellOverlay 的计时, 由 CallList 的实时状态直接驱动。
 *
 * 画在顶部状态栏下方: 那是全屏唯一一条"不属于任何场景内容"的带子, 压谁都不心虚。 */
#define CB_H   52
#define CB_Y   64
#define CB_W_MIN 300
#define CB_W_MAX 720
/* 通话状态 → 状态词。⛔ 全树**唯一**的映射(build.sh lint: STR_PH_DIALLING 只许出现在这个函数里) ——
 *   "正在拨出"断言的是 CallList **真的**处于 DIALLING; 电话页拨号后那句"已发出拨号请求…"(STR_PB_DIAL_REQ)
 *   只说明命令入了队, 两者不许混用(规格 §6.6)。横幅、电话页的键盘通话块都调这里。 */
static const char *shell_call_word(int state){
    switch(state){
        case CALL_RINGING:  return T(STR_PH_INCOMING);
        case CALL_DIALLING: return T(STR_PH_DIALLING);
        case CALL_ALERTING: return T(STR_PH_ALERTING);
        case CALL_ON_HOLD:  return T(STR_PH_ONHOLD);
        case CALL_WAITING:  return T(STR_PH_WAITING);
        default:            return T(STR_PH_ACTIVE);
    }
}
/* ★2026-09-23 横幅的名字钩子(电话页规格 §5.5 §8.2)。外壳不直接依赖电话页的数据层(pbv / 回查), 只调这个钩子:
 *   电话页注册时由 pcm_shell.c 的 shell_register 装上(PcmScene.banner_who)。钩子自己 acquire/release 视图、
 *   算绑定、走 pb_lookup_gated(换了手机 = B_OTHER 时不回查), 结果按 (号码, CallList gen, 视图 gen, 绑定) 缓存。
 *   返回 1 = 有名字(写进 name, 已按需补过省略号)。
 *   为 0(没编进电话页的构建单元: studio_navigation_harness / main_interaction …)⇒ 旧逻辑: 只用 CallList 名字, 不回查。 */
typedef int (*ShellBannerWhoFn)(const PcmCallList *cl, int slot, char *name, int cap);
static ShellBannerWhoFn g_banner_who = 0;
/* 来电响铃的配色: 0 = 方案 (b) 暗卡 + 24px 红色"来电"(Will 2026-09-23 拍板, 规格 §12-3e);
 *                1 = 方案 (a) 整条实心红、字全白(只留给对照稿 E04; 产品里不改它)。 */
static int g_banner_scheme_a = 0;
/* 没装钩子时的名字: 只用手机自己在 CallList 里给的名字; 读取端截断过就补省略号(按前一个字选, gfx_ell_str) */
static int shell_banner_name_plain(const PcmCallList *cl, int slot, char *out, int cap){
    int n = 0; const char *s = cl->name[slot];
    out[0] = 0;
    if(!s[0] || cap < 8) return 0;
    while(s[n] && n < cap - 4){ out[n] = s[n]; n++; }
    out[n] = 0;
    if(cl->name_trunc[slot]){
        const char *e = gfx_ell_str(gfx_u8_last_cp(out, n)); int k = 0;
        while(e[k] && n < cap - 1) out[n++] = e[k++];
        out[n] = 0;
    }
    return 1;
}
/* 来电 / 通话横幅(规格 §5.5)。
 *   版式: 有名字 [28][状态词 FS_TITLE][20][名字 FS_TITLE][14][号码 FS_BODY][28];
 *         没名字 [28][状态词][20][号码 FS_TITLE][28]; 号码也空 ⇒ "未知号码"(SEC)。
 *   宽 300..720 居中; 超宽**只压名字**(限宽 + 省略号), 号码和状态词完整显示。
 *   🔑 **凡画名字就同时画号码**: 名字可能来自按区号规则的回查, 挂错名时用户一眼能从号码看出来。
 *   状态词 FS_TITLE 红(16px 红字对暗卡只有 3.5:1, 规格 §2.2 只许 24px 红字)。 */
/* ⛔ 2026-09-23 起不再调用(Will: 没有 dialog 了, 通话全在左侧面板)。保留作历史对照, 别再接回去。 */
static int shell_call_banner(u16_ *fb) __attribute__((unused));
static int shell_call_banner(u16_ *fb){
    PcmCallList cl;
    int slot, x0, x, w, k, named, tl, tn, tnum, ring, cy = CB_Y + CB_H/2;
    char who[96];
    const char *lab, *num;
    gfx_target(fb);
    if(!plat_phone_calls(&cl)) return 0;
    slot = plat_phone_active_slot(&cl);
    if(slot < 0) return 0;
    ring = (cl.state[slot] == CALL_RINGING);
    lab = shell_call_word(cl.state[slot]);
    num = cl.number[slot];
    named = g_banner_who ? g_banner_who(&cl, slot, who, (int)sizeof who)
                         : shell_banner_name_plain(&cl, slot, who, (int)sizeof who);
    if(!who[0]) named = 0;
    tl = gfx_text_w_s(lab, FS_TITLE);
    if(named){
        tn = gfx_text_w_s(who, FS_TITLE);
        tnum = num[0] ? gfx_text_w_s(num, FS_BODY) : 0;
        w = 28 + tl + 20 + tn + (num[0] ? 14 + tnum : 0) + 28;
        if(w > CB_W_MAX){ tn -= w - CB_W_MAX; w = CB_W_MAX; }
    } else {
        tnum = 0;
        tn = gfx_text_w_s(num[0] ? num : T(STR_PH_UNKNOWN), FS_TITLE);
        w = 28 + tl + 20 + tn + 28;
        if(w > CB_W_MAX){ tn -= w - CB_W_MAX; w = CB_W_MAX; }
    }
    if(w < CB_W_MIN) w = CB_W_MIN;
    /* 居中。⚠️ 别做成满屏横带: 各页内容起始高度不一样(设置页 y≈90 就有东西), 满屏带会把标题和第一行
     * **切掉一半**, 看着像渲染坏了 —— 2026-09-22 截图实测。悬浮卡片压住内容读起来是"浮在上面", 是有意的。 */
    x0 = (SCR_W - w)/2;

    /* 投影: 和 overlay 同一套, 视觉语言统一 —— 用户一眼认出"这是临时浮起来的东西" */
    for(k = 1; k <= 8; k++)
        gfx_rrect_ring(x0-k, CB_Y-k+2, w+2*k, CB_H+2*k, 16+k, 0,0,0, (9-k)*5);

    x = x0 + 28;
    if(ring && g_banner_scheme_a){
        /* 方案 (a)(对照): 整条实心红, 字全白(白对红 4.9:1) */
        gfx_rrect(x0, CB_Y, w, CB_H, 16, V3_RED);
        x = gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), lab, FS_TITLE, 0, GFX_ELL_AUTO, V3_WHITE) + 20;
        if(named){
            x = gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), who, FS_TITLE, tn, GFX_ELL_AUTO, V3_WHITE);
            if(num[0]) gfx_text_cy(x + 14, cy, num, FS_BODY, V3_WHITE);
        } else gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), num[0] ? num : T(STR_PH_UNKNOWN), FS_TITLE, tn, GFX_ELL_AUTO, V3_WHITE);
    } else {
        /* 方案 (b) / 通话中 / 拨出 / 保持: 深色卡片。照 iOS 语义实心红读起来是"挂断/告警",
         * 和同屏的绿色接听键打架 ⇒ 实心红只留给挂断键(Will 2026-09-23 定 b)。 */
        gfx_rrect_a(x0, CB_Y, w, CB_H, 16, 22,27,38, 238);
        gfx_rrect_ring(x0, CB_Y, w, CB_H, 16, 255,255,255, 26);
        x = gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), lab, FS_TITLE, 0, GFX_ELL_AUTO, V3_RED) + 20;
        if(named){
            x = gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), who, FS_TITLE, tn, GFX_ELL_AUTO, V3_INK);
            if(num[0]) gfx_text_cy(x + 14, cy, num, FS_BODY, V3_SEC);
        } else if(num[0]) gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), num, FS_TITLE, tn, GFX_ELL_AUTO, V3_INK);
        else gfx_text_lim_e(x, gfx_cap_y(cy, FS_TITLE), T(STR_PH_UNKNOWN), FS_TITLE, tn, GFX_ELL_AUTO, V3_SEC);
    }
    return 1;
}

/* ═══ 通话侧滑面板(整个通话过程的唯一 UI) ═══════════════════════════════════════════
 * ★2026-09-23 Will: 来电时直接给接听挂断按钮, 仿 iOS → 从左侧弹出, 约 1/3 面积, 宽同设置页左栏(右沿 x=280) →
 *   "按接听, 弹出页就要保持, 挂断也在弹出页, 没有 dialog 了"。
 * ⇒ 只要有通话(来电 / 拨出 / 对方振铃 / 通话中 / 保持), 左侧就是这块面板; 顶部横幅(旧 dialog)不再画。
 *   来电: [拒绝(红)] [接听(绿)];  其余: 居中一个 [挂断(红)]。拒绝/挂断都是 HangupAll, 接听是 Accept。
 *   呼叫等待(通话中又来一路): 面板仍显示当前通话 + 一行"呼叫等待 号码", 不给"拒绝"(HangupAll 会连当前通话一起挂)。
 * 计时: 只在**亲眼看到**本通话进入"通话中"时才画(g_icp_act_t0 由 pcm_shell.c 记), studio 中途启动的通话不画时长。
 * 防误触(pcm_shell.c shell_icp_touch): 面板出现后 / 按钮布局刚变(接通、挂断键刚出现)后 ICP_GUARD_MS 内不响应。
 * 状态机/事件/动画在 pcm_shell.c(shell_icp_*), 这里只画。 */
#define ICP_W        292
#define ICP_BTN_D    72
#define ICP_BTN_CY   (SCR_H - 118)
#define ICP_DEC_CX   78                     /* 相对面板左沿 */
#define ICP_ACC_CX   (ICP_W - 78)
#define ICP_MID_CX   (ICP_W / 2)
#define ICP_GUARD_MS 1000
#define ICP_ANIM_MS  220
/* 面板底图: 不透明深炭灰 + 右中部微光(V3_CALL_BG / V3_CALL_GLOW, 仿 iPhone 通话页)。
 * ★Will 2026-09-23: "做张图划出来, 反正是固定的" ⇒ 第一次用时画进这张图(292×480×2 = 280KB), 之后每帧只拷贝。
 *   SH4 实测(dev/sh4emu.py 执行 sh4-linux-gnu-gcc-13 -O2 编出的真机器码, 按 292×480 数实际执行的指令):
 *     逐帧毛玻璃(背后模糊 + 半透明底) 1984 万条 ≈33ms@600MHz / 逐帧抖动实心填充 492 万条 ≈8ms / 拷贝这张图 57 万条 ≈1ms。
 *   ⇒ 半透明毛玻璃弃用(滑动 220ms 里每帧多 30ms, 明显掉帧; 纯半透明不模糊 85%/92% 实测有字和按钮的清晰重影)。 */
static u16_ g_icp_img[SCR_H * ICP_W];
static int  g_icp_img_ok = 0;
static void shell_icp_img_build(void){
    static const int c0[3] = { V3_CALL_BG }, c1[3] = { V3_CALL_GLOW };
    const int gx = ICP_W + 20, gy = SCR_H * 52 / 100, r2 = 420 * 420;     /* 微光中心在面板右沿外一点、略低于正中 */
    int x, y, k;
    for(y = 0; y < SCR_H; y++) for(x = 0; x < ICP_W; x++){
        int dx = x - gx, dy = y - gy, d2 = dx*dx + dy*dy, t = 0, c[3];
        if(d2 < r2) t = (int)((long long)(r2 - d2) * 256 / r2);          /* 0..256, 中心 256 */
        t = t * t / 256;                                                   /* 平方: 光集中在中心, 边缘很快落回底色 */
        for(k = 0; k < 3; k++) c[k] = c0[k] + (c1[k] - c0[k]) * t / 256;
        g_icp_img[y*ICP_W + x] = gfx_pack_d(x, y, c[0], c[1], c[2]);
    }
    g_icp_img_ok = 1;
}
/* 最近一次画出来的内容。挂断后 CallList 立刻全空闲, 滑出动画要照着它画完(Will: 弹出是动画, 弹回去也得是动画)。 */
static struct { int valid, st, named, has_wait; char who[96], num[CALL_STRLEN], wnum[CALL_STRLEN]; } g_icp_last;
/* 面板要显示哪一路: 纯来电 ⇒ 那一路 RINGING; 否则第一路不在 RINGING/WAITING 的非空闲(当前通话); 再否则任一路非空闲。
 * *wait 返回另一路正在等待/响铃的下标(呼叫等待), 没有为 -1。返回 -1 = 没有通话。 */
static int shell_icp_slot(const PcmCallList *cl, int *wait){
    int k, cur = -1, ring = -1, any = -1;
    *wait = -1;
    for(k = 0; k < CALL_SLOTS; k++){
        int st = cl->state[k];
        if(st == CALL_IDLE) continue;
        if(any < 0) any = k;
        if(st == CALL_RINGING || st == CALL_WAITING){ if(ring < 0) ring = k; }
        else if(cur < 0) cur = k;
    }
    if(cur >= 0){ if(ring >= 0) *wait = ring; return cur; }
    if(ring >= 0) return ring;
    return any;
}
static void shell_icp_btn(int cx, int kind_green, int icon, int press_id, int label){
    if(kind_green){
        if(shell_press_on(press_id)) gfx_circle(cx, ICP_BTN_CY, ICP_BTN_D/2, V3_PRESSED_SOLID(V3_GREEN));
        else                         gfx_circle(cx, ICP_BTN_CY, ICP_BTN_D/2, V3_GREEN);
    } else {
        if(shell_press_on(press_id)) gfx_circle(cx, ICP_BTN_CY, ICP_BTN_D/2, V3_PRESSED_SOLID(V3_RED));
        else                         gfx_circle(cx, ICP_BTN_CY, ICP_BTN_D/2, V3_RED);
    }
    gfx_icon(cx, ICP_BTN_CY, icon, V3_WHITE);
    { const char *s = T(label); int w = gfx_text_w_s(s, FS_FOOT);
      gfx_text_cy(cx - w/2, ICP_BTN_CY + ICP_BTN_D/2 + 20, s, FS_FOOT, V3_SEC); }
}
/* x = 面板左沿; act_ms = 本通话已接通多少毫秒(0xFFFFFFFF = 不知道, 不画时长) */
static void shell_incoming_panel(u16_ *fb, int x, unsigned act_ms){
    PcmCallList cl;
    int slot, wait, k, named, st;
    char who[96];
    const char *num;
    int ended = 0;
    gfx_target(fb);
    slot = plat_phone_calls(&cl) ? shell_icp_slot(&cl, &wait) : -1;
    if(slot >= 0){
        st = cl.state[slot];
        num = cl.number[slot];
        named = g_banner_who ? g_banner_who(&cl, slot, who, (int)sizeof who)
                             : shell_banner_name_plain(&cl, slot, who, (int)sizeof who);
        if(!who[0]) named = 0;
        /* 记下这一帧的内容, 挂断后滑出时照着画 */
        g_icp_last.valid = 1; g_icp_last.st = st; g_icp_last.named = named;
        for(k = 0; k < (int)sizeof g_icp_last.who - 1 && who[k]; k++) g_icp_last.who[k] = who[k];
        g_icp_last.who[k] = 0;
        for(k = 0; k < CALL_STRLEN - 1 && num[k]; k++) g_icp_last.num[k] = num[k];
        g_icp_last.num[k] = 0;
        g_icp_last.has_wait = 0;
    } else {
        /* 通话已经结束(CallList 全空闲): 滑出动画用最后一帧的名字/号码, 状态写"通话结束", 不画按钮 */
        if(!g_icp_last.valid) return;
        ended = 1; st = CALL_IDLE; named = g_icp_last.named; wait = -1;
        for(k = 0; g_icp_last.who[k]; k++) who[k] = g_icp_last.who[k];
        who[k] = 0;
        num = g_icp_last.num;
    }
    /* 右缘投影(浮在页面上面的一层) + 面板底: 左边伸出屏外, 只看得到右侧两个圆角 */
    for(k = 1; k <= 12; k++) gfx_rrect_ring(x - 24 - k, -k, ICP_W + 24 + 2*k, SCR_H + 2*k, 22 + k, 0,0,0, (13-k)*9);
    if(!g_icp_img_ok) shell_icp_img_build();
    gfx_img_rr(g_icp_img, ICP_W, SCR_H, x, 0, 22);
    gfx_rrect_ring(x - 24, 0, ICP_W + 24, SCR_H, 22, 255,255,255, 22);
    /* 状态词 + 计时(Will: 状态字不用红, 浅灰就行) */
    if(ended) gfx_text_cy(x + 28, 70, T(STR_PH_ENDED), FS_BODY, V3_SEC);
    else      gfx_text_cy(x + 28, 70, shell_call_word(st), FS_BODY, V3_SEC);
    if(st == CALL_ACTIVE && act_ms != 0xFFFFFFFFu){
        char tb[12]; unsigned sec = act_ms / 1000u, mm = sec / 60u, ss = sec % 60u; int n = 0, w;
        if(mm >= 100u) mm = 99u;
        tb[n++] = (char)('0' + mm/10u); tb[n++] = (char)('0' + mm%10u); tb[n++] = ':';
        tb[n++] = (char)('0' + ss/10u); tb[n++] = (char)('0' + ss%10u); tb[n] = 0;
        w = gfx_text_w_s(tb, FS_BODY);
        gfx_text_cy(x + ICP_W - 28 - w, 70, tb, FS_BODY, V3_SEC);
    }
    /* 名字(大) / 号码 */
    if(named){
        gfx_text_lim_e(x + 28, gfx_cap_y(128, FS_TITLE), who, FS_TITLE, ICP_W - 52, GFX_ELL_AUTO, V3_INK);
        if(num[0]) gfx_text_lim_e(x + 28, gfx_cap_y(168, FS_BODY), num, FS_BODY, ICP_W - 52, GFX_ELL_AUTO, V3_SEC);
    } else if(num[0]) gfx_text_lim_e(x + 28, gfx_cap_y(128, FS_TITLE), num, FS_TITLE, ICP_W - 52, GFX_ELL_AUTO, V3_INK);
    else gfx_text_lim_e(x + 28, gfx_cap_y(128, FS_TITLE), T(STR_PH_UNKNOWN), FS_TITLE, ICP_W - 52, GFX_ELL_AUTO, V3_SEC);
    /* 呼叫等待: 另一路的号码(只提示; 接它用方向盘接听键) */
    if(wait >= 0){
        const char *wn = cl.number[wait][0] ? cl.number[wait] : T(STR_PH_UNKNOWN);
        gfx_text_cy(x + 28, 220, T(STR_PH_WAITING), FS_FOOT, V3_INK);
        gfx_text_lim_e(x + 28 + gfx_text_w_s(T(STR_PH_WAITING), FS_FOOT) + 10, gfx_cap_y(220, FS_FOOT), wn, FS_FOOT,
                       ICP_W - 66 - gfx_text_w_s(T(STR_PH_WAITING), FS_FOOT), GFX_ELL_AUTO, V3_SEC);
    }
    /* 按钮: 来电 = 拒绝 + 接听; 通话结束(滑出中) = 不画; 其余 = 居中挂断 */
    if(ended) return;
    if(st == CALL_RINGING){
        shell_icp_btn(x + ICP_DEC_CX, 0, ICON_HANDSET_END, PRESS_ID_ICP_DEC, STR_PH_DECLINE);
        shell_icp_btn(x + ICP_ACC_CX, 1, ICON_HANDSET_L,   PRESS_ID_ICP_ACC, STR_PH_ANSWER);
    } else {
        shell_icp_btn(x + ICP_MID_CX, 0, ICON_HANDSET_END, PRESS_ID_ICP_END, STR_PH_HANGUP);
    }
}

/* ════ SSP Pairing Modal (global overlay drawn above scene content) ════════════ */
#define PAIR_CW 460
#define PAIR_CH 268
#define PAIR_CX ((SCR_W-PAIR_CW)/2)
#define PAIR_CY ((SCR_H-PAIR_CH)/2-8)
#define PAIR_BTN_W 190
#define PAIR_BTN_H 46
#define PAIR_BTN_Y (PAIR_CY+PAIR_CH-PAIR_BTN_H-22)
#define PAIR_CANCEL_X (PAIR_CX+24)
#define PAIR_PAIR_X   (PAIR_CX+PAIR_CW-PAIR_BTN_W-24)
static void shell_pair_modal(u16_ *fb){
    int code=plat_bt_pair_code(); char cb[12];
    gfx_target(fb);
    gfx_rrect(PAIR_CX,PAIR_CY,PAIR_CW,PAIR_CH,18, V3_CARD2);
    gfx_rrect_ring(PAIR_CX,PAIR_CY,PAIR_CW,PAIR_CH,18, V3_RED,255);
    { const char *s=T(STR_BT_PAIRREQ); int w=gfx_text_w_s(s,FS_BODY);
      gfx_text_s(PAIR_CX+(PAIR_CW-w)/2, PAIR_CY+22, s, FS_BODY, V3_INK); }
    { const char *nm=plat_bt_pair_name(); int w=gfx_text_w_s(nm,FS_FOOT);
      gfx_text_s(PAIR_CX+(PAIR_CW-w)/2, PAIR_CY+54, nm, FS_FOOT, V3_SEC); }
    if(code>=0){
        int n=0,k,c=0; char t[12]; int v=code;
        if(v==0)t[c++]='0'; while(v){t[c++]=(char)('0'+v%10);v/=10;}
        while(c<6)t[c++]='0';                              /* 左补零到 6 位 */
        for(k=c-1;k>=0;k--)cb[n++]=t[k]; cb[n]=0;
        { int w=gfx_text_w_s(cb,FS_NUM); gfx_text_s(PAIR_CX+(PAIR_CW-w)/2, PAIR_CY+92, cb, FS_NUM, V3_INK); }
        { const char *h=T(STR_BT_PAIRMATCH); int w=gfx_text_w_s(h,FS_FOOT);
          gfx_text_s(PAIR_CX+(PAIR_CW-w)/2, PAIR_CY+158, h, FS_FOOT, V3_MUT); }
    } else {
        const char *h=T(STR_BT_PAIRMATCH); int w=gfx_text_w_s(h,FS_FOOT);
        gfx_text_s(PAIR_CX+(PAIR_CW-w)/2, PAIR_CY+112, h, FS_FOOT, V3_SEC);
    }
    if(shell_press_on(PRESS_ID_PAIR_NO)) gfx_rrect(PAIR_CANCEL_X, PAIR_BTN_Y, PAIR_BTN_W, PAIR_BTN_H, 12, V3_PRESSED(V3_CARD));
    else                           gfx_rrect(PAIR_CANCEL_X, PAIR_BTN_Y, PAIR_BTN_W, PAIR_BTN_H, 12, V3_CARD);
    gfx_rrect_ring(PAIR_CANCEL_X, PAIR_BTN_Y, PAIR_BTN_W, PAIR_BTN_H, 12, V3_LINE, 255);
    { const char *s=T(STR_CANCEL); int w=gfx_text_w_s(s,FS_BODY);
      gfx_text_cy(PAIR_CANCEL_X+(PAIR_BTN_W-w)/2, PAIR_BTN_Y+PAIR_BTN_H/2, s, FS_BODY, V3_INK); }
    if(shell_press_on(PRESS_ID_PAIR_OK)) gfx_rrect(PAIR_PAIR_X, PAIR_BTN_Y, PAIR_BTN_W, PAIR_BTN_H, 12, V3_PRESSED_SOLID(V3_RED));
    else                           gfx_rrect(PAIR_PAIR_X, PAIR_BTN_Y, PAIR_BTN_W, PAIR_BTN_H, 12, V3_RED);
    { const char *s=T(STR_BT_PAIR); int w=gfx_text_w_s(s,FS_BODY);
      gfx_text_cy(PAIR_PAIR_X+(PAIR_BTN_W-w)/2, PAIR_BTN_Y+PAIR_BTN_H/2, s, FS_BODY, 255,255,255); }
}

static void shell_draw_overlay(u16_ *fb, int a){
    int ow = OV_W, x0, y0 = OV_Y;
    gfx_target(fb);
    if(g_ov.kind == OV_NONE || a <= 0) return;
    /* toast 宽度按文字自适应(gauge 固定宽)。⚠️ 早先固定 300 宽 + 从左 24 起画,
     * 长文字直接溢出面板 —— 看起来像"文字被截断"。 */
    if(g_ov.kind == OV_TOAST){
        ow = gfx_text_w_s(g_ov.text,FS_TITLE) + 56;
        if(ow < 180) ow = 180;
        if(ow > SCR_W-80) ow = SCR_W-80;
    }
    x0 = (SCR_W - ow)/2;

    /* 背景压暗 —— 弹层不是"挤进空位", 是临时接管注意力。压暗随 alpha 一起进出。
     *
     * 🚨 只压**面板周围一圈**, 绝不整屏。台架实测(2026-08-05, 用户报"拧旋钮明显卡滞"):
     *   整屏压暗时压暗量随 alpha 变 ⇒ 每一帧全屏都跟影子不同 ⇒ 局部更新退化成整屏,
     *   日志实录 `搬行=233/480 上屏=62ms`(常态只有 27 行 / 8ms)。一次音量条 ≈ 2.3 个整屏。
     *   压暗的视觉作用本来也只在面板附近 —— 屏幕边角压不压 15% 根本看不出来。
     *   限制到面板 + 投影的包围盒后, 搬行数回到几十行。 */
    /* ★2026-09-23 Will: "背景有个方块" —— 旧实现两个毛病叠在一起:
     *   ① 压暗范围是直角矩形, 边缘一刀切;
     *   ② 直接在 5 位通道上乘再截断: 深色卡片(16,21,29)每通道只有 2~3 级, 2*217/255 截成 1
     *      ⇒ 不是压暗 15% 而是暗了一半, 方块边缘更扎眼。
     *   ⇒ 改成离面板越远压得越轻(OV_FEATHER px 内从最深平方渐隐到 0), 在 8 位上算、抖动回写(gfx_pack_d):
     *   平均值准、没有硬边。包围盒不变(面板 + OV_FEATHER), 盒内离面板够远的像素因子为 0 直接跳过、原样不动
     *   ⇒ 局部更新搬的行数和原来一样。渐隐因子按"到面板矩形距离的平方"查表(只算一次)。 */
    {
#define OV_FEATHER 40
        static unsigned char fall[OV_FEATHER*OV_FEATHER];
        static int fall_ok = 0;
        int yy, xx, d = a*38/255;                  /* 最深压 15% */
        int bx0 = x0 - OV_FEATHER,        bx1 = x0 + ow + OV_FEATHER;
        int by0 = y0 - OV_FEATHER,        by1 = y0 + OV_H + OV_FEATHER;
        if(!fall_ok){
            int d2, s16 = 0;                       /* s16 = sqrt(d2) * 16, 随 d2 单调增 */
            for(d2 = 0; d2 < OV_FEATHER*OV_FEATHER; d2++){
                int t;
                while((s16+1)*(s16+1) <= d2*256) s16++;
                t = OV_FEATHER*16 - s16;           /* 0..640 */
                fall[d2] = (unsigned char)(255 * t / (OV_FEATHER*16) * t / (OV_FEATHER*16));
            }
            fall_ok = 1;
        }
        if(bx0 < 0) bx0 = 0;  if(bx1 > SCR_W) bx1 = SCR_W;
        if(by0 < 0) by0 = 0;  if(by1 > SCR_H) by1 = SCR_H;
        for(yy=by0; yy<by1; yy++){
            u16_ *row = fb + yy*SCR_W;
            int dy = yy < y0 ? y0 - yy : (yy >= y0 + OV_H ? yy - (y0 + OV_H - 1) : 0);
            for(xx=bx0; xx<bx1; xx++){
                int dx = xx < x0 ? x0 - xx : (xx >= x0 + ow ? xx - (x0 + ow - 1) : 0);
                int d2 = dx*dx + dy*dy, f, inv, r, g, b;
                if(d2 >= OV_FEATHER*OV_FEATHER) continue;
                f = GFX_DIV255(fall[d2] * d);
                if(!f) continue;
                inv = 255 - f;
                gfx_unpack(row[xx], &r, &g, &b);
                r = GFX_DIV255(r*inv + 127); g = GFX_DIV255(g*inv + 127); b = GFX_DIV255(b*inv + 127);
                row[xx] = gfx_pack_d(xx, yy, r, g, b);
            }
        }
#undef OV_FEATHER
    }
    /* 投影: 面板外圈渐隐, 让它浮起来 */
    {
        int k;
        for(k=1;k<=10;k++)
            gfx_rrect_ring(x0-k, y0-k+3, ow+2*k, OV_H+2*k, 18+k, 0,0,0, a*(11-k)*4/255);
    }

    /* 面板(深色胶囊 + 细边) */
    gfx_rrect_a(x0, y0, ow, OV_H, 18, 22,27,38, a*235/255);
    gfx_rrect_ring(x0, y0, ow, OV_H, 18, 255,255,255, a*22/255);

    if(g_ov.kind == OV_GAUGE){
        int bx = x0+62, by = y0+OV_H/2-4, bw = ow-62-58, bh = 8;
        int pct = g_ov.maxval>0 ? g_ov.val*100/g_ov.maxval : 0;
        int fw;
        if(pct<0)pct=0; if(pct>100)pct=100;
        fw = bw*pct/100;
        shell_icon_speaker(x0+24, y0+OV_H/2-10, g_ov.icon==2, 233,237,244, a);
        gfx_pill_a(bx, by, bw, bh, 60,68,84, a*90/100);
        if(fw > bh) gfx_pill_a(bx, by, fw, bh, 233,178,74, a);
        /* 数值 */
        {
            char n[8]; int p=0, v=g_ov.val;
            if(v>=10){ n[p++]='0'+(v/10)%10; }
            n[p++]='0'+v%10; n[p]=0;
            gfx_text_a_cy(x0+ow-46, y0+OV_H/2, n, FS_TITLE, 243,245,249, a);
        }
    } else {
        gfx_text_a_cy(x0 + (ow - gfx_text_w_s(g_ov.text,FS_TITLE))/2, y0+OV_H/2, g_ov.text, FS_TITLE, 243,245,249, a);
    }
}

#endif /* SHELL_DRAW_C */
