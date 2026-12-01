/* shell_press.h —— 触摸按下反馈(全页面共用)。
 *
 * Will 2026-09-23: "触摸必须有反馈, 不用太明显, 改背景色就可以了" —— 所有页面、所有可点的控件。
 *
 * 用法(场景里):
 *   · on_event 处理 EV_TOUCH_DOWN、判定命中了某个控件时: shell_press_mark(该控件的编号)。
 *     编号在一个场景内唯一即可(场景自己定 enum; 外壳保留 PRESS_ID_* 段)。换页时外壳自动清掉。
 *   · 画这个控件的底色时: if(shell_press_on(编号)) 用 V3_PRESSED(底色)(深色底) 或 V3_PRESSED_SOLID(底色)
 *     (亮色实心底: 绿色呼叫 / 红色挂断 / 白色), 否则用原底色。⛔ 别写成 `cond ? V3_X : V3_Y`(构建 lint 拦)。
 *   · 没有底色的控件(返回箭头、纯文字按钮): 按下时在它后面垫一块 V3_PRESSED(V3_CARD) 的圆角底。
 * 时长: **按住一直亮, 抬手才熄灭**, 但至少亮 PRESS_MIN_MS(快点一下也看得见)。收不到抬手时(只发按下的调试注入:
 *   /tmp/studio_tap、STUDIO_TAP)最长 PRESS_NOUP_MS 兜底熄灭。车机触摸屏和 Mac 模拟器网页(2026-09-23 起
 *   pointerdown/pointerup)都发抬起 ⇒ 两边同一条规则(sim == car)。开始和结束各整页重画一次。
 * ★2026-09-23 **抬起才执行**(Will: "点击高亮现在没问题, 但选中应该是抬起生效, 现在是点的时候就生效了")。
 *   外壳(pcm_shell.c shell_touch_down / shell_touch_up)在手指**按下**时以**试探**方式(g_press_probe = 1)把
 *   EV_TOUCH_DOWN 交给面板/页面: 照常判命中、点亮, 但在动作前停下; 手指**抬起**时在**按下的坐标**上再交一次
 *   (g_press_probe = 0), 这一次才执行 ⇒ 点亮的和执行的是同一段命中代码判出来的同一个目标。
 *   场景写法: 命中后用 PRESS_ACT(编号) 代替 shell_press_mark(编号) —— 试探时它点亮后直接 return 1;
 *   没有按下色、却要做事的分支, 做事之前写 `if(shell_press_probe()) return 1;`。
 *   兜底(代码, 不是这段注释): 试探时换页 -> 外壳拒绝并打 ‼️; 导航测试的 plat_command 替身在试探时被调就判失败。
 * 纯内存, 只在主线程用。 */
#ifndef SHELL_PRESS_H
#define SHELL_PRESS_H

unsigned plat_now_ms(void);

#define PRESS_MIN_MS    140
#define PRESS_NOUP_MS   1500    /* 兜底: 只给"永远不发抬起"的注入路径用 */

/* 外壳保留的编号(场景自己的编号请用 1..0x7EFFFFFF) */
#define PRESS_ID_BACK   0x7F000001      /* 左上角返回箭头 */
#define PRESS_ID_ICP_DEC 0x7F000010     /* 来电侧滑面板: 拒绝 */
#define PRESS_ID_ICP_ACC 0x7F000011     /* 来电侧滑面板: 接听 */
#define PRESS_ID_ICP_END 0x7F000012     /* 通话侧滑面板: 挂断 */
#define PRESS_ID_PAIR_NO 0x7F000030     /* Pairing modal: Cancel */
#define PRESS_ID_PAIR_OK 0x7F000031     /* Pairing modal: Pair */

/* 按下态颜色: 深色底往白里混 8%(卡片 16,21,29 -> 35,39,47, 介于 CARD2 与 LINE 之间, 看得出但不跳);
 * 亮色实心底压暗 15%(绿色呼叫 48,209,88 -> 40,177,74)。两种都只是"改背景色"。 */
