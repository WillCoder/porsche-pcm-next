/*
 * scene_phone.c — Phone Scene (Recents, Contacts, Keypad)
 *
 * Uses double-buffered PbView snapshots via pbv_acquire()/pbv_release(),
 * session trip call tracking via phone_trip.c, and abstract CMD_PHONE_*
 * commands via plat_command().
 */
#ifndef SCENE_PHONE_C
#define SCENE_PHONE_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"
#include "../sys/phone_vm.h"

/* 第二道门(第一道在 pcm_caps.h): 谁在电话页里动手画时长 / 号码类型 / 头像, 第一眼先看到这里 */
#if CAP_CALL_DURATION || CAP_NUMBER_TYPE_LABEL || CAP_CONTACT_PHOTO
#error "没有数据来源, 先接数据再开(CAP_CALL_DURATION / CAP_NUMBER_TYPE_LABEL / CAP_CONTACT_PHOTO)"
#endif

/* ═══════════════ §3 几何常量(画和命中共用; 半开区间 [x0,x1)) ═══════════════
 * ⚠️ 通讯录分节几何 CL_ROW_H / CL_HDR_H / CL_GAP_* / CL_Y0 / CL_Y1 在 phone_vm.h(分页在工作线程上算, 同一份), 这里不重定义。
 * ⚠️ 光晕宽 GLOW_N 在 shell_draw.c。 */
/* 顶栏 */
#define TB_BACK_X1   76      /* 返回命中 [0,76)x[0,60) */
#define TB_TOP_Y1    60      /* y<60 的触摸全部由场景吃掉(不落进外壳 x<70&&y<52 的隐形返回热区) */
#define SEG_X0       88      /* 页签容器左缘 */
#define SEG_Y        9
#define SEG_H        36      /* 容器 y 9..45, 中心 27 = V3_TOP_CY */
#define SEG_R        18
#define SEG_IN       2       /* 选中段(thumb)内缩 */
#define SEG_PAD      16      /* 段宽 = 文字宽 + 2*SEG_PAD(段 0 另加 SEG_BADGE_RSV) */
#define SEG_BADGE_RSV 14     /* 段 0 给角标预留(有没有角标都留, 版式不跳) */
#define SEG_CY       27
#define SEG_RAIL_Y   51      /* 当前段红线: x = 文字左缘, 宽 = 文字宽, 高 2 */
#define SEG_RAIL_H   2
#define HIT_GAP      4       /* 相邻两个不同目标各从分界让 4px ⇒ 死区 8 */
#define BADGE_H      20      /* 未看角标: 胶囊 高 20, 宽 = 文字宽 + 8(至少 20), 圆角 10 */
#define BADGE_PAD    8
#define BADGE_CY     13
#define BADGE_GAP    3       /* 角标左缘 = 段 0 文字右缘 + 3 */
/* 头带(= 来电横幅 64..116) */
#define HB_CY        90
#define FSEG_X0      32      /* 「全部|未接」分段控件 */
#define FSEG_Y       72
#define FSEG_H       36
#define FSEG_R       18
#define FSEG_PAD     18
#define HB_HIT_Y0    68      /* 头带控件命中 [68,112) */
#define HB_HIT_Y1    112
#define HB_TEXT_R    688     /* 头带状态字限宽右界 */
#define HB_STAT_GAP  20      /* 状态字 x = 分段控件右缘 + 20 */
#define HB_CON_X     32      /* 通讯录头带状态字 x */
#define HB_LET_X     40      /* V_LETTERS 头带 "按首字母跳转" x */
/* 最近通话行(两行式) */
#define LR_X         32
#define LR_W         656     /* 卡片 x 32..688 */
#define LR_Y0        124
#define LR_H         64
#ifdef PB_TEST_BAD_GEOM      /* §3.2 证伪: 自检必须报错 */
#define LR_STEP      76
#else
#define LR_STEP      80      /* 卡间距 16 = 2*GLOW_N */
#endif
#define LR_N         4
#define LR_R         14
#define LR_Y(i)      (LR_Y0 + (i)*LR_STEP)   /* 124/204/284/364, 底 428 */
#define LR_TX        52      /* 文字左缘 */
#define LR_TIME_R    612     /* 时间右对齐线 */
#define LR_TIME_GAP  16      /* 主文字离时间 */
#define LR_L1        22      /* 第一行中心 = y+22; 没有第二行时 y+LR_H/2 */
#define LR_L2        47      /* 第二行中心 = y+47 */
#define LR_L2_R      602     /* 第二行限宽右界 */
#define LR_ICON_CX   59      /* ↗ ICON_CALL_OUT 中心 x */
#define LR_ICON_TX   72      /* 有 ↗ 时第二行文字起点 */
#define LR_BTN_CX    654     /* 圆 632..676, cy = y+32, 右内边距 12 */
#define LR_BTN_D     44
#define LR_HIT_X0    24
#define LR_BODY_X1   618     /* 有号码的行: 行体命中 [24,618) */
#define LR_BODY_X1_NB 692    /* 没号码的行: 行体命中 [24,692), 离翻页列 8 */
#define LR_BTN_HX0   626     /* 行内按钮命中 [626,682)x[y+4,y+60) */
#define LR_BTN_HX1   682
#define LR_HIT_PAD   4       /* 行体命中上下各扩 4 ⇒ 行间死区 8 */
/* 通讯录分节列表(一行式) */
#define CL_HDR_X     52      /* 分节标题和行文字左对齐(iOS 同) */
#define CL_HIT_X1    692     /* 行命中 [24,692)x[y-4,y+60) */
#define CL_DETAIL_R  648     /* 右列(号码 / "N 个号码" / "无号码")右对齐线 */
#define CL_CHEV_CX   666     /* › */
#define CL_NAME_GAP  24      /* 名字限宽 = 右列左缘 - 24 */
/* 翻页列 */
#define PG_X         704
#define PG_W         64
#define PG_UP_Y      124
#define PG_UP_H      96
#define PG_MID_Y     236     /* 最近通话: "p/N"(不可点); 通讯录: 字母跳转卡(可点, 可聚焦) */
#define PG_MID_H     80
#define PG_DN_Y      332
#define PG_DN_H      96
#define PG_R         14
#define PG_HIT_PAD   4       /* [700,772) */
#define PG_LET_CY    266     /* 跳转卡: 本页字母 FS_TITLE */
#define PG_PN_CY     296     /* 跳转卡: p/N FS_FOOT */
#define PG_PN_W      56
/* 通话详情 V_CALL */
#define VC_IDX       40      /* 身份块左缘(y 124..196, 不在头带里) */
#define VC_IDW       408
#define VC_ID_CY1    146     /* 有名字: 名字 */
#define VC_ID_CY2    178     /*         号码 */
#define VC_ID_CY     158     /* 没名字: 号码 / 未知号码 */
#define VC_HX        32      /* 历史卡 (32,200,424,228) */
#define VC_HY        200
#define VC_HW        424
#define VC_HH        228
#define VC_R         14
#define VC_HDR_CY    226     /* 表头 */
#define VC_HDR_ICX   55      /* ↗ / 红点中心 x */
#define VC_HDR_TX    48      /* 表头文字(没有图标) */
#define VC_HDR_TX2   68      /* 表头文字(有图标或红点) */
#define VC_DOT_R     4       /* 未接红点 d8 */
#define VC_SEP_X     48
#define VC_SEP_Y     246
#define VC_SEP_W     392
#define VC_HIST_CY0  270
#define VC_HIST_STEP 28
#define VC_HIST_END  420     /* 下一行 cy+28 超过它就改写 "+K" */
#define VC_AX        472     /* 右栏: 号码卡(拨号) / 编辑后拨号卡; 号码为空时右栏整体不画 */
#define VC_AW        296
#define VC_A_Y       124
#define VC_A_H       96
#define VC_B_Y       236
#define VC_B_H       72
#define VC_TX        488
#define VC_NUM_CY1   158     /* 有第二行 */
#define VC_NUM_CY2   188
#define VC_BTN_CX    728     /* 圆 700..756, 右内边距 12; cy = VC_A_Y + VC_A_H/2 */
#define VC_BTN_D     56
#define VC_NUM_LIM   192     /* = VC_AW-16-16-VC_BTN_D-16 */
#define VC_EDIT_CY   272
#define VC_EDIT_LIM  240     /* 编辑卡文字限宽(= VC_AW-16-40) */
#define VC_CHEV_CX   746
#define VC_HIT_X0    468
#define VC_HIT_X1    772
#define VC_A_HY0     120
#define VC_A_HY1     224
#define VC_B_HY0     232
#define VC_B_HY1     312
/* 联系人卡 V_CONTACT */
#define CC_LX        40      /* 左栏: 名字(最多两行) + 号码数 */
#define CC_LW        272
#define CC_NAME_CY1  146
#define CC_NAME_CY2  178
#define CC_SUB_CY1   180     /* 名字一行时 */
#define CC_SUB_CY2   212     /* 名字两行时 */
#define CC_SUB_STEP  28
#define CC_RX        328     /* 右栏号码行 */
#define CC_RW        440
#define CC_ROW_Y(i)  (124 + (i)*80)
#define CC_ROW_H     64
#define CC_R         14
#define CC_TX        344
#define CC_NUM_DY1   22      /* 有第二行: 号码 y+22, 第二行 y+44 */
#define CC_NUM_DY2   44
#define CC_BTN_CX    732     /* 圆 708..756, 右内边距 12 */
#define CC_BTN_D     48
#define CC_NUM_LIM   348     /* = CC_RW-16-12-CC_BTN_D-16 */
#define CC_HIT_X0    324     /* 号码行命中 [324,772)x[y-2,y+66): 一点就拨, 死区 12 */
#define CC_HIT_X1    772
#define CC_HIT_PAD   2
/* 首字母格 V_LETTERS(行列数 PB_LG_ROWS / PB_LG_COLS / PB_LG_COLS_PG 在 phone_vm.h: 版式由纯函数 pbm_lg_layout 算, 同一份)。
 * ★Will 09-28 定: 方案 2(只列有人的组) + 兜底(§4.7)。一页 8 列; 超过 32 格才分两页 7 列, 第 7 列命中右缘 = LG_CX(6)+40 = 632,
 * 离翻页列命中 700 有 68。 */
#define LG_CX(c)     (64 + (c)*88)
#define LG_CY(r)     (156 + (r)*80)
#define LG_D         64
#define LG_HW        40      /* 命中 [cx-40,cx+40)x[cy-36,cy+36) */
#define LG_HH        36
/* 拨号键盘 */
#define KP_CX(c)     (512 + (c)*104)
#define KP_CY(r)     (156 + (r)*80)
#define KP_D         64
#define KP_HW        48      /* 键命中 96x72 >= 现有规格 96x62 */
#define KP_HH        36
#define KP_DIG_DY    6       /* 有字母的键: 数字 cy-6, 字母 cy+17 */
#define KP_LET_DY    17
#define KP_LCX       236     /* 左栏中线, 左栏 x 40..432 */
#define KP_NUM_W     392
#define KP_NUM_CY    164     /* 空闲态: 号码 */
#define KP_HINT_CY   204     /*         名字提示 / 拨出反馈 */
#define KP_NOSTATE_CY 244    /*         CallList 读不到 */
#define KP_DEV_CY    306     /*         设备名(来自 GAP) */
#define KP_C_ST_CY   150     /* 通话态: 状态词 FS_TITLE 红 */
#define KP_C_WHO_CY  190     /*         对方: 名字或号码 FS_TITLE */
#define KP_C_NUM_CY  222     /*         有名字时, 对方号码 FS_BODY SEC */
#define KP_C_ENT_CY  262     /*         之前输入的号码 FS_BODY SEC(非空才画) */
#define KP_C_NOTE_CY 306     /*         按键说明 FS_FOOT SEC */
#define KP_ACT_CY    384     /* 底排中心线 */
#define KP_ACT_D     72      /* 主动作圆 200..272 */
#define KP_ACT_GAP   2       /* 实心时光晕内缝 */
#ifdef PB_TEST_BAD_GEOM
#define KP_LBL_CY    432
#else
#define KP_LBL_CY    442     /* 主动作标签; 墨迹顶 437, 离光晕外沿 430 有 7 */
#endif
#define KP_LBL_W     104
#define KP_CLR_CX    104
#define KP_BS_CX     368
#define KP_PILL_W    96
#define KP_PILL_H    48
#define KP_PILL_HPAD 8       /* 药丸命中外扩 8 */
#define KP_ACT_HX0   184     /* 主动作命中 [184,288)x[340,440) */
#define KP_ACT_HX1   288
#define KP_ACT_HY0   340
#define KP_ACT_HY1   440
/* 状态面板 */
#define SP_CX        400
#define SP_CY1       250
#define SP_CY2       290
#define SP_W         736
/* 命中区下缘上限(§3.2-4) */
#define PB_HIT_YMAX  440
/* 时间闸(ms) */
#define PB_TOUCH_GUARD_MS    400
#define PB_SETTLE_MS         1500   /* 通话相位变化后, 所有拨号/接听/挂断入口不响应 */
#define PB_DIAL_DEBOUNCE_MS  2500   /* 两次拨号最小间隔; 也是"拨号后多久才接受挂断" */
#define PB_FB_NORESP_MS      8000
#define PB_FB_END_MS         13000
#define PB_UPDATED_MS        3000
#define PB_FOCUS_FRESH_MS    15000
#define PB_QUIET_MS          3000
#define PB_ANIM_MS           500
/* 拨号键盘录入上限 = 清洗后能拨的上限(phone_model.c PB_DIAL_MAX = 31)。评审 minor: 原来能输 39 位, 拨号时清洗只留前 31 位,
 * 屏上显示的是"..."+尾部 ⇒ 拨出去的号码和屏上的对不上。 */
#ifdef PB_TEST_NO_KP_LIMIT
#define PB_KP_MAX            39
#else
#define PB_KP_MAX            PB_DIAL_MAX
#endif

/* ═══════════════ 状态 ═══════════════ */
enum { PB_TAB_REC, PB_TAB_CON, PB_TAB_PAD };
enum { PB_VW_LIST, PB_VW_CALL, PB_VW_CON, PB_VW_LET };
#define PBF_HIDE (-3)            /* 焦点: 不画 */
#define PBF_TAB  (-2)            /* 页签容器 */
#define PBF_HEAD (-1)            /* 头带控件(最近通话: 筛选; 通讯录: 字母跳转卡) */
#define KF_ACT   12              /* 键盘: 主动作 */
#define KF_BS    14              /*       ⌫ */
#define KF_CLR   15              /*       清除 */
enum { ACT_DIAL, ACT_ANSWER, ACT_HANGUP };
enum { PB_SRC_SNAPSHOT, PB_SRC_TRIP, PB_SRC_KEYPAD };
enum { FBT_NONE, FBT_ROW, FBT_CON, FBT_PAD };       /* 反馈贴在哪: 最近通话行(列表或 V_CALL) / 联系人号码 / 键盘 */
enum { FB_NONE, FB_REQ, FB_NORESP, FB_NOSTATE };
enum { TONE_INK, TONE_SEC, TONE_MUT, TONE_RED, TONE_WHITE };
/* 命中类(§3.1 命中表 pb_hits 用; 放在这里是因为画按下态也要用) */
enum { PBH_NONE, PBH_BACK, PBH_TAB, PBH_FALL, PBH_FMISS, PBH_PGUP, PBH_PGDN, PBH_JUMP, PBH_ROW, PBH_RBTN,
       PBH_CROW, PBH_VCNUM, PBH_VCEDIT, PBH_VCON, PBH_LET, PBH_KEY, PBH_CLR, PBH_BS, PBH_ACT };
/* 触摸按下反馈(sys/shell_press.h; Will 2026-09-23 "触摸必须有反馈, 改背景色就可以了"):
 * 按下态编号 = 命中类 << 8 | 命中参数(页内行号 / 键号 / 字母格号…), 场景内唯一且非 0(PBH_BACK 走外壳的 PRESS_ID_BACK)。
 * pb_touch 在命中判定那一拍 mark(时间闸 / 禁用态拒绝动作时也 mark: 颜色照变, 动作照拒); 画的地方用 pb_pr() 查。 */
#define PB_PRESS(id, arg) (((id) << 8) | ((arg) & 0xff))
static int pb_pr(int id, int arg){ return shell_press_on(PB_PRESS(id, arg)); }

/* 内容键(§7.5): 场景里存"键", 下标只是缓存 */
typedef struct { int kind; unsigned key; int dir; char norm[24]; int near; } PbRk;   /* kind 0 无 / 1 行程行 / 2 库分组 */
typedef struct { int valid; unsigned key; char name[PIMR_NAME]; char num0[PIMR_NUMLEN]; int near; } PbCk;
typedef struct { int kind; PbRk row; PbCk con; char num[PIMR_NUMLEN]; } PbTarget;   /* num = 号码原样(头带显示 / 联系人号码匹配) */
typedef struct { unsigned char trip; short idx; } PbRowRef;   /* 最近通话第 i 行: 行程记录下标 / 库分组下标 */
typedef struct {                                             /* 一行要画 / 要拨的全部内容(指针只在这一次持有期间有效) */
    int trip, dir, kind, utc, cnt, trunc, hh, mm;
    unsigned key;
    const char *num, *name, *when;
    const PbRec *lr;
} PbRowV;

static int g_pb_tab = PB_TAB_REC, g_pb_view = PB_VW_LIST, g_pb_focus = PBF_HIDE, g_pb_filter = 0;
static int g_pb_pg[3];                         /* 每个页签各自的页码(enter 时全部归 0) */
static int g_pb_sub = -1;                      /* 子视图对象: V_CALL = 行号; V_CONTACT = 联系人下标 */
static int g_pb_sub_vis = 0;                   /* 子视图是旋钮/按键打开的(关掉时焦点还原到原条目) */
static int g_pb_let_focus_letter = -1;         /* V_LETTERS 焦点所在字母(重绑按字母找回) */
static int g_pb_let_pg = 0;                    /* V_LETTERS 当前页(首字母格超过 32 格分两页时, §4.7) */
static unsigned g_pb_view_t0, g_pb_focus_ms, g_pb_upd_t0, g_pb_now;
static int g_pb_upd = 0;
static char g_pb_num[40];                      /* 拨号键盘的号码(离开再回来保留) */
static char g_pb_sub_num[PIMR_NUMLEN];         /* V_CONTACT 焦点号码的字符串拷贝(重绑按字符串找回) */
static PbRk g_pb_k_focus, g_pb_k_sub, g_pb_k_page;
static PbCk g_pb_ck_focus, g_pb_ck_sub, g_pb_ck_page;
static unsigned g_pb_page_hash = 0;              /* 上一个入口结尾记下的内容签名(pb_sig) */
static unsigned g_pb_sig_t0 = 0; static int g_pb_sig_hot = 0;   /* 重绑让内容签名变了的时刻(旋钮按下 / 接听键的 400ms 闸) */
static int g_pb_rec_drawn = 0;                 /* 这次访问里最近通话列表真的画出来过(leave 推进水位线的前提) */
static int g_pb_unseen = 0;
static PbWm g_pb_wm;
/* 拨号 */
static unsigned g_pb_last_dial_ms = 0; static int g_pb_dialed = 0;
static struct { int on; unsigned t0; PbTarget tg; } g_pb_fb;
/* 每个入口开头算一次 */
static const PbView *g_pb_v = 0;
static int g_pb_depth = 0, g_pb_bind = B_UNK, g_pb_bind_prev = B_UNK, g_pb_nconn = -1, g_pb_eat = 0;
static PbBtDev g_pb_dev[PB_BTDEV_MAX];
static char g_pb_conn[PB_BTDEV_MAX][13];
static PbRowRef g_pb_rows[TRIP_MAX + PBV_MAXREC];
static int g_pb_nrows = 0, g_pb_ntrip = 0, g_pb_lib_shown = 0;
static PbState g_pb_ls_r, g_pb_ls_c;
static unsigned g_pb_sig_vgen, g_pb_sig_tgen, g_pb_sig_conn; static int g_pb_sig_bind = -1, g_pb_sig_filter = -1, g_pb_sig_ok = 0;
/* 顶栏布局(seg_layout 每帧算; 画、命中、自检共用) */
static int g_pb_seg_x[3], g_pb_seg_w[3], g_pb_seg_tx[3], g_pb_seg_tw[3], g_pb_seg_cw;
static int g_pb_drawn_live = 0;                /* 上一帧画进了会随时间变的东西(反馈 / 列表已更新 / 时间闸) ⇒ 到期后还要再画一帧 */
static int g_pb_tap_armed = 0, g_pb_tap_guard = 0;           /* ★触摸按下时记: 这一下落在触摸闸内没有 */
static unsigned g_pb_tap_vt0 = 0;                           /* 按下时的 g_pb_view_t0(按住期间变了 ⇒ 视图变了) */

