/* phone_vm.h — Phone scene view model, shared by UI scenes and host backends.
 *
 * Thread ownership:
 *   - Host/worker thread builds a PbView snapshot via pbm_build() and publishes
 *     it via double buffering.
 *   - UI main thread reads only inside pbv_acquire() .. pbv_release().
 *   - Pure model functions live in phone_model.c and phone_trip.c.
 */
#ifndef PHONE_VM_H
#define PHONE_VM_H
#include "pcm_sys.h"
#include "phone_types.h"

#define PBV_MAXREC   PIMR_MAXCALL                     /* 300: 库分组上限(全部/只看未接各一份) */
#define PBV_MAXMEM   PIMR_MAXCALL                     /* 每份的成员总数上限 */
#define PBV_MAXCON   PIMR_MAXCONTACT                  /* 2000 */
#define PBV_MAXNUMIX (PIMR_MAXCONTACT * PIMR_MAXNUM)  /* 8000 */
#define PB_SYNC_C  1u                                 /* 同步位(§5.3): 联系人 */
#define PB_SYNC_MC 2u                                 /*   通话 mc 步 ↔ 库 STORAGE 4 */
#define PB_SYNC_RC 4u                                 /*   通话 rc 步 ↔ 库 STORAGE 8(未接) */
#define PB_SYNC_DC 8u                                 /*   通话 dc 步 ↔ 库 STORAGE 2(已拨) */
#define PB_F_NAME_TRUNC  1u   /* 名字在读取端被截断过, UI 要补省略号 */
#define PB_F_NAME_LOOKUP 2u   /* 名字来自回查(不是手机给的 FN) */
/* 通讯录首字母组(桶, §4.5 §7.6)。桶号就是排序次序: A..Z, 然后 ㄱ..ㅎ, 最后 '#'。
 * ★2026-09-28 Will: 韩文联系人按初声 ㄱ ㄴ ㄷ … 分 14 组, 紧音并入平音(ㄲ→ㄱ ㄸ→ㄷ ㅃ→ㅂ ㅆ→ㅅ ㅉ→ㅈ)。以前谚文一律归 '#'(桶 26)。 */
#define PB_LET_KO0   26      /* 26..39 = ㄱ ㄴ ㄷ ㄹ ㅁ ㅂ ㅅ ㅇ ㅈ ㅊ ㅋ ㅌ ㅍ ㅎ */
#define PB_LET_KON   14
#define PB_LET_HASH  40      /* '#': 数字 / 符号 / 外文 / 扩展 A / 假名 / emoji / 单独的兼容字母 ㄱ… */
#define PB_LET_N     41

/* §4.7 首字母格的版式(纯函数 pbm_lg_layout 算, 画 / 命中 / 焦点链 / 自检共用)。
 * ★Will 09-28 定: 方案 2(只列有人的组, 有韩文联系人才出现 ㄱ–ㅎ 那一段) + 兜底(见 pbm_lg_layout)。
 * 一页最多 4 行 × 8 列 = 32 格; 超过 32 格才分两页, 两页时 7 列 —— 右边让给翻页列(命中 [700,772), 离第 7 列命中右缘 632 有 68)。 */
#define PB_LG_ROWS    4
#define PB_LG_COLS    8
#define PB_LG_COLS_PG 7
typedef struct { unsigned char L, pg, r, c; } PbLgCell;   /* 桶 / 页 / 行 / 列(只有有人的桶才有格子) */

