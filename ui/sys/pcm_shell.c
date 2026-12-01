/*
 * pcm_shell.c — PCM Studio · 系统外壳(场景管理器)
 *
 * 这是"新系统"的骨架, 跟平台无关: 场景注册 / 切换 / 事件路由 / 渲染循环 / 返回栈。
 * Mac 和真机跑的是**同一份这个文件**。
 *
 * 一个场景 = 一屏(播放页/首页/音源/收音机/设置...)。场景只需实现:
 *   enter/leave (可选) · render(必需) · on_event(可选)
 * 场景不碰硬件, 只用 PcmState 读状态 + plat_command 发命令 + 画到给它的帧缓冲。
 */
#ifndef PCM_SHELL_C
#define PCM_SHELL_C

#include "pcm_sys.h"
#include "pcm_navigation.h"
#include "pcm_i18n.h"
#include "phone_trip.c"

#define MAX_SCENES 16
#define NAV_DEPTH  8

typedef struct PcmScene {
    const char *id;                               /* 场景标识, 例 "btplay" */
    int title;                                    /* 显示名的**文案 id**(STR_*), 不是字符串 ——
                                                   * 表是 static const, 存字符串就得在编译期定死语言。
                                                   * ⚠️ 目前全树没有任何地方读它; 保留是因为它零成本且类型正确。 */
    void (*enter)(void);                          /* 进入(可选) */
    void (*leave)(void);                          /* 离开(可选) */
    void (*render)(u16_ *fb, const PcmState *st, unsigned t_ms);  /* 画一帧(必需) */
    int  (*on_event)(const PcmEvent *ev, const PcmState *st);     /* 处理输入, 返回1=已消费 */
    /* 场景想要连续动画时返回**重画间隔(ms)**, 不想要返回 0(或整个指针为 0)。
     * 🚨 为什么要场景自己说、而且要给间隔而不是"每帧画":
     *   台架实测一次重画 = 渲染 27ms + 上屏 20ms ≈ **47ms**, 主循环才 25ms 一拍。
     *   无脑每帧画会把 CPU 吃满、触摸响应变钝。所以由场景按"动画本身的步长"给间隔,
     *   动画停了(比如暂停)就返回 0, 一拍都不多画。 */
    int  (*anim_ms)(const PcmState *st);
    /* 局部动画的**脏矩形**: 填 [x0,y0,x1,y1) 并返回 1, 不做局部就返回 0(或指针为 0)。
     * 🚨 只在"这一拍**唯一**的重画理由是动画计时器"时才生效 —— 事件/状态变化/转场一律整页。
     * 为什么这样是安全的(2026-08-13 想清楚的, 别再怀疑一遍):
     *   g_fb 是**唯一一块**系统内存帧缓冲, 场景永远画进它; 局部只覆盖矩形内, 矩形外仍是上一整帧
     *   ⇒ g_fb 任何时刻都是完整正确的一帧。
     *   而 present_diff 拿 g_fb 跟**每块 bank 各自的影子**比 ⇒ 双缓冲"隔一帧陈旧"的坑在这个
     *   结构下根本不存在(影子各算各的, 该补的差它自己会补上)。
     * 💰 收益: 场景 render 整页 ~27ms; 裁剪后成本≈矩形面积占比(原语全带包围盒早退)。 */
    int  (*anim_rect)(const PcmState *st, int *x0, int *y0, int *x1, int *y1);
    /* ★2026-09-23 来电横幅的名字钩子(电话页规格 §5.5)。只有电话页给; shell_register 时装进 shell_draw.c 的
     * g_banner_who。为 0 的场景什么都不做 —— 没装钩子时横幅走旧逻辑(只用 CallList 名字, 不回查, 也就不会泄漏)。 */
    ShellBannerWhoFn banner_who;
    /* ★2026-09-24 这一页画不画**播放进度**(进度条 / 时间)。只有画的页才在"播放位置秒变"时整页重画。
     *   以前是所有页面都跟着每秒整页重画一次: 放着歌停在音源页 / 设置页 / 电话页, 台架上每秒白画一整页(75~110ms),
     *   性能门(perf_gate.py)量出这些页播放中 20~29% vs 暂停时 13%。暂停时本来就没有这个每秒重画,
     *   所以没有哪一页的刷新依赖它(依赖的话暂停时早就是旧画面了)。 */
    int shows_pos;
} PcmScene;

/* ---------------- 弹层(overlay) ----------------
 * 结构定义在 pcm_sys.h(shell_draw.c 也要用)。这里是实体 + 生命周期。
 * 任何地方调 shell_gauge/shell_toast 就能弹, 场景不用管。 */
ShellOverlay g_ov;

/* 返回当前不透明度 0..255, 0 = 已结束 */
static int shell_ov_alpha(unsigned now){
    unsigned dt;
    if(g_ov.kind == OV_NONE) return 0;
    dt = now - g_ov.t0;
    if(dt < (unsigned)g_ov.fade_in)  return (int)(dt*255/(unsigned)g_ov.fade_in);
    dt -= (unsigned)g_ov.fade_in;
    if(dt < (unsigned)g_ov.hold)     return 255;
    dt -= (unsigned)g_ov.hold;
    if(dt < (unsigned)g_ov.fade_out) return 255 - (int)(dt*255/(unsigned)g_ov.fade_out);
    g_ov.kind = OV_NONE;
    return 0;
}
static void shell_gauge(int val,int maxval,int icon){
    g_ov.kind=OV_GAUGE; g_ov.val=val; g_ov.maxval=maxval; g_ov.icon=icon;
    g_ov.text[0]=0; g_ov.t0=plat_now_ms();
    g_ov.fade_in=140; g_ov.hold=1200; g_ov.fade_out=320;
}
static void shell_toast_hold(const char *s, int hold_ms){
    int i;
    g_ov.kind=OV_TOAST; g_ov.icon=0;
    for(i=0;i<47 && s[i];i++) g_ov.text[i]=s[i];
    g_ov.text[i]=0;
    g_ov.t0=plat_now_ms();
    g_ov.fade_in=140; g_ov.hold=hold_ms; g_ov.fade_out=320;
}
static void shell_toast(const char *s){
    shell_toast_hold(s, 1600);
}

/* ---------------- 内部状态 ---------------- */
static const PcmScene *g_scenes[MAX_SCENES];
static int   g_nscene = 0;
static int   g_cur = -1;                 /* 当前场景索引 */
static int   g_navstack[NAV_DEPTH];      /* 返回栈 */
static int   g_navtop = 0;
static int   g_drew = 0;         /* 本拍 shell 是否真渲染了(给 main 判要不要 present) */
static int   g_dirty = 1;                /* 需要重画 */
/* 两个定长字符串比到第一个 \0 为止, 变了返回 1。裸 C, 不拉 string.h。 */
static int str_chg(const char *a, const char *b, int cap){
    int i;
    for(i = 0; i < cap; i++){ if(a[i] != b[i]) return 1; if(!a[i]) return 0; }
    return 0;
}
/* 这一拍的重画是不是"整页级"的理由(事件/状态变化/切场景/外部 invalidate)。
 * 只有它 == 0 而 g_dirty == 1 时, 才允许走 anim_rect 的局部重绘。 */
