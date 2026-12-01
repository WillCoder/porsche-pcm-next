/* phone_trip.c — Session trip-call observer and unseen-missed watermark logic.
 *
 * Pure logic: no clock, no I/O; caller passes PtripCtx per tick.
 */
#ifndef PHONE_TRIP_C
#define PHONE_TRIP_C
#include "phone_model.c"

#define TRIP_MAX       8        /* 行程记录最多 8 条, 最新在前 */
#define TRIP_SEEN_MAX  16       /* "已看行程认领表"(让位后被认领的库成员 mkey, 库部分跳过它们) */
#define TRIP_NOANS     PIM_DIR_MISSED   /* 响铃没接 = 行程里的"未接" */
enum { PH_IDLE, PH_RING, PH_BUSY };                        /* §5.2 通话相位 */
enum { TS_IDLE, TS_OUTG, TS_PEND_IN, TS_IN, TS_UNK };     /* 每个槽位的状态机 */

typedef struct {
  unsigned seq;                          /* 单调序号; 行程行的内容键 = 0x80000000 | seq */
  unsigned char dir;                     /* PIM_DIR_OUT / IN / MISSED(=NOANS) / UNKNOWN */
  unsigned char name_trunc, seen, uncertain, yielded, rsv;
  signed char hh, mm;                    /* 通话开始时 pcm_clock 的时分; -1 = 没有 */
  char num[CALL_STRLEN], name[CALL_STRLEN];   /* name = 通话期间 CallList 里见过的非空名字(手机自己的判定) */
  char addr[13];                         /* 这通电话走的是哪台手机(见 ptrip_pick_addr); "" = 不知道 */
  unsigned gen_at_end, end_ms;           /* 结束时的 plat_pbv_gen() / 时刻 */
  unsigned lib_gen, lib_epoch;           /* 结束时已发布视图的通话库(pbm_calls_mark): 那一版 gen / 它的连续段 epoch_l;
                                          * 通话库不可用(没发布过 / ok_l=0) ⇒ 0, 0 = 这条永不让位(§7.9) */
  unsigned claim_mkey;                   /* yielded 时: 认领的库成员 mkey */
} TripRec;

typedef struct {
  /* 槽位 */
  unsigned char st[CALL_SLOTS], unc[CALL_SLOTS], ntr[CALL_SLOTS];
  signed char hh[CALL_SLOTS], mm[CALL_SLOTS];
  char num[CALL_SLOTS][CALL_STRLEN], name[CALL_SLOTS][CALL_STRLEN], addr[CALL_SLOTS][13];
  /* 记录 */
  TripRec rec[TRIP_MAX]; int nrec; unsigned seq, gen;
  /* 相位 */
  int phase, phase_set; unsigned phase_ms;
  /* 收包 / 摘要 */
  int rx_init, rx_any, have_gen; unsigned rx_base, rx_prev, rx_ms, nsum, last_gen, ndrop;
  /* 已看的认领 */
  unsigned seen_mk[TRIP_SEEN_MAX]; int nseen;
} PTrip;

typedef struct {
  unsigned now_ms;       /* plat_now_ms() */
  unsigned pbv_gen;      /* plat_pbv_gen(): 结束时记进 gen_at_end */
  unsigned lib_gen, lib_epoch;   /* plat_pbv_calls_mark(): 此刻已发布视图的通话库 gen / 连续段(不可用 = 0, 0), 结束时记进记录 */
  int hh, mm;            /* pcm_clock; hh < 0 = 没有 */
  const char *addr;      /* 这一拍开始的通话记哪台手机(ptrip_pick_addr 的结果); 0/"" = 不知道 */
} PtripCtx;

