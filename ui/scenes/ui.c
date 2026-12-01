/*
 * ui.c — PCM Studio · 控件层(**声明式行表**)
 *
 * 【一句话】场景不再画行, 场景**声明**行: 一个 UiRow 数组交给 ui_list(),
 *   它负责版式 / 绘制 / 登记命中区 / 开机自检。场景代码从"绘制调用"变成"数据"。
 *
 * 【为什么有这一层 —— 三个都是量出来的, 不是审美】
 *  ① 上下居中: 25 个调用点手写 `y + H/2 - 9` 这类魔法偏移。`-9` 只对 12px 那一档是对的,
 *     却被用在 14 个画 16px 的地方(偏低 3.5px), 而真正该用 -9 的两处是**碰巧**写对的。
 *     正确值 = cy - CAP[字号], CAP 是**从字库量出来的**(见 ui_metrics)。
 *     ⇒ 本层的所有文字入口**都不收 y**, 只收盒子。调用方连写错的机会都没有。
 *  ② 画/点分家: 同一个矩形在两处各写一遍(radio 的预设格、phone 的清除键、
 *     settings 第 4 行的按钮)。⇒ 本层**先登记再返回矩形**: 你拿不到矩形, 除非命中区已经登记好。
 *  ③ 颜色宏是三个逗号值, 塞不进三元 ⇒ 每个"选中/未选"都被拆成三条并行三元。
 *     ⇒ 本层只收 UiTone(一个枚举, 三元合法), 颜色表是全树唯一一处展开颜色宏的地方。
 *
 * 【不做什么】不做保留树、不做 diff、不做分配、不做布局求解器。
 *   一帧之内: 算矩形 -> 登记 -> 画。每帧从头来一遍, 和现在一模一样。
 *
 * 【包含顺序】gfx.c -> **ui.c** -> shell_draw.c -> pcm_shell.c。
 *   shell_draw.c 顶上 #include "../scenes/ui.c" 即可(它已经在 include v3_theme.h)。
 */
#ifndef STUDIO_UI_C
#define STUDIO_UI_C

#include "gfx.c"
#include "v3_theme.h"
#include "../sys/pcm_i18n.h"   /* T() —— 行表里存的是 STR_*, 不是字符串 */

/* ══════════════════════════════════════════════════════════════════════
 * §1 字阶: **枚举, 不是像素数**
 * ════════════════════════════════════════════════════════════════════ */
/* 🚨 本层所有文字入口收的是 UiSize, 不是 sc16。
 *   scene_source.c:163 曾写 `gfx_text_cy(..., 7, ...)` —— 一个裸整数, 解析成 10px
 *   从 12px 档重采样, 于是版本号在音源页比别的页又小又糊, 而 lint ⑩ 只认 `TS(数字)`,
 *   看不见裸整数。收成枚举之后这一类整个不存在。 */
typedef enum { UI_FOOT = 0, UI_BODY, UI_TITLE, UI_NUM, UI_BIG, UI_SIZE_N } UiSize;
static const short UI_SC16[UI_SIZE_N] = { FS_FOOT, FS_BODY, FS_TITLE, FS_NUM, FS_BIG };

/* ══════════════════════════════════════════════════════════════════════
 * §2 度量: 字号 -> 中心线到行顶的距离。**量出来的, 不是抄的**
 * ════════════════════════════════════════════════════════════════════ */
/* 这张表就是那 3px 的解药。y_top = cy - UI_CAP[字号]。
 * 对 studio_v3.fnt 量出来是 { 9, 13, 19, 32, 57 } —— 下面 UI_CAP_DOC 写着这五个数,
 * 而 ui_metrics() 每次字库换代都会**重量一遍并比对**: 对不上就 plat_log 报警。
 * ⇒ 换字库 / 重烤字阶时, 这里不会悄悄地错, 会当场喊。
 * (构建期还有一道: tools/build.sh 的 lint ⑫ 直接拿 studio_v3.fnt 算一遍比 UI_CAP_DOC。) */
static const short UI_CAP_DOC[UI_SIZE_N] = { 9, 13, 19, 32, 57 };
static short g_ui_cap[UI_SIZE_N];      /* cy -> y_top 的距离 */
static short g_ui_caph[UI_SIZE_N];     /* 大写字高(图标按它做高, 别再读 SF_ASC) */
static int   g_ui_cap_gen = -1;        /* 已量到的字库代号 */

/* 🚨 **只有 gfx.c 能读 SF_* 那些全局。**
 *   shell_draw.c 的 SB_ASC/SB_ICY/SB_ICON 就是宏套着 SFONT_ASC(= 当前档的 asc, 会跟着
 *   上一次画字切档而变)。实测状态栏蓝牙图标会在 6/8/12/21/38px 之间跳, 取决于你从哪一页
 *   进来; 字库刚加载那一帧是 38px 画在 y=15(截在屏幕外)。
 *   ⇒ 要字体度量就走这里, 它内部走 gfx_cap_y/gfx_cap_bottom(那两个会自己选档再还原)。 */