static int   g_dirty_full = 1;
static unsigned g_scene_t0 = 0;          /* 当前场景进入时刻(动画用) */
#define SCENE_FADE_MS 220                /* 场景转场时长 */
static int   g_was_anim = 0;             /* 上一拍是否在动画中(用于"动画结束补最后一帧") */
static unsigned g_tick_ms = 0;           /* 实测一拍耗时 */
unsigned g_render_ms = 0;                /* 实测场景 render 耗时(平台侧打日志用) */
/* ★2026-09-24 性能量具(Will: "能不用 CPU 的尽量不用, 模拟器上也增加性能限制")。
 *   每真画一帧(场景 render + 版本号 + 横幅 + 弹层, 也就是 shell 在这一拍花在"画"上的全部)累计一次。
 *   宿主运行时: [计时] 行打"渲染 N 次 平均 X ms" —— 统计每页真实渲染耗时;
 *   模拟器: 按宿主平台定义的微秒计时接口累计等效渲染耗时。
 *   时钟: 平台定义了 SHELL_NOW_US() 就用微秒, 否则退回毫秒 ×1000。 */
#ifndef SHELL_NOW_US
#define SHELL_NOW_US() (plat_now_ms() * 1000u)
#endif
unsigned g_render_n = 0, g_render_full_n = 0, g_render_us = 0;
/* 平台提供了 SHELL_NOW_KI()(当前线程已退休指令数, 千条)时再累计一份按指令数统计的渲染量具。 */
#ifdef SHELL_NOW_KI
unsigned g_render_ki = 0;
#endif
/* 主循环分段计时: 这一拍 shell_tick 里"事件 + 状态"和"绘制"各花多少 ms */
unsigned g_tick_ev_ms = 0, g_tick_draw_ms = 0;
static unsigned g_fade_ms = SCENE_FADE_MS;  /* 本拍生效的转场时长(慢机器上会被压成 0) */

/* ---------------- 注册 / 查找 ---------------- */
static int shell_register(const PcmScene *sc){
    if(g_nscene >= MAX_SCENES || !sc || !sc->render) return -1;
    g_scenes[g_nscene] = sc;
    if(sc->banner_who) g_banner_who = sc->banner_who;      /* §8.2 (e): 场景注册处装横幅名字钩子 */
    return g_nscene++;
}
static int shell_find(const char *id){
    int i, j;
    for(i=0;i<g_nscene;i++){
        const char *a=g_scenes[i]->id, *b=id;
        for(j=0; a[j] && b[j] && a[j]==b[j]; j++);
        if(!a[j] && !b[j]) return i;
    }
    return -1;
}

/* ---------------- 切换 ---------------- */
int plat_is_yield(void);              /* 平台: 1 = 屏幕正让给原厂(倒车 / 优先事件), 触摸不送到我们这里 */
static unsigned g_nav_serial = 0;     /* 每换一次页 +1(shell_touch_up 用它判"按下之后换过页没有") */
static void shell_goto_idx_ex(int idx, int push, int sync_src){
    if(idx < 0 || idx >= g_nscene || idx == g_cur) return;
    /* 兜底: 手指按下(试探)阶段只许点亮, 换页一律拒绝 —— 有场景忘了在动作前停下时, 至少不会"按下就跳走" */
    if(g_press_probe){ plat_log("‼️ [触摸] 按下(试探)阶段有场景要换页 -> 拒绝: "); plat_log(g_scenes[idx]->id); plat_log("\n"); return; }
    if(g_cur >= 0){
        if(push && g_navtop < NAV_DEPTH) g_navstack[g_navtop++] = g_cur;
        if(g_scenes[g_cur]->leave) g_scenes[g_cur]->leave();
    }
    g_cur = idx;
    g_nav_serial++;               /* ★触摸抬起生效: 按下之后换过页(哪怕又换回来)这一下就作废 */
    shell_press_clear();          /* ★触摸反馈: 换页清掉上一页的按下态 */
    g_scene_t0 = plat_now_ms();
    if(g_scenes[g_cur]->enter) g_scenes[g_cur]->enter();
    g_dirty = 1; g_dirty_full = 1;
    plat_log("scene -> ");
    plat_log(g_scenes[g_cur]->id);
    plat_log("\n");
    /* ★★2026-09-20 **音源跟着页面走。** */
    if(sync_src){
        int want = pcm_scene_source(g_scenes[g_cur]->id);
        if(want != SRC_NONE){
            PcmState ss; plat_read_state(&ss);
            if(ss.source != want){
                plat_log("[音源] 跟页面走: 进 "); plat_log(g_scenes[g_cur]->id);
                plat_log(" -> 切源\n");
                (void)plat_command(CMD_SET_SOURCE, want);
            }
        }
    }
}
static void shell_goto_idx(int idx, int push){
    shell_goto_idx_ex(idx, push, 1);
}
/* 切场景。⚠️ 找不到就 toast 提示 —— 早先版本静默返回, 点了没反应还以为是事件没送到, 白查。 */
/* ★2026-09-23 进页意图: 换页前记下, 目标页的 enter() 用 shell_intent() 读一次(读完即清)。
 *   用途: 音源页第 2 页的"通讯录"卡 = 进电话页并落在通讯录页签(INTENT_PHONE_CONTACTS)。
 *   换页没发生(已在那一页 / 页不存在)时意图直接作废 —— 不留给以后某次不相干的进页捡到。 */
static int g_intent = INTENT_NONE;
static int shell_intent(void){ int v = g_intent; g_intent = INTENT_NONE; return v; }
static void shell_goto(const char *id);
static void shell_goto_intent(const char *id, int intent){
    g_intent = intent;
    shell_goto(id);
    g_intent = INTENT_NONE;
}
static void shell_goto(const char *id){
    int idx = shell_find(id);
    if(idx < 0){
        plat_log("scene not found: "); plat_log(id); plat_log("\n");
        shell_toast(T(STR_NOT_BUILT));
        return;
    }
    shell_goto_idx(idx, 1);
}
static int shell_home(void){
    int idx = shell_find(STUDIO_HOME_SCENE);
    if(idx < 0){
        plat_log("home scene not registered: " STUDIO_HOME_SCENE "\n");
        return 0;
    }
    g_navtop = 0;
    shell_goto_idx(idx, 0);
    return 1;
}

static void shell_back(void){
    int t;
    if(g_navtop <= 0){ shell_home(); return; }
    t = g_navstack[--g_navtop];
    shell_goto_idx(t, 0);
}
static const PcmScene *shell_current(void){ return g_cur>=0 ? g_scenes[g_cur] : 0; }
static void shell_invalidate(void){ g_dirty = 1; g_dirty_full = 1; }