/* ═══════════════ 小工具 ═══════════════ */
static const char *pb_ell(const char *s, int end){ return gfx_ell_str(gfx_u8_last_cp(s, end)); }   /* §2.3 唯一的省略号选择 */
static void pb_log(const char *a, const char *b, const char *c){
    char buf[256]; buf[0] = 0;
    pbm_cat(buf, (int)sizeof buf, a); if(b) pbm_cat(buf, (int)sizeof buf, b); if(c) pbm_cat(buf, (int)sizeof buf, c);
    pbm_cat(buf, (int)sizeof buf, "\n"); plat_log(buf);
}
static void pb_tail4(const char *num, char out[8]){        /* 日志只记号码后 4 位 */
    int n = pbm_slen(num), i = n > 4 ? n - 4 : 0, k = 0;
    out[k++] = '*'; while(num[i] && k < 7) out[k++] = num[i++]; out[k] = 0;
}
static void pb_name_disp(const char *name, int trunc, char *out, int cap){   /* 名字 + (读取端截断过 ⇒ 省略号) */
    pbm_cpy(out, cap, name);
    if(trunc) pbm_cat(out, cap, pb_ell(out, pbm_slen(out)));
}
static int pb_tw(const char *s, int sc){ return gfx_text_w_s(s, sc); }
static int pb_tx(int x, int cy, const char *s, int sc, int maxw, int tone){
    int y = gfx_cap_y(cy, sc);
#ifdef PB_TEST_TEXT_HOOK
    PB_TEST_TEXT_HOOK(s);                                          /* 回归门记录上屏文字(产品构建没有这一行) */
#endif
    switch(tone){
    case TONE_SEC:   return gfx_text_lim_e(x, y, s, sc, maxw, GFX_ELL_AUTO, V3_SEC);
    case TONE_MUT:   return gfx_text_lim_e(x, y, s, sc, maxw, GFX_ELL_AUTO, V3_MUT);
    case TONE_RED:   return gfx_text_lim_e(x, y, s, sc, maxw, GFX_ELL_AUTO, V3_RED);
    case TONE_WHITE: return gfx_text_lim_e(x, y, s, sc, maxw, GFX_ELL_AUTO, V3_WHITE);
    default:         return gfx_text_lim_e(x, y, s, sc, maxw, GFX_ELL_AUTO, V3_INK);
    }
}
static void pb_tx_c(int cx, int cy, const char *s, int sc, int maxw, int tone){
    int w = pb_tw(s, sc); if(maxw > 0 && w > maxw) w = maxw;
    pb_tx(cx - w/2, cy, s, sc, maxw, tone);
}
static void pb_tx_r(int rx, int cy, const char *s, int sc, int tone){ pb_tx(rx - pb_tw(s, sc), cy, s, sc, 0, tone); }
/* 卡片 / 圆卡。on = 按下态: 只换底色(V3_PRESSED 提亮 8%), 描边不变; on=0 的像素和原来逐字节相同 */
static void pb_card_p(int x, int y, int w, int h, int rad, int on){
    if(on) gfx_rrect(x, y, w, h, rad, V3_PRESSED(V3_CARD)); else gfx_rrect(x, y, w, h, rad, V3_CARD);
    gfx_rrect_ring(x, y, w, h, rad, V3_LINE, 255);
}
static void pb_card(int x, int y, int w, int h, int rad){ pb_card_p(x, y, w, h, rad, 0); }
static void pb_ccard_p(int cx, int cy, int d, int on){
    if(on) gfx_circle(cx, cy, d/2, V3_PRESSED(V3_CARD)); else gfx_circle(cx, cy, d/2, V3_CARD);
    gfx_rrect_ring(cx - d/2, cy - d/2, d, d, d/2, V3_LINE, 255);
}
/* 圆形按钮。⛔ V3_GREEN / V3_GREEN_BG 只许出现在这里和 pb_act_draw(build.sh lint ⑬): 绿色只表示"呼叫/接听"。
 * on = 按下态: 实心绿 / 红压暗 15%(V3_PRESSED_SOLID), 浅绿底 / 禁用灰底提亮 8%(V3_PRESSED); 图标颜色不变。
 * 禁用键按下也变色(Will: 触摸必须有反馈), 动作照旧由调用方拒绝。 */
enum { BTN_GREEN, BTN_TINT, BTN_OFF, BTN_RED };
static void pb_round_btn(int cx, int cy, int d, int kind, int icon, int on){
    switch(kind){
    case BTN_GREEN:
        if(on) gfx_circle(cx, cy, d/2, V3_PRESSED_SOLID(V3_GREEN)); else gfx_circle(cx, cy, d/2, V3_GREEN);
        gfx_icon(cx, cy, icon, V3_WHITE); break;
    case BTN_TINT:
        if(on) gfx_circle(cx, cy, d/2, V3_PRESSED(V3_GREEN_BG)); else gfx_circle(cx, cy, d/2, V3_GREEN_BG);
        gfx_icon(cx, cy, icon, V3_GREEN); break;
    case BTN_RED:
        if(on) gfx_circle(cx, cy, d/2, V3_PRESSED_SOLID(V3_RED)); else gfx_circle(cx, cy, d/2, V3_RED);
        gfx_icon(cx, cy, icon, V3_WHITE); break;
    default:                                                       /* 禁用 */
        if(on) gfx_circle(cx, cy, d/2, V3_PRESSED(V3_CARD2)); else gfx_circle(cx, cy, d/2, V3_CARD2);
        gfx_icon(cx, cy, icon, V3_MUT); break;
    }
}
/* §11.8: 名字里至少一个非空格字符在 FS_TITLE(含跨档回退)找得到字形 */
/* ★2026-09-24 "能画" = **有墨迹**的字形(w、h 都不为 0)。v2.94 完整字库把 NBSP / 全角空格 U+3000 / en/em 空格也烤进去了,
 *   它们在字库里、但画出来是空白 —— 以前只跳过 ASCII 空格, 于是"全角空格 + emoji"这种名字被当成能画, 不再退回号码
 *   (评审 wf_5485e328)。 */
static int pb_ink(const SFontGlyph *g){ return g && g->w > 0 && g->h > 0; }
static int pb_drawable(const char *s){
    int cp, gsc, want = SF_NOMINAL*FS_TITLE/16;
    while(*s){
        const SFontGlyph *g;
        s += pbm_u8dec(s, &cp);
        if(cp == ' ') continue;
        gfx_sc(FS_TITLE);
        if(pb_ink(gfx_glyph(cp))) return 1;
        g = gfx_glyph_any(cp, want, &gsc);
        gfx_pick_strike(want);
        if(pb_ink(g)) return 1;
    }
    return 0;
}

/* ═══════════════ §5.1 绑定 + 名字回查闸 ═══════════════ */
/* scene_phone.c 和横幅钩子共用。唯一允许在工作线程之外调用 pbm_lookup 的地方(build.sh lint 拦别处)。 */
static const char *pb_lookup_gated(const PbView *v, int bind, const char *raw){
#ifndef PB_TEST_NO_LOOKUP_GATE
    if(bind == B_OTHER) return 0;          /* 上一部手机的通讯录已隐藏, 也不许拿来配名字 */
#else
    (void)bind;
#endif
    return pbm_lookup(v, raw);
}
/* 回查名是否被截断过(读取端 name_trunc) */
static int pb_lookup_trunc(const PbView *v, const char *name){ return (pbm_name_flags(v, name) & PB_F_NAME_TRUNC) != 0; }
/* GAP 已连接集合(有界 seqlock 读) → 12 位地址表; 返回台数, -1 = GAP 表从没收到过 */
static int pb_conn_read(PbBtDev *dev, char (*addr)[13]){
    int n = plat_bt_connected(dev, PB_BTDEV_MAX), i;
    if(n > PB_BTDEV_MAX) n = PB_BTDEV_MAX;
    for(i = 0; i < n; i++) pbm_addr12(dev[i].addr, addr[i]);
    return n;
}
/* §5.1 绑定: 快照来源 src_addr 对照 GAP 已连接集合(有界 seqlock 读, 纯内存)。场景每个入口算一次, 横幅钩子自己也算一次 */
static int pb_bind_now(const PbView *v, PbBtDev *dev, char (*conn)[13], int *nconn){
    *nconn = pb_conn_read(dev, conn);
    return pbm_bind(v->src_addr, (const char (*)[13])conn, *nconn);
}
/* 通话相位(§5.2): 场景现读一次 CallList; 和外壳记下的不同 ⇒ 这一拍刚变(按 0ms 前处理) */
static int pb_calls(PcmCallList *cl){ return plat_phone_calls_fresh(cl); }
static int pb_phase_now(void){ PcmCallList cl; int ok = pb_calls(&cl); return ptrip_phase_of(ok, cl.state); }
static unsigned pb_phase_age(int ph_now){
#ifdef PB_TEST_NO_SETTLE
    (void)ph_now; return 0xFFFFFFFFu;                              /* 证伪: 相位刚变闸 / 通话结束闸全拆 */
#else
    if(ph_now != shell_call_phase()) return 0;
    return ptrip_phase_age(shell_trip(), g_pb_now);
#endif
}
static int pb_in_call(void){ PcmCallList cl; return pb_calls(&cl) && plat_phone_active_slot(&cl) >= 0; }
/* 能不能拨: 只看通话相位和时间闸。⛔ st.u_bt_link(来自 AVRCP 节点)在电话页一律不读(§5.2)。 */
static int pb_can_dial(void){ int ph = pb_phase_now(); return ph == PH_IDLE && pb_phase_age(ph) >= PB_SETTLE_MS; }
/* 主动作键: 画和按共用这一个判定。*en = 这一刻按下去会不会执行 */
static int pb_act(int *en){
    int ph = pb_phase_now(); unsigned age = pb_phase_age(ph);
    if(ph == PH_IDLE){ *en = g_pb_num[0] && age >= PB_SETTLE_MS; return ACT_DIAL; }
    if(ph == PH_RING){ *en = age >= PB_SETTLE_MS; return ACT_ANSWER; }
#ifdef PB_TEST_NO_DIAL_DEBOUNCE
    *en = age >= PB_SETTLE_MS;
#else
    *en = age >= PB_SETTLE_MS && (!g_pb_dialed || g_pb_now - g_pb_last_dial_ms >= PB_DIAL_DEBOUNCE_MS);   /* 拨号后挂断闸 */
#endif
    return ACT_HANGUP;
}
static int pb_gate_pending(void){                                   /* 时间闸还没到期 ⇒ 到期那一刻要重画 */
    unsigned age = pb_phase_age(pb_phase_now());
    if(age < PB_SETTLE_MS) return 1;
    return g_pb_dialed && g_pb_now - g_pb_last_dial_ms < PB_DIAL_DEBOUNCE_MS;
}

/* ═══════════════ 行 / 键 / 重绑(§7.5) ═══════════════ */
static const PbRec *pb_lib(int missed_only){ return missed_only ? g_pb_v->rec_m : g_pb_v->rec; }
static void pb_row(int i, PbRowV *o){
    PbRowRef rf = g_pb_rows[i];
    o->hh = o->mm = -1; o->lr = 0; o->utc = 0; o->cnt = 1; o->trunc = 0; o->when = "";
    if(rf.trip){
        const TripRec *r = &shell_trip()->rec[rf.idx]; const char *lk;
        o->trip = 1; o->dir = r->dir; o->num = r->num; o->hh = r->hh; o->mm = r->mm; o->key = 0x80000000u | r->seq;
        if(r->name[0]){ o->name = r->name; o->trunc = r->name_trunc; o->kind = 0; }            /* 手机自己在 CallList 里给的名字 */
        else if(r->num[0] && (lk = pb_lookup_gated(g_pb_v, g_pb_bind, r->num)) != 0){
            o->name = lk; o->trunc = pb_lookup_trunc(g_pb_v, lk); o->kind = 0; }
        else { o->name = ""; o->kind = r->num[0] ? 1 : 2; }
    } else {
        const PbRec *lr = &pb_lib(g_pb_filter)[rf.idx];
        o->trip = 0; o->lr = lr; o->dir = lr->dir; o->kind = lr->kind; o->utc = lr->utc; o->cnt = lr->count;
        o->trunc = (lr->flags & PB_F_NAME_TRUNC) != 0; o->num = lr->num; o->name = lr->name; o->when = lr->when; o->key = lr->key;
    }
}
/* 绘制时再退一步(§4.3): kind 0 的名字一个可绘字形都没有 ⇒ 按号码画 */
static int pb_disp_kind(const PbRowV *r){ return (r->kind == 0 && r->num[0] && !pb_drawable(r->name)) ? 1 : r->kind; }
static void pb_rk_of(int i, PbRk *k){
    PbRowV r;
    if(i < 0 || i >= g_pb_nrows){ k->kind = 0; return; }
    pb_row(i, &r);
    k->kind = r.trip ? 1 : 2; k->key = r.key; k->dir = r.dir; k->near = i;
    if(r.trip) k->norm[0] = 0; else pbm_cpy(k->norm, 24, r.lr->norm);
}
static int pb_rk_eq(const PbRk *a, const PbRk *b){ return a->kind && a->kind == b->kind && a->key == b->key; }
static int pb_find_row(const PbRk *k){
    int i, j;
    if(!k->kind) return -1;
    if(k->kind == 1){
        for(i = 0; i < g_pb_ntrip; i++) if((0x80000000u | shell_trip()->rec[g_pb_rows[i].idx].seq) == k->key) return i;
        return -1;
    }
    if(!g_pb_lib_shown) return -1;
    j = pbm_find_rec(g_pb_v, g_pb_filter, k->key, k->dir, k->norm, k->near > g_pb_ntrip ? k->near - g_pb_ntrip : 0);
    return j < 0 ? -1 : g_pb_ntrip + j;
}
static int pb_con_shown(void){ return g_pb_ls_c.panel1 == 0 && g_pb_ls_c.st == PB_ST_NORMAL; }
static void pb_ck_of(int k, PbCk *c){
    const PbCon *p;
    if(k < 0 || !pb_con_shown() || k >= g_pb_v->ncon){ c->valid = 0; return; }
    p = &g_pb_v->con[k];
    c->valid = 1; c->key = p->key; c->near = k;
    pbm_cpy(c->name, PIMR_NAME, p->name); pbm_cpy(c->num0, PIMR_NUMLEN, p->nnum ? p->num[0] : "");
}
static int pb_find_con(const PbCk *c){
    if(!c->valid || !pb_con_shown()) return -1;
    return pbm_find_con(g_pb_v, c->key, c->name, c->num0, c->near);
}
static int pb_rec_npg(void){ return (g_pb_nrows + LR_N - 1) / LR_N; }
static int pb_con_npg(void){ return pb_con_shown() ? g_pb_v->ncpage : 0; }
static int pb_con_page_first(int pg){ return g_pb_v->cpage[pg].first; }
static unsigned pb_fold(unsigned h, unsigned v){ return (h ^ v) * 16777619u; }
/* §6.4 §7.5 内容签名 = 此刻"按下去会拨给谁"的全部输入: 当前页每一行的内容键 + 号码; 子视图(V_CALL / V_CONTACT)那一条的
 * 内容键 + 全部号码。重绑之后它变了 ⇒ 手指 / 焦点底下的目标换了内容 ⇒ 400ms 触摸闸重新起算, 旋钮按下 / 接听键这 400ms 只亮焦点。
 * 🔴 评审 major: 原来这里只在列表视图下累加行键, 联系人卡 / 通话详情里恒为初值 ⇒ 新视图把联系人的号码插到中间时, 点某个槽
 *   拨出的是新视图里这个槽的号码(从没画在那个位置上), 没有触摸闸; 通讯录列表里号码数 2→1 时 K_OK 直接拨 num[0](上一帧画的是
 *   "2 个号码", 这一下本来是打开联系人卡)。行里还要算号码: 分组键相同、号码写法不同(+86 / 空格)时拨出去的串也不同。 */