static void ui_metrics(void){
    int k;
    if(SFONT_NG == 0) return;                 /* 字库还没到: 先别量, 量出来是默认值 */
    if(g_ui_cap_gen == gfx_font_gen) return;  /* 已量过这一代 */
    for(k = 0; k < UI_SIZE_N; k++){
        int sc  = UI_SC16[k];
        int top = -gfx_cap_y(0, sc);          /* = H->yo + H->h/2 */
        int bot =  gfx_cap_bottom(0, sc);     /* = H->yo + H->h   */
        g_ui_cap[k]  = (short)top;
        g_ui_caph[k] = (short)(2*(bot - top));
        if(top != UI_CAP_DOC[k])
            plat_log("‼️ [ui] 字库度量和 UI_CAP_DOC 对不上 —— 行内文字会整体偏移, 去改 UI_CAP_DOC\n");
    }
    g_ui_cap_gen = gfx_font_gen;
}
/* 中心线 cy 上、字号 sz 的**行顶 y**。本层之外没人需要它。 */
static int ui_cap_top(int cy, UiSize sz){ ui_metrics(); return cy - g_ui_cap[sz]; }
/* 该字号的大写字高(图标高度、分隔线间距按它算) */
static int ui_cap_h(UiSize sz){ ui_metrics(); return g_ui_caph[sz]; }

/* ══════════════════════════════════════════════════════════════════════
 * §3 语气与表面: **全树唯一一处展开颜色宏**
 * ════════════════════════════════════════════════════════════════════ */
/* 🚨 `V3_INK` 展开是 `242,245,249` 三个逗号值, 逗号优先级最低 ⇒ 塞进三元会静默画错色
 *   (2026-09-19 的蓝色 "connected"、scene_boot 那个青色亮点都是这么来的)。
 *   下面这两张表是**唯一**合法的展开位置(花括号初值里逗号是分隔符, 不是运算符)。
 *   出了这张表, 全层只传 UiTone/UiSurf —— 它们是 int, 三元随便写。 */
typedef enum { UI_INK = 0, UI_SEC, UI_MUT, UI_ACC, UI_ON, UI_TONE_N } UiTone;
static const unsigned char UI_RGB[UI_TONE_N][3] = {
    { V3_INK }, { V3_SEC }, { V3_MUT }, { V3_RED }, { 255,255,255 }
};
typedef enum { UI_CARD = 0, UI_SEL, UI_ACCENT, UI_GHOST, UI_SURF_N } UiSurf;
static const unsigned char UI_FILL[UI_SURF_N][3] = { { V3_CARD }, { V3_CARD2 }, { V3_RED }, { V3_CARD } };
static const unsigned char UI_RING[UI_SURF_N][3] = { { V3_LINE }, { V3_LINE }, { V3_RED }, { V3_LINE } };
static const unsigned char UI_DIV [UI_SURF_N][3] = { { V3_LINE }, { V3_ONEDGE }, { V3_ONEDGE }, { V3_LINE } };
/* 各表面画不画描边 / 画不画左侧红条 */
static const unsigned char UI_HASRING[UI_SURF_N] = { 1, 0, 0, 0 };
static const unsigned char UI_HASBAR [UI_SURF_N] = { 0, 1, 0, 0 };

/* ══════════════════════════════════════════════════════════════════════
 * §4 矩形 + 文字: **没有 y 参数的文字入口**
 * ════════════════════════════════════════════════════════════════════ */
typedef struct { short x, y, w, h; } UiRect;

enum { UI_LEFT = 0, UI_MID, UI_RIGHT };      /* 横向对齐; 纵向**永远**是大写字高居中 */