/* 🔁 **请求路由重判一次。**
 * 点卡片只做一件事 —— 发 `CMD_SET_SOURCE`, 由宿主/路由层统一决定目标页切换,
 * 保证全屏优先级、让屏与白名单策略都在单一路由处收口。 */
static int g_reroute = 0;
static void shell_request_reroute(void){ g_reroute = 1; }
static int  shell_take_reroute(void){ int r = g_reroute; g_reroute = 0; return r; }

/* ---------------- 本次行程观察器 + 通话相位(电话页规格 §5.2 §7.9, §8.2 (b)(c)) ----------------
 * 外壳**每一拍**(任何页面)把 CallList 摘要环取完喂给观察器, 所以从别的页刚切到电话页也知道"相位刚变过"。
 * 顺序不能换(phone_trip.c 文件头): ① 先读收包计数 ② 再取完摘要环 ③ 最后结算(丢包判定滞后一拍)。
 * 全是内存: 摘要环 ≤16 条、GAP 表 / 会话地址是有界 seqlock 读 —— 主线程上没有 I/O、没有 DSI(§7.1)。 */
static PTrip g_trip;
static int g_trip_init = 0;
static unsigned g_trip_cur = 0, g_trip_logged = 0;
static void p_logd_shell(int v){ char b[12]; int i = 11, neg = v < 0; unsigned u = neg ? (unsigned)(-v) : (unsigned)v;
    b[11] = 0; do { b[--i] = (char)('0' + u % 10u); u /= 10u; } while(u && i > 1); if(neg) b[--i] = '-'; plat_log(b + i); }
static void trip_poll(const PcmState *st){
    PcmCallSum sum; PtripCtx c; PbBtDev dv[PB_BTDEV_MAX]; char conn[PB_BTDEV_MAX][13], sess[13], addr[13];
    int lost, n, hh, mm; unsigned rx;
    if(!g_trip_init){ ptrip_init(&g_trip); g_trip_init = 1; }
    rx = plat_phone_rx_count();                                   /* ① */
    c.now_ms = plat_now_ms(); c.pbv_gen = plat_pbv_gen();
    plat_pbv_calls_mark(&c.lib_gen, &c.lib_epoch);                /* §7.9: 这一拍结束的通话记下"当时的通话库"(让位只在同一段里比) */
    if(pcm_clock(st, &hh, &mm)){ c.hh = hh; c.mm = mm; } else { c.hh = -1; c.mm = -1; }
    n = plat_bt_connected(dv, PB_BTDEV_MAX);
    if(n > 0){ int i; for(i = 0; i < n; i++){ int k; for(k = 0; k < 13; k++) conn[i][k] = dv[i].addr[k]; } }
    plat_pim_sess_addr(sess);
    ptrip_pick_addr((const char (*)[13])conn, n, sess, addr); c.addr = addr;
    {   int ph0 = ptrip_phase(&g_trip); unsigned tg0 = ptrip_gen(&g_trip), nd0 = g_trip.ndrop;
        while(plat_phone_sum_read(&g_trip_cur, &sum, &lost))      /* ② */
            ptrip_feed(&g_trip, &sum, lost, &c);
        ptrip_tick(&g_trip, rx, c.now_ms);                        /* ③ */
        /* 台架判据 16 / §10 的量具: 相位什么时候变、行程记了什么、丢过包没有(号码只记后 4 位) */
        if(ptrip_phase(&g_trip) != ph0){
            static const char *nm[3] = { "IDLE", "RING", "BUSY" }; int p1 = ptrip_phase(&g_trip);
            plat_log("[通话] 相位 "); plat_log(nm[ph0 < 0 || ph0 > 2 ? 0 : ph0]); plat_log(" -> "); plat_log(nm[p1 < 0 || p1 > 2 ? 0 : p1]); plat_log("\n"); }
        if(g_trip.ndrop != nd0){ plat_log("[通话] ⚠ 收包计数涨了但摘要没来(解码器丢过包) -> 进行中的通话记为不确定\n"); }
        if(ptrip_gen(&g_trip) != tg0 && g_trip.nrec > 0 && g_trip.rec[0].seq != g_trip_logged){
            const TripRec *r = &g_trip.rec[0]; int L = 0; while(r->num[L]) L++;
            g_trip_logged = r->seq;
            plat_log("[行程] +1 dir="); p_logd_shell(r->dir); plat_log(r->uncertain ? "(不确定)" : "");
            plat_log(" 号码…"); plat_log(L > 4 ? r->num + L - 4 : r->num); plat_log(r->name[0] ? " 有名字" : ""); plat_log("\n"); }
    }
}
/* 场景 / 横幅读这些(只读)。相位 = PH_IDLE / PH_RING / PH_BUSY(phone_trip.c 的 ptrip_phase_of 同一定义) */
static PTrip *shell_trip(void){ if(!g_trip_init){ ptrip_init(&g_trip); g_trip_init = 1; } return &g_trip; }
static int      shell_call_phase(void){ return ptrip_phase(shell_trip()); }
static unsigned shell_call_phase_ms(void){ return ptrip_phase_ms(shell_trip()); }
/* 距离 CallList **最后一次收到包**多少毫秒(按收包计数, 被解码器丢弃的包也算); 开机以来没收到过 ⇒ 0xFFFFFFFF */
static unsigned shell_call_quiet_ms(void){ return ptrip_quiet_ms(shell_trip(), plat_now_ms()); }