static unsigned pb_sig(void){
    unsigned h = pb_fold(PBM_FNV0, (unsigned)(g_pb_tab * 8 + g_pb_view)); int i;
    if(g_pb_tab == PB_TAB_REC && (g_pb_view == PB_VW_LIST || g_pb_view == PB_VW_CALL)){
        int i0 = g_pb_view == PB_VW_CALL ? g_pb_sub : g_pb_pg[PB_TAB_REC]*LR_N, i1 = g_pb_view == PB_VW_CALL ? g_pb_sub + 1 : i0 + LR_N;
        PbRowV r;
        for(i = i0; i >= 0 && i < g_pb_nrows && i < i1; i++){ pb_row(i, &r); h = pbm_fnv(pbm_fnv_sep(pb_fold(h, r.key)), r.num); }
    } else if(g_pb_tab == PB_TAB_CON && pb_con_shown()){
        int i0 = -1, i1 = -1, k;
        if(g_pb_view == PB_VW_LIST && pb_con_npg() > 0){ const PbPage *pg = &g_pb_v->cpage[g_pb_pg[PB_TAB_CON]]; i0 = pg->first; i1 = pg->first + pg->n; }
        else if(g_pb_view == PB_VW_CON && g_pb_sub >= 0 && g_pb_sub < g_pb_v->ncon){ i0 = g_pb_sub; i1 = g_pb_sub + 1; }
#ifndef PB_TEST_LG_NO_SIG
        else if(g_pb_view == PB_VW_LET){
            /* 首字母格(2026-09-28 审查): 手指 / 焦点底下是"哪个格子下标 → 哪个字母"。重发布让格子重排(多一个组、一页变两页、
             * 谚文段另起一行 ↔ 兜底接着排)时同一坐标上可能换了字母 ⇒ 把整张版式(每格 桶 / 页 / 行 / 列)折进来。
             * 当前页不用折: 重绑只在版式变了的时候才改页(夹回 / 跟焦点), 版式一变签名已经变了 */
            PbLgCell lc[PB_LET_N]; int npg, cols, n = pbm_lg_layout(g_pb_v->letter_first, lc, &npg, &cols);
            h = pb_fold(h, (unsigned)(npg * 16 + cols));
            for(k = 0; k < n; k++) h = pb_fold(h, (unsigned)lc[k].L | (unsigned)lc[k].pg << 8 | (unsigned)lc[k].r << 16 | (unsigned)lc[k].c << 24);
        }
#endif
        for(i = i0; i >= 0 && i < i1 && i < g_pb_v->ncon; i++){
            const PbCon *c = &g_pb_v->con[i];
            h = pb_fold(pb_fold(h, c->key), c->nnum);
            for(k = 0; k < c->nnum; k++) h = pbm_fnv(pbm_fnv_sep(h), c->num[k]);
        }
    }
    return h;
}
/* 内容签名刚变(400ms 内): 旋钮按下 / 接听键只亮焦点, 不执行 */
static int pb_sig_fresh(void){ return g_pb_sig_hot && g_pb_now - g_pb_sig_t0 < PB_TOUCH_GUARD_MS; }
static void pb_set_updated(void){ g_pb_upd = 1; g_pb_upd_t0 = g_pb_now; }
static void pb_rows_build(void){
    const PbView *v = g_pb_v; PTrip *t = shell_trip(); int i, nlib;
    g_pb_nrows = 0;
    for(i = 0; i < t->nrec; i++){
        const TripRec *r = &t->rec[i];
        if(!ptrip_shown(r, g_pb_bind, (const char (*)[13])g_pb_conn, g_pb_nconn)) continue;
        if(g_pb_filter && r->dir != TRIP_NOANS) continue;
        g_pb_rows[g_pb_nrows].trip = 1; g_pb_rows[g_pb_nrows].idx = (short)i; g_pb_nrows++;
    }
    g_pb_ntrip = g_pb_nrows;
    nlib = g_pb_filter ? v->nrec_m : v->nrec;
    pbm_list_state(v, PB_LIB_CALLS, g_pb_bind, g_pb_filter, g_pb_ntrip + nlib, g_pb_ntrip, 0, &g_pb_ls_r);
    g_pb_lib_shown = (g_pb_ls_r.st == PB_ST_NORMAL);
    if(g_pb_lib_shown) for(i = 0; i < nlib && g_pb_nrows < TRIP_MAX + PBV_MAXREC; i++){
        g_pb_rows[g_pb_nrows].trip = 0; g_pb_rows[g_pb_nrows].idx = (short)i; g_pb_nrows++; }
    pbm_list_state(v, PB_LIB_CONTACTS, g_pb_bind, 0, v->ncon, 0, 0, &g_pb_ls_c);
}
/* 收起子视图回列表(重绑找不到 / 绑定翻成 B_OTHER): 焦点 F_HIDE + "列表已更新" 3 秒 + 400ms 触摸闸 */
static void pb_collapse(const char *why){
    if(g_pb_view != PB_VW_LIST){ g_pb_view = PB_VW_LIST; g_pb_sub = -1; }
    g_pb_focus = PBF_HIDE; pb_set_updated(); g_pb_view_t0 = g_pb_now;
    pb_log("[电话] 收起子视图 / 丢焦点: ", why, 0);
}
static void pb_rebind(void){
    int f, s, p, np;
    /* 最近通话 */
    if(g_pb_tab == PB_TAB_REC && g_pb_view == PB_VW_CALL){
        s = pb_find_row(&g_pb_k_sub);
        if(s < 0) pb_collapse("详情那一组不在新视图里"); else g_pb_sub = s;
    }
    f = -1;
    if(g_pb_tab == PB_TAB_REC && g_pb_view == PB_VW_LIST && g_pb_focus >= 0){
        f = pb_find_row(&g_pb_k_focus);
        if(f < 0) pb_collapse("焦点那一行不在新视图里"); else g_pb_focus = f;   /* ⛔ 绝不夹回原下标(那可能是另一个人) */
    }
    np = pb_rec_npg();
    if(f >= 0) p = f / LR_N;
    else if(g_pb_tab == PB_TAB_REC && g_pb_view == PB_VW_CALL && g_pb_sub >= 0) p = g_pb_sub / LR_N;
    else { p = pb_find_row(&g_pb_k_page); p = p < 0 ? g_pb_pg[PB_TAB_REC] : p / LR_N; }
    if(p >= np) p = np - 1;
    if(p < 0) p = 0;
    g_pb_pg[PB_TAB_REC] = p;
    /* 通讯录 */
    if(g_pb_tab == PB_TAB_CON && g_pb_view == PB_VW_CON){
        s = pb_find_con(&g_pb_ck_sub);
        if(s < 0) pb_collapse("联系人卡那一位不在新视图里");
        else {
            g_pb_sub = s;
            if(g_pb_focus >= 0){ int k = pbm_con_slot(&g_pb_v->con[s], g_pb_sub_num); if(k < 0) g_pb_focus = PBF_HIDE; else g_pb_focus = k; }
        }
    }
    f = -1;
    if(g_pb_tab == PB_TAB_CON && g_pb_view == PB_VW_LIST && g_pb_focus >= 0){
        f = pb_find_con(&g_pb_ck_focus);
        if(f < 0) pb_collapse("焦点那一位不在新视图里"); else g_pb_focus = f;
    }
    np = pb_con_npg();
    if(f >= 0) p = pbm_con_page(g_pb_v, f);
    else if(g_pb_tab == PB_TAB_CON && g_pb_view == PB_VW_CON && g_pb_sub >= 0) p = pbm_con_page(g_pb_v, g_pb_sub);
    else { p = pb_find_con(&g_pb_ck_page); p = p < 0 ? g_pb_pg[PB_TAB_CON] : pbm_con_page(g_pb_v, p); }
    if(p >= np) p = np - 1;
    if(p < 0) p = 0;
    g_pb_pg[PB_TAB_CON] = p;
    /* 字母格: 按字母找回(格子下标随版式变, 字母不变); 焦点可见 ⇒ 页跟着焦点, 否则页码夹到新的页数里 */
    if(g_pb_tab == PB_TAB_CON && g_pb_view == PB_VW_LET){
        if(!pb_con_shown()) pb_collapse("通讯录没画出来");
        else {
            PbLgCell c[PB_LET_N]; int n, npg, cols, k;
            n = pbm_lg_layout(g_pb_v->letter_first, c, &npg, &cols);
            if(g_pb_focus >= 0){
                for(k = 0; k < n; k++) if(c[k].L == g_pb_let_focus_letter) break;
                g_pb_focus = k < n ? k : PBF_HIDE;
                if(g_pb_focus >= 0) g_pb_let_pg = c[k].pg;
            }
            if(g_pb_let_pg >= npg) g_pb_let_pg = npg - 1;
            if(g_pb_let_pg < 0) g_pb_let_pg = 0;
        }
    }
}
/* 每个入口结尾: 把焦点 / 页 / 子视图记成内容键(下一版视图来了按它重绑) */
static void pb_store_keys(void){
    if(g_pb_tab == PB_TAB_REC){
        if(g_pb_view == PB_VW_LIST && g_pb_focus >= 0) pb_rk_of(g_pb_focus, &g_pb_k_focus);
        if(g_pb_view == PB_VW_CALL) pb_rk_of(g_pb_sub, &g_pb_k_sub);
    }
    if(g_pb_tab == PB_TAB_CON){
        if(g_pb_view == PB_VW_LIST && g_pb_focus >= 0) pb_ck_of(g_pb_focus, &g_pb_ck_focus);
        if(g_pb_view == PB_VW_CON){
            pb_ck_of(g_pb_sub, &g_pb_ck_sub);
            if(g_pb_focus >= 0 && g_pb_sub >= 0 && g_pb_focus < g_pb_v->con[g_pb_sub].nnum)
                pbm_cpy(g_pb_sub_num, PIMR_NUMLEN, g_pb_v->con[g_pb_sub].num[g_pb_focus]);
        }
        if(g_pb_view == PB_VW_LET && g_pb_focus >= 0){
            PbLgCell c[PB_LET_N]; int npg, cols, n = pbm_lg_layout(g_pb_v->letter_first, c, &npg, &cols);
            if(g_pb_focus < n) g_pb_let_focus_letter = c[g_pb_focus].L;
        }
    }
    if(g_pb_nrows > 0) pb_rk_of(g_pb_pg[PB_TAB_REC]*LR_N < g_pb_nrows ? g_pb_pg[PB_TAB_REC]*LR_N : 0, &g_pb_k_page);
    if(pb_con_npg() > 0) pb_ck_of(pb_con_page_first(g_pb_pg[PB_TAB_CON]), &g_pb_ck_page);
    g_pb_page_hash = pb_sig();
}
/* 视图 gen / 行程 gen / 绑定 / 已连接集合 / 筛选 变了 ⇒ 让位 + 重建行 + 按内容键重绑 */
static void pb_refresh(int force){
    unsigned vg = g_pb_v->gen, tg = ptrip_gen(shell_trip()), cg = plat_bt_conn_gen();
    if(!force && g_pb_sig_ok && vg == g_pb_sig_vgen && tg == g_pb_sig_tgen && cg == g_pb_sig_conn
       && g_pb_bind == g_pb_sig_bind && g_pb_filter == g_pb_sig_filter) return;
    ptrip_yield(shell_trip(), g_pb_v, g_pb_v->gen && g_pb_v->ok_l && g_pb_bind != B_OTHER);
    pb_rows_build();
    if(g_pb_sig_ok){
        unsigned h0 = g_pb_page_hash;
#ifndef PB_TEST_NO_REBIND
        pb_rebind();
#endif
#ifndef PB_TEST_NO_SIG_GATE
        if(pb_sig() != h0){                                        /* 手指 / 焦点底下的目标换了内容 ⇒ 400ms 触摸闸重新起算(§6.4), 按键这 400ms 只亮焦点 */
            g_pb_view_t0 = g_pb_now; g_pb_sig_t0 = g_pb_now; g_pb_sig_hot = 1;
            pb_log("[电话] 重绑后内容签名变了 -> 400ms 内触摸吞掉, 旋钮按下 / 接听键只亮焦点", 0, 0);
        }
#else
        (void)h0;
#endif
    }
    g_pb_sig_vgen = vg; g_pb_sig_tgen = tg; g_pb_sig_conn = cg; g_pb_sig_bind = g_pb_bind; g_pb_sig_filter = g_pb_filter; g_pb_sig_ok = 1;
}
static void pb_unseen_compute(void);
/* 每个入口开头(§7.3 入口清单: enter / leave / on_event / render / anim_ms; 横幅钩子自己另 acquire)。可以嵌套 */
static void pb_begin(int entering){
    if(g_pb_depth++ > 0){ (void)pbv_acquire(); return; }
    g_pb_now = plat_now_ms();
    g_pb_v = pbv_acquire();
    g_pb_eat = 0;
    g_pb_bind = pb_bind_now(g_pb_v, g_pb_dev, g_pb_conn, &g_pb_nconn);
    if(entering) g_pb_bind_prev = g_pb_bind;
    if(g_pb_bind == B_OTHER && g_pb_bind_prev != B_OTHER){
        /* 绑定刚翻成 B_OTHER: 上一部手机的联系人卡不许留在屏上, 也不许被下一下旋钮按下拨出去(§5.1) */
#ifndef PB_TEST_NO_BIND_COLLAPSE
        pb_collapse("换了手机(B_OTHER)");
        g_pb_eat = 1;                                              /* 这一拍的按键不执行动作 */
#endif
        /* 角标重算一次(评审 minor): §5.1 表 B_OTHER 时角标只有行程部分。enter() 里算的库部分是上一部手机的未接数, 那部手机的
         * 数据已经隐藏了, 不许再挂着它的数字。 */
        g_pb_unseen = ptrip_unseen_trip(shell_trip(), B_OTHER, (const char (*)[13])g_pb_conn, g_pb_nconn);
    } else if(!entering && g_pb_bind != B_OTHER && g_pb_bind_prev == B_OTHER){
        pb_unseen_compute();                                       /* 又翻回来了(可能是另一台手机的库): 按 enter() 的算法重算一次 */
    }
    /* 除了这两种翻转, 角标"这次访问期间不变"(§7.10) */
    g_pb_bind_prev = g_pb_bind;
#ifndef PB_TEST_NO_FILTER_OFF
    if(g_pb_filter && pb_in_call()){ g_pb_filter = 0; pb_log("[电话] 通话开始 -> 自动关掉'只看未接'", 0, 0); }   /* §5.5 */
#endif
    pb_refresh(entering);
}
static void pb_end(void){
    if(g_pb_depth == 1) pb_store_keys();
    pbv_release();
    if(--g_pb_depth <= 0){ g_pb_depth = 0; g_pb_v = 0; }
}

/* ═══════════════ 拨号管线 + 就地反馈(§6.6) ═══════════════ */
static int pb_fb_kind(void){
    PcmCallList cl; int ok; unsigned t;
    if(!g_pb_fb.on) return FB_NONE;
    t = g_pb_now - g_pb_fb.t0;
    ok = pb_calls(&cl);
    if(ok && plat_phone_active_slot(&cl) >= 0){ g_pb_fb.on = 0; return FB_NONE; }  /* 横幅 / 通话块接手(它们写 CallList 的真实状态) */
    if(t >= PB_FB_END_MS){ g_pb_fb.on = 0; return FB_NONE; }
#ifndef PB_TEST_FB_NO_NOSTATE
    if(!ok){ if(t < PB_FB_NORESP_MS) return FB_NOSTATE; g_pb_fb.on = 0; return FB_NONE; }   /* 读不到就不断言"没有反应" */
#endif
    return t < PB_FB_NORESP_MS ? FB_REQ : FB_NORESP;
}
static const char *pb_fb_text(int k){
    /* ⚠️ 不用 STR_PH_DIALLING("正在拨出"): rc==0 只说明命令入了队, 那个词只表示 CallList 真的在 DIALLING */
    return k == FB_REQ ? T(STR_PB_DIAL_REQ) : k == FB_NORESP ? T(STR_PH_DIAL_NORESP) : k == FB_NOSTATE ? T(STR_PH_NOSTATE) : "";
}
static int pb_fb_tone(int k){ return k == FB_NORESP ? TONE_INK : TONE_SEC; }
static int pb_fb_row(const PbRk *k){ return g_pb_fb.tg.kind == FBT_ROW && pb_rk_eq(&g_pb_fb.tg.row, k); }
static int pb_fb_con(unsigned ckey, const char *num){
    return g_pb_fb.tg.kind == FBT_CON && g_pb_fb.tg.con.valid && g_pb_fb.tg.con.key == ckey && !pbm_scmp(g_pb_fb.tg.num, num);
}
/* raw 必须是持有中的视图行 / 行程记录的拷贝, 或场景自己的 g_pb_num。返回 1 = 命令发出去了 */
static int pb_dial(const char *raw, const PbTarget *tg, int src){
    char buf[PB_DIAL_MAX + 1], t4[8]; int rc, cut;
    cut = pbm_sanitize(raw, buf, (int)sizeof buf);
    if(!buf[0]) return 0;
    pb_tail4(buf, t4);
    if(cut){ pb_log("[电话] 不拨: 号码超过 31 位, 清洗时会截掉几位 -> 拨出去的就不是屏幕上那一串 ", t4, 0); return 0; }   /* §6.6 */
    if(!pb_can_dial()){ pb_log("[电话] 不拨: 通话中或通话刚结束(时间闸) ", t4, 0); return 0; }   /* 拨之前现读一次 CallList */
#if CAP_PHONE_LINK
    if(plat_phone_link() == 0){ pb_log("[电话] 不拨: 手机链路确定断开 ", t4, 0); return 0; }
#endif
    if(src == PB_SRC_SNAPSHOT && g_pb_bind == B_OTHER){ pb_log("[电话] 不拨: 快照属于上一部手机(B_OTHER) ", t4, 0); return 0; }
#ifndef PB_TEST_NO_DIAL_DEBOUNCE
    if(g_pb_dialed && g_pb_now - g_pb_last_dial_ms < PB_DIAL_DEBOUNCE_MS){ pb_log("[电话] 不拨: 2.5 秒去抖 ", t4, 0); return 0; }
#endif
    plat_phone_set_number(buf);
    rc = plat_command(CMD_PHONE_DIAL, 0);
#ifndef PB_TEST_FB_IGNORE_RC
    if(rc != 0){ pb_log("[电话] 拨号命令被拒(让开态 / 引擎拒发 / 电话队列满), 不开反馈 ", t4, 0); return 0; }
#else
    (void)rc;
#endif
    g_pb_dialed = 1; g_pb_last_dial_ms = g_pb_now;
    g_pb_fb.on = 1; g_pb_fb.t0 = g_pb_now; g_pb_fb.tg = *tg;
    pb_log("[电话] 拨号已发出 ", t4, src == PB_SRC_TRIP ? " (本次行程行)" : src == PB_SRC_KEYPAD ? " (键盘)" : " (快照)");
    return 1;
}
static void pb_dial_row(int i){
    PbRowV r; PbTarget tg;
    pb_row(i, &r);
    tg.kind = FBT_ROW; pb_rk_of(i, &tg.row); tg.con.valid = 0; pbm_cpy(tg.num, PIMR_NUMLEN, r.num);
    pb_dial(r.num, &tg, r.trip ? PB_SRC_TRIP : PB_SRC_SNAPSHOT);
}
static void pb_dial_con(int k, int slot){
    PbTarget tg; const PbCon *c = &g_pb_v->con[k];
    tg.kind = FBT_CON; tg.row.kind = 0; pb_ck_of(k, &tg.con); pbm_cpy(tg.num, PIMR_NUMLEN, c->num[slot]);
    pb_dial(c->num[slot], &tg, PB_SRC_SNAPSHOT);
}
static void pb_dial_pad(void){
    PbTarget tg; tg.kind = FBT_PAD; tg.row.kind = 0; tg.con.valid = 0; pbm_cpy(tg.num, PIMR_NUMLEN, g_pb_num);
    pb_dial(g_pb_num, &tg, PB_SRC_KEYPAD);
}

/* ═══════════════ 页签 / 视图切换 ═══════════════ */
static void pb_set_tab(int tab){ g_pb_tab = tab; g_pb_view = PB_VW_LIST; g_pb_sub = -1; g_pb_view_t0 = g_pb_now; }
static void pb_open_call(int row, int vis){
    g_pb_view = PB_VW_CALL; g_pb_sub = row; g_pb_sub_vis = vis; g_pb_view_t0 = g_pb_now;
    g_pb_focus = PBF_HIDE;
    if(vis){                                                        /* V_CALL 首落点: 0 能聚焦就 0, 否则 1, 都不能就不亮 */
        PbRowV r; pb_row(row, &r);
        if(r.num[0]){ g_pb_focus = pb_can_dial() ? 0 : 1; g_pb_focus_ms = g_pb_now; }
    }
    pb_rk_of(row, &g_pb_k_sub);
}
static void pb_open_con(int k, int vis){
    g_pb_view = PB_VW_CON; g_pb_sub = k; g_pb_sub_vis = vis; g_pb_view_t0 = g_pb_now;
    g_pb_focus = (vis && g_pb_v->con[k].nnum > 0) ? 0 : PBF_HIDE;
    if(g_pb_focus == 0){ g_pb_focus_ms = g_pb_now; pbm_cpy(g_pb_sub_num, PIMR_NUMLEN, g_pb_v->con[k].num[0]); }
    pb_ck_of(k, &g_pb_ck_sub);
}
/* 有人的首字母组(桶升序 = 显示次序 A..Z, ㄱ..ㅎ, #) —— ◁▷ 跳组用 */
static int pb_letters(int *lets){ int L, n = 0; for(L = 0; L < PB_LET_N; L++) if(g_pb_v->letter_first[L] >= 0) lets[n++] = L; return n; }
static int pb_cur_letter(void){ return pb_con_npg() > 0 ? g_pb_v->con[pb_con_page_first(g_pb_pg[PB_TAB_CON])].letter : -1; }
/* §4.7 首字母格的版式(每个入口现算: 41 次循环, 纯内存)。焦点 / 命中参数 = 格子下标(格子 = 有人的组) */
static PbLgCell g_pb_lg[PB_LET_N]; static int g_pb_lg_n = 0, g_pb_lg_npg = 1, g_pb_lg_cols = PB_LG_COLS;
static void pb_lg(void){ g_pb_lg_n = pbm_lg_layout(g_pb_v->letter_first, g_pb_lg, &g_pb_lg_npg, &g_pb_lg_cols); }
static int pb_lg_ok(int k){ return k >= 0 && k < g_pb_lg_n; }
static int pb_lg_cell(int L){ int k; for(k = 0; k < g_pb_lg_n; k++) if(g_pb_lg[k].L == L) return k; return -1; }
static void pb_open_letters(int vis){
    int k, cur = pb_cur_letter();
    pb_lg(); k = pb_lg_cell(cur);
    g_pb_view = PB_VW_LET; g_pb_sub_vis = vis; g_pb_view_t0 = g_pb_now; g_pb_focus = PBF_HIDE;
#ifndef PB_TEST_LG_OPEN_PG0
    g_pb_let_pg = k >= 0 ? g_pb_lg[k].pg : 0;                       /* 打开在"当前字母"所在的那一页 */
#else
    g_pb_let_pg = 0;
#endif
    if(vis && pb_lg_ok(k)){ g_pb_focus = k; g_pb_let_focus_letter = cur; g_pb_focus_ms = g_pb_now; }
}
static void pb_close_sub(void){                                    /* 关子视图, 页码和焦点还原到原条目 */
    int vis = g_pb_sub_vis, sub = g_pb_sub, v = g_pb_view;
    g_pb_view = PB_VW_LIST; g_pb_sub = -1; g_pb_view_t0 = g_pb_now; g_pb_focus = PBF_HIDE;
    if(v == PB_VW_CALL && sub >= 0 && sub < g_pb_nrows){ g_pb_pg[PB_TAB_REC] = sub / LR_N; if(vis){ g_pb_focus = sub; g_pb_focus_ms = g_pb_now; } }
    if(v == PB_VW_CON && sub >= 0 && pb_con_shown() && sub < g_pb_v->ncon){
        g_pb_pg[PB_TAB_CON] = pbm_con_page(g_pb_v, sub); if(vis){ g_pb_focus = sub; g_pb_focus_ms = g_pb_now; } }
    if(v == PB_VW_LET && vis && pb_con_npg() > 1){ g_pb_focus = PBF_HEAD; g_pb_focus_ms = g_pb_now; }
}
/* 编辑后拨号(§6.6): 号码写进键盘, 切到键盘页签; 焦点**绝不落在挂断上** */
static void pb_edit_before_dial(const char *raw, int by_knob){
    int ph = pb_phase_now();
    (void)pbm_sanitize(raw, g_pb_num, PB_KP_MAX + 1);             /* 行 / 联系人号码最多 31 字节, 清洗后不会超过键盘上限 */
    pb_set_tab(PB_TAB_PAD);
    g_pb_focus = PBF_HIDE;
    if(by_knob){
#ifdef PB_TEST_NO_EDIT_FOCUS
        (void)ph; g_pb_focus = KF_ACT;                               /* 证伪: 不看相位, 一律落在主动作 */
#else
        if(ph == PH_IDLE) g_pb_focus = KF_ACT;                       /* 主动作 = 拨号, 再按一下就拨 */
        else if(g_pb_num[0]) g_pb_focus = KF_BS;                     /* 响铃 / 通话中: 落在 ⌫, 不落在 12(那是挂断) */
#endif
        if(g_pb_focus != PBF_HIDE) g_pb_focus_ms = g_pb_now;
    }
}
static void pb_jump_letter(int L, int vis){                         /* 字母格 / ◁▷: 跳到该组第一条 */
    int first = g_pb_v->letter_first[L];
    if(first < 0) return;
    g_pb_pg[PB_TAB_CON] = pbm_con_page(g_pb_v, first);
    g_pb_view = PB_VW_LIST; g_pb_view_t0 = g_pb_now;
    g_pb_focus = vis ? first : PBF_HIDE;
    if(vis) g_pb_focus_ms = g_pb_now;
}