typedef struct {
  char when[20]; unsigned char utc, dir; unsigned short rsv;
  unsigned mkey;           /* 成员身份 = FNV-1a(dir, norm, when)。不随分组合并/拆分而变 */
  unsigned first_gen;      /* 这个成员第一次出现在哪一版视图(行程让位用, §7.9) */
} PbMem;                   /* 32B */
typedef struct { unsigned mkey, first_gen; } PbMk;   /* 全部成员按 mkey 排序, 下一版继承 first_gen 用 */
typedef struct {
  unsigned key;            /* 分组身份 = FNV-1a(dir, norm, 组内最老一条 when)。只用于重绑焦点/页码/子视图 */
  unsigned char dir, kind, utc, flags;       /* PIM_DIR_*; 0 名字 / 1 号码 / 2 未知; 最新一条是否 UTC; PB_F_* */
  unsigned short count, mem0, nmem, rsv2;    /* (N); 成员在 mem[] / mem_m[] 的起点和个数 */
  char num[PIMR_NUMLEN];   /* ★号码原样拷贝(组内最新一条; 画、拨都用它) */
  char norm[24];           /* 归一化号码(匹配/身份) */
  char name[PIMR_NAME];    /* ★显示名拷贝: FN 或唯一回查结果; 空 = 没有 */
  char when[20];           /* 组内最新一条 */
} PbRec;
typedef struct {
  unsigned key;            /* FNV-1a(name, 全部号码) */
  unsigned char letter, nnum, flags, rsv;    /* 桶: 0..25=A..Z 26..39=ㄱ..ㅎ 40='#'(PB_LET_*); PB_F_NAME_TRUNC */
  unsigned short ntel, rsv2;                 /* ntel = 真实总数(>nnum 时画"只显示前 4 个") */
  char name[PIMR_NAME];
  char num[PIMR_MAXNUM][PIMR_NUMLEN];
} PbCon;                   /* 204B */
typedef struct { unsigned key; short con; unsigned char slot, rsv; } PbNumIx;   /* key = (min(7,len)<<24)|末 min(7,len) 位 */
typedef struct { short first; unsigned char n, rsv; } PbPage;                  /* 通讯录分节分页 */
typedef struct {
  unsigned gen;                        /* 视图版本, 单调递增, 0 = 还没发布过 */
  char src_addr[13];                   /* 来源手机, 12 位大写十六进制; "" = 未知 */
  unsigned char ok_c, ok_l;            /* §5.3 当前来源设备的这个库至少成功读出过一次 */
  unsigned char fin_known;             /* §5.3 / §7.7 fin 的归属是否可信 */
  unsigned fin;                        /* PB_SYNC_*, 已归属到 src_addr */
  unsigned epoch_l;                    /* §7.9 通话库的"连续段"起点: 同一个 src_addr、ok_l=1 一版接一版发布下来的这一段是从哪一版
                                        * 开始的(换来源 / 中间有一版 ok_l=0 ⇒ 新一段, 成员 first_gen 从这里重新起算)。
                                        * 0 = 这一版通话库不可用。行程让位只在同一段里比 first_gen(pbm_build 算, 纯函数) */
  int dbm_c, dbm_l;                    /* 库 SYSTEM 表 LAST_SYNC_TYPE_* 的按位或; -1 = 读不到 */
  int nrec, nrec_m;                    /* 全部 / 只看未接 的分组数 */
  PbRec rec[PBV_MAXREC], rec_m[PBV_MAXREC];
  PbMem mem[PBV_MAXMEM], mem_m[PBV_MAXMEM];
  int nmem, nmem_m;                    /* mem[] / mem_m[] 实际条数(= 分组 nmem 之和) */
  int nmk; PbMk mk[PBV_MAXMEM];        /* 按 mkey 排好(稳定: 同 mkey 保持出现次序) */
  int ncon, ncpage;
  PbCon con[PBV_MAXCON];               /* 已按拼音排好 */
  short letter_first[PB_LET_N];        /* 每个首字母组(桶)的第一条, -1 = 没有 */
  PbPage cpage[PBV_MAXCON];
  int nnumix;
  PbNumIx numix[PBV_MAXNUMIX];         /* 按 key 排好, 回查用 */
  unsigned build_ms;                   /* 构建耗时(日志; pbm_build 不碰时钟, 由调用方填) */
} PbView;                              /* 约 600KB */