/* ---------------- 全局输入(任何场景都生效) ---------------- */
static int shell_global_key(const PcmEvent *ev){
    /* 🔊 音量是**系统级**的, 不该由某个场景各写一遍 —— 原来只有 btplay 处理,
     *   在 FM 页拧音量旋钮什么都不会发生(2026-08-12 上机发现)。
     *   放在这里 = 任何页面都能调音量, 和原厂行为一致。
     *   (音量条弹出由下面主循环里的"volume 变了"自动触发, 不用场景管。) */
    if(ev->type == EV_ROTARY && ev->which == KNOB_VOLUME){
        /* Relative volume step keeps UI state independent of host readback latency. */
        plat_command(CMD_VOL_STEP, ev->arg);
        return 1;
    }
    if(ev->type != EV_KEY_DOWN) return 0;
    if(ev->arg == K_BACK){ shell_back(); return 1; }
    if(ev->arg == K_MUTE){ plat_mute_toggle(); return 1; }
    if(ev->arg == K_TEL_UP)  { plat_command(CMD_PHONE_ACCEPT, 0); return 1; }
    if(ev->arg == K_TEL_DOWN){ plat_command(CMD_PHONE_HANGUP, 0); return 1; }
    /* ★2026-09-23 Will: "现在车机选中的是蓝牙而且正在播放, 即使页面在 source, 按切歌也应该有效"。
     *   媒体键(◀◀ ▶▶ ⏯)是**系统级**的, 和音量、接听同理: 当前音源是蓝牙就发给蓝牙, 在哪一页都一样。
     *   场景优先: 页面自己要用这几个键时先给页面(电话页列表里 ◀▶ = 翻页; 蓝牙播放页自己处理, 行为相同)。
     *   音源不是蓝牙(收音机 / AUX)时不发 —— 那时 AVRCP 命令会让手机开始播、喇叭却在放收音机; 收音机的 ◀▶
     *   要做成什么(搜台 / 预设)还没定, 别替用户猜。 */
    if(ev->arg == K_PREV || ev->arg == K_NEXT || ev->arg == K_PLAY){
        PcmState ms;
        PcmCallList cl;
        int k;
        plat_read_state(&ms);
        if(ms.source != SRC_BT) return 0;
        /* 有通话(来电 / 拨出 / 通话中 / 保持)时不发: 那时按 ▶▶ 多半是想操作电话(电话页通话中落在拨号键盘,
         *   那一页不吃 ◀▶), AVRCP 下一首发过去, 手机那首被暂停的歌会被切走、挂断后接着放下一首。 */
        if(plat_phone_calls(&cl)) for(k = 0; k < CALL_SLOTS; k++) if(cl.state[k] != CALL_IDLE) return 0;
        if(ev->arg == K_NEXT)      (void)plat_command(CMD_NEXT, 0);
        else if(ev->arg == K_PREV) (void)plat_command(CMD_PREV, 0);
        else if(ms.play_state == PLAY_PLAYING) (void)plat_command(CMD_PAUSE, 0);
        else                                   (void)plat_command(CMD_PLAY, 0);
        return 1;
    }
    /* ★2026-09-23 Will: "NAVI MAP 这两项, 提示暂不支持"。导航/地图不做(全替换路线砍了导航), 按了给个提示,
     *   别让人以为键坏了。不跳页、不发命令。 */
    if(ev->arg == K_NAV || ev->arg == K_MAP){ shell_toast(T(STR_NOT_SUPPORTED)); return 1; }
    /* OPTION 拉起设置页, 在设置页上再按一次 = 收起(返回上一页) */
    if(ev->arg == K_OPTION && g_cur >= 0 && g_cur == shell_find("settings")){ shell_back(); return 1; }
    { const char *scene = pcm_key_scene(ev->arg);
      if(scene){
          int before = g_cur;
          shell_goto(scene);
          /* 直达键(SOUND/INFO/CAR): 进了设置页再把同一个键补发给它, 由它选分类。
           * 只补发给**这一下刚换到**的那一页: 本来就在那一页时键已经先给过它(场景优先), 它没要, 不能再塞一遍。 */
          if(pcm_key_redeliver(ev->arg) && g_cur >= 0 && g_cur != before && g_cur == shell_find(scene)
             && g_scenes[g_cur]->on_event){
              PcmState rs;
              plat_read_state(&rs);
              (void)g_scenes[g_cur]->on_event(ev, &rs);
          }
          return 1;
      } }
    return 0;
}

/* ---------------- 通话侧滑面板(画在 shell_draw.c shell_incoming_panel) ----------------
 * 有通话(CallList 可读且任一路非空闲)就显示: 进入从左滑入 ICP_ANIM_MS; 全部空闲后滑出。做不起动画(g_fade_ms==0)就直接出现/消失。
 * g_icp_lay_t = 按钮布局最近一次变化的时刻(面板出现 / 来电↔非来电): 之后 ICP_GUARD_MS 内面板上的触摸不生效 ——
 *   连点两下"接听"时, 第二下会落在刚出现的"挂断"旁边, 不能把刚接起的电话挂掉。
 * g_icp_act_t0 = 亲眼看到本通话进入"通话中"的时刻(计时起点); 0 = 没看到(面板出现时已经在通话中) ⇒ 不画时长。 */
static int      g_icp_on = 0, g_icp_out = 0, g_icp_st = -1;
/* ★v2.106 滑入 / 滑出动画进行中这一拍突然"做不起动画"(一拍太慢 ⇒ g_fade_ms 变 0)时, 原来就不再标脏 ⇒ 画面停在半截
 *   (回归门车用模式那一遍在满载下抓到: C03d 面板停在一半, 帧 450ms 不变被截走)。开始动画时置 1, 补画一帧最终位置后清。 */