/* ═══════════════ 顶栏(§4.1) ═══════════════ */
static const char *pb_tab_label(int i){ return T(i == 0 ? STR_PH_TAB_RECENT : i == 1 ? STR_PH_TAB_CONTACTS : STR_PH_TAB_KEYPAD); }
static void pb_seg_layout(void){
    int i, x = SEG_X0 + SEG_IN;
    for(i = 0; i < 3; i++){
        g_pb_seg_tw[i] = pb_tw(pb_tab_label(i), FS_BODY);
        g_pb_seg_w[i] = g_pb_seg_tw[i] + 2*SEG_PAD + (i == 0 ? SEG_BADGE_RSV : 0);
        g_pb_seg_x[i] = x; g_pb_seg_tx[i] = x + (g_pb_seg_w[i] - g_pb_seg_tw[i])/2; x += g_pb_seg_w[i];
    }
    g_pb_seg_cw = x + SEG_IN - SEG_X0;
}
static int pb_badge_w(const char *b){ int w = pb_tw(b, FS_FOOT) + BADGE_PAD; return w < BADGE_H ? BADGE_H : w; }
static void pb_chrome(const PcmState *st){
    int i, sb_left;
    sb_left = v3_chrome_frame(st, 1);                              /* 纯黑 + HUD + 状态栏右组 + ‹ ; 返回状态栏真左边界 */
    pb_seg_layout();
    if(g_pb_focus == PBF_TAB) v3_focus_glow(SEG_X0, SEG_Y, g_pb_seg_cw, SEG_H, SEG_R);
    pb_card(SEG_X0, SEG_Y, g_pb_seg_cw, SEG_H, SEG_R);
    for(i = 0; i < 3; i++){
        int cur = (i == g_pb_tab), on = pb_pr(PBH_TAB, i);
        if(cur){                                                   /* 选中 = V3_HUD; 按下 = 同一块提亮 */
            if(on) gfx_rrect(g_pb_seg_x[i], SEG_Y + SEG_IN, g_pb_seg_w[i], SEG_H - 2*SEG_IN, SEG_R - SEG_IN, V3_PRESSED(V3_HUD));
            else   gfx_rrect(g_pb_seg_x[i], SEG_Y + SEG_IN, g_pb_seg_w[i], SEG_H - 2*SEG_IN, SEG_R - SEG_IN, V3_HUD);
        } else if(on) gfx_rrect(g_pb_seg_x[i], SEG_Y + SEG_IN, g_pb_seg_w[i], SEG_H - 2*SEG_IN, SEG_R - SEG_IN, V3_PRESSED(V3_CARD));   /* 未选中段被按(闸内没切过去) */
        pb_tx(g_pb_seg_tx[i], SEG_CY, pb_tab_label(i), FS_BODY, 0, cur ? TONE_INK : TONE_SEC);
        if(cur) gfx_rect(g_pb_seg_tx[i], SEG_RAIL_Y, g_pb_seg_tw[i], SEG_RAIL_H, V3_RED);
    }
    if(g_pb_unseen > 0){                                           /* 未看角标(§7.10): 段 0 文字右上, 骑在容器上缘 */
        char b[8]; int bw, bx;
        pbm_fmt_badge(b, (unsigned)g_pb_unseen);
        bw = pb_badge_w(b); bx = g_pb_seg_tx[0] + g_pb_seg_tw[0] + BADGE_GAP;
        gfx_rrect(bx, BADGE_CY - BADGE_H/2, bw, BADGE_H, BADGE_H/2, V3_RED);
        pb_tx_c(bx + bw/2, BADGE_CY, b, FS_FOOT, 0, TONE_WHITE);
    }
    /* 版本号 ★2026-09-24 起由外壳统一画在右下角(Will: "版本号改到右下角固定位置"), 顶栏不再画 */
    (void)sb_left;
}

/* ═══════════════ 头带 / 翻页列 / 面板 ═══════════════ */
static int pb_band_on(void){ return !pb_in_call(); }             /* CallList 可读且有通话(含响铃) ⇒ 头带整条让给横幅 */
static void pb_fseg_geom(int *wa, int *wm, int *cw){
    *wa = pb_tw(T(STR_PH_FILTER_ALL), FS_BODY) + 2*FSEG_PAD;
    *wm = pb_tw(T(STR_PH_MISSED), FS_BODY) + 2*FSEG_PAD;
    *cw = *wa + *wm + 2*SEG_IN;
}
static int pb_fseg_draw(void){                                     /* [全部 | 未接], 返回容器右缘 */
    int wa, wm, cw, x0 = FSEG_X0 + SEG_IN, on_cur, on_oth;
    pb_fseg_geom(&wa, &wm, &cw);
    on_cur = pb_pr(g_pb_filter ? PBH_FMISS : PBH_FALL, 0);         /* 按的是当前段(正常情况: 按下那一拍已经切过去了) */
    on_oth = pb_pr(g_pb_filter ? PBH_FALL : PBH_FMISS, 0);         /* 按的是另一段(闸内没切过去) */
    if(g_pb_focus == PBF_HEAD) v3_focus_glow(FSEG_X0, FSEG_Y, cw, FSEG_H, FSEG_R);
    pb_card(FSEG_X0, FSEG_Y, cw, FSEG_H, FSEG_R);
    if(on_cur) gfx_rrect(g_pb_filter ? x0 + wa : x0, FSEG_Y + SEG_IN, g_pb_filter ? wm : wa, FSEG_H - 2*SEG_IN, FSEG_R - SEG_IN, V3_PRESSED(V3_HUD));
    else       gfx_rrect(g_pb_filter ? x0 + wa : x0, FSEG_Y + SEG_IN, g_pb_filter ? wm : wa, FSEG_H - 2*SEG_IN, FSEG_R - SEG_IN, V3_HUD);
    if(on_oth) gfx_rrect(g_pb_filter ? x0 : x0 + wa, FSEG_Y + SEG_IN, g_pb_filter ? wa : wm, FSEG_H - 2*SEG_IN, FSEG_R - SEG_IN, V3_PRESSED(V3_CARD));
    pb_tx_c(x0 + wa/2, HB_CY, T(STR_PH_FILTER_ALL), FS_BODY, 0, g_pb_filter ? TONE_SEC : TONE_INK);
    pb_tx_c(x0 + wa + wm/2, HB_CY, T(STR_PH_MISSED), FS_BODY, 0, g_pb_filter ? TONE_INK : TONE_SEC);
    return FSEG_X0 + cw;
}
static void pb_band_status(int x, const char *s){ if(s && s[0]) pb_tx(x, HB_CY, s, FS_BODY, HB_TEXT_R - x, TONE_SEC); }
static int pb_msg_str(int m){
    switch(m){
    case PB_MSG_NOTREAD_CALLS: return STR_PB_NOTREAD_CALLS;       case PB_MSG_NOTREAD_CONTACTS: return STR_PB_NOTREAD_CONTACTS;
    case PB_MSG_NOTREAD_MISSED: return STR_PB_NOTREAD_MISSED;     case PB_MSG_ALLOW_HINT: return STR_PB_ALLOW_HINT;
    case PB_MSG_OTHER1: return STR_PB_OTHER1;                     case PB_MSG_OTHER2: return STR_PB_OTHER2;
    case PB_MSG_OTHER_CALLS: return STR_PB_OTHER_CALLS;           case PB_MSG_CALLS_NOTSYNCED: return STR_PB_CALLS_NOTSYNCED;
    case PB_MSG_CONTACTS_NOTSYNCED: return STR_PB_CONTACTS_NOTSYNCED; case PB_MSG_MISSED_NOTSYNCED: return STR_PB_MISSED_NOTSYNCED;
    case PB_MSG_EMPTY_CALLS: return STR_PB_EMPTY_CALLS;           case PB_MSG_EMPTY_CONTACTS: return STR_PB_EMPTY_CONTACTS;
    case PB_MSG_EMPTY_SUB: return STR_PB_EMPTY_SUB;               case PB_MSG_EMPTY_MISSED: return STR_PB_EMPTY_MISSED;
    case PB_MSG_LASTSYNC: return STR_PB_LASTSYNC;
    default: return -1;                                            /* P1 文案还没进表 ⇒ 不画(P0 恒不出现) */
    }
}
static const char *pb_msg(int m){ int id = pb_msg_str(m); return id < 0 ? 0 : T(id); }
static void pb_panel(const PbState *s){
    const char *l1 = pb_msg(s->panel1), *l2 = pb_msg(s->panel2);
    if(l1) pb_tx_c(SP_CX, SP_CY1, l1, FS_TITLE, SP_W, TONE_INK);
    if(l2) pb_tx_c(SP_CX, SP_CY2, l2, FS_BODY, SP_W, TONE_SEC);
}
static void pb_pager_arrows(int pg, int npg){
    pb_card_p(PG_X, PG_UP_Y, PG_W, PG_UP_H, PG_R, pb_pr(PBH_PGUP, 0));   /* 到头(不可点的样子)被按也变色, 页码不动 */
    pb_card_p(PG_X, PG_DN_Y, PG_W, PG_DN_H, PG_R, pb_pr(PBH_PGDN, 0));
    if(pg > 0) gfx_icon(PG_X + PG_W/2, PG_UP_Y + PG_UP_H/2, ICON_PG_UP, V3_SEC);
    else       gfx_icon(PG_X + PG_W/2, PG_UP_Y + PG_UP_H/2, ICON_PG_UP, V3_LINE);            /* 到头 = 不可点的样子 */
    if(pg < npg - 1) gfx_icon(PG_X + PG_W/2, PG_DN_Y + PG_DN_H/2, ICON_PG_DOWN, V3_SEC);
    else             gfx_icon(PG_X + PG_W/2, PG_DN_Y + PG_DN_H/2, ICON_PG_DOWN, V3_LINE);
}

/* ═══════════════ §4.3 最近通话列表 ═══════════════ */
static const char *pb_dir_label(int dir){
    return dir == PIM_DIR_OUT ? T(STR_PH_OUT) : dir == PIM_DIR_IN ? T(STR_PH_IN) : dir == PIM_DIR_MISSED ? T(STR_PH_MISSED) : "";
}
static void pb_row_time(const PbRowV *r, char *tm, int cap){
    tm[0] = 0;
    if(r->trip){
        pbm_cpy(tm, cap, T(STR_PH_THIS_TRIP));
        if(r->hh >= 0){ char hm[8]; pbm_fmt_hm(hm, r->hh, r->mm); pbm_cat(tm, cap, " "); pbm_cat(tm, cap, hm); }
    } else if(r->when[0]){
        int i; for(i = 0; i < 16 && r->when[i] && i < cap - 1; i++) tm[i] = r->when[i];
        tm[i] = 0;
        if(r->utc) pbm_cat(tm, cap, " UTC");
    }
}
#define PB_SEP "  \xc2\xb7  "                                      /* 语言无关连接符 U+00B7(§1-5) */
static void pb_rec_row(int i, int y, int can, int slot){          /* slot = 页内第几行(命中参数, 按下态用) */
    PbRowV r; PbRk k; char tm[48], l2[160], main_s[96]; int tw, l1cy, x2, has2, tone1, dk, fbk;
    pb_row(i, &r); pb_rk_of(i, &k); dk = pb_disp_kind(&r);
    fbk = pb_fb_row(&k) ? pb_fb_kind() : FB_NONE;
    pb_card_p(LR_X, y, LR_W, LR_H, LR_R, pb_pr(PBH_ROW, slot));   /* 行体和行尾呼叫键是两个命中区, 各自的按下态 */
    pb_row_time(&r, tm, (int)sizeof tm);
    tw = tm[0] ? pb_tw(tm, FS_BODY) : 0;
    l2[0] = 0;                                                     /* 方向词 [(N)] [· 号码(只在画名字时)] */
    pbm_cat(l2, (int)sizeof l2, pb_dir_label(r.dir));
    if(r.cnt > 1){ char c[16]; pbm_fmt_cnt(c, (int)sizeof c, (unsigned)r.cnt); if(l2[0]) pbm_cat(l2, (int)sizeof l2, " "); pbm_cat(l2, (int)sizeof l2, c); }
    if(dk == 0 && r.num[0]){ if(l2[0]) pbm_cat(l2, (int)sizeof l2, PB_SEP); pbm_cat(l2, (int)sizeof l2, r.num); }
    has2 = l2[0] || fbk != FB_NONE;
    l1cy = has2 ? y + LR_L1 : y + LR_H/2;
    if(tm[0]) pb_tx_r(LR_TIME_R, l1cy, tm, FS_BODY, TONE_SEC);
    tone1 = r.dir == PIM_DIR_MISSED ? TONE_RED : (dk == 2 ? TONE_SEC : TONE_INK);   /* 未接 24px 红(≥3:1) */
    if(dk == 0) pb_name_disp(r.name, r.trunc, main_s, (int)sizeof main_s);
    else pbm_cpy(main_s, (int)sizeof main_s, dk == 1 ? r.num : T(STR_PH_UNKNOWN));
    pb_tx(LR_TX, l1cy, main_s, FS_TITLE, (LR_TIME_R - tw - LR_TIME_GAP) - LR_TX, tone1);
    if(has2){
        x2 = LR_TX;
        if(r.dir == PIM_DIR_OUT){ gfx_icon(LR_ICON_CX, y + LR_L2, ICON_CALL_OUT, V3_SEC); x2 = LR_ICON_TX; }
        if(fbk != FB_NONE){                                        /* 反馈段追加在后面(不替换方向词), 必须完整显示 */
            const char *ft = pb_fb_text(fbk); int segw, xe;
            segw = (l2[0] ? pb_tw(PB_SEP, FS_BODY) : 0) + pb_tw(ft, FS_BODY);
            xe = l2[0] ? pb_tx(x2, y + LR_L2, l2, FS_BODY, LR_L2_R - x2 - segw, TONE_SEC) : x2;
            if(l2[0]) xe = pb_tx(xe, y + LR_L2, PB_SEP, FS_BODY, 0, TONE_SEC);
            pb_tx(xe, y + LR_L2, ft, FS_BODY, 0, pb_fb_tone(fbk));
        } else pb_tx(x2, y + LR_L2, l2, FS_BODY, LR_L2_R - x2, TONE_SEC);
    }
    if(r.num[0]) pb_round_btn(LR_BTN_CX, y + LR_H/2, LR_BTN_D, can ? BTN_TINT : BTN_OFF, ICON_HANDSET_S, pb_pr(PBH_RBTN, slot));   /* 不能拨: 只有按钮变暗, 文字不降档 */
}
static int pb_row_on_page(const PbRk *k){
    int i, p = g_pb_pg[PB_TAB_REC]; PbRk rk;
    for(i = p*LR_N; i < g_pb_nrows && i < (p + 1)*LR_N; i++){ pb_rk_of(i, &rk); if(pb_rk_eq(&rk, k)) return 1; }
    return 0;
}
static void pb_render_recents(void){
    const PbState *s = &g_pb_ls_r; int band = pb_band_on(), npg, i, can, p;
    if(s->st == PB_ST_NOMISSED){                                   /* §5.4 #9: 面板 + 分段控件照常可点回"全部" */
        if(band) pb_fseg_draw();
        pb_panel(s); return;
    }
    if(s->panel1){ pb_panel(s); return; }
    g_pb_rec_drawn = 1;
    if(band){
        int x = pb_fseg_draw() + HB_STAT_GAP, fbk = FB_NONE; char b[160]; const char *st = 0;
        if(g_pb_fb.tg.kind == FBT_ROW) fbk = pb_fb_kind();
        if(fbk != FB_NONE){                                        /* 1. 拨出反馈; 目标不在当前页 ⇒ 带号码 */
            pbm_cpy(b, (int)sizeof b, pb_fb_text(fbk));
            if(!pb_row_on_page(&g_pb_fb.tg.row)){ pbm_cat(b, (int)sizeof b, "  "); pbm_cat(b, (int)sizeof b, g_pb_fb.tg.num); }
            st = b;
        } else if(g_pb_upd) st = T(STR_PB_UPDATED);                /* 2. 列表已更新 */
        else if(s->band) st = pb_msg(s->band);                     /* 3. 有行程行而库没画出来的原因(和 §5.4 同一套判定) */
        else if(s->lastsync) st = T(STR_PB_LASTSYNC);              /* 5. 画的是快照 + 没连 / 不知道 */
        pb_band_status(x, st);
    }
    npg = pb_rec_npg(); p = g_pb_pg[PB_TAB_REC];
    if(npg > 1){
        char b[16]; pb_pager_arrows(p, npg); pbm_fmt_pn(b, (int)sizeof b, p, npg);
        pb_tx_c(PG_X + PG_W/2, PG_MID_Y + PG_MID_H/2, b, FS_BODY, PG_W, TONE_SEC);
    }
    can = pb_can_dial();
    if(g_pb_focus >= 0 && g_pb_focus / LR_N == p) v3_focus_glow(LR_X, LR_Y(g_pb_focus % LR_N), LR_W, LR_H, LR_R);
    for(i = 0; i < LR_N; i++){ int k = p*LR_N + i; if(k >= g_pb_nrows) break; pb_rec_row(k, LR_Y(i), can, i); }
}