static void ptrip_init(PTrip *t){
  unsigned char *p = (unsigned char *)t; unsigned i;
  for(i = 0; i < sizeof *t; i++) p[i] = 0;
  t->phase = PH_IDLE;
}
/* 相位(§5.2): 读不到 = IDLE; 有槽在 RINGING = RING; 其他非 IDLE = BUSY。场景的 ph_now 也用这一个定义 */
static int ptrip_phase_of(int valid, const unsigned char *state){
  int i, busy = 0;
  if(!valid) return PH_IDLE;
  for(i = 0; i < CALL_SLOTS; i++){ if(state[i] == CALL_RINGING) return PH_RING; if(state[i] != CALL_IDLE) busy = 1; }
  return busy ? PH_BUSY : PH_IDLE;
}
static int ptrip_phase(const PTrip *t){ return t->phase; }
static unsigned ptrip_phase_ms(const PTrip *t){ return t->phase_ms; }
/* 距离相位上一次变化多少毫秒; 开机以来没变过 ⇒ 很大(时间闸不拦) */
static unsigned ptrip_phase_age(const PTrip *t, unsigned now){ return t->phase_set ? now - t->phase_ms : 0xFFFFFFFFu; }
/* shell_call_quiet_ms(): 距离 CallList **最后一次收到包**(按收包计数, 解码器丢弃的也算) */
static unsigned ptrip_quiet_ms(const PTrip *t, unsigned now){ return t->rx_any ? now - t->rx_ms : 0xFFFFFFFFu; }
static unsigned ptrip_gen(const PTrip *t){ return t->gen; }

/* 记录的 addr(§7.9): GAP 已连接集合正好一台 ⇒ 它(直接反映"这通电话走的是哪台手机"); 否则 PimMgr 会话地址; 否则 "" */
static void ptrip_pick_addr(const char (*conn)[13], int nconn, const char *sess, char out[13]){
  if(nconn == 1) pbm_addr12(conn[0], out); else pbm_addr12(sess, out);
}
static void ptrip_copy(char *d, int cap, const char *s){ pbm_cpy(d, cap, s ? s : ""); }

static void ptrip_mark_uncertain(PTrip *t){ int i; for(i = 0; i < CALL_SLOTS; i++) if(t->st[i] != TS_IDLE) t->unc[i] = 1; }