static int      g_icp_final = 0;
static unsigned g_icp_t0 = 0, g_icp_lay_t = 0, g_icp_act_t0 = 0, g_icp_last_sec = 0;
/* 当前面板显示的那一路状态; -1 = 没有通话 / 读不到 */
static int shell_icp_state(void){
    PcmCallList cl; int slot, wait;
    if(!plat_phone_calls(&cl)) return -1;
    slot = shell_icp_slot(&cl, &wait);
    return slot < 0 ? -1 : cl.state[slot];
}
/* 当前面板左沿 x(完全滑入 = 0, 看不见 = -ICP_W); 返回 0 = 不画 */
static int shell_icp_x(int *x){
    unsigned now = plat_now_ms(), age = now - g_icp_t0;
    int p256;
    if(!g_icp_on && !g_icp_out) return 0;
    if(!g_fade_ms || age >= ICP_ANIM_MS) p256 = 256;
    else { int t = (int)(age * 256u / ICP_ANIM_MS), u = 256 - t; p256 = 256 - (u * u * u) / (256 * 256); }  /* ease-out 三次 */
    if(g_icp_out) p256 = 256 - p256;
    *x = -ICP_W + (ICP_W * p256) / 256;
    return 1;
}
static unsigned shell_icp_act_ms(void){
    return (g_icp_st == CALL_ACTIVE && g_icp_act_t0) ? plat_now_ms() - g_icp_act_t0 : 0xFFFFFFFFu;
}
/* 每拍调: 进出状态 + 布局变化 + 计时每秒重画 + 动画逐帧重画 */
static void shell_icp_tick(void){
    int st = shell_icp_state();
    unsigned now = plat_now_ms();
    if(st >= 0 && !g_icp_on){
        g_icp_on = 1; g_icp_out = 0; g_icp_t0 = now; g_icp_lay_t = now; g_icp_final = (g_fade_ms != 0);
        g_icp_act_t0 = 0;                                      /* 出现时已经在通话中 ⇒ 不知道从什么时候开始的 */
        g_icp_st = st; g_dirty = 1; g_dirty_full = 1; plat_log("[通话面板] 滑入\n");
    } else if(st < 0 && g_icp_on){
        g_icp_on = 0; g_icp_out = 1; g_icp_t0 = now; g_dirty = 1; g_dirty_full = 1; g_icp_final = (g_fade_ms != 0); plat_log("[通话面板] 滑出\n");
    } else if(g_icp_on && st != g_icp_st){
        if((st == CALL_RINGING) != (g_icp_st == CALL_RINGING)) g_icp_lay_t = now;   /* 按钮布局变了 */
        if(st == CALL_ACTIVE && g_icp_st != CALL_ON_HOLD) g_icp_act_t0 = now;        /* 亲眼看到接通(保持→通话不重计) */
        plat_log("[通话面板] 状态 -> "); p_logd_shell(st); plat_log("\n");
        g_icp_st = st; g_dirty = 1; g_dirty_full = 1;
    }
    if(g_icp_on && g_icp_st == CALL_ACTIVE && g_icp_act_t0){
        unsigned sec = (now - g_icp_act_t0) / 1000u;
        if(sec != g_icp_last_sec){ g_icp_last_sec = sec; g_dirty = 1; g_dirty_full = 1; }
    }
    if(g_icp_on || g_icp_out){
        if(now - g_icp_t0 < ICP_ANIM_MS + 40u && g_fade_ms){ g_dirty = 1; g_dirty_full = 1; }
        if(g_icp_final && (!g_fade_ms || now - g_icp_t0 >= ICP_ANIM_MS + 40u)){ g_icp_final = 0; g_dirty = 1; g_dirty_full = 1; }
        if(g_icp_out && (now - g_icp_t0 >= ICP_ANIM_MS || !g_fade_ms)){ g_icp_out = 0; g_dirty = 1; g_dirty_full = 1; }
    }
}
/* 触摸: 落在面板上 ⇒ 面板吃掉(按钮之外也吃, 不漏给下面的页面)。返回 1 = 已处理 */
static int shell_icp_hit(int x, int cx, const PcmEvent *ev){
    int dx = ev->x - (x + cx), dy = ev->y - ICP_BTN_CY, r = ICP_BTN_D/2 + 8;
    return dx*dx + dy*dy <= r*r;
}
static int shell_icp_touch(const PcmEvent *ev){
    int x;
    if(!g_icp_on || ev->type != EV_TOUCH_DOWN) return 0;
    if(!shell_icp_x(&x) || ev->x >= x + ICP_W) return 0;           /* 面板外: 交给页面 */
    if(plat_now_ms() - g_icp_lay_t < ICP_GUARD_MS){ if(!g_press_probe) plat_log("[通话面板] 按钮刚出现 1 秒内的触摸不生效\n"); return 1; }
    if(g_icp_st == CALL_RINGING){
        if(shell_icp_hit(x, ICP_DEC_CX, ev)){ PRESS_ACT(PRESS_ID_ICP_DEC); plat_log("[通话面板] 拒绝\n"); plat_command(CMD_PHONE_HANGUP, 0); }
        else if(shell_icp_hit(x, ICP_ACC_CX, ev)){ PRESS_ACT(PRESS_ID_ICP_ACC); plat_log("[通话面板] 接听\n"); plat_command(CMD_PHONE_ACCEPT, 0); }
    } else if(shell_icp_hit(x, ICP_MID_CX, ev)){
        PRESS_ACT(PRESS_ID_ICP_END); plat_log("[通话面板] 挂断\n"); plat_command(CMD_PHONE_HANGUP, 0);
    }
    return 1;
}

/* ---------------- SSP Pairing Confirmation Modal ---------------- */
static int      g_pair_on = 0;
static unsigned g_pair_gen = 0;
static unsigned g_tap_pair_gen = 0;       /* 按下时已显示的配对框代数; 平台认领时再在锁内核实 */
static void shell_pair_tick(void){
    int on = plat_bt_pair_pending(); unsigned g = plat_bt_pair_gen();
    if(on != g_pair_on || g != g_pair_gen){
        g_pair_on = on; g_pair_gen = g; g_dirty = 1; g_dirty_full = 1;
        plat_log(on ? "[配对框] 弹出(全局浮层, 当拍重画)\n" : "[配对框] 收起\n");
    }
}
static int shell_pair_hit_rect(const PcmEvent *ev){
    return ev->x >= PAIR_CX && ev->x < PAIR_CX + PAIR_CW && ev->y >= PAIR_CY && ev->y < PAIR_CY + PAIR_CH;
}
static int shell_pair_touch(const PcmEvent *ev){
    if(ev->type != EV_TOUCH_DOWN || !plat_bt_pair_pending()) return 0;
    if(!shell_pair_hit_rect(ev)) return 0;                       /* 框外: 先让问答条看看, 再在 shell_touch_route 里吞掉 */
    if(ev->y >= PAIR_BTN_Y && ev->y < PAIR_BTN_Y + PAIR_BTN_H){
        if(ev->x >= PAIR_CANCEL_X && ev->x < PAIR_CANCEL_X + PAIR_BTN_W){ PRESS_ACT(PRESS_ID_PAIR_NO); plat_bt_pair_confirm(0, g_tap_pair_gen); return 1; }
        if(ev->x >= PAIR_PAIR_X   && ev->x < PAIR_PAIR_X + PAIR_BTN_W){ PRESS_ACT(PRESS_ID_PAIR_OK); plat_bt_pair_confirm(1, g_tap_pair_gen); return 1; }
    }
    return 1;                                                    /* 框里别的地方: 吞掉 */
}
/* ★v2.108 配对框在时哪些输入不许进下面的页面(见 shell_dispatch) */
static int shell_pair_blocks(const PcmEvent *ev){
    if(ev->type == EV_TOUCH_MOVE) return 1;
    if(ev->type == EV_ROTARY) return ev->which != KNOB_VOLUME;
    if(ev->type == EV_KEY_DOWN || ev->type == EV_KEY_UP)
        return !(ev->arg == K_SOURCE || ev->arg == K_TEL_UP || ev->arg == K_TEL_DOWN || ev->arg == K_MUTE ||
                 ev->arg == K_PREV || ev->arg == K_NEXT || ev->arg == K_PLAY);
    return 0;
}