#define V3_PRL_(c)               ((c) + (255 - (c)) * 8 / 100)
#define V3_PRD_(c)               ((c) * 85 / 100)
#define V3_PRESSED_(r,g,b)       V3_PRL_(r), V3_PRL_(g), V3_PRL_(b)
#define V3_PRESSED(...)          V3_PRESSED_(__VA_ARGS__)
#define V3_PRESSED_SOLID_(r,g,b) V3_PRD_(r), V3_PRD_(g), V3_PRD_(b)
#define V3_PRESSED_SOLID(...)    V3_PRESSED_SOLID_(__VA_ARGS__)

/* 1 = 手指刚按下: 只点亮不执行(收音机预设卡在这一下开始按住计时);
 * 2 = 纯命中测试(抬起时外壳问"手指还在不在按下的那个目标上"): 只点亮, **任何状态都不许动**。
 * 0 = 执行。外壳设, 场景只读。 */
static int      g_press_probe = 0;
static int shell_press_probe(void){ return g_press_probe; }
/* 执行那一遍(抬起)外壳会设 g_press_expect = 按下时点亮的编号: **只有这个目标可以执行**。
 *   按住期间页面里弹出了别的东西(蓝牙配对确认框 / 翻了页 / 列表重排), 抬起时同一坐标上是另一个控件 ⇒ 它不执行。
 *   (评审 2026-09-24: 配对确认框在按住设备行时弹出, 抬手正好落在"配对"上 = 替用户确认了一次没看过配对码的配对。)
 *   0 = 不限(只给直接调 on_event 的单元测试)。 */
static int      g_press_expect = 0;
#define PRESS_EXPECT_NOTHING (-1)    /* 按下时什么都没点亮: 抬起这一遍照样交给页面(清焦点 / 记日志), 但任何目标都不许执行 */
static int shell_press_ok(int id){ return !g_press_expect || id == g_press_expect; }
/* 执行那一遍: 先判能不能执行、**再**点亮 —— 反过来的话, 不许执行的目标也会在抬手时闪一下(实测 ~110ms), 看着像按到了。 */
#define PRESS_ACT(id) do { int pa_id_ = (id); \
    if(!g_press_probe && !shell_press_ok(pa_id_)){ \
        if(g_press_expect != PRESS_EXPECT_NOTHING) plat_log("[触摸] 抬起时这里已经不是按下时点亮的那个目标 -> 不执行\n"); \
        return 1; } \
    shell_press_mark(pa_id_); if(g_press_probe) return 1; } while(0)
/* 手指还按着(外壳按下时置 1、抬起 / 让出时清 0): 按住期间按下态**不**因 PRESS_NOUP_MS 熄灭 ——
 *   否则按住 2 秒, 1.5 秒时灯灭了(像取消了), 抬手却照样执行。 */
static int      g_press_held = 0;
static int      g_press_id = 0;
static unsigned g_press_t0 = 0;
static int      g_press_up = 0;
static int      g_press_dirty = 0;

static void shell_press_mark(int id){
    if(!id) return;
    g_press_id = id; g_press_t0 = plat_now_ms(); g_press_up = 0; g_press_dirty = 1;
}
static int  shell_press_on(int id){ return id != 0 && g_press_id == id; }
static int  shell_press_any(void){ return g_press_id != 0; }
static void shell_press_up(void){ if(g_press_id) g_press_up = 1; }
static void shell_press_clear(void){ if(g_press_id){ g_press_id = 0; g_press_dirty = 1; } }

/* 外壳每拍调一次。返回 1 = 这一拍需要整页重画(刚按下 / 刚熄灭)。 */
static int shell_press_tick(void){
    int d = g_press_dirty;
    g_press_dirty = 0;
    if(g_press_id){
        unsigned age = plat_now_ms() - g_press_t0;
        if((age >= PRESS_NOUP_MS && !g_press_held) || (g_press_up && age >= PRESS_MIN_MS)){ g_press_id = 0; d = 1; }
    }
    return d;
}
#endif