/* ═══════════════ §4.4 通话详情 V_CALL ═══════════════ */
static void pb_render_vcall(void){
    PbRowV r; PbRk k; int can = pb_can_dial(), m, cy, x, dk, nm_; char b[64], nm[96];
    if(g_pb_sub < 0 || g_pb_sub >= g_pb_nrows) return;
    pb_row(g_pb_sub, &r); pb_rk_of(g_pb_sub, &k); dk = pb_disp_kind(&r);
    /* 身份块(y 124..196): 这一屏唯一的 24px 大字 */
    if(dk == 0){ pb_name_disp(r.name, r.trunc, nm, (int)sizeof nm);
                 pb_tx(VC_IDX, VC_ID_CY1, nm, FS_TITLE, VC_IDW, TONE_INK); pb_tx(VC_IDX, VC_ID_CY2, r.num, FS_BODY, VC_IDW, TONE_SEC); }
    else if(dk == 1) pb_tx(VC_IDX, VC_ID_CY, r.num, FS_TITLE, VC_IDW, TONE_INK);
    else pb_tx(VC_IDX, VC_ID_CY, T(STR_PH_UNKNOWN), FS_TITLE, VC_IDW, TONE_SEC);
    /* 历史卡 */
    pb_card(VC_HX, VC_HY, VC_HW, VC_HH, VC_R);
    x = VC_HDR_TX;
    if(r.dir == PIM_DIR_OUT){ gfx_icon(VC_HDR_ICX, VC_HDR_CY, ICON_CALL_OUT, V3_SEC); x = VC_HDR_TX2; }
    else if(r.dir == PIM_DIR_MISSED){ gfx_circle(VC_HDR_ICX, VC_HDR_CY, VC_DOT_R, V3_RED); x = VC_HDR_TX2; }   /* 红点(非文字图形), 字用 SEC */
    pbm_cpy(b, (int)sizeof b, pb_dir_label(r.dir));
    if(r.cnt > 1){ char c[16]; pbm_fmt_cnt(c, (int)sizeof c, (unsigned)r.cnt); if(b[0]) pbm_cat(b, (int)sizeof b, " "); pbm_cat(b, (int)sizeof b, c); }
    if(b[0]) pb_tx(x, VC_HDR_CY, b, FS_BODY, 0, TONE_SEC);
    gfx_rect(VC_SEP_X, VC_SEP_Y, VC_SEP_W, 1, V3_LINE);
    nm_ = r.trip ? 1 : r.lr->nmem;
    for(m = 0, cy = VC_HIST_CY0; m < nm_; m++, cy += VC_HIST_STEP){
        if(cy + VC_HIST_STEP > VC_HIST_END && m < nm_ - 1){                 /* 放不下: 最后一行写 "+K"(SEC) */
            b[0] = '+'; pbm_fmt_u(b + 1, (unsigned)(nm_ - m)); pb_tx(VC_HDR_TX, cy, b, FS_BODY, 0, TONE_SEC); break; }
        if(r.trip){ PbRowV t = r; t.when = ""; pb_row_time(&t, b, (int)sizeof b); }
        else {
            const PbMem *mm = &(g_pb_filter ? g_pb_v->mem_m : g_pb_v->mem)[r.lr->mem0 + m]; int q;
            for(q = 0; q < 19 && mm->when[q]; q++) b[q] = mm->when[q];
            b[q] = 0; if(mm->utc) pbm_cat(b, (int)sizeof b, " UTC");
        }
        pb_tx(VC_HDR_TX, cy, b, FS_BODY, 0, TONE_SEC);
    }
    if(!r.num[0]) return;                                           /* 号码为空: 右栏整体不画, 焦点链空 */
    if(g_pb_focus == 0 && can) v3_focus_glow(VC_AX, VC_A_Y, VC_AW, VC_A_H, VC_R);
    if(g_pb_focus == 1) v3_focus_glow(VC_AX, VC_B_Y, VC_AW, VC_B_H, VC_R);
    pb_card_p(VC_AX, VC_A_Y, VC_AW, VC_A_H, VC_R, pb_pr(PBH_VCNUM, 0));   /* 号码卡整张是一个命中区(含呼叫键): 卡底和键底一起变 */
    {   char dn[40]; const char *l2 = 0; int t2 = TONE_SEC, fbk = pb_fb_row(&k) ? pb_fb_kind() : FB_NONE;
        (void)pbm_sanitize(r.num, dn, PB_DIAL_MAX + 1);             /* 卡上写**清洗后要拨的号码**: 用户看得到到底拨什么 */
        /* 不能拨时第二行: 真有通话(相位不是 IDLE)才写"通话中，暂不能拨号"(不写当前通话的状态, 免得读成"在和这个人通话");
         * 通话结束闸内相位已经是 IDLE, 没有通话了 —— 不写第二行, 只有按钮是禁用样子(评审 minor, §4.4) */
        if(!can){ if(pb_phase_now() != PH_IDLE) l2 = T(STR_PB_BUSY); else if(fbk != FB_NONE){ l2 = pb_fb_text(fbk); t2 = pb_fb_tone(fbk); } }
        else if(fbk != FB_NONE){ l2 = pb_fb_text(fbk); t2 = pb_fb_tone(fbk); }
        if(l2){ pb_tx(VC_TX, VC_NUM_CY1, dn, FS_BODY, VC_NUM_LIM, TONE_INK); pb_tx(VC_TX, VC_NUM_CY2, l2, FS_BODY, VC_NUM_LIM, t2); }
        else pb_tx(VC_TX, VC_A_Y + VC_A_H/2, dn, FS_BODY, VC_NUM_LIM, TONE_INK);
        pb_round_btn(VC_BTN_CX, VC_A_Y + VC_A_H/2, VC_BTN_D, can ? BTN_TINT : BTN_OFF, ICON_HANDSET_M, pb_pr(PBH_VCNUM, 0));
    }
    pb_card_p(VC_AX, VC_B_Y, VC_AW, VC_B_H, VC_R, pb_pr(PBH_VCEDIT, 0));
    pb_tx(VC_TX, VC_EDIT_CY, T(STR_PH_EDIT), FS_BODY, VC_EDIT_LIM, TONE_INK);
    gfx_icon(VC_CHEV_CX, VC_EDIT_CY, ICON_CHEVRON, V3_SEC);
}

/* ═══════════════ §4.5 通讯录列表 ═══════════════ */
static void pb_con_count(char *s, int cap, int ntel){ pbm_fmt_u(s, (unsigned)ntel); pbm_cat(s, cap, T(STR_PB_NUMS_SFX)); }
static void pb_render_contacts(void){
    short ry[CL_PAGE_MAX], hy[CL_PAGE_MAX]; int i, n, first, npg, p, band = pb_band_on();
    if(!pb_con_shown()){ pb_panel(&g_pb_ls_c); return; }
    if(band){
        const char *st = 0; char b[160]; int fbk = g_pb_fb.tg.kind == FBT_CON ? pb_fb_kind() : FB_NONE;
        if(fbk != FB_NONE){ pbm_cpy(b, (int)sizeof b, pb_fb_text(fbk)); pbm_cat(b, (int)sizeof b, "  "); pbm_cat(b, (int)sizeof b, g_pb_fb.tg.num); st = b; }
        else if(g_pb_upd) st = T(STR_PB_UPDATED);
        else if(g_pb_ls_c.lastsync) st = T(STR_PB_LASTSYNC);
        pb_band_status(HB_CON_X, st);
    }
    npg = pb_con_npg(); p = g_pb_pg[PB_TAB_CON];
    first = g_pb_v->cpage[p].first; n = g_pb_v->cpage[p].n;
    pbm_cl_layout(g_pb_v, first, n, ry, hy);
    if(n > CL_PAGE_MAX) n = CL_PAGE_MAX;
    if(npg > 1){                                                    /* 翻页列; 中间 = 字母跳转卡(可点, 可聚焦 = F_HEAD) */
        char b[16], s[4];
        pb_pager_arrows(p, npg); pbm_fmt_pn(b, (int)sizeof b, p, npg);
        pbm_let_label(g_pb_v->con[first].letter, s);                /* A..Z / ㄱ..ㅎ / # */
        if(g_pb_focus == PBF_HEAD) v3_focus_glow(PG_X, PG_MID_Y, PG_W, PG_MID_H, PG_R);
        pb_card_p(PG_X, PG_MID_Y, PG_W, PG_MID_H, PG_R, pb_pr(PBH_JUMP, 0));
        pb_tx_c(PG_X + PG_W/2, PG_LET_CY, s, FS_TITLE, 0, TONE_INK);
        pb_tx_c(PG_X + PG_W/2, PG_PN_CY, b, FS_FOOT, PG_PN_W, TONE_SEC);
    }
    for(i = 0; i < n; i++){
        int k = first + i; const PbCon *c = &g_pb_v->con[k]; int y = ry[i], cy = y + CL_ROW_H/2, rx = CL_DETAIL_R, drawable = pb_drawable(c->name);
        char s[40], nm[96];
        if(hy[i] >= 0){ char h[4]; pbm_let_label(c->letter, h); pb_tx(CL_HDR_X, hy[i] + CL_HDR_H/2, h, FS_BODY, 0, TONE_SEC); }
        if(g_pb_focus == k) v3_focus_glow(LR_X, y, LR_W, CL_ROW_H, LR_R);
        pb_card_p(LR_X, y, LR_W, CL_ROW_H, LR_R, pb_pr(PBH_CROW, i));   /* i = 页内行号 = 命中参数 */
        gfx_icon(CL_CHEV_CX, cy, ICON_CHEVRON, V3_SEC);
        if(c->nnum == 1){ if(drawable){ rx = CL_DETAIL_R - pb_tw(c->num[0], FS_BODY); pb_tx(rx, cy, c->num[0], FS_BODY, 0, TONE_SEC); } }
        else if(c->nnum > 1){ pb_con_count(s, (int)sizeof s, c->ntel); rx = CL_DETAIL_R - pb_tw(s, FS_BODY); pb_tx(rx, cy, s, FS_BODY, 0, TONE_SEC); }
        else { rx = CL_DETAIL_R - pb_tw(T(STR_PB_NONUM), FS_BODY); pb_tx(rx, cy, T(STR_PB_NONUM), FS_BODY, 0, TONE_SEC); }
        if(!drawable && c->nnum >= 1) pbm_cpy(nm, (int)sizeof nm, c->num[0]);      /* 一个可绘字形都没有 ⇒ 主文字退回号码 */
        else pb_name_disp(c->name, (c->flags & PB_F_NAME_TRUNC) != 0, nm, (int)sizeof nm);
        pb_tx(LR_TX, cy, nm, FS_TITLE, rx - CL_NAME_GAP - LR_TX, c->nnum ? TONE_INK : TONE_SEC);
    }
}

/* ═══════════════ §4.6 联系人卡 V_CONTACT ═══════════════ */
static int pb_meas_title(const char *s, int nbytes){
    char b[200]; int i;
    if(nbytes > (int)sizeof b - 1) nbytes = (int)sizeof b - 1;
    for(i = 0; i < nbytes; i++) b[i] = s[i];
    b[nbytes] = 0;
    return pb_tw(b, FS_TITLE);
}
static void pb_render_vcon(void){
    const PbCon *c; int i, can = pb_can_dial(), busy = !can && pb_phase_now() != PH_IDLE, y2; char b[48], nm[96];
    if(g_pb_sub < 0 || !pb_con_shown() || g_pb_sub >= g_pb_v->ncon) return;
    c = &g_pb_v->con[g_pb_sub];
    pb_name_disp(c->name, (c->flags & PB_F_NAME_TRUNC) != 0, nm, (int)sizeof nm);
    {   int cut, next, n = pbm_wrap2(nm, CC_LW, pb_meas_title, &cut, &next);
        if(n == 1){ pb_tx(CC_LX, CC_NAME_CY1, nm, FS_TITLE, CC_LW, TONE_INK); y2 = CC_SUB_CY1; }
        else {
            char l1[96]; int q; for(q = 0; q < cut && q < (int)sizeof l1 - 1; q++) l1[q] = nm[q];
            l1[q] = 0;
            pb_tx(CC_LX, CC_NAME_CY1, l1, FS_TITLE, CC_LW, TONE_INK);
            pb_tx(CC_LX, CC_NAME_CY2, nm + next, FS_TITLE, CC_LW, TONE_INK);   /* 第二行还放不下: 限宽补 pb_ell(同一个省略号只出现一次) */
            y2 = CC_SUB_CY2;
        }
    }
    if(c->nnum >= 2){
        pb_con_count(b, (int)sizeof b, c->ntel); pb_tx(CC_LX, y2, b, FS_BODY, CC_LW, TONE_SEC);
        if(c->ntel > c->nnum) pb_tx(CC_LX, y2 + CC_SUB_STEP, T(STR_PB_FIRST4), FS_BODY, CC_LW, TONE_SEC);
    }
    if(c->nnum == 0) pb_tx(CC_LX, y2, T(STR_PB_NONUM), FS_BODY, CC_LW, TONE_SEC);
    for(i = 0; i < c->nnum; i++){
        int y = CC_ROW_Y(i), fbk = pb_fb_con(c->key, c->num[i]) ? pb_fb_kind() : FB_NONE;
        const char *l2 = fbk != FB_NONE ? pb_fb_text(fbk) : (busy ? T(STR_PB_BUSY) : 0); int t2 = fbk != FB_NONE ? pb_fb_tone(fbk) : TONE_SEC;   /* 结束闸内不写"通话中"(§4.6) */
        if(g_pb_focus == i) v3_focus_glow(CC_RX, y, CC_RW, CC_ROW_H, CC_R);
        pb_card_p(CC_RX, y, CC_RW, CC_ROW_H, CC_R, pb_pr(PBH_VCON, i));   /* 号码行整行是一个命中区(含呼叫键): 卡底和键底一起变 */
        if(l2){ pb_tx(CC_TX, y + CC_NUM_DY1, c->num[i], FS_BODY, CC_NUM_LIM, TONE_INK); pb_tx(CC_TX, y + CC_NUM_DY2, l2, FS_BODY, CC_NUM_LIM, t2); }
        else pb_tx(CC_TX, y + CC_ROW_H/2, c->num[i], FS_BODY, CC_NUM_LIM, TONE_INK);
        pb_round_btn(CC_BTN_CX, y + CC_ROW_H/2, CC_BTN_D, can ? BTN_TINT : BTN_OFF, ICON_HANDSET_M, pb_pr(PBH_VCON, i));
    }
}

/* ═══════════════ §4.7 首字母格 ═══════════════ */
static void pb_render_letters(void){
    int i, cur = pb_cur_letter();
    pb_lg();
    if(pb_band_on()) pb_tx(HB_LET_X, HB_CY, T(STR_PB_JUMP), FS_BODY, 0, TONE_SEC);
    if(g_pb_lg_npg > 1){                                           /* 分两页: 翻页列(和最近通话同一套: 上 / 下两张卡, 中间 p/N 不可点) */
        char b[16]; pb_pager_arrows(g_pb_let_pg, g_pb_lg_npg); pbm_fmt_pn(b, (int)sizeof b, g_pb_let_pg, g_pb_lg_npg);
        pb_tx_c(PG_X + PG_W/2, PG_MID_Y + PG_MID_H/2, b, FS_BODY, PG_W, TONE_SEC);
    }
    for(i = 0; i < g_pb_lg_n; i++){
        const PbLgCell *c = &g_pb_lg[i]; int cx = LG_CX(c->c), cy = LG_CY(c->r); char s[4];
        if(c->pg != g_pb_let_pg) continue;
        pbm_let_label(c->L, s);
        if(i == g_pb_focus) v3_focus_glow_circle(cx, cy, LG_D, 0);
        if(c->L == cur){                                           /* 当前字母 = 状态(V3_HUD), 不是光标 */
            if(pb_pr(PBH_LET, i)) gfx_circle(cx, cy, LG_D/2, V3_PRESSED(V3_HUD)); else gfx_circle(cx, cy, LG_D/2, V3_HUD);
        } else pb_ccard_p(cx, cy, LG_D, pb_pr(PBH_LET, i));
        pb_tx_c(cx, cy, s, FS_TITLE, 0, TONE_INK);
    }
}

/* ═══════════════ §4.8 拨号键盘 ═══════════════ */
static const char *const PB_KEYS[12] = { "1","2","3","4","5","6","7","8","9","*","0","#" };
static const char *const PB_KLET[12] = { "","ABC","DEF","GHI","JKL","MNO","PQRS","TUV","WXYZ","","","" };
/* §5.5 名字顺序: CallList 名字(被截断时, 回查名以它为前缀就换成回查名)→ pb_lookup_gated → 没有。键盘通话块和横幅共用 */
static int pb_call_who(const PbView *v, int bind, const PcmCallList *cl, int slot, char *out, int cap){
    const char *lk, *nm = cl->name[slot], *num = cl->number[slot];
    out[0] = 0;
    if(nm[0]){
        if(cl->name_trunc[slot]){
            lk = num[0] ? pb_lookup_gated(v, bind, num) : 0;
            if(lk){ int L = pbm_slen(nm), q; for(q = 0; q < L && lk[q] == nm[q]; q++){} if(q == L){ pb_name_disp(lk, pb_lookup_trunc(v, lk), out, cap); return 1; } }
            pb_name_disp(nm, 1, out, cap);
        } else pbm_cpy(out, cap, nm);
        return 1;
    }
    if(num[0] && (lk = pb_lookup_gated(v, bind, num)) != 0){ pb_name_disp(lk, pb_lookup_trunc(v, lk), out, cap); return 1; }
    return 0;
}
static void pb_num_left_trim(int cy, const char *num, int sc, int tone){   /* 放不下从左裁: 省略号 + 能放下的尾部 */
    const char *p = num, *ell; int ew, x0 = KP_LCX - KP_NUM_W/2;
    if(pb_tw(num, sc) <= KP_NUM_W){ pb_tx_c(KP_LCX, cy, num, sc, 0, tone); return; }
    ell = pb_ell("0", 1);                                          /* 号码全是 ASCII ⇒ pb_ell 选 "..." */
    ew = pb_tw(ell, sc);
    while(*p && pb_tw(p, sc) > KP_NUM_W - ew) p++;
    pb_tx(x0, cy, ell, sc, 0, TONE_SEC); pb_tx(x0 + ew, cy, p, sc, 0, tone);
}
static void pb_key_star(int cx, int cy){                           /* `*` 用 FS_NUM, 按它自己的墨迹垂直居中(§4.8) */
    int top, bot;
    if(!gfx_ink_rows('*', FS_NUM, &top, &bot)){ pb_tx_c(cx, cy, "*", FS_TITLE, 0, TONE_INK); return; }
    gfx_text_s(cx - pb_tw("*", FS_NUM)/2, cy - (top + bot)/2, "*", FS_NUM, V3_INK);
}
/* 主动作键(§4.8)。⛔ V3_GREEN 只经 pb_round_btn(lint ⑬ 允许的第二处就是这个函数) */
static void pb_act_draw(void){
    int en, act = pb_act(&en), on = pb_pr(PBH_ACT, 0);             /* 按下: 实心绿/红压暗, 禁用灰底提亮(时间闸内照样变色, 动作照拒) */
    if(g_pb_focus == KF_ACT) v3_focus_glow_circle(KP_LCX, KP_ACT_CY, KP_ACT_D, en ? KP_ACT_GAP : 0);   /* 实心键留 2px 黑缝 */
    if(act == ACT_HANGUP) pb_round_btn(KP_LCX, KP_ACT_CY, KP_ACT_D, en ? BTN_RED : BTN_OFF, ICON_HANDSET_END, on);
    else pb_round_btn(KP_LCX, KP_ACT_CY, KP_ACT_D, en ? BTN_GREEN : BTN_OFF, ICON_HANDSET_L, on);
    pb_tx_c(KP_LCX, KP_LBL_CY, T(act == ACT_HANGUP ? STR_PH_HANGUP : act == ACT_ANSWER ? STR_PH_ANSWER : STR_PH_DIAL), FS_FOOT, KP_LBL_W, TONE_SEC);
}
static void pb_render_pad(void){
    PcmCallList cl; int i, ok = pb_calls(&cl), slot = ok ? plat_phone_active_slot(&cl) : -1;
    if(slot < 0){                                                  /* 空闲版式(CallList 读不到也按空闲画) */
        int fbk = g_pb_fb.tg.kind == FBT_PAD ? pb_fb_kind() : FB_NONE;
        if(!g_pb_num[0]) pb_tx_c(KP_LCX, KP_NUM_CY, T(STR_PH_HINT), FS_BODY, KP_NUM_W, TONE_SEC);   /* HINT 只在空闲版式 */
        else if(pb_tw(g_pb_num, FS_NUM) <= KP_NUM_W) pb_tx_c(KP_LCX, KP_NUM_CY, g_pb_num, FS_NUM, 0, TONE_INK);
        else pb_num_left_trim(KP_NUM_CY, g_pb_num, FS_TITLE, TONE_INK);
        if(fbk != FB_NONE) pb_tx_c(KP_LCX, KP_HINT_CY, pb_fb_text(fbk), FS_BODY, KP_NUM_W, pb_fb_tone(fbk));
        else if(g_pb_num[0]){
            const char *nm = pb_lookup_gated(g_pb_v, g_pb_bind, g_pb_num);   /* B_OTHER 时不回查, 这一行空着 */
            if(nm){ char d[96]; pb_name_disp(nm, pb_lookup_trunc(g_pb_v, nm), d, (int)sizeof d); pb_tx_c(KP_LCX, KP_HINT_CY, d, FS_BODY, KP_NUM_W, TONE_SEC); }
        }
        if(!ok) pb_tx_c(KP_LCX, KP_NOSTATE_CY, T(STR_PH_NOSTATE), FS_FOOT, KP_NUM_W, TONE_SEC);
        if(g_pb_nconn == 1 && g_pb_dev[0].name[0]) pb_tx_c(KP_LCX, KP_DEV_CY, g_pb_dev[0].name, FS_FOOT, KP_NUM_W, TONE_SEC);   /* 设备名来自 GAP(正好一台) */
    } else {
        /* ★2026-09-23 通话版式: 左栏**什么都不画** —— 有通话时外壳的通话侧滑面板(宽 292)盖在左边, 状态/名字/号码/挂断
         *   都在面板里(Will: 按接听弹出页保持、挂断也在弹出页, 没有 dialog)。以前这里画的通话块和"按键不会发给对方"
         *   提示会从面板右沿露出半截。 */
#ifdef PB_TEST_HINT_IN_CALL
        pb_tx_c(KP_LCX, KP_C_ENT_CY, T(STR_PH_HINT), FS_BODY, KP_NUM_W, TONE_SEC);    /* 证伪: 通话版式里画了 HINT */
#endif
    }
    if(g_pb_num[0]){                                               /* 有数字才出现 清除 / ⌫(照 iOS) */
        int py = KP_ACT_CY - KP_PILL_H/2;
        if(g_pb_focus == KF_CLR) v3_focus_glow(KP_CLR_CX - KP_PILL_W/2, py, KP_PILL_W, KP_PILL_H, KP_PILL_H/2);
        if(g_pb_focus == KF_BS)  v3_focus_glow(KP_BS_CX - KP_PILL_W/2, py, KP_PILL_W, KP_PILL_H, KP_PILL_H/2);
        pb_card_p(KP_CLR_CX - KP_PILL_W/2, py, KP_PILL_W, KP_PILL_H, KP_PILL_H/2, pb_pr(PBH_CLR, 0));
        pb_card_p(KP_BS_CX - KP_PILL_W/2, py, KP_PILL_W, KP_PILL_H, KP_PILL_H/2, pb_pr(PBH_BS, 0));
        pb_tx_c(KP_CLR_CX, KP_ACT_CY, T(STR_PH_CLEAR), FS_BODY, KP_PILL_W - 16, TONE_SEC);
        gfx_icon(KP_BS_CX, KP_ACT_CY, ICON_BKSP, V3_SEC);
    }
    pb_act_draw();
    for(i = 0; i < 12; i++){
        int cx = KP_CX(i % 3), cy = KP_CY(i / 3);
        if(g_pb_focus == i) v3_focus_glow_circle(cx, cy, KP_D, 0);
        pb_ccard_p(cx, cy, KP_D, pb_pr(PBH_KEY, i));
        if(i == 9) pb_key_star(cx, cy);
        else pb_tx_c(cx, PB_KLET[i][0] ? cy - KP_DIG_DY : cy, PB_KEYS[i], FS_TITLE, 0, TONE_INK);
        if(PB_KLET[i][0]) pb_tx_c(cx, cy + KP_LET_DY, PB_KLET[i], FS_FOOT, 0, TONE_SEC);
    }
}