/* ---------------- Touch Press-Probe & Release-Commit ---------------- */
static int g_tap_on = 0, g_tap_x = 0, g_tap_y = 0, g_tap_icp = 0, g_tap_icp_st = -1, g_tap_pair = 0;
static unsigned g_tap_nav = 0;
static int g_tap_id = 0;
static int g_tap_cancel = 0;
static int shell_touch_cancelled(void){ return g_tap_cancel; }
static void shell_touch_route(const PcmEvent *ev, const PcmState *st){
    const PcmScene *sc;
    if(shell_icp_touch(ev)) return;
    if(shell_pair_touch(ev)) return;
    if(ev->type == EV_TOUCH_DOWN && plat_bt_pair_pending()) return;
    sc = shell_current();
    if(sc && sc->on_event && sc->on_event(ev, st)) return;
    if(ev->x<70 && ev->y<52 && g_navtop>0){
        if(g_press_probe || shell_press_ok(PRESS_ID_BACK)){
            shell_press_mark(PRESS_ID_BACK);
            if(!g_press_probe) shell_back();
        }
    }
}
static void shell_touch_down(const PcmEvent *ev, const PcmState *st){
    g_tap_on = 1; g_tap_x = ev->x; g_tap_y = ev->y;
    g_tap_nav = g_nav_serial; g_tap_icp = g_icp_on; g_tap_icp_st = g_icp_st; g_tap_pair = g_pair_on;
    g_tap_pair_gen = g_pair_gen;                     /* 新请求还没画出来时, 不能把旧框上的点击绑定给它 */
    shell_press_clear();                             /* 新的按下: 旧的按下态作废, 下面判出来的才是这一下的目标 */
    g_press_held = 1;
    g_press_probe = 1;
    shell_touch_route(ev, st);
    g_press_probe = 0;
    g_tap_id = g_press_id;
}
/* 纯命中测试: (x,y) 上点中的是哪个目标(按下编号, 0 = 没有)。走和按下同一条路, 但按下态原样恢复、场景不许动任何状态。 */
static int shell_touch_id_at(int x, int y, const PcmState *st){
    PcmEvent pe;
    int sid = g_press_id, sup = g_press_up, sdirty = g_press_dirty, id;
    unsigned st0 = g_press_t0;
    pe.type = EV_TOUCH_DOWN; pe.which = 0; pe.arg = 0; pe.x = x; pe.y = y;
    g_press_id = 0; g_press_probe = 2;
    shell_touch_route(&pe, st);
    id = g_press_id;
    g_press_probe = 0;
    g_press_id = sid; g_press_t0 = st0; g_press_up = sup; g_press_dirty = sdirty;
    return id;
}
static void shell_touch_up(const PcmEvent *ev, const PcmState *st){
    const PcmScene *sc;
    g_press_held = 0;
    if(g_tap_on){
        g_tap_on = 0;
        /* ★v2.108(蓝牙复核 中 6) 配对框比"在不在"还要比**代数**: 按下时框上是 A、抬起前换成了 B(或收起又弹出), 框一直在,
         *   原来照样执行 —— "配对"就确认给了 B。代数不同 ⇒ 这一下作废。 */
        if(g_nav_serial != g_tap_nav || g_icp_on != g_tap_icp || (g_icp_on && g_icp_st != g_tap_icp_st) ||
           g_pair_on != g_tap_pair || plat_bt_pair_gen() != g_tap_pair_gen){
            plat_log("[touch] target invalidated before release -> cancelled\n"); g_tap_cancel = 1;
        } else {
            /* Touch release must land on the same target pressed. */
            if(!g_tap_id){
                /* 照样交给页面(电话页靠它清焦点、记"已处理"), 但 g_press_expect = 什么都不许执行 */
                PcmEvent tap = *ev;
                tap.type = EV_TOUCH_DOWN; tap.x = g_tap_x; tap.y = g_tap_y;
                g_press_expect = PRESS_EXPECT_NOTHING;
                shell_touch_route(&tap, st);
                g_press_expect = 0;
                g_tap_cancel = 1;
            }
            else if(shell_touch_id_at(ev->x, ev->y, st) != g_tap_id){
                plat_log("[触摸] 抬起时已经不在按下的那个目标上 -> 这一下作废\n"); g_tap_cancel = 1;
            } else {
                PcmEvent tap = *ev;
                tap.type = EV_TOUCH_DOWN; tap.x = g_tap_x; tap.y = g_tap_y;
                g_press_expect = g_tap_id;           /* 执行这一遍只认按下时点亮的那个目标 */
                shell_touch_route(&tap, st);
                g_press_expect = 0;
            }
        }
    }
    shell_press_up();                                /* 按下态至少再亮到 PRESS_MIN_MS */
    sc = shell_current();
    if(sc && sc->on_event) (void)sc->on_event(ev, st);
    g_tap_cancel = 0;
}

static void shell_dispatch(const PcmEvent *ev, const PcmState *st){
    const PcmScene *sc;
    static int s_dark_swallow_touch = 0;
    if(s_dark_swallow_touch){
        if(ev->type == EV_TOUCH_UP) s_dark_swallow_touch = 0;
        if(ev->type == EV_TOUCH_DOWN || ev->type == EV_TOUCH_MOVE || ev->type == EV_TOUCH_UP) return;
    }
    if(plat_display_is_dark() &&
       (ev->type == EV_TOUCH_DOWN || ev->type == EV_TOUCH_MOVE || ev->type == EV_TOUCH_UP ||
        ev->type == EV_KEY_DOWN || ev->type == EV_KEY_UP || ev->type == EV_ROTARY)){
        if(plat_display_wake()){ g_dirty = 1; g_dirty_full = 1; }
        if(ev->type == EV_TOUCH_DOWN){ s_dark_swallow_touch = 1; return; }
        if(ev->type == EV_TOUCH_MOVE || ev->type == EV_TOUCH_UP) return;
    }
    if(plat_bt_pair_pending() && shell_pair_blocks(ev)){
        return;
    }
    if(ev->type == EV_KEY_DOWN && ev->arg == K_SOURCE){
        plat_take_screen();
        if(shell_home()){ const PcmScene *h = shell_current(); if(h && h->on_event) (void)h->on_event(ev, st); }
        g_dirty = 1; g_dirty_full = 1;
        return;
    }
    if(ev->type == EV_KEY_DOWN && ev->arg == K_RADIO){
        if(plat_command(CMD_SET_SOURCE, SRC_FM) == 0){
            const char *rsc = pcm_source_scene(SRC_FM);
            if(rsc) shell_goto(rsc);
            g_dirty = 1; g_dirty_full = 1;
        }
        return;
    }
    if(ev->type == EV_KEY_DOWN && ev->arg == K_MEDIA){
        PcmState ms; int nx;
        plat_read_state(&ms);
        nx = pcm_next_source(ms.source);
        if(plat_command(CMD_SET_SOURCE, nx) == 0){
            const char *nsc = pcm_source_scene(nx);
            if(nsc) shell_goto(nsc);
            g_dirty = 1; g_dirty_full = 1;
        }
        return;
    }
    /* ★2026-09-23 触摸: 按下只试探(点亮), 抬起才执行 —— 见 shell_touch_down / shell_touch_up */
    if(ev->type == EV_TOUCH_DOWN){ shell_touch_down(ev, st); g_dirty = 1; g_dirty_full = 1; return; }
    if(ev->type == EV_TOUCH_UP){   shell_touch_up(ev, st);   g_dirty = 1; g_dirty_full = 1; return; }
    sc = shell_current();
    /* 先给场景, 场景不要再走全局 */
    if(!(sc && sc->on_event && sc->on_event(ev, st)))
        shell_global_key(ev);
    g_dirty = 1; g_dirty_full = 1;
}