/* 一个槽位结束 ⇒ 生成一条记录(最新在前, 满了挤掉最旧) */
static void ptrip_end(PTrip *t, int i, const PtripCtx *c){
  TripRec *r; int k, dir;
  switch(t->st[i]){
  case TS_OUTG: dir = PIM_DIR_OUT; break;
  case TS_IN: dir = PIM_DIR_IN; break;
  case TS_PEND_IN: dir = TRIP_NOANS; break;
  default: dir = PIM_DIR_UNKNOWN; break;
  }
  if(t->unc[i]) dir = PIM_DIR_UNKNOWN;
  if(t->nrec < TRIP_MAX) t->nrec++;
  for(k = t->nrec - 1; k > 0; k--) t->rec[k] = t->rec[k - 1];
  r = &t->rec[0];
  r->seq = ++t->seq; r->dir = (unsigned char)dir; r->name_trunc = t->ntr[i]; r->seen = 0; r->uncertain = t->unc[i];
  r->yielded = 0; r->rsv = 0; r->hh = t->hh[i]; r->mm = t->mm[i];
  ptrip_copy(r->num, CALL_STRLEN, t->num[i]); ptrip_copy(r->name, CALL_STRLEN, t->name[i]); ptrip_copy(r->addr, 13, t->addr[i]);
  r->gen_at_end = c->pbv_gen; r->end_ms = c->now_ms; r->claim_mkey = 0;
  r->lib_gen = c->lib_gen; r->lib_epoch = c->lib_gen ? c->lib_epoch : 0;
  t->gen++;
  t->st[i] = TS_IDLE; t->unc[i] = 0; t->ntr[i] = 0; t->num[i][0] = 0; t->name[i][0] = 0; t->addr[i][0] = 0;
}
static int ptrip_is_out(int s){ return s == CALL_DIALLING || s == CALL_ALERTING; }
static int ptrip_is_ring(int s){ return s == CALL_RINGING || s == CALL_WAITING; }
/* 一个槽位吃一版状态(§7.9 状态机) */
static void ptrip_slot(PTrip *t, int i, int ns, const char *num, const char *name, int ntr, const PtripCtx *c){
  if(ns == CALL_IDLE){ if(t->st[i] != TS_IDLE) ptrip_end(t, i, c); return; }
  /* 非 IDLE 期间号码从一个非空值变成另一个非空值 ⇒ 旧的那通按当前状态先结束, 再按新状态开始一通新的 */
  if(t->st[i] != TS_IDLE && num[0] && t->num[i][0] && pbm_scmp(num, t->num[i])) ptrip_end(t, i, c);
  if(t->st[i] == TS_IDLE){
    t->st[i] = (unsigned char)(ptrip_is_out(ns) ? TS_OUTG : (ptrip_is_ring(ns) ? TS_PEND_IN : TS_UNK));   /* 直接见到 ACTIVE/HOLD ⇒ UNK */
    t->unc[i] = 0;
    ptrip_copy(t->num[i], CALL_STRLEN, num); ptrip_copy(t->name[i], CALL_STRLEN, name); t->ntr[i] = (unsigned char)(name[0] ? ntr : 0);
    ptrip_copy(t->addr[i], 13, c->addr);
    t->hh[i] = (signed char)(c->hh >= 0 ? c->hh : -1); t->mm[i] = (signed char)(c->hh >= 0 ? c->mm : -1);
    return;
  }
  if(t->st[i] == TS_PEND_IN && !ptrip_is_ring(ns) && !ptrip_is_out(ns)) t->st[i] = TS_IN;   /* 响铃 → ACTIVE/HOLD = 接了 */
  if(!t->num[i][0] && num[0]) ptrip_copy(t->num[i], CALL_STRLEN, num);
  if(name[0]){ ptrip_copy(t->name[i], CALL_STRLEN, name); t->ntr[i] = (unsigned char)ntr; }
}
/* 取一条摘要(外壳每拍把环取完)。lost = plat_phone_sum_read 报"落后超过 16 条, 跳过了一些" */
static void ptrip_feed(PTrip *t, const PcmCallSum *s, int lost, const PtripCtx *c){
  int i, ph;
  t->nsum++;
  if(lost || (t->have_gen && s->gen != t->last_gen + 1u)) ptrip_mark_uncertain(t);    /* 中间漏了版本 ⇒ 正在进行的都不确定 */
  t->last_gen = s->gen; t->have_gen = 1;
  ph = ptrip_phase_of(s->valid, s->state);
  if(ph != t->phase){ t->phase = ph; t->phase_ms = c->now_ms; t->phase_set = 1; }
  if(!s->valid){ ptrip_mark_uncertain(t); return; }           /* CallList 读不到的期间不生成任何记录 */
  for(i = 0; i < CALL_SLOTS; i++) ptrip_slot(t, i, s->state[i], s->number[i], s->name[i], s->name_trunc[i], c);
}
/* 每拍一次, 在 feed 完这一拍的摘要**之后**。rx_now = 这一拍**开头**(取环之前)读到的收包计数 */
static void ptrip_tick(PTrip *t, unsigned rx_now, unsigned now){
  if(!t->rx_init){ t->rx_init = 1; t->rx_base = rx_now; t->rx_prev = rx_now; t->nsum = 0; return; }
  if(t->rx_prev - t->rx_base > t->nsum){                       /* 上一拍开头已计数的包没全变成摘要 ⇒ 解码器丢过包 */
    ptrip_mark_uncertain(t);
    t->ndrop += (t->rx_prev - t->rx_base) - t->nsum;
    t->rx_base = t->rx_prev - t->nsum;                         /* 重新对齐, 同一次丢包只报一次 */
  }
  if(rx_now != t->rx_prev){ t->rx_ms = now; t->rx_any = 1; }
  t->rx_prev = rx_now;
}