/* ═══════════════ 命中区(§3.1): 画、按、自检共用这一张表(命中类 PBH_* 在文件开头"状态"一节) ═══════════════ */
typedef struct { short x0, y0, x1, y1, id, arg; } PbHit;
typedef struct {                        /* 画面上此刻有哪些目标(自检用最坏情形另造一份) */
    int tab, view, band, fseg, npg;
    int nrow; unsigned char rnum[LR_N];                 /* 最近通话: 本页行数 / 每行有没有号码 */
    int ncrow; short cry[CL_PAGE_MAX];                  /* 通讯录: 本页每行卡片顶 */
    int vc_num, vcon_n, kp_num;
    int nlc; unsigned char lcr[PB_LET_N], lcc[PB_LET_N], lci[PB_LET_N];   /* 首字母格: 本页可点的格(行 / 列 / 格子下标 = 命中参数) */
} PbGeo;
#define PB_MAXHIT 64
static int pb_hit_add(PbHit *h, int n, int x0, int y0, int x1, int y1, int id, int arg){
    if(n >= PB_MAXHIT) return n;
    h[n].x0 = (short)x0; h[n].y0 = (short)y0; h[n].x1 = (short)x1; h[n].y1 = (short)y1; h[n].id = (short)id; h[n].arg = (short)arg;
    return n + 1;
}
static int pb_hits(const PbGeo *g, PbHit *h){
    int n = 0, i;
    pb_seg_layout();
    n = pb_hit_add(h, n, 0, 0, TB_BACK_X1, TB_TOP_Y1, PBH_BACK, 0);
    for(i = 0; i < 3; i++){
        int x0 = i == 0 ? SEG_X0 - HIT_GAP : g_pb_seg_x[i] + HIT_GAP;
        int x1 = i == 2 ? SEG_X0 + g_pb_seg_cw + HIT_GAP : g_pb_seg_x[i] + g_pb_seg_w[i] - HIT_GAP;
        n = pb_hit_add(h, n, x0, 0, x1, TB_TOP_Y1, PBH_TAB, i);
    }
    if(g->tab == PB_TAB_REC && g->view == PB_VW_LIST){
        if(g->band && g->fseg){
            int wa, wm, cw, xa; pb_fseg_geom(&wa, &wm, &cw); xa = FSEG_X0 + SEG_IN + wa;
            n = pb_hit_add(h, n, FSEG_X0 - HIT_GAP, HB_HIT_Y0, xa - HIT_GAP, HB_HIT_Y1, PBH_FALL, 0);
            n = pb_hit_add(h, n, xa + HIT_GAP, HB_HIT_Y0, FSEG_X0 + cw + HIT_GAP, HB_HIT_Y1, PBH_FMISS, 0);
        }
        for(i = 0; i < g->nrow && i < LR_N; i++){
            int y = LR_Y(i);
            n = pb_hit_add(h, n, LR_HIT_X0, y - LR_HIT_PAD, g->rnum[i] ? LR_BODY_X1 : LR_BODY_X1_NB, y + LR_H + LR_HIT_PAD, PBH_ROW, i);
            if(g->rnum[i]) n = pb_hit_add(h, n, LR_BTN_HX0, y + LR_HIT_PAD, LR_BTN_HX1, y + LR_H - LR_HIT_PAD, PBH_RBTN, i);
        }
        if(g->npg > 1){
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_UP_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_UP_Y + PG_UP_H + PG_HIT_PAD, PBH_PGUP, 0);
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_DN_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_DN_Y + PG_DN_H + PG_HIT_PAD, PBH_PGDN, 0);
        }
    } else if(g->tab == PB_TAB_CON && g->view == PB_VW_LIST){
        for(i = 0; i < g->ncrow; i++)
            n = pb_hit_add(h, n, LR_HIT_X0, g->cry[i] - LR_HIT_PAD, CL_HIT_X1, g->cry[i] + CL_ROW_H + LR_HIT_PAD, PBH_CROW, i);
        if(g->npg > 1){
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_UP_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_UP_Y + PG_UP_H + PG_HIT_PAD, PBH_PGUP, 0);
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_MID_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_MID_Y + PG_MID_H + PG_HIT_PAD, PBH_JUMP, 0);
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_DN_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_DN_Y + PG_DN_H + PG_HIT_PAD, PBH_PGDN, 0);
        }
    } else if(g->view == PB_VW_CALL){
        if(g->vc_num){
            n = pb_hit_add(h, n, VC_HIT_X0, VC_A_HY0, VC_HIT_X1, VC_A_HY1, PBH_VCNUM, 0);
            n = pb_hit_add(h, n, VC_HIT_X0, VC_B_HY0, VC_HIT_X1, VC_B_HY1, PBH_VCEDIT, 0);
        }
    } else if(g->view == PB_VW_CON){
        for(i = 0; i < g->vcon_n && i < PIMR_MAXNUM; i++)
            n = pb_hit_add(h, n, CC_HIT_X0, CC_ROW_Y(i) - CC_HIT_PAD, CC_HIT_X1, CC_ROW_Y(i) + CC_ROW_H + CC_HIT_PAD, PBH_VCON, i);
    } else if(g->view == PB_VW_LET){
        for(i = 0; i < g->nlc; i++){
            int cx = LG_CX(g->lcc[i]), cy = LG_CY(g->lcr[i]);
            n = pb_hit_add(h, n, cx - LG_HW, cy - LG_HH, cx + LG_HW, cy + LG_HH, PBH_LET, g->lci[i]);
        }
        if(g->npg > 1){                                             /* 首字母格分两页: 翻页列(和列表同一个命中区) */
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_UP_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_UP_Y + PG_UP_H + PG_HIT_PAD, PBH_PGUP, 0);
            n = pb_hit_add(h, n, PG_X - PG_HIT_PAD, PG_DN_Y - PG_HIT_PAD, PG_X + PG_W + PG_HIT_PAD, PG_DN_Y + PG_DN_H + PG_HIT_PAD, PBH_PGDN, 0);
        }
    } else if(g->tab == PB_TAB_PAD){
        for(i = 0; i < 12; i++){
            int cx = KP_CX(i % 3), cy = KP_CY(i / 3);
            n = pb_hit_add(h, n, cx - KP_HW, cy - KP_HH, cx + KP_HW, cy + KP_HH, PBH_KEY, i);
        }
        if(g->kp_num){
            int y0 = KP_ACT_CY - KP_PILL_H/2 - KP_PILL_HPAD, y1 = KP_ACT_CY + KP_PILL_H/2 + KP_PILL_HPAD;
            n = pb_hit_add(h, n, KP_CLR_CX - KP_PILL_W/2 - KP_PILL_HPAD, y0, KP_CLR_CX + KP_PILL_W/2 + KP_PILL_HPAD, y1, PBH_CLR, 0);
            n = pb_hit_add(h, n, KP_BS_CX - KP_PILL_W/2 - KP_PILL_HPAD, y0, KP_BS_CX + KP_PILL_W/2 + KP_PILL_HPAD, y1, PBH_BS, 0);
        }
        n = pb_hit_add(h, n, KP_ACT_HX0, KP_ACT_HY0, KP_ACT_HX1, KP_ACT_HY1, PBH_ACT, 0);
    }
    return n;
}
static int pb_hit_at(const PbHit *h, int n, int x, int y, int *arg){
    int i;
    for(i = 0; i < n; i++) if(x >= h[i].x0 && x < h[i].x1 && y >= h[i].y0 && y < h[i].y1){ *arg = h[i].arg; return h[i].id; }
    *arg = 0; return PBH_NONE;
}
static void pb_geo_now(PbGeo *g){                                  /* 此刻画面上的目标 */
    int i;
    g->tab = g_pb_tab; g->view = g_pb_view; g->band = pb_band_on(); g->npg = 0; g->nrow = 0; g->ncrow = 0;
    g->vc_num = 0; g->vcon_n = 0; g->nlc = 0; g->kp_num = g_pb_num[0] != 0;
    g->fseg = g_pb_ls_r.st == PB_ST_NOMISSED || !g_pb_ls_r.panel1;
    if(g_pb_tab == PB_TAB_REC && g_pb_view == PB_VW_LIST && !g_pb_ls_r.panel1){
        int p = g_pb_pg[PB_TAB_REC]; PbRowV r;
        g->npg = pb_rec_npg();
        for(i = 0; i < LR_N && p*LR_N + i < g_pb_nrows; i++){ pb_row(p*LR_N + i, &r); g->rnum[i] = r.num[0] != 0; g->nrow++; }
    }
    if(g_pb_tab == PB_TAB_CON && g_pb_view == PB_VW_LIST && pb_con_shown()){
        short hy[CL_PAGE_MAX]; const PbPage *pg = &g_pb_v->cpage[g_pb_pg[PB_TAB_CON]];
        g->npg = pb_con_npg(); g->ncrow = pg->n > CL_PAGE_MAX ? CL_PAGE_MAX : pg->n;
        pbm_cl_layout(g_pb_v, pg->first, g->ncrow, g->cry, hy);
    }
    if(g_pb_view == PB_VW_CALL && g_pb_sub >= 0 && g_pb_sub < g_pb_nrows){ PbRowV r; pb_row(g_pb_sub, &r); g->vc_num = r.num[0] != 0; }
    if(g_pb_view == PB_VW_CON && g_pb_sub >= 0 && pb_con_shown()) g->vcon_n = g_pb_v->con[g_pb_sub].nnum;
    if(g_pb_view == PB_VW_LET){
        pb_lg(); g->npg = g_pb_lg_npg;
        for(i = 0; i < g_pb_lg_n; i++) if(g_pb_lg[i].pg == g_pb_let_pg){
            g->lcr[g->nlc] = g_pb_lg[i].r; g->lcc[g->nlc] = g_pb_lg[i].c; g->lci[g->nlc] = (unsigned char)i; g->nlc++; }
    }
}

/* ═══════════════ 焦点链(§4 各节; 到头就停, 不回绕) ═══════════════ */
#define PB_CHAIN_MAX 48                  /* 焦点链最长: 键盘 16 / 首字母格 41(全部组都有人) */
static int pb_chain(int *c){
    int n = 0, i;
    if(g_pb_tab == PB_TAB_PAD){
        c[n++] = PBF_TAB; for(i = 0; i < 12; i++) c[n++] = i;
        if(g_pb_num[0]){ c[n++] = KF_BS; c[n++] = KF_CLR; }
        c[n++] = KF_ACT;                                            /* 主动作在链的最末端: 盲操作"拧到底就是呼叫" */
        return n;
    }
    if(g_pb_view == PB_VW_CALL){
        PbRowV r; if(g_pb_sub < 0 || g_pb_sub >= g_pb_nrows) return 0;
        pb_row(g_pb_sub, &r);
        if(r.num[0]){ if(pb_can_dial()) c[n++] = 0; c[n++] = 1; }
        return n;
    }
    if(g_pb_view == PB_VW_CON){ if(g_pb_sub >= 0 && pb_con_shown()) for(i = 0; i < g_pb_v->con[g_pb_sub].nnum; i++) c[n++] = i; return n; }
    if(g_pb_view == PB_VW_LET){ pb_lg(); for(i = 0; i < g_pb_lg_n; i++) c[n++] = i; return n; }   /* 跨页, 按格子次序 */
    c[n++] = PBF_TAB;
    return n;                                                       /* 列表的行不在数组里(可能上百行), 见 pb_rotate */
}
static int pb_list_nrows(void){
    if(g_pb_tab == PB_TAB_REC) return g_pb_ls_r.panel1 ? 0 : g_pb_nrows;
    return pb_con_shown() ? g_pb_v->ncon : 0;
}
static int pb_list_has_head(void){
    if(g_pb_tab == PB_TAB_REC) return pb_band_on() && (g_pb_ls_r.st == PB_ST_NOMISSED || !g_pb_ls_r.panel1);
    return pb_con_shown() && pb_con_npg() > 1;
}
static void pb_follow_page(void){                                   /* 焦点在行上 ⇒ 页码跟着走 */
    int op = g_pb_pg[g_pb_tab];
#ifndef PB_TEST_LG_NO_FOLLOW
    if(g_pb_view == PB_VW_LET && g_pb_focus >= 0){                  /* 首字母格: 焦点拧到另一页的格子 ⇒ 翻过去(算一次换页: 400ms 触摸闸) */
        pb_lg();
        if(pb_lg_ok(g_pb_focus) && g_pb_lg[g_pb_focus].pg != g_pb_let_pg){
            g_pb_let_pg = g_pb_lg[g_pb_focus].pg;
#ifndef PB_TEST_LG_NO_FLIP_GUARD
            g_pb_view_t0 = g_pb_now;
#endif
        }
        return;
    }
#endif
    if(g_pb_view != PB_VW_LIST || g_pb_focus < 0) return;
    if(g_pb_tab == PB_TAB_REC) g_pb_pg[PB_TAB_REC] = g_pb_focus / LR_N;
    else if(g_pb_tab == PB_TAB_CON) g_pb_pg[PB_TAB_CON] = pbm_con_page(g_pb_v, g_pb_focus);
    if(g_pb_pg[g_pb_tab] != op) g_pb_view_t0 = g_pb_now;
}
static int pb_default_focus(void){                                  /* 焦点隐藏时第一下的落点(§6.2) */
    int c[PB_CHAIN_MAX], n;
    if(g_pb_tab == PB_TAB_PAD) return (!g_pb_num[0] && pb_phase_now() == PH_IDLE) ? 0 : KF_ACT;
    if(g_pb_view == PB_VW_LIST){
        int nr = pb_list_nrows();
        if(nr <= 0) return PBF_TAB;                                 /* 空状态面板 */
        if(g_pb_tab == PB_TAB_REC) return g_pb_pg[PB_TAB_REC]*LR_N < nr ? g_pb_pg[PB_TAB_REC]*LR_N : 0;
        return pb_con_page_first(g_pb_pg[PB_TAB_CON]);
    }
    if(g_pb_view == PB_VW_LET){
        /* 当前字母的格子在正显示的这一页 ⇒ 落在它上面; 不在(分两页时用户点翻页列翻到了另一页)⇒ 落在这一页第一格,
         * 不把页扯回去(2026-09-28 审查: 和列表"第一下落在本页第一行"一致)。当前字母没有格子(不该发生)⇒ 同样落本页第一格 */
        int k; pb_lg(); k = pb_lg_cell(pb_cur_letter());
#ifndef PB_TEST_LG_FOCUS_CUR
        if(pb_lg_ok(k) && g_pb_lg[k].pg == g_pb_let_pg) return k;
        for(k = 0; k < g_pb_lg_n; k++) if(g_pb_lg[k].pg == g_pb_let_pg) return k;
#else
        if(pb_lg_ok(k)) return k;
#endif
        n = pb_chain(c); return n ? c[0] : PBF_HIDE;
    }
    n = pb_chain(c);
    return n ? c[0] : PBF_HIDE;                                     /* V_CALL: 0 不能聚焦就 1; V_CONTACT: 0; 链空 = 不亮 */
}
static void pb_show_focus(void){ g_pb_focus = pb_default_focus(); if(g_pb_focus != PBF_HIDE){ g_pb_focus_ms = g_pb_now; pb_follow_page(); } }
static void pb_rotate(int d){
    if(g_pb_focus == PBF_HIDE){ pb_show_focus(); return; }         /* 第一下只让焦点出现, 不按 arg 移动 */
    if(g_pb_view == PB_VW_LIST && g_pb_tab != PB_TAB_PAD){
        /* 列表: 位置 0 = F_TAB, 1 = F_HEAD(有的话), 然后是全局行号 */
        int head = pb_list_has_head(), nr = pb_list_nrows(), base = 1 + head, pos, last;
        pos = g_pb_focus == PBF_TAB ? 0 : g_pb_focus == PBF_HEAD ? (head ? 1 : 0) : base + g_pb_focus;
        last = base + nr - 1; if(last < 0) last = 0;
        pos += d; if(pos < 0) pos = 0; if(pos > last) pos = last;
        g_pb_focus = pos == 0 ? PBF_TAB : (head && pos == 1) ? PBF_HEAD : pos - base;
    } else {
        int c[PB_CHAIN_MAX], n = pb_chain(c), i, pos = -1;
        for(i = 0; i < n; i++) if(c[i] == g_pb_focus) pos = i;
        if(n == 0){ g_pb_focus = PBF_HIDE; return; }
        if(pos < 0){ pb_show_focus(); return; }                     /* 焦点所在的元素刚从链里消失(比如号码卡变成不能拨) */
        pos += d; if(pos < 0) pos = 0; if(pos > n - 1) pos = n - 1;
        g_pb_focus = c[pos];
    }
    g_pb_focus_ms = g_pb_now;
    pb_follow_page();
}