/* 🔧 触摸按下注入入口(宿主触摸 / 模拟器 / 测试统一走这里): 走 shell_dispatch ⇒
 *   shell_touch_down, **只点亮不执行**; 要执行得再来一次 shell_inject_touch_up(抬起)。 */
void shell_inject_touch(int x, int y){
    PcmEvent ev; PcmState st;
    ev.type=EV_TOUCH_DOWN; ev.which=0; ev.arg=0; ev.x=x; ev.y=y;
    plat_read_state(&st);
    shell_dispatch(&ev, &st);
    g_dirty=1; g_dirty_full=1;
    pbv_check_released("inject_touch");      /* §7.3 防"忘了 release" */
}

/* ★2026-09-20 **抬起也要派发** —— 长按靠它。★2026-09-23 起抬起才**执行**这一次点击(shell_touch_up)。 */
void shell_inject_touch_up(int x, int y){
    PcmEvent ev; PcmState st;
    ev.type=EV_TOUCH_UP; ev.which=0; ev.arg=0; ev.x=x; ev.y=y;
    plat_read_state(&st);
    shell_dispatch(&ev, &st);
    g_dirty=1; g_dirty_full=1;
    pbv_check_released("inject_touch_up");
}

/* 🔧 调试/截图: 合成一次旋钮事件, 走**和真机同一条派发路径**。
 * 用在 Mac 预览(STUDIO_KNOB=n)上, 为的是截"焦点停在第 N 张卡"那种图。
 * ⚠️ 特意不提供"直接设 g_focus"的口子: 那样截出来的图可能和真机按同一条路走出来的不一样,
 *    而不一样的截图**不能当判据** —— 本项目在"量具和被测对象不是同一个东西"上栽过多次。 */
void shell_inject_rotary(int which, int delta){
    PcmEvent ev; PcmState st;
    ev.type=EV_ROTARY; ev.which=which; ev.arg=delta; ev.x=0; ev.y=0;
    plat_read_state(&st);
    shell_dispatch(&ev, &st);
    g_dirty=1; g_dirty_full=1;
    pbv_check_released("inject_rotary");
}

/* ★2026-09-23 合成一次按键(EV_KEY_DOWN), 走**真实的派发路径**(§8.2 (f)): SOURCE/TUNER/MEDIA 的外壳特判 →
 * 场景 → 全局, 和 shell_tick 里一模一样。Mac 预览 STUDIO_KEYS / 回归门用它; 键码是 pcm_sys.h 的 K_*。 */
void shell_inject_key(int k){
    PcmEvent ev; PcmState st;
    ev.type=EV_KEY_DOWN; ev.which=0; ev.arg=k; ev.x=0; ev.y=0;
    plat_read_state(&st);
    shell_dispatch(&ev, &st);
    g_dirty=1; g_dirty_full=1;
    pbv_check_released("inject_key");
}