/* ═════════════ 让位(§7.9): 按成员一一认领 ═════════════ */
/* 方向兼容: OUT↔OUT; IN↔IN; NOANS↔MISSED 或 IN; UNK 和任何方向都兼容(行程侧或库侧是 UNK 都算) */
static int ptrip_dir_compat(int trip_dir, int lib_dir){
  if(trip_dir == PIM_DIR_UNKNOWN || lib_dir == PIM_DIR_UNKNOWN) return 1;
  if(trip_dir == PIM_DIR_OUT) return lib_dir == PIM_DIR_OUT;
  if(trip_dir == PIM_DIR_IN) return lib_dir == PIM_DIR_IN;
  return lib_dir == PIM_DIR_MISSED || lib_dir == PIM_DIR_IN;
}
static void ptrip_seen_add(PTrip *t, unsigned mkey){
  int i; for(i = 0; i < t->nseen; i++) if(t->seen_mk[i] == mkey) return;
  if(t->nseen == TRIP_SEEN_MAX){ for(i = 1; i < TRIP_SEEN_MAX; i++) t->seen_mk[i - 1] = t->seen_mk[i]; t->nseen--; }
  t->seen_mk[t->nseen++] = mkey;
}
static int ptrip_seen_has(const PTrip *t, unsigned mkey){ int i; for(i = 0; i < t->nseen; i++) if(t->seen_mk[i] == mkey) return 1; return 0; }
/* 这条记录能不能拿 v 的成员 first_gen 来判"是不是这通之后才同步进来的"(§7.9)。能 ⇒ 返回比较基准(记录结束时那一版 gen); 不能 ⇒ 0。
 *   · 结束时通话库不可用(没发布过 / ok_l=0): 不能 —— 那时库里有什么根本不知道, 之后同一台手机的第一版里所有成员
 *     first_gen 都是新 gen, 会把库里上周那通同号码的旧记录当成"新同步来的"认领掉, 这通电话就从列表里消失了。
 *   · 结束之后通话库换过来源 / 断过(epoch_l 不同): 不能 —— 新段的成员 first_gen 从新段起算, 同样不可比(含 A→B→A)。
 *   · 这通电话走的手机(addr)和库的来源都知道、而且不是同一台: 不能 —— 那个库里不会有这通。
 *   不能就两条都显示(行程行"本次" + 库里那条), 都是真话。
 * 证伪: -DPTRIP_TEST_OLD_YIELD 退回旧规则(只看 gen_at_end ≠ 0), phone_trip_test 的"前一版不可比"几例必须失败。 */
static unsigned ptrip_yield_base(const TripRec *r, const PbView *v){
#ifdef PTRIP_TEST_OLD_YIELD
  (void)v; return r->gen_at_end;
#else
  if(!r->lib_gen || !r->lib_epoch || r->lib_epoch != v->epoch_l) return 0;
  if(r->addr[0] && v->src_addr[0] && pbm_scmp(r->addr, v->src_addr)) return 0;
  return r->lib_gen;
#endif
}
/* 重算让位。lib_visible = 这份视图的通话库此刻画得出来(gen && ok_l && 绑定 ≠ B_OTHER); 否则谁都不让位。
 * 可让位的记录(ptrip_yield_base ≠ 0)从旧到新, 每条去"全部"分组里找一个还没被认领的成员 m:
 *   m 所在分组 norm == 记录的归一化号码; 方向兼容; m.first_gen > 基准(这通电话结束**之后**才第一次出现, 而且是同一段里比的)。
 * 分组键取组内最老一条 ⇒ 新电话并进已有组时分组键不变, 所以必须按成员判(r2 按分组判会永远不让位)。 */