/* ═══════════════ 动作(旋钮按下 / 触摸共用) ═══════════════ */
static void pb_pad_key(int f, int by_knob){
    int en, act, L = pbm_slen(g_pb_num);
    if(f >= 0 && f < 12){                                           /* 录入上限 = 能拨的上限(31): 屏上的串就是拨出去的串 */
        if(L < PB_KP_MAX && L < (int)sizeof g_pb_num - 1){ g_pb_num[L] = PB_KEYS[f][0]; g_pb_num[L + 1] = 0; }
        else pb_log("[电话] 号码已到 31 位上限 -> 这一位不收", 0, 0);
        return; }
    if(f == KF_BS){ if(L > 0) g_pb_num[L - 1] = 0; }
    else if(f == KF_CLR) g_pb_num[0] = 0;
    else if(f == KF_ACT){
        act = pb_act(&en);
        if(!en){ pb_log("[电话] 主动作在时间闸内 / 不可按 -> 不执行", 0, 0); return; }
        if(act == ACT_DIAL) pb_dial_pad();
        else if(act == ACT_ANSWER){ plat_command(CMD_PHONE_ACCEPT, 0); pb_log("[电话] 接听", 0, 0); }
        else { plat_command(CMD_PHONE_HANGUP, 0); pb_log("[电话] 挂断", 0, 0); }
        return;
    }
    if((f == KF_BS || f == KF_CLR) && !g_pb_num[0] && by_knob && (g_pb_focus == KF_BS || g_pb_focus == KF_CLR)) g_pb_focus = 0;   /* 药丸消失了 */
}
static void pb_ok(void){
    int f = g_pb_focus;
    if(f == PBF_HIDE){ pb_show_focus(); return; }                  /* 焦点隐藏时按下只让焦点出现 */
    g_pb_focus_ms = g_pb_now;
    if(g_pb_tab != PB_TAB_PAD && f != PBF_TAB && pb_sig_fresh()){   /* 重绑刚把焦点底下的内容换了(400ms 内): 只亮焦点, 不执行 */
        pb_log("[电话] 内容刚变(400ms 内) -> 这一下只亮焦点, 不执行", 0, 0); return; }
    if(f == PBF_TAB){ int t = (g_pb_tab + 1) % 3; pb_set_tab(t); g_pb_focus = PBF_TAB; return; }
    if(g_pb_tab == PB_TAB_PAD){ pb_pad_key(f, 1); return; }
    if(g_pb_view == PB_VW_LIST){
        if(f == PBF_HEAD){
            if(g_pb_tab == PB_TAB_REC){ g_pb_filter = !g_pb_filter; pb_refresh(1); g_pb_pg[PB_TAB_REC] = 0; g_pb_view_t0 = g_pb_now; }
            else pb_open_letters(1);
            return;
        }
        if(g_pb_tab == PB_TAB_REC && f < g_pb_nrows){
            PbRowV r; pb_row(f, &r);
            if(r.num[0] && pb_can_dial()) pb_dial_row(f); else pb_open_call(f, 1);
            return;
        }
        if(g_pb_tab == PB_TAB_CON && pb_con_shown() && f < g_pb_v->ncon){
            if(g_pb_v->con[f].nnum == 1 && pb_can_dial()) pb_dial_con(f, 0); else pb_open_con(f, 1);
        }
        return;
    }
    if(g_pb_view == PB_VW_CALL){
        PbRowV r; if(g_pb_sub < 0 || g_pb_sub >= g_pb_nrows) return;
        pb_row(g_pb_sub, &r);
        if(f == 0){ PbTarget tg; tg.kind = FBT_ROW; pb_rk_of(g_pb_sub, &tg.row); tg.con.valid = 0; pbm_cpy(tg.num, PIMR_NUMLEN, r.num);
                    pb_dial(r.num, &tg, r.trip ? PB_SRC_TRIP : PB_SRC_SNAPSHOT); }
        else if(f == 1) pb_edit_before_dial(r.num, 1);
        return;
    }
    if(g_pb_view == PB_VW_CON){
        if(g_pb_sub >= 0 && f < g_pb_v->con[g_pb_sub].nnum && pb_can_dial()) pb_dial_con(g_pb_sub, f);   /* 不能拨: 通话中行上写着"通话中", 结束闸内按钮是禁用样子 */
        return;
    }
    if(g_pb_view == PB_VW_LET){ pb_lg(); if(pb_lg_ok(f)) pb_jump_letter(g_pb_lg[f].L, 1); }
}
/* 按下反馈: 命中了哪个控件就 mark 哪个(只改颜色, 不碰状态)。返回命中类, g / arg 给调用方接着用 */
static int pb_hit_now(int x, int y, PbGeo *g, int *arg){           /* 纯命中: 不点亮 */
    PbHit h[PB_MAXHIT]; int n;
    pb_geo_now(g); n = pb_hits(g, h);
    return pb_hit_at(h, n, x, y, arg);
}
static void pb_mark(int id, int arg){
    if(id == PBH_BACK) shell_press_mark(PRESS_ID_BACK);              /* 电话页自己吃掉左上角返回 ⇒ 自己 mark, 外壳画底 */
    else if(id != PBH_NONE) shell_press_mark(PB_PRESS(id, arg));
}
static int pb_press_at(int x, int y, PbGeo *g, int *arg){
    int id = pb_hit_now(x, y, g, arg);
    pb_mark(id, *arg);
    return id;
}
#ifndef PB_TEST_LG_NO_PG_GUARD
#define PB_LG_PG_GUARD() (g_pb_view_t0 = g_pb_now)
#else
#define PB_LG_PG_GUARD() ((void)0)
#endif
static void pb_touch(int x, int y){
    PbGeo g; int id, arg, armed = g_pb_tap_armed;
    g_pb_focus = PBF_HIDE;                                          /* 任何一次触摸都清焦点 */
    g_pb_tap_armed = 0;
    id = pb_hit_now(x, y, &g, &arg);
    /* ★2026-09-24 抬起才执行: 只执行按下时点亮的那个目标(外壳 g_press_expect; 按住期间视图变了, 同一坐标上可能是另一个人)。
     *   先判再点亮: 不许执行的目标抬手时不闪。 */
    if(id != PBH_NONE && !shell_press_ok(id == PBH_BACK ? PRESS_ID_BACK : PB_PRESS(id, arg))){
        if(g_press_expect != PRESS_EXPECT_NOTHING) pb_log("[电话] 抬起时这里已不是按下时点亮的目标 -> 不执行", 0, 0);
        return; }
    pb_mark(id, arg);                                               /* 先亮按下态: 下面闸内吞掉 / 禁用拒绝时颜色照变, 动作照拒 */
#ifndef PB_TEST_NO_TOUCH_GUARD
    /* ★2026-09-24 触摸闸按**手指落下**那一刻判(§6.4 "只看按下"): 落在闸内、或按住期间视图 / 翻页 / 内容又变了 ⇒ 吞掉。
     *   评审: 改成抬起才执行之后, 闸若按抬起时刻判, 按住 450ms 就能把"刚挤进这一行的新号码"拨出去。 */
    if(armed && (g_pb_tap_guard || g_pb_view_t0 != g_pb_tap_vt0)){ pb_log("[电话] 触摸闸(按下时在闸内 / 按住期间视图变了) -> 吞掉", 0, 0); return; }
    if(g_pb_now - g_pb_view_t0 < PB_TOUCH_GUARD_MS){ pb_log("[电话] 触摸闸(换视图/翻页/内容变了 400ms 内) -> 吞掉", 0, 0); return; }
#endif
    switch(id){
    case PBH_BACK: if(g_pb_view != PB_VW_LIST) pb_close_sub(); else shell_back(); break;
    case PBH_TAB:  pb_set_tab(arg); break;
    case PBH_FALL: case PBH_FMISS:
        g_pb_filter = id == PBH_FMISS; pb_refresh(1); g_pb_pg[PB_TAB_REC] = 0; g_pb_view_t0 = g_pb_now; break;
    case PBH_PGUP:
        if(g_pb_view == PB_VW_LET){ if(g_pb_let_pg > 0){ g_pb_let_pg--; PB_LG_PG_GUARD(); } }   /* 首字母格翻页(算换页: 400ms 触摸闸) */
        else if(g_pb_pg[g_pb_tab] > 0){ g_pb_pg[g_pb_tab]--; g_pb_view_t0 = g_pb_now; }
        break;
    case PBH_PGDN:
        if(g_pb_view == PB_VW_LET){ if(g_pb_let_pg < g.npg - 1){ g_pb_let_pg++; PB_LG_PG_GUARD(); } }
        else if(g_pb_pg[g_pb_tab] < g.npg - 1){ g_pb_pg[g_pb_tab]++; g_pb_view_t0 = g_pb_now; }
        break;
    case PBH_JUMP: pb_open_letters(0); break;
    case PBH_ROW:  pb_open_call(g_pb_pg[PB_TAB_REC]*LR_N + arg, 0); break;       /* 行体只进详情, 不拨号 */
    case PBH_RBTN: { int k = g_pb_pg[PB_TAB_REC]*LR_N + arg; if(pb_can_dial()) pb_dial_row(k); else pb_open_call(k, 0); } break;
    case PBH_CROW: pb_open_con(g_pb_v->cpage[g_pb_pg[PB_TAB_CON]].first + arg, 0); break;
    case PBH_VCON: if(pb_can_dial() && g_pb_sub >= 0) pb_dial_con(g_pb_sub, arg); break;
    case PBH_VCNUM: { PbRowV r; PbTarget tg; pb_row(g_pb_sub, &r); tg.kind = FBT_ROW; pb_rk_of(g_pb_sub, &tg.row); tg.con.valid = 0;
                      pbm_cpy(tg.num, PIMR_NUMLEN, r.num); pb_dial(r.num, &tg, r.trip ? PB_SRC_TRIP : PB_SRC_SNAPSHOT); } break;
    case PBH_VCEDIT: { PbRowV r; pb_row(g_pb_sub, &r); pb_edit_before_dial(r.num, 0); } break;
    case PBH_LET: pb_lg(); if(pb_lg_ok(arg)) pb_jump_letter(g_pb_lg[arg].L, 0); break;
    case PBH_KEY: pb_pad_key(arg, 0); break;
    case PBH_CLR: pb_pad_key(KF_CLR, 0); break;
    case PBH_BS:  pb_pad_key(KF_BS, 0); break;
    case PBH_ACT: pb_pad_key(KF_ACT, 0); break;
    default: break;                                                 /* y<60 的其他位置 / 死区 / 有通话时的头带: 吃掉, 什么都不做 */
    }
}
/* ◁▷(§6.5): 最近通话翻一页(焦点可见就一起 ±4); 通讯录跳上/下一个字母组的第一行(只有一个组就翻页) */
static int pb_prev_next(int dir){
    if(g_pb_view != PB_VW_LIST || g_pb_tab == PB_TAB_PAD) return 0;
    if(g_pb_tab == PB_TAB_REC){
        int np = pb_rec_npg(), p = g_pb_pg[PB_TAB_REC] + dir, nr = pb_list_nrows();
        if(p < 0 || p >= np) return 1;
        g_pb_pg[PB_TAB_REC] = p; g_pb_view_t0 = g_pb_now;
        if(g_pb_focus >= 0){ int f = g_pb_focus + dir*LR_N; if(f < 0) f = 0; if(f > nr - 1) f = nr - 1; g_pb_focus = f; g_pb_focus_ms = g_pb_now; }
        return 1;
    }
    if(pb_con_shown()){
        int lets[PB_LET_N], n = pb_letters(lets), cur, i, L = -1;
        if(n <= 1){
            int p = g_pb_pg[PB_TAB_CON] + dir;
            if(p >= 0 && p < pb_con_npg()){ g_pb_pg[PB_TAB_CON] = p; g_pb_view_t0 = g_pb_now; if(g_pb_focus >= 0) g_pb_focus = pb_con_page_first(p); }
            return 1;
        }
        cur = g_pb_focus >= 0 ? g_pb_v->con[g_pb_focus].letter : pb_cur_letter();
        if(dir > 0){ for(i = 0; i < n; i++) if(lets[i] > cur){ L = lets[i]; break; } }
        else { for(i = n - 1; i >= 0; i--) if(lets[i] < cur){ L = lets[i]; break; } }
        if(L >= 0) pb_jump_letter(L, g_pb_focus >= 0);
    }
    return 1;
}
/* 接听键(§6.8, P0): 全部条件满足才吃掉并拨出焦点所在的目标; 否则交给全局(照旧发 Accept ⇒ 有来电时第一下永远是接听) */
static int pb_tel_up(void){
    PcmCallList cl; int f = g_pb_focus;
    if(!pb_calls(&cl) || plat_phone_active_slot(&cl) >= 0) return 0;
#ifndef PB_TEST_NO_TELUP_GATE
    if(shell_call_quiet_ms() < PB_QUIET_MS) return 0;              /* 距离最后一次**收包**(含被丢弃的包)不到 3 秒 */
    if(f == PBF_HIDE || g_pb_now - g_pb_focus_ms > PB_FOCUS_FRESH_MS) return 0;
#else
    if(f == PBF_HIDE) return 0;
#endif
    if(g_pb_tab != PB_TAB_PAD && pb_sig_fresh()) return 0;          /* 重绑刚把焦点底下的内容换了: 交给全局(Accept), 不拨 */
    if(g_pb_tab == PB_TAB_PAD){ if(!g_pb_num[0]) return 0; pb_dial_pad(); return 1; }
    if(g_pb_view == PB_VW_LIST && f >= 0){
        if(g_pb_tab == PB_TAB_REC && f < g_pb_nrows){ PbRowV r; pb_row(f, &r); if(!r.num[0]) return 0; pb_dial_row(f); return 1; }
        if(g_pb_tab == PB_TAB_CON && pb_con_shown() && f < g_pb_v->ncon && g_pb_v->con[f].nnum == 1){ pb_dial_con(f, 0); return 1; }
        return 0;
    }
    if(g_pb_view == PB_VW_CON && f >= 0 && g_pb_sub >= 0 && f < g_pb_v->con[g_pb_sub].nnum){ pb_dial_con(g_pb_sub, f); return 1; }
    if(g_pb_view == PB_VW_CALL && f == 0){
        PbRowV r; PbTarget tg; pb_row(g_pb_sub, &r); if(!r.num[0]) return 0;
        tg.kind = FBT_ROW; pb_rk_of(g_pb_sub, &tg.row); tg.con.valid = 0; pbm_cpy(tg.num, PIMR_NUMLEN, r.num);
        pb_dial(r.num, &tg, r.trip ? PB_SRC_TRIP : PB_SRC_SNAPSHOT); return 1;
    }
    return 0;
}
static int pb_key(int k){
    switch(k){
    case K_OK: pb_ok(); return 1;
    case K_PHONE: pb_set_tab((g_pb_tab + 1) % 3); g_pb_focus = PBF_HIDE; return 1;       /* 关子视图 + 下一个页签(循环) */
    case K_PREV: return pb_prev_next(-1);
    case K_NEXT: return pb_prev_next(1);
    case K_OPTION:
        if(g_pb_view == PB_VW_LIST && g_pb_focus >= 0){
            if(g_pb_tab == PB_TAB_REC && g_pb_focus < g_pb_nrows){ pb_open_call(g_pb_focus, 1); return 1; }
            if(g_pb_tab == PB_TAB_CON && pb_con_shown() && g_pb_focus < g_pb_v->ncon){ pb_open_con(g_pb_focus, 1); return 1; }
            return 0;
        }
        if(g_pb_view == PB_VW_CON && g_pb_focus >= 0 && g_pb_sub >= 0 && g_pb_focus < g_pb_v->con[g_pb_sub].nnum){
            pb_edit_before_dial(g_pb_v->con[g_pb_sub].num[g_pb_focus], 1); return 1; }
        if(g_pb_view == PB_VW_CALL && g_pb_sub >= 0 && g_pb_sub < g_pb_nrows){
            PbRowV r; pb_row(g_pb_sub, &r); if(!r.num[0]) return 0; pb_edit_before_dial(r.num, 1); return 1; }
        return 0;
    case K_BACK: if(g_pb_view != PB_VW_LIST){ pb_close_sub(); return 1; } return 0;   /* 列表: 交给全局返回(筛选开着也直接离开) */
    case K_TEL_UP: return pb_tel_up();
    default: return 0;                                              /* K_TEL_DOWN 永远不拦(全局 HangupAll) */
    }
}