static UiRect ui_rect(int x, int y, int w, int h){
    UiRect r; r.x=(short)x; r.y=(short)y; r.w=(short)w; r.h=(short)h; return r;
}
static UiRect ui_inset(UiRect r, int dx, int dy){
    return ui_rect(r.x+dx, r.y+dy, r.w-2*dx, r.h-2*dy);
}
static int ui_in(UiRect r, int x, int y){
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
static int ui_vis(UiRect r){ return gfx_hit(r.x, r.y, r.x + r.w, r.y + r.h); }

/* 在盒子里画一段字。
 * 🚨 **没有 y 参数, 而且不会有。** 纵向由 box + 字号唯一决定(ui_cap_top),
 *   这就是那 3px 的结构性修法 —— 不是换个更好的魔法数, 是把这个决定从调用点拿走。
 * · 横向 align = UI_LEFT/UI_MID/UI_RIGHT —— 右对齐再也不用手写 `x+w-gfx_text_w_s(...)`(15 处)。
 * · 宽度不够自动截省略号(走 gfx_text_lim_s), 顺手关掉"笔画被切一半"那一类。
 * 返回墨迹右边界(想接着画单位/图标时用)。 */
static int ui_text(UiRect box, int align, UiSize sz, UiTone tone, const char *s){
    int sc, w, x, y;
    if(!s || !s[0] || box.w <= 0) return box.x;
    sc = UI_SC16[sz];
    w  = gfx_text_w_s(s, sc);
    if(w > box.w) w = box.w;
    x = box.x;
    if(align == UI_MID)        x = box.x + (box.w - w)/2;
    else if(align == UI_RIGHT) x = box.x + box.w - w;
    y = ui_cap_top(box.y + box.h/2, sz);
    return gfx_text_lim_s(x, y, s, sc, box.w, UI_RGB[tone][0], UI_RGB[tone][1], UI_RGB[tone][2]);
}
/* 文案 id 版(行表里存的都是 id, 换语言当场生效) */
static int ui_text_id(UiRect box, int align, UiSize sz, UiTone tone, int str){
    return ui_text(box, align, sz, tone, T(str));
}
/* 一块面板(卡片/按钮/弹窗)。选中态的红左条**由圆角算出来**, 不再每处手调:
 *   inset = rad - 3。今天三处是 9/18/12 配 rad 12/18/14, 各调各的。 */
static void ui_panel(UiRect b, UiSurf s, int rad){
    if(s == UI_GHOST) return;
    gfx_rrect(b.x, b.y, b.w, b.h, rad, UI_FILL[s][0], UI_FILL[s][1], UI_FILL[s][2]);
    if(UI_HASRING[s])
        gfx_rrect_ring(b.x, b.y, b.w, b.h, rad, UI_RING[s][0], UI_RING[s][1], UI_RING[s][2], 255);
    if(UI_HASBAR[s]){
        int ins = rad - 3; if(ins < 2) ins = 2;
        gfx_rect(b.x, b.y + ins, 3, b.h - 2*ins, V3_RED);
    }
}
/* 一条分隔线(终于用上 V3_ONEDGE: 选中卡片里的线要比普通卡片的暖一档) */
static void ui_rule(UiRect b, UiSurf s){
    gfx_rect(b.x, b.y, b.w, 1, UI_DIV[s][0], UI_DIV[s][1], UI_DIV[s][2]);
}
/* 焦点框: 一个内缩规则, 一个圆角规则。今天是 4/3/9 三种内缩、22/12/8 三种圆角。 */
static void ui_focus_ring(UiRect b, int rad){
    gfx_rrect_ring(b.x-3, b.y-3, b.w+6, b.h+6, rad+3, V3_INK, 255);
}

/* ══════════════════════════════════════════════════════════════════════
 * §5 行描述符: 场景声明的那个"数据"
 * ════════════════════════════════════════════════════════════════════ */
typedef enum {
    UI_R_BLANK = 0,   /* 占位: 占一格, 什么都不画, 不可点 */
    UI_R_LABEL,       /* 标签 */
    UI_R_VALUE,       /* 标签 + 右侧值 */
    UI_R_TOGGLE,      /* 标签 + 开关 */
    UI_R_SLIDER,      /* 标签 + [-] 轨道 [+] 值 */
    UI_R_SEGMENT,     /* 标签 + N 个选项(每个**单独可点**) */
    UI_R_BUTTON       /* 整行一个按钮, 文字居中 */
} UiRowKind;

/* 行标志 */
#define UI_F_OFF   0x01   /* 禁用: 灰掉, **一个命中区都不登记** */
#define UI_F_SEL   0x02   /* 选中: 表面换成 UI_SEL(带红左条) */
#define UI_F_MORE  0x04   /* 右侧 › 尖角(未选中时显示) */

/* 🚨 **结构体本身就是 API**, 下面那些 ui_row_* 只是常见形状的速记。
 *   要设备名当标签(不是 STR_*)、要自定义图标, 直接写字段就行:
 *     r[n] = ui_row_value(0, s, UI_ACC);  r[n].ltext = dev_name;  r[n].icon = ICON_BT;  n++;
 *   这比再造六个构造函数便宜, 也比给引擎加一堆开关便宜。 */
typedef struct {
    unsigned char kind;     /* UI_R_* */
    unsigned char flags;    /* UI_F_* */
    unsigned char icon;     /* 0 = 无前导图标; 否则场景自己的图标号(经 ui_icon_fn 回调画) */
    unsigned char tone;     /* 标签语气(UI_F_OFF 会强制成 UI_MUT) */
    unsigned char vtone;    /* 值的语气 */
    unsigned char surf;     /* 仅 UI_R_BUTTON: 按钮表面 */
    short label;            /* 标签 STR_*; <0 -> 用 ltext */
    short id;               /* **场景自己的身份**: CFG_* 或动作号。0 = 不可点 */
    const char *ltext;      /* label<0 时的标签(设备名这种非 STR_*) */
    const char *vtext;      /* 右侧值文本 */
    short v, vmax, vmid;    /* 开关 on / 滑块 值,量程,中点(<0=不显示带符号) / 分段 当前,个数,0 */
    const short *opt;       /* 分段的 STR_* 数组(vmax 个) */
} UiRow;

static UiRow ui_row_blank(void){
    UiRow r; r.kind=UI_R_BLANK; r.flags=0; r.icon=0; r.tone=UI_INK; r.vtone=UI_MUT;
    r.surf=UI_CARD; r.label=0; r.id=0; r.ltext=0; r.vtext=0; r.v=0; r.vmax=0; r.vmid=-1; r.opt=0;
    return r;
}
static UiRow ui_row_label(int label, int id){
    UiRow r = ui_row_blank(); r.kind=UI_R_LABEL; r.label=(short)label; r.id=(short)id; return r;
}
static UiRow ui_row_value(int label, const char *val, UiTone vt){
    UiRow r = ui_row_blank(); r.kind=UI_R_VALUE; r.label=(short)label;
    r.vtext=val; r.vtone=(unsigned char)vt; return r;
}
static UiRow ui_row_toggle(int label, int id, int on){
    UiRow r = ui_row_blank(); r.kind=UI_R_TOGGLE; r.label=(short)label;
    r.id=(short)id; r.v=(short)(on!=0); return r;
}
static UiRow ui_row_slider(int label, int id, int val, int max, int mid){
    UiRow r = ui_row_blank(); r.kind=UI_R_SLIDER; r.label=(short)label; r.id=(short)id;
    r.v=(short)val; r.vmax=(short)max; r.vmid=(short)mid; r.vtone=UI_SEC; return r;
}
static UiRow ui_row_segment(int label, int id, const short *opts, int nopt, int cur){
    UiRow r = ui_row_blank(); r.kind=UI_R_SEGMENT; r.label=(short)label; r.id=(short)id;
    r.opt=opts; r.vmax=(short)nopt; r.v=(short)cur; return r;
}
static UiRow ui_row_button(int label, int id, UiSurf surf){
    UiRow r = ui_row_blank(); r.kind=UI_R_BUTTON; r.label=(short)label; r.id=(short)id;
    r.surf=(unsigned char)surf; r.tone=(surf==UI_ACCENT)?UI_ON:UI_INK; return r;
}
/* 🚨 **未接通的项专用**: 灰掉 + 右侧写明原因 + **一个命中区都不登记**。
 *   今天"禁用"只是把颜色调灰, 命中区照登记 —— scene_settings 的四个 EQ 行就是这样:
 *   画成禁用态, 而 settings_event 仍按 r<4 去写 CFG_BASS…, 而且因为 0 行插了只读的
 *   功放类型行, 整张 SK[] 表还错位一格(点"低音"写的是高音)。走这个修饰符就不可能发生。 */
static UiRow ui_row_off(UiRow r, int note_str){
    r.flags |= UI_F_OFF; r.id = 0; r.vtext = T(note_str); r.vtone = UI_MUT; r.tone = UI_MUT;
    if(r.kind == UI_R_SLIDER || r.kind == UI_R_TOGGLE || r.kind == UI_R_SEGMENT) r.kind = UI_R_VALUE;
    return r;
}

/* ══════════════════════════════════════════════════════════════════════
 * §6 列表几何
 * ════════════════════════════════════════════════════════════════════ */
/* cols>1 = 网格(电话键盘 3×4 / 收音机 6 预设 / 音源 3 卡)。
 * 格子位置只有这一个公式(scene_radio 今天在 render 和 event 里各写了一遍)。 */
typedef struct {
    short x, y;            /* 第一格左上 */
    short w, h;            /* 一格宽高 */
    short step;            /* 行距(格高 + 竖间隙) */
    short cols, colstep;   /* 列数 / 列距; cols<=1 时 colstep 无用 */
    unsigned char surf;    /* 基础表面(UI_GHOST = 只有选中才画底, 左栏分类就是这样) */
    unsigned char rad;     /* 圆角 */
} UiList;

static UiRect ui_cell(const UiList *L, int i){
    int c = (L->cols > 1) ? (i % L->cols) : 0;
    int r = (L->cols > 1) ? (i / L->cols) : i;
    return ui_rect(L->x + c * L->colstep, L->y + r * L->step, L->w, L->h);
}

/* ── 行内版式常量: **一处定义。** 今天 18/50/16/20/4 五种内缩散在 25 个地方 ── */
#define UI_PAD      18    /* 行内左右内缩 */
#define UI_RAD      12    /* 行/按钮圆角 */
#define UI_ICON_DX  26    /* 前导图标中心距行左 */
#define UI_ICON_W   32    /* 有图标时标签右移 */
#define UI_SW_W     48    /* 开关 */
#define UI_SW_H     27
#define UI_STEP_W   28    /* 滑块 [-]/[+] */
#define UI_STEP_H   28
#define UI_SL_VAL   30    /* 滑块数值槽 */
#define UI_SL_GAP    8
#define UI_SL_TRK  110    /* 轨道 */
#define UI_SEG_MAX   4    /* 一行最多几个分段 */

/* 一行里所有子矩形的**唯一出处**: ui_row_draw 和 ui_row_cells 都只从这儿取。
 * 这就是"画和点不可能分家"的机制 —— 两边没有第二条算矩形的路。 */
typedef struct {
    UiRect box, icon, label, val, acc, dec, inc, trk;
    UiRect seg[UI_SEG_MAX];
    short  nseg;
} UiRowGeom;

static void ui_row_geom(const UiList *L, const UiRow *r, int i, UiRowGeom *g){
    int lx, rx, k;
    g->box   = ui_cell(L, i);
    lx       = g->box.x + UI_PAD;
    rx       = g->box.x + g->box.w - UI_PAD;      /* 右基准线 */
    g->icon  = ui_rect(g->box.x + UI_ICON_DX - 10, g->box.y + g->box.h/2 - 10, 20, 20);
    if(r->icon) lx = g->box.x + UI_PAD + UI_ICON_W;
    g->acc = g->dec = g->inc = g->trk = ui_rect(0,0,0,0);
    g->nseg = 0;
    switch(r->kind){
    case UI_R_TOGGLE:
        g->acc = ui_rect(rx - UI_SW_W, g->box.y + (g->box.h - UI_SW_H)/2, UI_SW_W, UI_SW_H);
        g->val = ui_rect(lx, g->box.y, g->acc.x - 8 - lx, g->box.h);
        g->label = ui_rect(lx, g->box.y, g->acc.x - 8 - lx, g->box.h);
        break;
    case UI_R_SLIDER: {
        int vx = rx - UI_SL_VAL;
        int px = vx - 10 - UI_STEP_W;                       /* [+] */
        int tx = px - UI_SL_GAP - UI_SL_TRK;                /* 轨道 */
        int mx = tx - UI_SL_GAP - UI_STEP_W;                /* [-] */
        int cy = g->box.y + g->box.h/2;
        g->val = ui_rect(vx, g->box.y, UI_SL_VAL, g->box.h);
        g->inc = ui_rect(px, cy - UI_STEP_H/2, UI_STEP_W, UI_STEP_H);
        g->trk = ui_rect(tx, cy - 3, UI_SL_TRK, 6);
        g->dec = ui_rect(mx, cy - UI_STEP_H/2, UI_STEP_W, UI_STEP_H);
        g->label = ui_rect(lx, g->box.y, mx - 8 - lx, g->box.h);
        break; }
    case UI_R_SEGMENT: {
        int n = r->vmax, wsep = gfx_text_w_s("  ", UI_SC16[UI_FOOT]), tot = 0, x;
        if(n > UI_SEG_MAX) n = UI_SEG_MAX;
        for(k = 0; k < n; k++){
            int w = gfx_text_w_s(T(r->opt[k]), UI_SC16[UI_FOOT]);
            g->seg[k] = ui_rect(0, g->box.y, w, g->box.h);
            tot += w + (k ? wsep : 0);
        }
        x = rx - tot;
        for(k = 0; k < n; k++){ g->seg[k].x = (short)x; x += g->seg[k].w + wsep; }
        g->nseg  = (short)n;
        g->val   = ui_rect(rx - tot, g->box.y, tot, g->box.h);
        g->label = ui_rect(lx, g->box.y, g->val.x - 8 - lx, g->box.h);
        break; }
    case UI_R_BUTTON:
        g->label = ui_rect(g->box.x, g->box.y, g->box.w, g->box.h);   /* 居中 */
        g->val   = ui_rect(0,0,0,0);
        break;
    default: {                                     /* LABEL / VALUE / BLANK */
        int vw = r->vtext ? gfx_text_w_s(r->vtext, UI_SC16[UI_FOOT]) : 0;
        if(vw > (rx - lx)/2 + 40) vw = (rx - lx)/2 + 40;
        g->val   = ui_rect(rx - vw, g->box.y, vw, g->box.h);
        g->label = ui_rect(lx, g->box.y, (vw ? g->val.x - 8 : rx) - lx, g->box.h);
        break; }
    }
}

/* ══════════════════════════════════════════════════════════════════════
 * §7 命中登记表: **画的时候登记, 点的时候查**
 * ════════════════════════════════════════════════════════════════════ */
/* 这是整套设计的核心: 场景**拿不到矩形, 除非命中区已经登记好**(ui_slot 见下)。
 * 于是"画在这儿、点在那儿"不再是纪律问题, 是写不出来。
 *
 * 一帧的生命周期(由外壳驱动, 场景不用管):
 *   pcm_shell.c 在 sc->render() 之前调 ui_frame_begin(sc->id);
 *   场景 render 里每个 ui_list()/ui_slot() 往表里追加格子;
 *   场景 on_event 里 ui_hit() 查**上一帧画出来的那些格子** —— 也就是用户真正看到的东西。
 * ⚠️ 裁剪重绘(局部)下**照样登记**: 登记在 ui_vis() 判断之前, 只有画被跳过。
 *    否则局部重绘一次就会把裁剪框外的控件点没了。 */
enum { UI_P_BODY = 1, UI_P_SWITCH, UI_P_DEC, UI_P_INC, UI_P_SEG, UI_P_VALUE };

typedef struct {
    short x, y, w, h;
    short part;      /* UI_P_* */
    short arg;       /* 分段序号 k / 其它 0 */
    short id;        /* 行描述符里的 id: CFG_* 或动作号 */
    short row;       /* 行下标 */
} UiCell;

#define UI_MAX_CELLS 96
static UiCell g_ui_cells[UI_MAX_CELLS];
static int    g_ui_ncell = 0;
static int    g_ui_modal = 0;        /* >=0: 只有下标 >= 它的格子可点, 外面的一律吞掉 */
static const char *g_ui_owner = 0;   /* 这一帧是哪个场景画的 —— 换页后陈表不许被点 */
static int    g_ui_over = 0;

static void ui_frame_begin(const char *scene_id){
    g_ui_ncell = 0; g_ui_modal = -1; g_ui_owner = scene_id; g_ui_over = 0;
}
/* 模态: 在画弹窗**之前**调一次。之后登记的格子才可点, 之前的全部作废,
 * 而且没命中也不会漏到下面去(ui_hit 返回 -1 = "吞掉")。 */
static void ui_modal_begin(void){ g_ui_modal = g_ui_ncell; }

static void ui_add_cell(UiRect b, int part, int arg, int id, int row){
    UiCell *c;
    if(b.w <= 0 || b.h <= 0) return;
    if(g_ui_ncell >= UI_MAX_CELLS){
        if(!g_ui_over){ g_ui_over = 1; plat_log("‼️ [ui] 命中表满了 —— 后面的控件点不动, 调大 UI_MAX_CELLS\n"); }
        return;
    }
    c = &g_ui_cells[g_ui_ncell++];
    c->x=b.x; c->y=b.y; c->w=b.w; c->h=b.h;
    c->part=(short)part; c->arg=(short)arg; c->id=(short)id; c->row=(short)row;
}

/* 🔑 **自己画内容、但把命中交给引擎。**
 *   返回格子的矩形, 同时登记它。音源卡/收音机预设/唱片封面这类"内容是定制的"就用它:
 *     UiRect b = ui_slot(&SRC_GRID, i, ACT_SRC + i);
 *     ...在 b 里随便画...
 *   你**没有别的办法拿到 b** ⇒ 画了就一定登记过, 登记的就一定是画的那块。 */
static UiRect ui_slot(const UiList *L, int i, int id){
    UiRect b = ui_cell(L, i);
    ui_add_cell(b, UI_P_BODY, 0, id, i);
    return b;
}
/* 不在列表里的单独一块(状态栏齿轮、返回箭头)。同样是"先登记再给你矩形"。 */
static UiRect ui_slot_rect(UiRect b, int id){ ui_add_cell(b, UI_P_BODY, 0, id, -1); return b; }

typedef struct { short row, part, arg, id; } UiHit;

/* 返回 1 = 命中(out 有效) / 0 = 没命中 / **-1 = 模态吞掉**(场景应当 return 1, 什么都别做)。
 * 倒着找 = 后画的在上面(画家顺序), 和眼睛看到的一致。 */
static int ui_hit(int x, int y, UiHit *out){
    int i, lo = (g_ui_modal >= 0) ? g_ui_modal : 0;
    for(i = g_ui_ncell - 1; i >= lo; i--){
        UiCell *c = &g_ui_cells[i];
        if(x >= c->x && x < c->x + c->w && y >= c->y && y < c->y + c->h){
            out->row=c->row; out->part=c->part; out->arg=c->arg; out->id=c->id;
            return 1;
        }
    }
    return (g_ui_modal >= 0) ? -1 : 0;
}

/* 自检: **每个登记过的格子都必须点得到**(在它自己的范围里至少有一个点回查是它)。
 *
 * 这一层里"画在这儿、点在那儿"已经不可能发生(矩形只有一个来源), 所以自检剩下的唯一职责是
 * **遮挡**: 后画的东西把先画的整个盖住 —— 屏幕上看得见, 手指点不着。
 * 🚨 不能拿"中心点回查是不是自己"当判据: 滑块行的行本体正中就坐着 [-] 按钮,
 *   中心点回查当然是 [-]。这不是 bug(两者 id 相同, 点哪儿都对)。**正确的判据是"有没有一处点得到"。**
 *   (我第一版就是写成中心点判据, 一跑就误报 —— 留着这段话, 免得有人再"修"回去。)
 *
 * 🚨 由外壳在换页后的第一帧自动跑 —— 场景不用再各写一个 *_enter 自检, 而且它覆盖**每一个**
 *   登记过的格子。手写的那五个自检都只覆盖作者想起来的那几个:
 *   scene_phone 查了 12 个键 + 2 个动作键, 漏掉的正好是唯一有手写几何的"清除"键(而它确实是错的);
 *   scene_settings 只查 0..3 行, 而第 4 行那个全宽按钮的矩形在事件里是**另写一遍**的;
 *   scene_radio / scene_aux 一个自检都没有, 而 radio 正是唯一把格子公式抄了两遍的页面。 */
static void ui_selfcheck(void){
    static const unsigned char PX[5] = { 8, 25, 50, 75, 92 };
    static const unsigned char PY[3] = { 25, 50, 75 };
    int i, k, lo = (g_ui_modal >= 0) ? g_ui_modal : 0;
    UiHit h;
    for(i = lo; i < g_ui_ncell; i++){
        UiCell *c = &g_ui_cells[i];
        int ok = 0;
        for(k = 0; k < 15 && !ok; k++){
            int x = c->x + c->w * PX[k % 5] / 100;
            int y = c->y + c->h * PY[k / 5] / 100;
            if(ui_hit(x, y, &h) == 1 && h.row == c->row && h.part == c->part && h.arg == c->arg) ok = 1;
        }
        if(!ok){
            char m[16];
            m[0]='r'; m[1]=(char)('0'+(c->row<0?0:c->row)%10);
            m[2]='p'; m[3]=(char)('0'+c->part%10);
            m[4]='a'; m[5]=(char)('0'+c->arg%10); m[6]='\n'; m[7]=0;
            plat_log("‼️ [ui] 自检: 有控件被上面的东西盖死了, 画得出来点不着 ");
            plat_log(m);
        }
    }
}

/* ══════════════════════════════════════════════════════════════════════
 * §8 绘制
 * ════════════════════════════════════════════════════════════════════ */
/* 前导图标由场景提供(蓝牙符文/分类图标都是场景自己的事), 引擎只给中心点和颜色。 */
typedef void (*UiIconFn)(int icon, int cx, int cy, int r, int g, int b);
static UiIconFn g_ui_icon = 0;
static void ui_icon_fn(UiIconFn f){ g_ui_icon = f; }

static void ui_switch(UiRect b, int on){
    int rad = b.h/2;
    gfx_rrect(b.x, b.y, b.w, b.h, rad, on?226:36, on?6:45, on?42:59);
    if(on) gfx_circle(b.x + b.w - rad, b.y + rad, rad-3, 255,255,255);
    else   gfx_circle(b.x + rad,       b.y + rad, rad-3, 124,136,160);
}
static void ui_stepper(UiRect b, int plus){
    gfx_rrect(b.x, b.y, b.w, b.h, 8, V3_CARD2);
    gfx_rect(b.x + 8, b.y + b.h/2 - 1, b.w - 16, 2, V3_INK);
    if(plus) gfx_rect(b.x + b.w/2 - 1, b.y + b.h/2 - 7, 2, 14, V3_INK);
}
static void ui_track(UiRect b, int val, int max){
    int fw = max > 0 ? b.w * val / max : 0;
    if(fw < 0) fw = 0; if(fw > b.w) fw = b.w;
    gfx_rrect(b.x, b.y, b.w, b.h, b.h/2, V3_LINE);
    if(fw > 0) gfx_rrect(b.x, b.y, fw, b.h, b.h/2, V3_RED);
    gfx_circle(b.x + fw, b.y + b.h/2, 7, 255,255,255);
}
static void ui_chevron(UiRect b){
    int ax = b.x + b.w - 20, ay = b.y + b.h/2;
    float a[4], c[4];
    a[0]=(float)(ax-3); a[1]=(float)(ay-5); a[2]=(float)(ax+3); a[3]=(float)ay;
    c[0]=(float)(ax+3); c[1]=(float)ay;     c[2]=(float)(ax-3); c[3]=(float)(ay+5);
    gfx_shape(a,2,2.0f,0,0,V3_MUT,200); gfx_shape(c,2,2.0f,0,0,V3_MUT,200);
}
/* int -> 十进制(免 libc)。带符号显示用在滑块的"相对中点"值上。 */
static void ui_itoa(int v, char *b){
    int n=0,j,c=0; char t[12];
    if(v < 0){ b[n++]='-'; v = -v; }
    if(v==0) t[c++]='0';
    while(v){ t[c++]=(char)('0'+v%10); v/=10; }
    for(j=c-1;j>=0;j--) b[n++]=t[j];
    b[n]=0;
}

/* 一行: 先登记命中区(裁剪外也登记), 再画(裁剪外跳过)。 */
static void ui_row_one(const UiList *L, const UiRow *r, int i){
    UiRowGeom g;
    UiSurf surf;
    UiTone lt, vt;
    int k, off = (r->flags & UI_F_OFF) != 0;

    if(r->kind == UI_R_BLANK) return;
    ui_row_geom(L, r, i, &g);

    /* ---- ① 登记(**先于任何可见性判断**) ----
     * 🚨 登记顺序 = 绘制顺序 = 画家顺序: 先整行, 再配件。ui_hit 倒着找 ⇒ 配件压在行上面,
     *   和眼睛看到的一致。写反了的话 [-]/[+] 会被行本体吃掉 —— ui_selfcheck 当场就报
     *   (我第一版正是写反的, 自检抓到了)。 */
    if(!off && r->id){
        ui_add_cell(g.box, UI_P_BODY, 0, r->id, i);
        switch(r->kind){
        case UI_R_SLIDER:
            /* arg = 量程 ⇒ 事件里夹逼不用再抄一遍 maxv(今天 settings_event 写死 0..8 / 0..9) */
            ui_add_cell(g.dec, UI_P_DEC, r->vmax, r->id, i);
            ui_add_cell(g.inc, UI_P_INC, r->vmax, r->id, i);
            break;
        case UI_R_SEGMENT:
            for(k = 0; k < g.nseg; k++)
                ui_add_cell(ui_inset(g.seg[k], -6, 0), UI_P_SEG, k, r->id, i);
            break;
        case UI_R_TOGGLE:
            ui_add_cell(g.acc, UI_P_SWITCH, 0, r->id, i);
            break;
        default:
            break;
        }
    }
    /* 🚨 登记在前, 可见性在后。局部重绘时裁剪框外的行**不画但仍可点**。 */
    if(!ui_vis(g.box)) return;

    /* ---- ② 画 ---- */
    surf = (r->kind == UI_R_BUTTON) ? (UiSurf)r->surf
         : (r->flags & UI_F_SEL)    ? UI_SEL
         : (UiSurf)L->surf;
    ui_panel(g.box, surf, L->rad);

    lt = off ? UI_MUT : (UiTone)r->tone;
    vt = off ? UI_MUT : (UiTone)r->vtone;

    if(r->icon && g_ui_icon)
        g_ui_icon(r->icon, g.icon.x + 10, g.icon.y + 10,
                  UI_RGB[lt][0], UI_RGB[lt][1], UI_RGB[lt][2]);

    if(r->kind == UI_R_BUTTON){
        if(r->label >= 0) ui_text_id(g.label, UI_MID, UI_BODY, lt, r->label);
        else              ui_text(g.label, UI_MID, UI_BODY, lt, r->ltext);
    } else {
        if(r->label >= 0 && !r->ltext) ui_text_id(g.label, UI_LEFT, UI_BODY, lt, r->label);
        else                           ui_text(g.label, UI_LEFT, UI_BODY, lt, r->ltext);
    }

    switch(r->kind){
    case UI_R_VALUE:
        ui_text(g.val, UI_RIGHT, UI_FOOT, vt, r->vtext);
        break;
    case UI_R_TOGGLE:
        ui_switch(g.acc, r->v);
        break;
    case UI_R_SLIDER: {
        char b[12];
        ui_stepper(g.dec, 0);
        ui_track(g.trk, r->v, r->vmax);
        ui_stepper(g.inc, 1);
        if(r->vmid >= 0){ int d = r->v - r->vmid;
            if(d > 0){ b[0]='+'; ui_itoa(d, b+1); } else ui_itoa(d, b); }
        else ui_itoa(r->v, b);
        ui_text(g.val, UI_RIGHT, UI_FOOT, vt, b);
        break; }
    case UI_R_SEGMENT:
        for(k = 0; k < g.nseg; k++)
            ui_text_id(g.seg[k], UI_LEFT, UI_FOOT, (k == r->v) ? UI_ON : UI_MUT, r->opt[k]);
        break;
    default:
        if(r->vtext) ui_text(g.val, UI_RIGHT, UI_FOOT, vt, r->vtext);
        break;
    }
    if((r->flags & UI_F_MORE) && !(r->flags & UI_F_SEL)) ui_chevron(g.box);
}

/* 整张行表: 画 + 登记 + 焦点框。**这就是场景要调的那一个函数。** */
static void ui_list(const UiList *L, const UiRow *rows, int n, int focus){
    int i;
    for(i = 0; i < n; i++) ui_row_one(L, &rows[i], i);
    if(focus >= 0 && focus < n) ui_focus_ring(ui_cell(L, focus), L->rad);
}

/* ══════════════════════════════════════════════════════════════════════
 * §9 焦点模型(旋钮盲操作): -1 不画 / 到头就停 / 触摸清掉
 * ════════════════════════════════════════════════════════════════════ */
/* scene_source 和 scene_phone 今天各写了一份一模一样的, 连夹逼都一样。 */
static void ui_focus_move(int *f, int delta, int n, int start){
    int v = (*f < 0) ? start : *f + delta;
    if(v < 0) v = 0;
    if(v >= n) v = n - 1;      /* 到头就停, **不回绕** —— 盲操作里回绕会让人转过头而不自知 */
    *f = v;
}

#endif /* STUDIO_UI_C */