/* ---------------- 主循环的一拍 ---------------- */
/* 返回 0 = 该退出。宿主(Mac 窗口 / 真机 main)反复调它。 */
static int shell_tick(void){
    PcmEvent ev;
    PcmState st;
    const PcmScene *sc;
    static PcmState last_st;
    static int have_last = 0;
    unsigned now, t_tick0 = plat_now_ms();
    int ov_a, in_anim;

    /* 先读状态 —— 事件处理要用它(早先版本在这之前就把 &st 传给 on_event, 是未初始化读) */
    plat_read_state(&st);
    /* ★2026-09-24 让出屏幕(倒车 / 优先事件)期间触摸不送到这里(抬起会丢) ⇒ 按到一半的点击作废。
     *   否则收回屏幕之后, 下一次抬起(另一次触摸的)会去执行让出之前那次按下(评审 2026-09-24)。 */
    if(g_tap_on && plat_is_yield()){ g_tap_on = 0; g_press_held = 0; shell_press_clear(); }
    if(plat_is_yield()){
        if(plat_display_wake()){ g_dirty = 1; g_dirty_full = 1; }
    } else if(plat_display_is_dark()){
        PcmCallList cl; int ck;
        if(plat_phone_calls(&cl) && cl.valid){
            for(ck = 0; ck < CALL_SLOTS; ck++){
                if(cl.state[ck] == CALL_RINGING || cl.state[ck] == CALL_DIALLING || cl.state[ck] == CALL_ALERTING){
                    if(plat_display_wake()){ g_dirty = 1; g_dirty_full = 1; }
                    break;
                }
            }
        }
    }

    /* 0. ★2026-09-23 通话相位 / 本次行程(§7.9): 先于事件 —— 场景这一拍解释按键时, 外壳记的相位已经是最新的 */
    trip_poll(&st);

    /* 1. 吃掉所有待处理事件(派发逻辑在 shell_dispatch, 和 shell_inject_* 同一条路) */
    while(plat_poll_event(&ev)){
        if(ev.type == EV_NONE) continue;
        shell_dispatch(&ev, &st);
    }

    /* 2. 状态变了就重画(省性能: SH4 上整屏 768KB/帧, 不能白刷) */
    {   int td = 0;
        /* 🎵 曲名/艺人/专辑/流派变化(无 strcmp): 含 空->有 = 等待页->播放页。
         * ★2026-09-19 艺人/专辑也要比。原来只比曲名 ——
         *   AVRCP 的元数据是**分条到的**(曲名先到, 艺人/专辑慢一拍), 曲名那一条已经刷过了,
         *   艺人到的时候没人标脏; 播放中靠每秒进度推进兜住了, 但**暂停时**进度不走,
         *   于是暂停状态下后到的艺人/专辑永远不上屏。 */
        td = str_chg(st.title,  last_st.title,  (int)sizeof st.title)
          || str_chg(st.artist, last_st.artist, (int)sizeof st.artist)
          || str_chg(st.album,  last_st.album,  (int)sizeof st.album)
          || str_chg(st.genre,  last_st.genre,  (int)sizeof st.genre);
        if(!have_last ||
           st.volume!=last_st.volume || st.source!=last_st.source ||
           st.play_state!=last_st.play_state ||
           st.u_minute!=last_st.u_minute || st.freq_khz!=last_st.freq_khz ||
           st.u_shuffle!=last_st.u_shuffle || st.u_repeat!=last_st.u_repeat || td){
            g_dirty = 1; g_dirty_full = 1;
        }
    }
    if(have_last && st.pos_ms/1000 != last_st.pos_ms/1000){
        const PcmScene *psc = shell_current();
        if(psc && psc->shows_pos){ g_dirty = 1; g_dirty_full = 1; } }
    /* Redraw when call state changes. */
    { static unsigned last_call_gen = 0;
      unsigned g = plat_phone_gen();
      if(g != last_call_gen){ last_call_gen = g; g_dirty = 1; g_dirty_full = 1; } }
    { static unsigned l_pbv = 0, l_trip = 0, l_conn = 0, l_btl = 0, l_btp = 0;
      static int l_ph = -1, l_btr = -1, l_btd = -1;
      unsigned a = plat_pbv_gen(), b = ptrip_gen(&g_trip), c = plat_bt_conn_gen();
      unsigned d = plat_bt_list_gen(), e = plat_bt_pair_done_gen();
      int p = ptrip_phase(&g_trip), r = plat_bt_ready(), sc = plat_bt_discoverable();
      if(a != l_pbv || b != l_trip || c != l_conn || d != l_btl || e != l_btp || p != l_ph || r != l_btr || sc != l_btd){
          l_pbv = a; l_trip = b; l_conn = c; l_btl = d; l_btp = e; l_ph = p; l_btr = r; l_btd = sc;
          g_dirty = 1; g_dirty_full = 1; } }
    { const PcmScene *asc = shell_current();
      static unsigned last_anim = 0;
      int iv = (asc && asc->anim_ms) ? asc->anim_ms(&st) : 0;
      if(iv > 0){
          unsigned n2 = plat_now_ms();
          if(last_anim == 0 || n2 - last_anim >= (unsigned)iv){ last_anim = n2; g_dirty = 1; }
      } else last_anim = 0; }
    /* 音量变化自动弹音量条 —— 系统级行为, 任何场景都有 */
    /* 🚫 **音量不再弹层**(2026-08-14)。弹层活着 ⇒ in_anim ⇒ 局部重绘被禁 ⇒ 整页重画,
     *   而且持续 1.66 秒 —— 台架上表现为"拧音量画面会跳"。
     *   音量现在画在各页的状态栏里(shell_draw_status), 拧一下 = 一次普通状态变化 = 重画一帧。
     *   ⚠️ 上面那段"状态变了就重画"里已经含 st.volume, 所以去掉弹层不影响刷新。 */
    shell_icp_tick();
    shell_pair_tick();
    /* ★2026-09-23 触摸按下反馈: 刚按下 / 刚熄灭 ⇒ 整页重画一帧 */
    if(shell_press_tick()){ g_dirty = 1; g_dirty_full = 1; }
    last_st = st; have_last = 1;

    /* 3. 画。动画期间(转场/弹层)必须每帧画, 不能等 dirty */
    now    = plat_now_ms();
    /* 🚨 自适应转场: 量一拍实际多久, **装不下动画就干脆不做动画**。
     *   台架实测一拍 ~358ms > 220ms 转场 —— 这种机器上淡入只会闪一下黑再跳到位,
     *   既难看又白搬两次整屏(每次 258ms)。Mac 上一拍 33ms, 动画照常。 */
    { static unsigned last_now = 0;
      if(last_now){ unsigned d = now - last_now; if(d < 5000) g_tick_ms = d; }
      last_now = now; }
    /* 硬闸门: 平台说做不起动画就不做。再叠一层实测保护(一拍太慢也不做)。 */
    g_fade_ms = (!plat_can_animate() || g_tick_ms * 2 >= SCENE_FADE_MS) ? 0 : SCENE_FADE_MS;
    ov_a   = shell_ov_alpha(now);
    in_anim = (ov_a > 0) || (now - g_scene_t0 < g_fade_ms);
    /* 🚨 动画结束必须**补画最后一帧**, 否则屏幕永久停在动画的中间态。
     *   2026-08-05 台架实测: 切到蓝牙页后**整屏纯黑不动**。
     *   原因是真机一拍 ~358ms(100ms sleep + 258ms 整屏拷进显存), 比整个 220ms 转场还长:
     *     第1拍 t≈0  -> 淡入 alpha=255 = 全黑, 画出去;
     *     第2拍 now-t0 已 >220ms -> in_anim=false, 而 g_dirty 上一拍就清了 -> 再也不画。
     *   Mac 上一拍 33ms 所以永远碰不到, 这是**只有真机才暴露的时序 bug**。 */
    if(g_was_anim && !in_anim){ g_dirty = 1; g_dirty_full = 1; }
    g_was_anim = in_anim;
    sc = shell_current();
    g_tick_ev_ms = plat_now_ms() - t_tick0; g_tick_draw_ms = 0;
    if(sc && (g_dirty || in_anim)){
        u16_ *fb = plat_framebuf();
        if(fb){
            unsigned t = now - g_scene_t0, t_r0 = plat_now_ms(), t_r0us = SHELL_NOW_US();
#ifdef SHELL_NOW_KI
            unsigned t_r0ki = SHELL_NOW_KI();
#endif
            /* 🔪 局部重绘: 只有这一拍**没有任何整页级理由**、且不在转场/弹层动画中时才走。
             *   场景没实现 anim_rect 或它返回 0 -> 不设裁剪 -> 整页, 行为与以前完全一致。 */
            int part = 0;
            if(g_dirty && !g_dirty_full && !in_anim && sc->anim_rect){
                int ax0, ay0, ax1, ay1;
                if(sc->anim_rect(&st, &ax0, &ay0, &ax1, &ay1) && ax1 > ax0 && ay1 > ay0){
                    gfx_clip_set(ax0, ay0, ax1, ay1);
                    part = 1;
                }
            }
            sc->render(fb, &st, t);
            gfx_target(fb); v3_version_corner();
            if(part) gfx_clip_reset();
            g_render_ms = plat_now_ms() - t_r0;
            if(g_fade_ms && t < g_fade_ms) shell_fade_scene(fb, 255 - (int)(t*255/g_fade_ms));
            if(g_pair_on) shell_pair_modal(fb);
            { int icx; if(shell_icp_x(&icx)) shell_incoming_panel(fb, icx, shell_icp_act_ms()); }
            if(ov_a > 0) shell_draw_overlay(fb, ov_a);
            g_render_us += SHELL_NOW_US() - t_r0us; g_render_n++; if(!part) g_render_full_n++;
#ifdef SHELL_NOW_KI
            g_render_ki += SHELL_NOW_KI() - t_r0ki;
#endif
#ifndef STUDIO_VFB_OUTPUT
            plat_present();
#else
            /* VFB 模式: shell 只把帧渲染进 g_fb, 上屏由 main 每拍统一驱动
               (present 每拍跑=差分+滚动带清原厂; 若这里也 present 会双拷贝拖慢)。 */
#endif
        }
        g_dirty = 0; g_dirty_full = 0;   /* ⚠️ full 也必须清, 否则一次整页之后局部路径永远进不去 */
        g_drew = 1;                      /* ★2026-09-18 告诉 main: 这一拍真画了新东西 */
        g_tick_draw_ms = plat_now_ms() - t_tick0 - g_tick_ev_ms;
    }
    pbv_check_released("shell_tick");    /* §7.3 (d): 每拍结尾查一次, 场景忘了 release 就报 ‼️ 并强制放手 */
    return 1;
}
/* Returns 1 if the previous tick rendered a new frame and clears the flag. */
static int shell_took_draw(void){ int d = g_drew; g_drew = 0; return d; }

#endif /* PCM_SHELL_C */