/* ═══════════════ §3.2 enter() 自检(失败 plat_log ‼️; -DPB_TEST_BAD_GEOM 证伪) ═══════════════ */
static int g_pb_geo_fail = 0;
static void pb_geo_fail(const char *what, const char *a){ g_pb_geo_fail++; if(g_pb_geo_fail <= 12) pb_log("‼️ [电话页] 自检失败: ", what, a); }
static int pb_rect_sep(int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1){
    int s = bx0 - ax1, t;
    t = ax0 - bx1; if(t > s) s = t;
    t = by0 - ay1; if(t > s) s = t;
    t = ay0 - by1; if(t > s) s = t;
    return s;
}
static void pb_check_hits(const PbGeo *g, int need, const char *view){
    PbHit h[PB_MAXHIT]; int n = pb_hits(g, h), i, j;
    for(i = 0; i < n; i++){
        if(h[i].y1 > PB_HIT_YMAX) pb_geo_fail("命中区下缘 > 440 ", view);
        for(j = i + 1; j < n; j++){
            int s = pb_rect_sep(h[i].x0, h[i].y0, h[i].x1, h[i].y1, h[j].x0, h[j].y0, h[j].x1, h[j].y1);
            int nd = (h[i].id == PBH_VCON && h[j].id == PBH_VCON) ? 12 : 8;
            if(nd < need) nd = need;
            if(s < nd) pb_geo_fail("两个目标的命中区之间死区不够 ", view);
        }
    }
}
static void pb_check_center(const PbGeo *g, int x, int y, int id, int arg, const char *what){
    PbHit h[PB_MAXHIT]; int n = pb_hits(g, h), a, got = pb_hit_at(h, n, x, y, &a);
    if(got != id || a != arg) pb_geo_fail("绘制中心不在自己的命中区里(点了会没反应或点错): ", what);
}
typedef struct { short x0, y0, x1, y1; } PbBox;
static void pb_check_vis(const PbBox *b, int n, const char *view){
    int i, j;
    for(i = 0; i < n; i++) for(j = i + 1; j < n; j++)
        if(pb_rect_sep(b[i].x0, b[i].y0, b[i].x1, b[i].y1, b[j].x0, b[j].y0, b[j].x1, b[j].y1) < 2*GLOW_N)
            pb_geo_fail("两个可聚焦元素的外框间隔 < 16(光晕会撞) ", view);
}
static PbBox pb_box(int x0, int y0, int x1, int y1){ PbBox b; b.x0 = (short)x0; b.y0 = (short)y0; b.x1 = (short)x1; b.y1 = (short)y1; return b; }
static u16_ g_pb_scratch[SCR_W * 64];                               /* 自检画字用的暂存(64 行), 不碰屏幕帧缓冲 */
static int pb_scratch_ink(int *top, int *bot){
    int x, y; *top = -1; *bot = -1;
    for(y = 0; y < 64; y++) for(x = 0; x < SCR_W; x++){
        int r, g, b; gfx_unpack(g_pb_scratch[y*SCR_W + x], &r, &g, &b);
        if(r > 96 || g > 96 || b > 96){ if(*top < 0) *top = y; *bot = y; break; }
    }
    return *top >= 0;
}
static void pb_selfcheck(void){
    PbGeo g; PbBox b[40]; int i, n, r, c, pg;
    g_pb_geo_fail = 0;
    pb_seg_layout();
    /* 最近通话: 4 行都有号码 + 筛选 + 翻页列 */
    g.tab = PB_TAB_REC; g.view = PB_VW_LIST; g.band = 1; g.fseg = 1; g.npg = 3; g.nrow = LR_N; g.ncrow = 0;
    g.vc_num = g.vcon_n = g.nlc = g.kp_num = 0;
    for(i = 0; i < LR_N; i++) g.rnum[i] = 1;
    pb_check_hits(&g, 8, "最近通话");
    pb_check_center(&g, 44, V3_TOP_CY, PBH_BACK, 0, "返回");
    for(i = 0; i < 3; i++) pb_check_center(&g, g_pb_seg_x[i] + g_pb_seg_w[i]/2, SEG_CY, PBH_TAB, i, "页签");
    {   int wa, wm, cw; pb_fseg_geom(&wa, &wm, &cw);
        pb_check_center(&g, FSEG_X0 + SEG_IN + wa/2, HB_CY, PBH_FALL, 0, "全部");
        pb_check_center(&g, FSEG_X0 + SEG_IN + wa + wm/2, HB_CY, PBH_FMISS, 0, "未接");
        n = 0; b[n++] = pb_box(SEG_X0, SEG_Y, SEG_X0 + g_pb_seg_cw, SEG_Y + SEG_H); b[n++] = pb_box(FSEG_X0, FSEG_Y, FSEG_X0 + cw, FSEG_Y + FSEG_H); }
    for(i = 0; i < LR_N; i++){
        pb_check_center(&g, LR_X + LR_W/2, LR_Y(i) + LR_H/2, PBH_ROW, i, "最近通话行");
        pb_check_center(&g, LR_BTN_CX, LR_Y(i) + LR_H/2, PBH_RBTN, i, "行内呼叫按钮");
        b[n++] = pb_box(LR_X, LR_Y(i), LR_X + LR_W, LR_Y(i) + LR_H);
    }
    pb_check_center(&g, PG_X + PG_W/2, PG_UP_Y + PG_UP_H/2, PBH_PGUP, 0, "上翻");
    pb_check_center(&g, PG_X + PG_W/2, PG_DN_Y + PG_DN_H/2, PBH_PGDN, 0, "下翻");
    b[n++] = pb_box(PG_X, PG_UP_Y, PG_X + PG_W, PG_UP_Y + PG_UP_H); b[n++] = pb_box(PG_X, PG_DN_Y, PG_X + PG_W, PG_DN_Y + PG_DN_H);
    pb_check_vis(b, n, "最近通话");
    for(i = 0; i < LR_N; i++) g.rnum[i] = 0;                        /* 没号码的行: 行体延伸到 692 */
    pb_check_hits(&g, 8, "最近通话(无号码行)");
    for(i = 0; i < LR_N; i++) pb_check_center(&g, LR_X + LR_W/2, LR_Y(i) + LR_H/2, PBH_ROW, i, "无号码行");
    /* 通讯录: 同一组 4 行(最密) + 翻页列 */
    g.tab = PB_TAB_CON; g.nrow = 0; g.ncrow = 4;
    for(i = 0; i < 4; i++) g.cry[i] = (short)(CL_Y0 + CL_HDR_H + CL_GAP_HR + i*(CL_ROW_H + CL_GAP_RR));
    pb_check_hits(&g, 8, "通讯录");
    n = 0;
    for(i = 0; i < 4; i++){ pb_check_center(&g, LR_X + LR_W/2, g.cry[i] + CL_ROW_H/2, PBH_CROW, i, "联系人行"); b[n++] = pb_box(LR_X, g.cry[i], LR_X + LR_W, g.cry[i] + CL_ROW_H); }
    if(g.cry[3] + CL_ROW_H > CL_Y1) pb_geo_fail("通讯录一页 4 行超出 428 ", 0);
    pb_check_center(&g, PG_X + PG_W/2, PG_MID_Y + PG_MID_H/2, PBH_JUMP, 0, "字母跳转卡");
    b[n++] = pb_box(PG_X, PG_UP_Y, PG_X + PG_W, PG_UP_Y + PG_UP_H); b[n++] = pb_box(PG_X, PG_MID_Y, PG_X + PG_W, PG_MID_Y + PG_MID_H);
    b[n++] = pb_box(PG_X, PG_DN_Y, PG_X + PG_W, PG_DN_Y + PG_DN_H);
    pb_check_vis(b, n, "通讯录");
    /* V_CALL */
    g.ncrow = 0; g.view = PB_VW_CALL; g.tab = PB_TAB_REC; g.vc_num = 1;
    pb_check_hits(&g, 8, "通话详情");
    pb_check_center(&g, VC_AX + VC_AW/2, VC_A_Y + VC_A_H/2, PBH_VCNUM, 0, "号码卡");
    pb_check_center(&g, VC_AX + VC_AW/2, VC_B_Y + VC_B_H/2, PBH_VCEDIT, 0, "编辑卡");
    n = 0; b[n++] = pb_box(VC_AX, VC_A_Y, VC_AX + VC_AW, VC_A_Y + VC_A_H); b[n++] = pb_box(VC_AX, VC_B_Y, VC_AX + VC_AW, VC_B_Y + VC_B_H);
    pb_check_vis(b, n, "通话详情");
    /* V_CONTACT: 4 个号码行, 一点就拨 ⇒ 死区 12 */
    g.view = PB_VW_CON; g.tab = PB_TAB_CON; g.vc_num = 0; g.vcon_n = PIMR_MAXNUM;
    pb_check_hits(&g, 8, "联系人卡");
    n = 0;
    for(i = 0; i < PIMR_MAXNUM; i++){ pb_check_center(&g, CC_RX + CC_RW/2, CC_ROW_Y(i) + CC_ROW_H/2, PBH_VCON, i, "号码行"); b[n++] = pb_box(CC_RX, CC_ROW_Y(i), CC_RX + CC_RW, CC_ROW_Y(i) + CC_ROW_H); }
    pb_check_vis(b, n, "联系人卡");
    /* V_LETTERS(§4.7 两种版式都查): ① 一页 8 列 × 4 行满格(32 格; 谚文段另起一行 / 兜底接着排都最多 4 行);
     *   ② 分两页 7 列 × 4 行满格(28 格) + 翻页列(上 / 下两张卡; 中间 p/N 是字, 不可点不可聚焦) */
    for(pg = 1; pg <= 2; pg++){
        int cols = pg == 1 ? PB_LG_COLS : PB_LG_COLS_PG; const char *nm = pg == 1 ? "字母格(一页 8 列)" : "字母格(两页 7 列 + 翻页列)";
        g.view = PB_VW_LET; g.tab = PB_TAB_CON; g.vcon_n = 0; g.npg = pg; g.nlc = 0;
        for(r = 0; r < PB_LG_ROWS; r++) for(c = 0; c < cols; c++){
            g.lcr[g.nlc] = (unsigned char)r; g.lcc[g.nlc] = (unsigned char)c; g.lci[g.nlc] = (unsigned char)g.nlc; g.nlc++; }
        pb_check_hits(&g, 8, nm);
        n = 0;
        for(i = 0; i < g.nlc; i++){
            int cx = LG_CX(g.lcc[i]), cy = LG_CY(g.lcr[i]);
            pb_check_center(&g, cx, cy, PBH_LET, i, nm);
            if(n < 40) b[n++] = pb_box(cx - LG_D/2, cy - LG_D/2, cx + LG_D/2, cy + LG_D/2);
        }
        if(pg == 2){
            pb_check_center(&g, PG_X + PG_W/2, PG_UP_Y + PG_UP_H/2, PBH_PGUP, 0, "字母格上翻");
            pb_check_center(&g, PG_X + PG_W/2, PG_DN_Y + PG_DN_H/2, PBH_PGDN, 0, "字母格下翻");
            b[n++] = pb_box(PG_X, PG_UP_Y, PG_X + PG_W, PG_UP_Y + PG_UP_H); b[n++] = pb_box(PG_X, PG_DN_Y, PG_X + PG_W, PG_DN_Y + PG_DN_H);
        }
        pb_check_vis(b, n, nm);
    }
    /* 键盘(实心主动作键按"圆 + KP_ACT_GAP"算外框) */
    g.tab = PB_TAB_PAD; g.view = PB_VW_LIST; g.nlc = 0; g.kp_num = 1;
    pb_check_hits(&g, 8, "拨号键盘");
    n = 0;
    for(i = 0; i < 12; i++){ int cx = KP_CX(i % 3), cy = KP_CY(i / 3); pb_check_center(&g, cx, cy, PBH_KEY, i, "数字键"); b[n++] = pb_box(cx - KP_D/2, cy - KP_D/2, cx + KP_D/2, cy + KP_D/2); }
    pb_check_center(&g, KP_CLR_CX, KP_ACT_CY, PBH_CLR, 0, "清除"); pb_check_center(&g, KP_BS_CX, KP_ACT_CY, PBH_BS, 0, "退格"); pb_check_center(&g, KP_LCX, KP_ACT_CY, PBH_ACT, 0, "主动作");
    b[n++] = pb_box(KP_CLR_CX - KP_PILL_W/2, KP_ACT_CY - KP_PILL_H/2, KP_CLR_CX + KP_PILL_W/2, KP_ACT_CY + KP_PILL_H/2);
    b[n++] = pb_box(KP_BS_CX - KP_PILL_W/2, KP_ACT_CY - KP_PILL_H/2, KP_BS_CX + KP_PILL_W/2, KP_ACT_CY + KP_PILL_H/2);
    b[n++] = pb_box(KP_LCX - KP_ACT_D/2 - KP_ACT_GAP, KP_ACT_CY - KP_ACT_D/2 - KP_ACT_GAP, KP_LCX + KP_ACT_D/2 + KP_ACT_GAP, KP_ACT_CY + KP_ACT_D/2 + KP_ACT_GAP);
    pb_check_vis(b, n, "拨号键盘");
    /* ⑤ 顶栏: 角标 / 版本号(状态栏真左边界要等画的时候才知道, 那一半在 pb_chrome 里现判现记) */
    {   int t0r = g_pb_seg_tx[0] + g_pb_seg_tw[0], bx = t0r + BADGE_GAP, bw99 = pb_badge_w("99+");
        if(BADGE_CY - BADGE_H/2 < 3) pb_geo_fail("角标上缘 < 3", 0);
        if(bx - t0r < 3) pb_geo_fail("角标左缘离段 0 文字 < 3", 0);
        if(bx + bw99 > g_pb_seg_tx[1] - 3) pb_geo_fail("'99+' 角标压到段 1 文字", 0);
    }
    /* ⑥ 键盘: 主动作标签墨迹顶 − 光晕外沿 ≥ 4; `*` 墨迹中心和键心差 ≤ 1(在暂存缓冲里真画一遍再量) */
    {   static const int lbl[3] = { STR_PH_DIAL, STR_PH_ANSWER, STR_PH_HANGUP };
        int k, top, bot, edge = KP_ACT_CY + KP_ACT_D/2 + KP_ACT_GAP + GLOW_N, off = KP_LBL_CY - 32;
        u16_ *old_fb = G_FB;
        gfx_target(g_pb_scratch); gfx_clip_set(0, 0, SCR_W, 64);
        for(k = 0; k < 3; k++){
            gfx_rect(0, 0, SCR_W, 64, V3_BG);
            pb_tx_c(KP_LCX, 32, T(lbl[k]), FS_FOOT, KP_LBL_W, TONE_WHITE);
            if(pb_scratch_ink(&top, &bot) && top + off - edge < 4) pb_geo_fail("主动作标签离光晕外沿 < 4: ", T(lbl[k]));
        }
        gfx_rect(0, 0, SCR_W, 64, V3_BG);
        pb_key_star(KP_CX(0), 32);
        if(!pb_scratch_ink(&top, &bot)) pb_geo_fail("'*' 键画不出来", 0);
        else { int d2 = (top + bot) - 64; if(d2 < 0) d2 = -d2; if(d2 > 2) pb_geo_fail("'*' 墨迹中心偏离键心 > 1", 0); }
        gfx_clip_reset(); gfx_target(old_fb);
    }
    /* 光晕: 圆形 alpha 序列 = 卡片直边序列; gap=2 时前面恰好 2 个 0(§3.2 像素断言的 alpha 部分; 实现在 shell_draw.c) */
    if(v3_glow_selfcheck(KP_D, 0) || v3_glow_selfcheck(KP_ACT_D, 0) || v3_glow_selfcheck(KP_ACT_D, KP_ACT_GAP))
        pb_geo_fail("圆形光晕序列不等于卡片(焦点会比卡片弱)", 0);
    if(g_pb_geo_fail){ char b2[16]; pbm_fmt_u(b2, (unsigned)g_pb_geo_fail); pb_log("‼️ [电话页] 几何自检共 ", b2, " 处失败 —— 画的和点的对不上, 先修再上车"); }
}

/* ═══════════════ 场景入口 ═══════════════ */
static void pb_unseen_compute(void){                               /* §7.10: enter() 里算一次, 这次访问期间不变 */
    char fa[13], fw[20], wm[20], wr[20]; int st = plat_pim_seen_get(fa, fw), lib = 0;
    if(ptrip_wm_pick(&g_pb_wm, st, fa, fw, g_pb_v, g_pb_bind, wm, wr)){
        lib = ptrip_unseen_lib(shell_trip(), g_pb_v, wm);
        if(wr[0]) plat_pim_seen_set(g_pb_v->src_addr, wr);          /* 只入队, pbio 线程写 HDD */
    }
    g_pb_unseen = lib + ptrip_unseen_trip(shell_trip(), g_pb_bind, (const char (*)[13])g_pb_conn, g_pb_nconn);
    {   static const char *const bn[4] = { "CUR", "OTHER", "NOCONN", "UNK" }, *const wn[4] = { "UNTRIED", "UNAVAIL", "NOFILE", "OK" };
        char b[96], n[12];
        pbm_cpy(b, (int)sizeof b, " 库部分 "); pbm_fmt_u(n, (unsigned)lib); pbm_cat(b, (int)sizeof b, n);
        pbm_cat(b, (int)sizeof b, " 行程部分 "); pbm_fmt_u(n, (unsigned)(g_pb_unseen - lib)); pbm_cat(b, (int)sizeof b, n);
        pbm_cat(b, (int)sizeof b, " 视图 gen="); pbm_fmt_u(n, g_pb_v->gen); pbm_cat(b, (int)sizeof b, n);
        pbm_cat(b, (int)sizeof b, " 绑定="); pbm_cat(b, (int)sizeof b, bn[g_pb_bind & 3]);
        pbm_cat(b, (int)sizeof b, " 水位线="); pbm_cat(b, (int)sizeof b, wn[st & 3]);
        pb_log("[电话] 进页: 未看未接", b, 0);
    }
}
static void pb_enter(void){
    int i;
    /* 先把上一次访问的状态全清掉, 再 acquire: 不拿旧的键去重绑(g_pb_sig_ok = 0 ⇒ 这一次只建行, 不重绑) */
    g_pb_depth = 0; g_pb_sig_ok = 0; g_pb_sig_hot = 0;
    g_pb_tab = pb_in_call() ? PB_TAB_PAD : PB_TAB_REC;              /* 有通话落在拨号键盘, 否则最近通话 */
    if(shell_intent() == INTENT_PHONE_CONTACTS) g_pb_tab = PB_TAB_CON;   /* 音源页"通讯录"卡: 显式选的, 通话中也照办 */
    g_pb_view = PB_VW_LIST; g_pb_sub = -1; g_pb_filter = 0; g_pb_focus = PBF_HIDE; g_pb_upd = 0; g_pb_rec_drawn = 0;
    for(i = 0; i < 3; i++) g_pb_pg[i] = 0;                         /* 每个页签的页码 enter 时全部重置; 键盘号码保留 */
    g_pb_k_focus.kind = g_pb_k_sub.kind = g_pb_k_page.kind = 0; g_pb_ck_focus.valid = g_pb_ck_sub.valid = g_pb_ck_page.valid = 0;
    pb_begin(1);
    g_pb_view_t0 = g_pb_now;                                        /* 400ms 触摸闸从进页算起 */
    pb_unseen_compute();
    pb_selfcheck();
    pb_end();
}
static void pb_leave(void){
    pb_begin(0);
    if(g_pb_rec_drawn){                                            /* 只有这次访问里最近通话列表真的画出来过才推进水位线(§7.10) */
        char fa[13], fw[20], wr[20]; int st = plat_pim_seen_get(fa, fw);
        ptrip_wm_leave(&g_pb_wm, st, g_pb_v, g_pb_bind, wr);
        if(wr[0]) plat_pim_seen_set(g_pb_v->src_addr, wr);
        ptrip_mark_seen(shell_trip(), g_pb_bind, (const char (*)[13])g_pb_conn, g_pb_nconn);   /* 只标这次真的可能被看到的 */
    }
    g_pb_rec_drawn = 0;
    pb_end();
}
static void pb_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    (void)t_ms;
    gfx_target(fb);
    pb_begin(0);
    if(g_pb_upd && g_pb_now - g_pb_upd_t0 >= PB_UPDATED_MS) g_pb_upd = 0;   /* 只在画的时候过期(anim_ms 过期的话最后那帧没人画) */
    g_pb_drawn_live = g_pb_upd || g_pb_fb.on || pb_gate_pending();
    pb_chrome(st);
    if(g_pb_tab == PB_TAB_PAD) pb_render_pad();
    else if(g_pb_view == PB_VW_CALL) pb_render_vcall();
    else if(g_pb_view == PB_VW_CON) pb_render_vcon();
    else if(g_pb_view == PB_VW_LET) pb_render_letters();
    else if(g_pb_tab == PB_TAB_REC) pb_render_recents();
    else pb_render_contacts();
    pb_end();
}
static int pb_event(const PcmEvent *ev, const PcmState *st){
    int r = 0; char b[48], n1[12], n2[12];
    (void)st;
    pb_begin(0);
    if(ev->type == EV_TOUCH_DOWN && shell_press_probe()){            /* ★手指按下: 只点亮, 不执行(外壳抬起时在同一坐标补交) */
        PbGeo g; int a;
        g_pb_focus = PBF_HIDE;                                      /* 任何一次触摸都清焦点(和 pb_touch 一致) */
        if(shell_press_probe() == 1){                               /* 真按下(不是抬起时外壳的纯命中测试): 记下这一刻的触摸闸 */
            g_pb_tap_armed = 1; g_pb_tap_vt0 = g_pb_view_t0;
            g_pb_tap_guard = (g_pb_now - g_pb_view_t0 < PB_TOUCH_GUARD_MS);
        }
        (void)pb_press_at(ev->x, ev->y, &g, &a);
        pb_end();
        return 1;                                                   /* 不记"已处理": 一次点击仍是 按下(补交) + 抬起 两行 */
    }
    if(ev->type == EV_TOUCH_DOWN){                                  /* 电话页对所有触摸都返回 1 */
        if(g_pb_eat){ PbGeo g; int a; (void)pb_press_at(ev->x, ev->y, &g, &a); g_pb_view_t0 = g_pb_now; }   /* 吃掉这一下: 只变色不执行 */
        else pb_touch(ev->x, ev->y);
        r = 1;
    }
    else if(ev->type == EV_TOUCH_UP || ev->type == EV_TOUCH_MOVE) r = 1;                                        /* 只用按下 */
    else if(ev->type == EV_ROTARY && ev->which == KNOB_TUNE){ if(!g_pb_eat) pb_rotate(ev->arg); r = 1; }     /* 右旋钮只挪焦点 */
    else if(ev->type == EV_KEY_DOWN){
        if(g_pb_eat && ev->arg == K_OK) r = 1;                     /* 绑定刚翻成 B_OTHER 的这一拍: 旋钮按下不执行 */
        else if(g_pb_eat && ev->arg == K_TEL_UP) r = 0;            /* 接听键交给全局(有来电时第一下永远是接听), 这一拍不拨 */
        else r = pb_key(ev->arg);
    }
    if(r){
        pbm_fmt_u(n1, (unsigned)ev->type); pbm_fmt_u(n2, (unsigned)(ev->arg < 0 ? -ev->arg : ev->arg));
        pbm_cpy(b, (int)sizeof b, " type="); pbm_cat(b, (int)sizeof b, n1); pbm_cat(b, (int)sizeof b, ev->arg < 0 ? " arg=-" : " arg="); pbm_cat(b, (int)sizeof b, n2);
        pb_log("[电话] 事件", b, " 已处理");                         /* 注入脚本靠这行断言事件真被消费了(§9.2) */
    }
    pb_end();
    return r;
}
static int pb_anim_ms(const PcmState *st){
    int r;
    (void)st;
    pb_begin(0);
    /* §6.7: 反馈窗口 / "列表已更新" / 时间闸没到期 ⇒ 500ms 一帧; 上一帧还画着它们 ⇒ 再来一帧把到期后的样子画出来 */
    r = (g_pb_fb.on || g_pb_upd || pb_gate_pending() || g_pb_drawn_live) ? PB_ANIM_MS : 0;
    pb_end();
    return r;
}
/* 横幅名字钩子(§5.5; 外壳在任何页面都会调): 自己 acquire/release、自己算绑定、只走 pb_lookup_gated。
 * 结果按 (号码, CallList gen, 视图 gen, 绑定) 缓存, 四者不变就不重算。不改场景状态。 */
static int pb_banner_who(const PcmCallList *cl, int slot, char *name, int cap){
    static char c_num[CALL_STRLEN], c_out[96]; static unsigned c_clgen, c_vgen; static int c_bind = -1, c_named = 0, c_ok = 0;
    const PbView *v = pbv_acquire(); PbBtDev dev[PB_BTDEV_MAX]; char conn[PB_BTDEV_MAX][13]; int n, bind;
    bind = pb_bind_now(v, dev, conn, &n);
    if(!(c_ok && c_clgen == cl->gen && c_vgen == v->gen && c_bind == bind && !pbm_scmp(c_num, cl->number[slot]))){
        c_named = pb_call_who(v, bind, cl, slot, c_out, (int)sizeof c_out);
        pbm_cpy(c_num, (int)sizeof c_num, cl->number[slot]); c_clgen = cl->gen; c_vgen = v->gen; c_bind = bind; c_ok = 1;
    }
    pbv_release();
    pbm_cpy(name, cap, c_named ? c_out : "");
    return c_named;
}

static const PcmScene SCENE_PHONE = {
    "phone", STR_PHONE_TITLE, pb_enter, pb_leave, pb_render, pb_event, pb_anim_ms, 0, pb_banner_who
};

#endif /* SCENE_PHONE_C */