/* 双缓冲 + 主线程持有协议(宿主平台侧提供实现) */
const PbView *pbv_acquire(void);       /* ⛔ 只许主线程调(代码闸: 别的线程调 ⇒ ‼️ + 拿到一份 gen=0 的空视图); 可以嵌套 */
void          pbv_release(void);
unsigned      plat_pbv_gen(void);      /* 外壳用它判断要不要重画 */
/* §7.9 行程记录结束时要记的"当时已发布视图的通话库": *gen = 那一版 gen, *epoch = 它的 epoch_l; 通话库不可用(没发布 / ok_l=0) ⇒ 都是 0。
 * 主线程调(内部 acquire/release, 纯内存)。外壳 trip_poll 每拍取一次喂给观察器(PtripCtx.lib_gen / lib_epoch)。 */
void          plat_pbv_calls_mark(unsigned *gen, unsigned *epoch);

/* ───── §3 通讯录分节几何: 分页(工作线程, pbm_build)和绘制/命中(scene_phone.c)共用这一份 ─────
 * ⛔ scene_phone.c 照 §3 搬常量时这几个不要再定义一遍(同值重定义编译器不报, 改一边另一边就静默错位)。 */
#define CL_ROW_H     56
#define CL_HDR_H     24      /* 分节标题行 */
#define CL_GAP_RR    16      /* 行-行 */
#define CL_GAP_HR    4       /* 标题-行 */
#define CL_GAP_RH    12      /* 行-下一个标题 */
#define CL_Y0        124
#define CL_Y1        428     /* 本页内容底线 */
#define CL_PAGE_MAX  8       /* 一页最多几行(版式实际最多 4 行; 这是 ry/hy 数组的上限) */

/* ───── §7.6 纯函数的输入 / 枚举 ───── */
typedef struct { unsigned char b; unsigned short u[12]; } PbSortKey;   /* 桶(0..40, PB_LET_*) + 12 个排序单元 */
typedef struct {
  unsigned gen; const char *src_addr; unsigned char ok_c, ok_l, fin_known; unsigned fin; int dbm_c, dbm_l;
  const PimContact *c; int nc; const PimCall *l; int nl;   /* 工作线程私有的"最后一次成功"暂存; l 必须已按时间倒序 */
} PbBuildIn;
enum { B_CUR, B_OTHER, B_NOCONN, B_UNK };             /* §5.1 来源设备绑定 */
enum { PB_LIB_CALLS, PB_LIB_CONTACTS };

/* §5.4 列表状态 + 文案 ID(场景把 PB_MSG_x 映射到 pcm_i18n.h 的 STR_PB_x, 一一同名; 0 = 不画) */
enum { PB_ST_NORMAL, PB_ST_NOTREAD, PB_ST_OTHER, PB_ST_P1, PB_ST_NOTSYNCED, PB_ST_READFAIL, PB_ST_EMPTY, PB_ST_NOMISSED };
enum {
  PB_MSG_NONE = 0,
  PB_MSG_NOTREAD_CALLS, PB_MSG_NOTREAD_CONTACTS, PB_MSG_NOTREAD_MISSED,
  PB_MSG_ALLOW_HINT,
  PB_MSG_OTHER1, PB_MSG_OTHER2, PB_MSG_OTHER_CALLS,
  PB_MSG_CALLS_NOTSYNCED, PB_MSG_CONTACTS_NOTSYNCED, PB_MSG_MISSED_NOTSYNCED,
  PB_MSG_EMPTY_CALLS, PB_MSG_EMPTY_CONTACTS, PB_MSG_EMPTY_SUB, PB_MSG_EMPTY_MISSED,
  PB_MSG_LASTSYNC,
  PB_MSG_P1_SYNC_CALLS, PB_MSG_P1_SYNC_CONTACTS, PB_MSG_P1_FAIL, PB_MSG_P1_FAIL_SUB,
  PB_MSG_COUNT
};
typedef struct {
  int st;          /* PB_ST_* */
  int panel1;      /* 状态面板第一行(FS_TITLE); 0 = 不画面板, 画列表 */
  int panel2;      /* 第二行(FS_BODY); 0 = 没有 */
  int band;        /* §4.2 头带第 3 项(有行程行、库没画出来的原因); 0 = 这一项不成立 */
  int lastsync;    /* §4.2 头带第 5 项"上次同步的数据"成立 */
} PbState;