static void ptrip_yield(PTrip *t, const PbView *v, int lib_visible){
  unsigned char claimed[PBV_MAXMEM]; int i, g, m;
  for(i = 0; i < t->nrec; i++){ t->rec[i].yielded = 0; t->rec[i].claim_mkey = 0; }
  if(!lib_visible || !v) return;
  for(m = 0; m < v->nmem && m < PBV_MAXMEM; m++) claimed[m] = 0;
  for(i = t->nrec - 1; i >= 0; i--){
    TripRec *r = &t->rec[i]; char a[24]; int done = 0; unsigned base = ptrip_yield_base(r, v);
    if(!base) continue;                                         /* first_gen 不可比: 永不让位(两条都是真话) */
    pbm_norm(r->num, a, (int)sizeof a);
    if(!a[0]) continue;
    for(g = 0; g < v->nrec && !done; g++){
      const PbRec *gr = &v->rec[g];
      if(pbm_scmp(gr->norm, a)) continue;
      for(m = gr->mem0; m < gr->mem0 + gr->nmem && m < v->nmem; m++){
        const PbMem *mm = &v->mem[m];
        if(claimed[m] || mm->first_gen <= base || !ptrip_dir_compat(r->dir, mm->dir)) continue;
        claimed[m] = 1; r->yielded = 1; r->claim_mkey = mm->mkey; done = 1;
        if(r->seen) ptrip_seen_add(t, mm->mkey);                /* 让位之前就被看过: 它认领的成员不再计未看 */
        break;
      }
    }
  }
}
/* 行程记录的 addr 属于当前手机吗: addr 为空 / GAP 表未知 / 在已连接集合里 */
static int ptrip_addr_ok(const char *addr, const char (*conn)[13], int nconn){
  int i;
  if(!addr[0] || nconn < 0) return 1;
  for(i = 0; i < nconn; i++) if(!pbm_scmp(conn[i], addr)) return 1;
  return 0;
}
/* 这条记录要不要显示成行程行(§5.1: B_OTHER 时只显示属于当前手机的) */
static int ptrip_shown(const TripRec *r, int bind, const char (*conn)[13], int nconn){
  return !r->yielded && (bind != B_OTHER || ptrip_addr_ok(r->addr, conn, nconn));
}

/* ═════════════ 未看数(§7.10; 场景 enter() 里算一次, 这次访问期间不变; 绑定翻成 B_OTHER 时重算一次) ═════════════ */
/* 行程部分: NOANS、没看过、而且**这一屏会显示它**(ptrip_shown: 没让位; B_OTHER 时只算属于当前手机的)。
 * 和显示用同一个判定: 显示了未接就一定有角标(B_NOCONN 时已连接集合为空, 旧写法按"addr 在集合里"算会漏报 —— 评审 minor)。 */
static int ptrip_unseen_trip(const PTrip *t, int bind, const char (*conn)[13], int nconn){
  int i, n = 0;
  for(i = 0; i < t->nrec; i++){
    const TripRec *r = &t->rec[i];
    if(r->dir == TRIP_NOANS && !r->seen && ptrip_shown(r, bind, conn, nconn)) n++;
  }
  return n;
}
/* 库部分(按成员, 不是分组): "全部"视图成员里 dir==MISSED、when 非空、when > wm、mkey 不在已看认领表里的条数。wm = 0 ⇒ 不算 */
static int ptrip_unseen_lib(const PTrip *t, const PbView *v, const char *wm){
  int m, n = 0;
  if(!wm || !v) return 0;
  for(m = 0; m < v->nmem; m++){
    const PbMem *mm = &v->mem[m];
    if(mm->dir == PIM_DIR_MISSED && mm->when[0] && pbm_scmp(mm->when, wm) > 0 && !ptrip_seen_has(t, mm->mkey)) n++;
  }
  return n;
}
/* 视图里最新一条有时间的未接的 when; 没有 ⇒ "" */
static const char *ptrip_newest_missed(const PbView *v){
  int m;
  for(m = 0; m < v->nmem; m++) if(v->mem[m].dir == PIM_DIR_MISSED && v->mem[m].when[0]) return v->mem[m].when;
  return "";
}

/* 会话内的水位线状态(场景静态): seen = 这次开机 leave() 推进过的值(用户真的看过); first = HDD 不可用 / 文件没法写时的
 * 会话首次运行值(**只在内存里, 不写文件, 不参与和文件取 max**); addr = 这两个值属于哪台手机(换手机就清) */
typedef struct { char addr[13], seen[20], first[20]; } PbWm;
#define PB_WM_ZERO "0000-00-00 00:00:00"      /* 首次运行时一条未接都没有: 记这个, 之后来的未接照常计数 */
static void ptrip_wm_max(char out[20], const char *a, const char *b){ pbm_cpy(out, 20, pbm_scmp(a, b) >= 0 ? a : b); }
static void ptrip_wm_own(PbWm *w, const PbView *v){
  if(pbm_scmp(w->addr, v->src_addr)){ pbm_cpy(w->addr, 13, v->src_addr); w->seen[0] = 0; w->first[0] = 0; }
}
/* Library watermark calculation. Returns 1 when library unseen count applies.
 * Non-empty write[] requests host persistence update. */
static int ptrip_wm_pick(PbWm *w, int state, const char *faddr, const char *fwm, const PbView *v, int bind, char out[20], char write[20]){
  const char *newest;
  out[0] = 0; write[0] = 0;
  if(bind == B_OTHER || state == WM_UNTRIED || !v || !v->gen || !v->ok_l) return 0;
  ptrip_wm_own(w, v);
  newest = ptrip_newest_missed(v);
  if(!newest[0]) newest = PB_WM_ZERO;
  if(state == WM_OK && v->src_addr[0] && !pbm_scmp(faddr ? faddr : "", v->src_addr) && fwm && pbm_when_ok(fwm)){
    w->first[0] = 0;
    ptrip_wm_max(out, fwm, w->seen); return 1;
  }
  if((state == WM_NOFILE || state == WM_OK) && v->src_addr[0]){
    w->first[0] = 0;
    ptrip_wm_max(out, newest, w->seen); pbm_cpy(write, 20, out); return 1;
  }
  if(!w->first[0]) pbm_cpy(w->first, 20, newest);
  ptrip_wm_max(out, w->first, w->seen); return 1;
}
/* leave(): 只有这次访问里最近通话列表**真的画出来过**才调。推进 seen 到库里最新一条未接; WM_OK / WM_NOFILE 时 write 非空(入队写文件)。
 * 断电不会调 leave() ⇒ 这次看过的不会被记成已看, 下次开机角标照样报(宁可多报, 不漏报) */
static void ptrip_wm_leave(PbWm *w, int state, const PbView *v, int bind, char write[20]){
  const char *newest;
  write[0] = 0;
  if(bind == B_OTHER || !v || !v->gen || !v->ok_l) return;
  ptrip_wm_own(w, v);
  newest = ptrip_newest_missed(v);
  if(newest[0] && pbm_scmp(newest, w->seen) > 0) pbm_cpy(w->seen, 20, newest);
  if((state == WM_OK || state == WM_NOFILE) && v->src_addr[0] && w->seen[0]) pbm_cpy(write, 20, w->seen);
}
/* leave() 同时: 这次**真的可能被看到**的行程 NOANS 标成已看(没让位的: ptrip_shown; 已让位的: 它认领的库成员在列表里),
 * 已经让位的再把认领的成员 mkey 记进已看认领表。B_OTHER 下被隐藏的上一部手机的行程未接**不标** —— 换回那台手机时它们
 * 从没被看过, 角标照样要报(评审 minor)。bind / conn / nconn = leave() 那一拍场景算的绑定和已连接集合。 */
static void ptrip_mark_seen(PTrip *t, int bind, const char (*conn)[13], int nconn){
  int i, ch = 0;
  for(i = 0; i < t->nrec; i++){
    TripRec *r = &t->rec[i];
    if(r->dir != TRIP_NOANS) continue;
    if(!r->yielded && !ptrip_shown(r, bind, conn, nconn)) continue;
    if(!r->seen){ r->seen = 1; ch = 1; }
    if(r->yielded) ptrip_seen_add(t, r->claim_mkey);
  }
  if(ch) t->gen++;
}

#endif /* PHONE_TRIP_C */