/* §7.7 同步归属记账(pim 工作线程私有; 建视图时换算成 fin / fin_known) */
typedef struct { char addr[13]; unsigned mask; unsigned unattr; } PbFinAcc;

/* §7.10 水位线文件状态(pbio 线程发布) */
enum { WM_UNTRIED = 0, WM_UNAVAIL, WM_NOFILE, WM_OK };

/* ───── CallList 摘要环(平台 rx 写, phone_trip.c 在主线程读) ───── */
typedef struct {
  unsigned gen; unsigned char valid, state[CALL_SLOTS], name_trunc[CALL_SLOTS];
  char number[CALL_SLOTS][CALL_STRLEN], name[CALL_SLOTS][CALL_STRLEN];
} PcmCallSum;
#define CALLSUM_N 16          /* 2 的幂(下标按 unsigned 回绕取模) */

/* ═══════════ 电话页的平台接口(Nimo Core 宿主与桌面模拟器分别实现) ═══════════
 * 全部是**主线程可调、不阻塞**的内存读: 有界 seqlock(最多 3 次, 失败用上一次成功的拷贝)或单写单读环。
 * ⛔ 不在 UI 主循环内阻塞等待文件 I/O 或底层服务。 */
typedef struct { char addr[13]; char name[40]; } PbBtDev;   /* GAP 设备表里 connection ≥ 2 的一台 */
#define PB_BTDEV_MAX 8
/* GAP 已连接集合(§5.1)。返回台数; **-1 = 从没收到过设备表**(绑定算 B_UNK)。out 最多写 max 台。 */
int      plat_bt_connected(PbBtDev *out, int max);
unsigned plat_bt_conn_gen(void);          /* 已连接集合(地址)变一次 +1; 外壳据此整页重画, pim 工作线程据此重读库 */
/* PimMgr 在 STATUS_CHANGED params 里自报的 btaddr(§7.7), 12 位大写十六进制; 返回 1 = 有, 0 = 没有(out="") */
int      plat_pim_sess_addr(char out[13]);
/* 水位线(§7.10, pbio 线程发布): 返回 WM_*; WM_OK 时 addr/wm 是文件内容 */
int      plat_pim_seen_get(char addr[13], char wm[20]);
void     plat_pim_seen_set(const char addr[13], const char wm[20]);   /* 只入队, pbio 线程写文件 */
int      plat_pim_postsync_on(void);      /* §7.11 补同步开关(pbio 发布的标志); 默认 0 */
/* CallList 摘要环(§7.9)。sum_read: 取 *cursor 之后的下一条, 没有返回 0; 落后超过环长 ⇒ *lost=1 并跳到最旧那条 */
int      plat_phone_sum_read(unsigned *cursor, PcmCallSum *out, int *lost);
unsigned plat_phone_rx_count(void);       /* 收到的 CallList 形状的包总数(解码器丢弃的也算) */
int      plat_phone_link(void);           /* 手机链路 1/0; **-1 = 不知道**。CAP_PHONE_LINK=0 时恒 -1(§5.2) */
int      plat_phone_calls_fresh(PcmCallList *out);   /* plat_phone_calls + §5.2 过期规则(挂在 CAP_PHONE_LINK 后) */
/* 防"忘了 release"(§7.3): 外壳每拍末尾和每个 shell_inject_* 之后调; depth≠0 ⇒ ‼️ 日志 + 强制放手, 返回 0 */
int      pbv_check_released(const char *where);

#endif
