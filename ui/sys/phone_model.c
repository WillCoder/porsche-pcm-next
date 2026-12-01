/* phone_model.c — Pure phonebook/call-history sorting, grouping, and view builder.
 *
 * Platform-independent C89 implementation: no dynamic allocation, no clock, no I/O.
 * Host worker calls pbm_build(); UI main thread calls read-only query helpers.
 */
#ifndef PHONE_MODEL_C
#define PHONE_MODEL_C
#include "phone_vm.h"
#include "pinyin_gb.h"

/* ═════════════ 小工具 ═════════════ */
static int pbm_slen(const char *s){ int n = 0; while(s[n]) n++; return n; }
static int pbm_scmp(const char *a, const char *b){ while(*a && *a == *b){ a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
/* 追加 s 到 d(容量 cap), 截断退到 UTF-8 字符边界(同 pimr_cat)。返回 1 = 截断了 */
static int pbm_cat(char *d, int cap, const char *s){
  int n = pbm_slen(d);
  while(*s && n < cap - 1) d[n++] = *s++;
  d[n] = 0;
  if(*s){
    if(((unsigned char)*s & 0xC0) == 0x80){             /* 切在一个多字节字符中间: 整字退掉 */
      while(n > 0 && ((unsigned char)d[n - 1] & 0xC0) == 0x80) n--;
      if(n > 0) n--;
    }
    d[n] = 0; return 1;
  }
  return 0;
}
static int pbm_cpy(char *d, int cap, const char *s){ d[0] = 0; return pbm_cat(d, cap, s); }
#define PBM_FNV0 2166136261u
static unsigned pbm_fnv(unsigned h, const char *s){ while(*s){ h ^= (unsigned char)*s++; h *= 16777619u; } return h; }
static unsigned pbm_fnv_sep(unsigned h){ h ^= 0x1Fu; return h * 16777619u; }     /* 字段分隔: "ab"+"c" ≠ "a"+"bc" */

/* 手写 UTF-8 解码: 返回消耗字节数(≥1), *cp = 码点; 坏序列 ⇒ U+FFFD 吃 1 字节(不越过 NUL) */
static int pbm_u8dec(const char *s, int *cp){
  const unsigned char *p = (const unsigned char *)s;
  if(p[0] < 0x80){ *cp = p[0]; return 1; }
  if((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80){ *cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); return 2; }
  if((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80){
    *cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); return 3; }
  if((p[0] & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 && (p[3] & 0xC0) == 0x80){
    *cp = ((p[0] & 7) << 18) | ((p[1] & 0x3F) << 12) | ((p[2] & 0x3F) << 6) | (p[3] & 0x3F); return 4; }
  *cp = 0xFFFD; return 1;
}
/* s[0..end) 的最后一个码点(end 在字符边界上); 空 ⇒ 0。给截断处选省略号用(pbm_ell) */
static int pbm_u8_last_cp(const char *s, int end){
  int i = 0, cp = 0, c;
  while(i < end && s[i]){ i += pbm_u8dec(s + i, &c); if(i <= end) cp = c; }
  return cp;
}
/* §2.3 省略号: 截断处前一个字 < 0x80 ⇒ 三个 ASCII 句点(拉丁省略号在基线上); 否则 U+2026(CJK 居中字形)。和界面语言无关 */
static const char *pbm_ell(int last_cp){ return last_cp < 0x80 ? "..." : "\xe2\x80\xa6"; }

/* 手写格式化(不用 snprintf) */
static int pbm_fmt_u(char *out, unsigned v){
  char t[12]; int n = 0, i;
  do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while(v);
  for(i = 0; i < n; i++) out[i] = t[n - 1 - i];
  out[n] = 0; return n;
}
static void pbm_fmt_hm(char *out, int hh, int mm){               /* "HH:MM" */
  if(hh < 0) hh = 0;
  if(hh > 99) hh = 99;
  if(mm < 0) mm = 0;
  if(mm > 99) mm = 99;
  out[0] = (char)('0' + hh / 10); out[1] = (char)('0' + hh % 10); out[2] = ':';
  out[3] = (char)('0' + mm / 10); out[4] = (char)('0' + mm % 10); out[5] = 0;
}
static void pbm_fmt_cnt(char *out, int cap, unsigned n){          /* "(N)" */
  char b[16]; b[0] = '('; pbm_fmt_u(b + 1, n); pbm_cat(b, (int)sizeof b, ")"); pbm_cpy(out, cap, b);
}
static void pbm_fmt_pn(char *out, int cap, int page, int npage){  /* "p/N", page 从 0 起, 显示从 1 起 */
  char b[24]; int k = pbm_fmt_u(b, (unsigned)(page + 1)); b[k++] = '/'; pbm_fmt_u(b + k, (unsigned)npage); pbm_cpy(out, cap, b);
}
static void pbm_fmt_badge(char *out, unsigned n){                 /* 未看角标: >99 ⇒ "99+" */
  if(n > 99u){ out[0] = '9'; out[1] = '9'; out[2] = '+'; out[3] = 0; } else pbm_fmt_u(out, n);
}

/* ═════════════ 拼音 / 排序键 ═════════════ */
/* Unicode → GB2312 一级字码(0 = 不是一级字)。二分 PY_U[3755] */
static int pbm_py_gb(int cp){
  int lo = 0, hi = PY_N - 1;
  if(cp < 0x4E00 || cp > 0x9FA5) return 0;
  while(lo <= hi){ int m = (lo + hi) >> 1; if(PY_U[m] == cp) return PY_G[m]; if(PY_U[m] < cp) lo = m + 1; else hi = m - 1; }
  return 0;
}
/* Unicode → 拼音排序键(0 = 不是有拼音的汉字)。一级字 = 自己的 GB 码; 其余 U+4E00..U+9FFF 里有拼音的字(繁体 / 二级字 /
 * GB2312 以外, 约 1.7 万)二分 PX_U[] 取 PX_K[] = 一个一级字的 GB 码: 繁体 = 对应简体的 GB 码(陳 ≡ 陈), 其余 = 同音节一级字块
 * 的第一个字(规格 §7.6)。键一律落在一级字的 GB 码区间里 ⇒ 首字母照样按 PY_BOUND 查, 排序照样比 u16。
 * 两个证伪开关只给回归门的证伪构建用(tests/run.sh): PBM_TEST_NO_EXTRA = 不查 PX 表(退回 2026-09-26 之前"只认一级字");
 *   PBM_TEST_SLOPPY_BSEARCH = 查不到时拿相邻项的键(典型二分查找错误, 表内码位段里没拼音的字会被错归) */
static int pbm_py_key(int cp){
  int gb = pbm_py_gb(cp), lo = 0, hi = PX_N - 1;
  if(gb) return gb;
#ifdef PBM_TEST_NO_EXTRA
  lo = hi + 1;
#endif
  if(cp < PX_U[0] || cp > PX_U[PX_N - 1]) return 0;
  while(lo <= hi){ int m = (lo + hi) >> 1; if(PX_U[m] == cp) return PX_K[m]; if(PX_U[m] < cp) lo = m + 1; else hi = m - 1; }
#ifdef PBM_TEST_SLOPPY_BSEARCH
  if(hi >= 0) return PX_K[hi];
#endif
  return 0;
}
static int pbm_py_letter_gb(int gb){ int i, L = -1; for(i = 0; i < PY_NB; i++) if(gb >= PY_BOUND[i]) L = PY_LET[i] - 'A'; return L; }
/* 谚文音节 U+AC00..U+D7A3 → 初声组 0..13(ㄱ ㄴ ㄷ ㄹ ㅁ ㅂ ㅅ ㅇ ㅈ ㅊ ㅋ ㅌ ㅍ ㅎ); 不是谚文音节 -1。
 * ★2026-09-28 Will: 韩文联系人按 ㄱ ㄴ ㄷ … 分组。初声序号 = (cp - 0xAC00) / 588(588 = 中声 21 × 终声 28, 终声含"没有"那一格),
 * 0..18 依次是 ㄱ ㄲ ㄴ ㄷ ㄸ ㄹ ㅁ ㅂ ㅃ ㅅ ㅆ ㅇ ㅈ ㅉ ㅊ ㅋ ㅌ ㅍ ㅎ。**紧音并入对应的平音**(ㄲ→ㄱ ㄸ→ㄷ ㅃ→ㅂ ㅆ→ㅅ ㅉ→ㅈ):
 * 韩国手机通讯录(三星 / iOS 韩文界面)的索引都只有这 14 个平音, 紧音名字排在同组平音名字后面 —— 音节码位本来就是这个次序,
 * 组内照旧比 pbm_other_unit 的保序键(가 < 깋 < 까)。
 * 只认音节: 单独的兼容字母(ㅋㅋ、ㄱ U+3131…)和组合字母 U+1100.. 仍归 '#'(规格 §7.6 已知局限)。
 * 证伪开关只给回归门用(tests/run.sh, 每个都要让点名的用例失败):
 *   PBM_TEST_NO_HANGUL_GROUP = 谚文一律归 '#'(= v2.100 的行为); PBM_TEST_NO_TENSE_MERGE = 紧音不并组(只认 14 个平音, 紧音掉进 '#');
 *   PBM_TEST_SLOPPY_CHOSEONG = 每个初声按 576 个音节算(把终声当成 27 格, 忘了"没有终声"那一格) —— 典型的边界错 */
static int pbm_hangul_group(int cp){
  static const signed char G[19] = { 0, 0, 1, 2, 2, 3, 4, 5, 5, 6, 6, 7, 8, 8, 9, 10, 11, 12, 13 };
  int i;
  if(cp < 0xAC00 || cp > 0xD7A3) return -1;
#ifdef PBM_TEST_NO_HANGUL_GROUP
  return -1;
#endif
#ifdef PBM_TEST_SLOPPY_CHOSEONG
  i = (cp - 0xAC00) / 576;
  if(i > 18) i = 18;
#else
  i = (cp - 0xAC00) / 588;
#endif
#ifdef PBM_TEST_NO_TENSE_MERGE
  if(i == 1 || i == 4 || i == 8 || i == 10 || i == 13) return -1;
#endif
  return G[i];
}
/* 首字母桶(PB_LET_*): 0..25 = A..Z, 26..39 = ㄱ..ㅎ, 40 = '#'。桶号就是分组的先后。跳过开头空格; 拉丁字母按字母,
 * 有拼音的汉字(一级字 / 繁体 / 二级字…)按拼音, 谚文音节按初声(紧音并平音, pbm_hangul_group),
 * 其余(数字/符号/外文/扩展 A/假名/单独的韩文字母/emoji)归 '#' */
static int pbm_letter(const char *name){
  int cp;
  while(*name == ' ') name++;
  if(!*name) return PB_LET_HASH;
  pbm_u8dec(name, &cp);
  if(cp >= 'a' && cp <= 'z') return cp - 'a';
  if(cp >= 'A' && cp <= 'Z') return cp - 'A';
  { int gb = pbm_py_key(cp); if(gb){ int L = pbm_py_letter_gb(gb); if(L >= 0) return L; } }
  { int g = pbm_hangul_group(cp); if(g >= 0) return PB_LET_KO0 + g; }
  return PB_LET_HASH;
}
/* 桶 → 组标题 / 字母格 / 跳转卡上画的字(UTF-8, 以 NUL 结尾, out 至少 4 字节): "A".."Z" / 兼容字母 ㄱ..ㅎ(U+3131..U+314E) / "#"。
 * 兼容字母在主字体(NotoSansSC)里就有, 不靠韩文副字体(bake_v3.sh: 副字体只补主字体没有的字)。越界 ⇒ "#" */
static void pbm_let_label(int L, char *out){
  static const unsigned char J[PB_LET_KON] = { 0x31, 0x34, 0x37, 0x39, 0x41, 0x42, 0x45, 0x47, 0x48, 0x4A, 0x4B, 0x4C, 0x4D, 0x4E };
  if(L >= 0 && L < 26){ out[0] = (char)('A' + L); out[1] = 0; return; }
  if(L >= PB_LET_KO0 && L < PB_LET_KO0 + PB_LET_KON){
    int cp = 0x3100 + J[L - PB_LET_KO0];
    out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[2] = (char)(0x80 | (cp & 0x3F)); out[3] = 0; return;
  }
  out[0] = '#'; out[1] = 0;
}
/* §4.7 首字母格版式(纯函数; 画 / 命中 / 焦点链 / 自检 / pb_sig 共用)。letter_first = 视图的 letter_first[PB_LET_N]。
 * ★Will 09-28 定: 方案 2 —— 只列有人的桶(没有韩文联系人时和 r3 逐格相同), 加兜底。格子的次序 = 桶的次序(A..Z, ㄱ..ㅎ, #),
 * 分两段: 段 1 = 拉丁 A..Z; 段 2 = 谚文 ㄱ..ㅎ + '#'。一页 4 行 × 8 列 = 32 格(格子尺寸不变: 命中 80×72、死区 8、下缘 ≤ 440)。
 *   ① 没有谚文格: 一段连续排, 一页 8 列 —— r3 原样('#' 接在拉丁后面)。最多 27 格, 一定一页。
 *   ② 有谚文格, 段 2 另起一行放得下(拉丁行数 + 段 2 行数 ≤ 4): 一页 8 列, 谚文段从新的一行开头。
 *   ③ 兜底(Will 09-28): 另起一行放不下、但总格数 ≤ 32 ⇒ 段 2 **接着拉丁排**(不另起行), 一页 8 列放完。
 *      代价: 谚文段不从新行开头(ㄱ 可能落在一行的中间)。换来少翻一页。
 *   ④ 总格数 > 32(只可能有谚文格时出现): 分两页 7 列, 第 1 页 = 段 1, 第 2 页 = 段 2; 每页最多 26 / 15 格, 7 × 4 = 28 放得下。
 *   (另起一行放得下时总格数一定 ≤ 32: 每段的格数 ≤ 行数 × 8。所以"分不分页"只看总格数。)
 * 返回格数(≤ PB_LET_N); *npg = 页数(1 或 2), *cols = 列数(8 或 7)。
 * 证伪开关只给回归门用(tests/run.sh): PBM_TEST_LG_NO_ROWBREAK = 段 2 从不另起一行(⇒ 字母格②④ 红);
 *   PBM_TEST_LG_NO_FALLBACK = 去掉兜底, 另起一行放不下就分两页(⇒ 字母格③④⑤ 红: 拉丁 20 + 谚文 9 + # 变成两页)。 */
static int pbm_lg_layout(const short *letter_first, PbLgCell *cell, int *npg, int *cols){
  int n = 0, n1 = 0, n2 = 0, nko = 0, L, i, r1, rowbreak, split;
  for(L = 0; L < PB_LET_N; L++){
    if(letter_first[L] < 0) continue;
    cell[n].L = (unsigned char)L; n++;
    if(L < 26) n1++; else { n2++; if(L < PB_LET_HASH) nko++; }
  }
  r1 = (n1 + PB_LG_COLS - 1) / PB_LG_COLS;
  rowbreak = nko && r1 + (n2 + PB_LG_COLS - 1) / PB_LG_COLS <= PB_LG_ROWS;
#ifdef PBM_TEST_LG_NO_ROWBREAK
  rowbreak = 0;
#endif
#ifdef PBM_TEST_LG_NO_FALLBACK
  split = nko && !rowbreak;
#else
  split = n > PB_LG_ROWS * PB_LG_COLS;
#endif
  *npg = split ? 2 : 1; *cols = split ? PB_LG_COLS_PG : PB_LG_COLS;
  for(i = 0; i < n; i++){
    int seg2 = i >= n1, k = i;                                     /* k = 在本页的第几格(行优先) */
    if(split) k = seg2 ? i - n1 : i;
    else if(rowbreak && seg2) k = r1 * PB_LG_COLS + (i - n1);
    cell[i].pg = (unsigned char)(split && seg2);
    cell[i].r = (unsigned char)(k / *cols); cell[i].c = (unsigned char)(k % *cols);
  }
  return n;
}
/* 没拼音的非 ASCII 字(cp ≥ 0x80 且 pbm_py_key = 0)的排序单元(2026-09-26 审查: 韩文名在 '#' 组里是乱序的):
 *   · 谚文音节 U+AC00..U+D7A3 = 0x1000 + (cp - 0xAC00) ∈ 0x1000..0x3BA3: 保序、不折叠。谚文音节的码位就是 가나다 字母序
 *     (初声 × 中声 × 终声 依次排), 所以 김 < 박 < 이 < 최 < 한。11172 个音节放不进拼音键(≤0xD7F9)以上的空间
 *     (0xD7FA..0xFFFF 只有 10246 个), 只好放在 ASCII(≤0x017A)和拼音键(≥0xB0A1)之间 ⇒ 名字**中间**的谚文排在汉字前面。
 *     ★2026-09-28 起韩文名按初声分组(pbm_hangul_group), 组间次序由桶决定; 这个键管组内次序(含紧音并组后 ㄱ 名排在 ㄲ 名前,
 *     以及跨 U+C000 的 ㅂ/ㅃ 组: 旧键在那里绕回, 삐 会排到 박 前面)。
 *   · 其余 = 0xE000 + (cp & 0x1FFF)(和以前一样): 码位差 0x2000 整数倍的会折叠成同一个单元(例如 U+3400 㐀 和 U+1F400 🐀
 *     都是 0xF400), 同单元的先后由后面的字 / 最后的 UTF-8 字节比决定。以前谚文也走这条: U+C000 处绕回, 이(0xE774) 排到 김(0xEE40) 前面。
 * PBM_TEST_OLD_OTHER_KEY 只给回归门的证伪构建用(tests/run.sh): 退回旧键, "谚文"用例必须失败 */
static unsigned short pbm_other_unit(int cp){
#ifndef PBM_TEST_OLD_OTHER_KEY
  if(cp >= 0xAC00 && cp <= 0xD7A3) return (unsigned short)(0x1000 + (cp - 0xAC00));
#endif
  return (unsigned short)(0xE000 + (cp & 0x1FFF));
}
/* 排序键 = 桶 + 12 个 u16: 字母 0x100+小写, 数字 0x80+c, 其他 ASCII 原值, 有拼音的汉字 = 拼音键(pbm_py_key, 一级字 GB 码区间),
 * 其他 = pbm_other_unit(谚文音节 0x1000+, 其余 0xE000+) */
static void pbm_sortkey(const char *name, PbSortKey *k){
  int i = 0, cp; const char *s = name;
  k->b = (unsigned char)pbm_letter(name);
  while(*s && i < 12){
    s += pbm_u8dec(s, &cp);
    if(cp >= 'A' && cp <= 'Z') cp += 32;
    if(cp >= 'a' && cp <= 'z') k->u[i++] = (unsigned short)(0x0100 + cp);
    else if(cp >= '0' && cp <= '9') k->u[i++] = (unsigned short)(0x0080 + cp);
    else if(cp < 0x80) k->u[i++] = (unsigned short)cp;
    else { int gb = pbm_py_key(cp); k->u[i++] = gb ? (unsigned short)gb : pbm_other_unit(cp); }
  }
  while(i < 12) k->u[i++] = 0;
}
/* 自底向上归并排序(稳定): 排的是下标数组 v[0..n), tmp 同样大小; cmp(ctx, a, b) 比的是两个**下标** */
static void pbm_msort(int *v, int *tmp, int n, int (*cmp)(const void *ctx, int a, int b), const void *ctx){
  int w, i;
  for(w = 1; w < n; w *= 2){
    for(i = 0; i < n; i += 2 * w){
      int a = i, am = (i + w < n) ? i + w : n, b = am, bm = (i + 2 * w < n) ? i + 2 * w : n, k = i;
      while(a < am && b < bm) tmp[k++] = (cmp(ctx, v[b], v[a]) < 0) ? v[b++] : v[a++];   /* 相等取左 ⇒ 稳定 */
      while(a < am) tmp[k++] = v[a++];
      while(b < bm) tmp[k++] = v[b++];
    }
    for(i = 0; i < n; i++) v[i] = tmp[i];
  }
}

/* ═════════════ 号码 ═════════════ */
/* 归一化: 只留数字; 13 位 861… 去 86; 15 位 00861… 去 0086(中国手机号的国际写法) */
static void pbm_norm(const char *raw, char *out, int cap){
  char t[40]; int k = 0, j = 0; const char *p;
  for(; *raw && k < 38; raw++) if(*raw >= '0' && *raw <= '9') t[k++] = *raw;
  t[k] = 0; p = t;
  if(k == 13 && t[0] == '8' && t[1] == '6' && t[2] == '1') p = t + 2;
  else if(k == 15 && t[0] == '0' && t[1] == '0' && t[2] == '8' && t[3] == '6' && t[4] == '1') p = t + 4;
  for(; *p && j < cap - 1; p++) out[j++] = *p;
  out[j] = 0;
}
/* 两个**已归一化**号码是否算同一个: 全等(≥3 位) / 两边 ≥11 位比末 11 位 / 区号规则: 短 7~8 位、长 = '0' + 2~3 位区号 + 短 */
static int pbm_num_match(const char *a, const char *b){
  int la = pbm_slen(a), lb = pbm_slen(b);
  if(la < 3 || lb < 3) return 0;
  if(!pbm_scmp(a, b)) return 1;
  if(la >= 11 && lb >= 11) return !pbm_scmp(a + la - 11, b + lb - 11);
  { const char *s = la < lb ? a : b, *l = la < lb ? b : a; int ls = la < lb ? la : lb, ll = la < lb ? lb : la;
    if(ls >= 7 && ls <= 8 && (ll == ls + 3 || ll == ls + 4) && l[0] == '0' && !pbm_scmp(l + ll - ls, s)) return 1; }
  return 0;
}
/* 回查索引键: (min(7,len)<<24) | 末 min(7,len) 位的值。三条匹配规则都要求末 7 位(或全部)相同 ⇒ 同键即候选 */
static unsigned pbm_sfx_key(const char *norm){
  int n = pbm_slen(norm), k = n < 7 ? n : 7, i; unsigned v = 0;
  for(i = n - k; i < n; i++) v = v * 10u + (unsigned)(norm[i] - '0');
  return ((unsigned)k << 24) | v;
}
/* 拨号清洗: 只留 [0-9*#] + 开头一个 '+', 最多 cap-1 个字符(显示仍用原串)。
 * 返回 1 = 合法字符超过 cap-1 个, 后面的被截掉了 —— 拨号管线据此**拒拨**(§6.6: 拨出去的必须是屏幕上那一串, 不能静默少几位)。 */
#define PB_DIAL_MAX 31          /* 清洗后最多几个字符(= pb_dial 的缓冲 32 - 1); 拨号键盘的录入上限也是它(§4.8 §6.6) */
static int pbm_sanitize(const char *raw, char *out, int cap){
  int j = 0, cut = 0;
  for(; *raw; raw++){
    char c = *raw;
    if((c >= '0' && c <= '9') || c == '*' || c == '#' || (c == '+' && j == 0)){
      if(j < cap - 1) out[j++] = c; else cut = 1;
    }
  }
  out[j] = 0;
  return cut;
}
/* 蓝牙地址归一化(只留 12 个十六进制并转大写, 不足 12 个输出 "") —— 和读取端共用 pim_types.h 那一份实现 */
static void pbm_addr12(const char *in, char out[13]){ pim_addr12(in, out); }

/* ═════════════ 回查(§7.6) ═════════════ */
/* 返回联系人下标, 没有/不唯一 -1。同 key 候选里逐条套 num_match; 命中不同姓名 ⇒ 不唯一(宁可不配名字, 也不挂错) */
static int pbm_lookup_idx(const PbView *v, const char *raw){
  char a[40], b[40]; unsigned k; int lo = 0, hi, i, hit = -1;
  if(!v || !raw || v->nnumix <= 0) return -1;
  pbm_norm(raw, a, (int)sizeof a);
  if(pbm_slen(a) < 3) return -1;
  k = pbm_sfx_key(a); hi = v->nnumix;
  while(lo < hi){ int m = (lo + hi) >> 1; if(v->numix[m].key < k) lo = m + 1; else hi = m; }
  for(i = lo; i < v->nnumix && v->numix[i].key == k; i++){
    const PbCon *c = &v->con[v->numix[i].con];
    pbm_norm(c->num[v->numix[i].slot], b, (int)sizeof b);
    if(!pbm_num_match(a, b)) continue;
    if(hit >= 0 && pbm_scmp(v->con[hit].name, c->name)) return -1;
    if(hit < 0) hit = v->numix[i].con;
  }
  if(hit >= 0 && !v->con[hit].name[0]) return -1;       /* 唯一命中的是个没名字的联系人: 没东西可画 */
  return hit;
}
/* ⛔ UI 只能经 pb_lookup_gated() 调(B_OTHER 时不回查, §5.1)。返回指向视图里联系人名字的指针(只在持有视图期间有效) */
static const char *pbm_lookup(const PbView *v, const char *raw){
  int k = pbm_lookup_idx(v, raw);
  return k < 0 ? 0 : v->con[k].name;
}
/* pbm_lookup 返回的名字属于哪个联系人 ⇒ 它的 PB_F_* (UI 要知道回查名是否被截断过, 以补省略号)。不是视图里的名字 ⇒ 0 */
static unsigned pbm_name_flags(const PbView *v, const char *name){
  const char *base = (const char *)v->con;
  unsigned long off;
  if(!name || name < base || name >= (const char *)(v->con + v->ncon)) return 0;
  off = (unsigned long)(name - base);
  if(off % sizeof(PbCon) != (unsigned long)((const char *)v->con[0].name - base)) return 0;
  return v->con[off / sizeof(PbCon)].flags;
}

/* ═════════════ 来源设备绑定(§5.1) ═════════════ */
/* conn = GAP 已连接集合(12 位地址), nconn = -1 表示 GAP 表从没收到过 */
static int pbm_bind(const char *src_addr, const char (*conn)[13], int nconn){
  int i;
  if(nconn < 0 || !src_addr || !src_addr[0]) return B_UNK;
  if(nconn == 0) return B_NOCONN;
  for(i = 0; i < nconn; i++) if(!pbm_scmp(conn[i], src_addr)) return B_CUR;
  return B_OTHER;
}

/* ═════════════ 通讯录分节版式 / 分页 / 折行 ═════════════ */
/* §4.5: 从 y=124 起; 组内行距 16; 换组先空 12 再放标题 24 再空 4。ry[k] = 第 k 行卡片顶, hy[k] = 标题行顶(-1 = 这行上面没标题)。
 * 每页第一行都重复它所在组的标题(吸顶)。返回末行底。绘制、命中、分页三处共用。n 夹到 CL_PAGE_MAX。 */
static int pbm_cl_layout(const PbView *v, int first, int n, short *ry, short *hy){
  int y = CL_Y0, k;
  if(n > CL_PAGE_MAX) n = CL_PAGE_MAX;
  for(k = 0; k < n; k++){
    int idx = first + k, newsec = (k == 0) || v->con[idx].letter != v->con[idx - 1].letter;
    if(k > 0) y += newsec ? CL_GAP_RH : CL_GAP_RR;
    if(newsec){ hy[k] = (short)y; y += CL_HDR_H + CL_GAP_HR; } else hy[k] = -1;
    ry[k] = (short)y; y += CL_ROW_H;
  }
  return y;
}
/* 第 k 个联系人(排序后下标)在哪一页; 没有页 ⇒ 0 */
static int pbm_con_page(const PbView *v, int k){
  int lo = 0, hi = v->ncpage - 1, ans = 0;
  while(lo <= hi){ int m = (lo + hi) >> 1; if(v->cpage[m].first <= k){ ans = m; lo = m + 1; } else hi = m - 1; }
  return ans;
}
static int pbm_is_alnum(int c){ return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
/* §4.6 两行折行(量宽走回调 measure(s, 前 nbytes 字节) ⇒ 纯函数可测)。
 * 返回 1 = 一行放得下(*cut = *next = 全长); 2 = 两行: 第一行 = s[0..*cut), 第二行从 s + *next 起。
 *   1. 按字符把第一行填到放不下为止 ⇒ 候选断点 c(至少一个字, 防止空行);
 *   2. 第一行里**最后一个**"后面紧跟 ASCII 字母/数字"的空格 ⇒ 在那儿折(拉丁单词不拆, "von" 不会变成 "v / on");
 *   3. 找不到(纯汉字名, 或空格后面接汉字) ⇒ 在 c 处按字符边界折, 第一行尽量填满;
 *   4. 折行处的空格不带到第二行行首, 也不留在第一行行尾。
 *   5. 第二行还放不下 / 名字带截断标记: 由调用方限宽补省略号(这里不管)。 */
static int pbm_wrap2(const char *s, int max_w, int (*measure)(const char *s, int nbytes), int *cut, int *next){
  int len = pbm_slen(s), i = 0, c = 0, sp = -1, k, cp;
  if(measure(s, len) <= max_w){ *cut = *next = len; return 1; }
  while(s[i]){
    int n = pbm_u8dec(s + i, &cp);
    if(i + n > len) n = len - i;
    if(measure(s, i + n) > max_w) break;
    i += n; c = i;
  }
  if(c == 0) c = pbm_u8dec(s, &cp);
  for(k = 1; k < c; k++) if(s[k] == ' ' && pbm_is_alnum((unsigned char)s[k + 1])) sp = k;
  *cut = sp > 0 ? sp : c;
  k = *cut; while(s[k] == ' ') k++;
  *next = k;
  while(*cut > 0 && s[*cut - 1] == ' ') (*cut)--;
  return 2;
}

/* ═════════════ 建视图(§7.4 第 5 步; ⛔ 只许 pim 工作线程调, 用下面这些静态暂存) ═════════════ */
static PbSortKey g_pbm_sk[PBV_MAXCON];
static int g_pbm_ord[PBV_MAXNUMIX], g_pbm_tmp[PBV_MAXNUMIX];
static PbNumIx g_pbm_nx[PBV_MAXNUMIX];
static char g_pbm_norm[PBV_MAXMEM][24];
static unsigned g_pbm_mkey[PBV_MAXMEM], g_pbm_fg[PBV_MAXMEM];
static PbMk g_pbm_prevmk[PBV_MAXMEM];

typedef struct { const PimContact *c; const PbSortKey *sk; } PbmConCtx;
static int pbm_con_cmp(const void *ctx, int a, int b){
  const PbmConCtx *x = (const PbmConCtx *)ctx; const PbSortKey *ka = &x->sk[a], *kb = &x->sk[b]; int i;
  if(ka->b != kb->b) return (int)ka->b - (int)kb->b;
  for(i = 0; i < 12; i++) if(ka->u[i] != kb->u[i]) return (int)ka->u[i] - (int)kb->u[i];
  return pbm_scmp(x->c[a].name, x->c[b].name);          /* 再相等 ⇒ 0, 归并稳定 ⇒ 保持读取端(ID)次序 */
}
static int pbm_nx_cmp(const void *ctx, int a, int b){
  const PbNumIx *x = (const PbNumIx *)ctx;
  return x[a].key < x[b].key ? -1 : (x[a].key > x[b].key ? 1 : 0);
}
static int pbm_key_cmp(const void *ctx, int a, int b){
  const unsigned *k = (const unsigned *)ctx;
  return k[a] < k[b] ? -1 : (k[a] > k[b] ? 1 : 0);
}
/* 分组 / 成员身份键: FNV-1a(dir, norm, when) —— 分组键传组内**最老**一条的 when, 成员键传自己的 */
static unsigned pbm_call_key(int dir, const char *norm, const char *when){
  char d[2]; unsigned h;
  d[0] = (char)('0' + (dir & 7)); d[1] = 0;
  h = pbm_fnv(PBM_FNV0, d); h = pbm_fnv_sep(h); h = pbm_fnv(h, norm); h = pbm_fnv_sep(h);
  return pbm_fnv(h, when);
}
static void pbm_build_contacts(PbView *out, const PimContact *c, int nc){
  PbmConCtx ctx; int i, k, j; short ry[CL_PAGE_MAX], hy[CL_PAGE_MAX];
  for(i = 0; i < nc; i++){ pbm_sortkey(c[i].name, &g_pbm_sk[i]); g_pbm_ord[i] = i; }
  ctx.c = c; ctx.sk = g_pbm_sk;
  pbm_msort(g_pbm_ord, g_pbm_tmp, nc, pbm_con_cmp, &ctx);
  for(k = 0; k < nc; k++){
    const PimContact *s = &c[g_pbm_ord[k]]; PbCon *d = &out->con[k]; int nn = s->nnum, nt = s->ntel; unsigned h;
    if(nn < 0) nn = 0;
    if(nn > PIMR_MAXNUM) nn = PIMR_MAXNUM;
    if(nt < nn) nt = nn;
    if(nt > 65535) nt = 65535;
    d->letter = g_pbm_sk[g_pbm_ord[k]].b; d->nnum = (unsigned char)nn; d->rsv = 0; d->rsv2 = 0;
    d->ntel = (unsigned short)nt;
    d->flags = (unsigned char)(s->name_trunc ? PB_F_NAME_TRUNC : 0);
    if(pbm_cpy(d->name, PIMR_NAME, s->name)) d->flags |= PB_F_NAME_TRUNC;
    h = pbm_fnv(PBM_FNV0, d->name);
    for(j = 0; j < PIMR_MAXNUM; j++){
      if(j < nn){ pbm_cpy(d->num[j], PIMR_NUMLEN, s->num[j]); h = pbm_fnv(pbm_fnv_sep(h), d->num[j]); }
      else d->num[j][0] = 0;
    }
    d->key = h;
  }
  out->ncon = nc;
  for(i = 0; i < PB_LET_N; i++) out->letter_first[i] = -1;
  for(k = 0; k < nc; k++) if(out->letter_first[out->con[k].letter] < 0) out->letter_first[out->con[k].letter] = (short)k;
  /* 分页: 贪心, 版式底 ≤ CL_Y1 */
  out->ncpage = 0; i = 0;
  while(i < nc){
    int n = 1;
    while(i + n < nc && n < CL_PAGE_MAX && pbm_cl_layout(out, i, n + 1, ry, hy) <= CL_Y1) n++;
    out->cpage[out->ncpage].first = (short)i; out->cpage[out->ncpage].n = (unsigned char)n; out->cpage[out->ncpage].rsv = 0;
    out->ncpage++; i += n;
  }
  /* 号码索引: 归一化后 ≥3 位的号码, 按 key 稳定排序(同 key 保持联系人排序次序) */
  { int nn = 0; char d[40];
    for(k = 0; k < nc; k++) for(j = 0; j < out->con[k].nnum; j++){
      pbm_norm(out->con[k].num[j], d, (int)sizeof d);
      if(pbm_slen(d) < 3) continue;
      g_pbm_nx[nn].key = pbm_sfx_key(d); g_pbm_nx[nn].con = (short)k; g_pbm_nx[nn].slot = (unsigned char)j; g_pbm_nx[nn].rsv = 0;
      g_pbm_ord[nn] = nn; nn++;
    }
    pbm_msort(g_pbm_ord, g_pbm_tmp, nn, pbm_nx_cmp, g_pbm_nx);
    for(i = 0; i < nn; i++) out->numix[i] = g_pbm_nx[g_pbm_ord[i]];
    out->nnumix = nn; }
}
/* 相邻合并分组(§4.3): 来源相同(同一个库)、方向相同、归一化号码相同且不为空。missed_only: 先筛 MISSED 再按相邻合并 */
static void pbm_group(PbView *out, const PimCall *l, int nl, int missed_only){
  PbRec *rec = missed_only ? out->rec_m : out->rec; PbMem *mem = missed_only ? out->mem_m : out->mem;
  int nrec = 0, nm = 0, i;
  for(i = 0; i < nl; i++){
    const PimCall *c = &l[i]; PbRec *r = nrec ? &rec[nrec - 1] : 0; PbMem *m; int k;
    if(missed_only && c->dir != PIM_DIR_MISSED) continue;
    if(!(r && r->dir == (unsigned char)c->dir && g_pbm_norm[i][0] && !pbm_scmp(g_pbm_norm[i], r->norm))){
      r = &rec[nrec++];
      r->dir = (unsigned char)c->dir; r->kind = 0; r->utc = c->utc; r->flags = 0;
      r->count = 0; r->mem0 = (unsigned short)nm; r->nmem = 0; r->rsv2 = 0;
      pbm_cpy(r->num, PIMR_NUMLEN, c->num); pbm_cpy(r->norm, 24, g_pbm_norm[i]); pbm_cpy(r->when, 20, c->when);
      r->name[0] = 0;
    }
    m = &mem[nm++];
    for(k = 0; k < 20; k++){ m->when[k] = c->when[k]; if(!c->when[k]) break; }
    m->when[19] = 0;
    m->utc = c->utc; m->dir = (unsigned char)c->dir; m->rsv = 0;
    m->mkey = g_pbm_mkey[i]; m->first_gen = g_pbm_fg[i];
    r->nmem++; r->count++;
    r->key = pbm_call_key(r->dir, r->norm, c->when);           /* 成员新在前 ⇒ 最后并进来的就是最老的 */
    if(!r->name[0] && c->name[0]){                                /* 名字 1: 手机给的 FN(组里第一条非空的) */
      r->flags = 0;
      if(pbm_cpy(r->name, PIMR_NAME, c->name) || c->name_trunc) r->flags |= PB_F_NAME_TRUNC;
    }
  }
  for(i = 0; i < nrec; i++){                                      /* 名字 2: 同一台手机通讯录里唯一回查; 3: 号码; 4: 未知 */
    PbRec *r = &rec[i];
    if(r->name[0]){ r->kind = 0; continue; }
    if(r->num[0]){
      int k = pbm_lookup_idx(out, r->num);
      if(k >= 0){ pbm_cpy(r->name, PIMR_NAME, out->con[k].name); r->kind = 0;
                  r->flags = (unsigned char)(PB_F_NAME_LOOKUP | (out->con[k].flags & PB_F_NAME_TRUNC)); }
      else r->kind = 1;
    } else r->kind = 2;
  }
  if(missed_only){ out->nrec_m = nrec; out->nmem_m = nm; } else { out->nrec = nrec; out->nmem = nm; }
}
/* §7.4 第 5 步: 一次做完所有派生。prev = 上一版已发布视图(继承成员 first_gen; 可以是 0; 可以和 out 是同一块)。
 * 不碰时钟: out->build_ms 由调用方填。 */
static void pbm_build(PbView *out, const PbBuildIn *in, const PbView *prev){
  int nc = (in->ok_c && in->c) ? in->nc : 0, nl = (in->ok_l && in->l) ? in->nl : 0, np = 0, i, k;
  if(nc < 0) nc = 0;
  if(nc > PBV_MAXCON) nc = PBV_MAXCON;
  if(nl < 0) nl = 0;
  if(nl > PBV_MAXMEM) nl = PBV_MAXMEM;
  /* 先把上一版的成员键表拷出来(prev 可能就是 out) */
  if(prev && prev->gen){
    np = prev->nmk; if(np < 0) np = 0; if(np > PBV_MAXMEM) np = PBV_MAXMEM;
    for(i = 0; i < np; i++) g_pbm_prevmk[i] = prev->mk[i];
  }
  /* §7.9 通话库连续段(同样要在覆盖 out 之前读 prev): 上一版也是同一来源、也 ok_l=1 ⇒ 接着上一版的段; 否则从这一版起新段。
   * 新段里所有成员的 first_gen 都会是新 gen(上一版没有它们可继承), 所以跨段比 first_gen 没有意义 —— 行程让位只在同一段里比。 */
  { unsigned ep = 0; char s12[13];
    if(in->ok_l){
      pbm_addr12(in->src_addr, s12);
      ep = (prev && prev->gen && prev->ok_l && prev->epoch_l && !pbm_scmp(prev->src_addr, s12)) ? prev->epoch_l : in->gen;
    }
    out->epoch_l = ep; }
  out->gen = in->gen;
  pbm_addr12(in->src_addr, out->src_addr);
  out->ok_c = in->ok_c; out->ok_l = in->ok_l; out->fin_known = in->fin_known; out->fin = in->fin;
  out->dbm_c = in->dbm_c; out->dbm_l = in->dbm_l; out->build_ms = 0;
  /* 联系人(先建: 通话分组的回查要用同一台手机的通讯录) */
  pbm_build_contacts(out, in->c, nc);
  /* 通话: 归一化 + 成员键 */
  for(i = 0; i < nl; i++){
    pbm_norm(in->l[i].num, g_pbm_norm[i], 24);
    g_pbm_mkey[i] = pbm_call_key(in->l[i].dir, g_pbm_norm[i], in->l[i].when);
    g_pbm_ord[i] = i;
  }
  /* 成员 first_gen 继承: 本版按 mkey 稳定排序, 和上一版(同样按 mkey 稳定排好)按 mkey 逐段一一配对 ——
   * 同一 mkey 出现多次(库里有完全相同的两条)时按出现次序一一继承, 多出来的算新成员(first_gen = 本版 gen) */
  pbm_msort(g_pbm_ord, g_pbm_tmp, nl, pbm_key_cmp, g_pbm_mkey);
  k = 0;
  while(k < nl){
    unsigned key = g_pbm_mkey[g_pbm_ord[k]]; int e = k, lo = 0, hi = np, p, j;
    while(e < nl && g_pbm_mkey[g_pbm_ord[e]] == key) e++;
    while(lo < hi){ int m = (lo + hi) >> 1; if(g_pbm_prevmk[m].mkey < key) lo = m + 1; else hi = m; }
    p = lo;
    for(j = k; j < e; j++){
      if(p < np && g_pbm_prevmk[p].mkey == key && g_pbm_prevmk[p].first_gen) g_pbm_fg[g_pbm_ord[j]] = g_pbm_prevmk[p++].first_gen;
      else g_pbm_fg[g_pbm_ord[j]] = in->gen;
    }
    k = e;
  }
  out->nmk = nl;
  for(k = 0; k < nl; k++){ out->mk[k].mkey = g_pbm_mkey[g_pbm_ord[k]]; out->mk[k].first_gen = g_pbm_fg[g_pbm_ord[k]]; }
  /* 分组: 全部一份, 只看未接一份 */
  pbm_group(out, in->l, nl, 0);
  pbm_group(out, in->l, nl, 1);
}
/* §7.9 行程记录结束时记下的"当时的通话库": 视图发布过而且 ok_l=1 ⇒ (gen, epoch_l); 否则 (0, 0) = 这通电话永不让位 */
static void pbm_calls_mark(const PbView *v, unsigned *gen, unsigned *epoch){
  if(v && v->gen && v->ok_l && v->epoch_l){ *gen = v->gen; *epoch = v->epoch_l; }
  else { *gen = 0; *epoch = 0; }
}

/* ═════════════ 按内容键重绑(§7.5) ═════════════ */
/* 在(全部 / 只看未接)分组里找内容键 key; 有多个同键取离 near 最近的。找不到 ⇒ 退一步找 dir 和 norm 都相同、离 near 最近的一组
 * (覆盖"分组键变了但还是同一个号码": 组里最老那条滚出了 300 条窗口)。都没有 ⇒ -1(⛔ 调用方绝不能夹回原下标)。 */
static int pbm_find_rec(const PbView *v, int missed_only, unsigned key, int dir, const char *norm, int near){
  const PbRec *r = missed_only ? v->rec_m : v->rec; int n = missed_only ? v->nrec_m : v->nrec, i, best = -1, bd = 0x7FFFFFFF;
  for(i = 0; i < n; i++) if(r[i].key == key){ int d = i > near ? i - near : near - i; if(d < bd){ bd = d; best = i; } }
  if(best >= 0 || !norm || !norm[0]) return best;
  for(i = 0; i < n; i++) if(r[i].dir == (unsigned char)dir && !pbm_scmp(r[i].norm, norm)){
    int d = i > near ? i - near : near - i; if(d < bd){ bd = d; best = i; } }
  return best;
}
/* 联系人: 同键; 退一步: 同名且 num[0] 相同(离 near 最近)。num0 为空 ⇒ 只认同名且没号码的 */
static int pbm_find_con(const PbView *v, unsigned key, const char *name, const char *num0, int near){
  int i, best = -1, bd = 0x7FFFFFFF;
  for(i = 0; i < v->ncon; i++) if(v->con[i].key == key){ int d = i > near ? i - near : near - i; if(d < bd){ bd = d; best = i; } }
  if(best >= 0 || !name) return best;
  for(i = 0; i < v->ncon; i++){
    const PbCon *c = &v->con[i];
    if(pbm_scmp(c->name, name)) continue;
    if(num0 && num0[0] ? (c->nnum < 1 || pbm_scmp(c->num[0], num0)) : c->nnum != 0) continue;
    { int d = i > near ? i - near : near - i; if(d < bd){ bd = d; best = i; } }
  }
  return best;
}
/* V_CONTACT 焦点号码按**字符串**重新找槽(§7.5), 找不到 -1 */
static int pbm_con_slot(const PbCon *c, const char *num){
  int j; if(!num || !num[0]) return -1;
  for(j = 0; j < c->nnum; j++) if(!pbm_scmp(c->num[j], num)) return j;
  return -1;
}

/* ═════════════ 读取状态 / 同步归属 / 列表状态(§5.3 §5.4 §4.2, 纯判定; §9.1 表驱动测试) ═════════════ */
static int pbm_stv(unsigned bit){ return bit == PB_SYNC_MC ? 4 : (bit == PB_SYNC_RC ? 8 : 2); }   /* 同步位 ↔ 库 STORAGE 值(C→2 DC→2) */
static unsigned pbm_lib_bits(int lib){ return lib == PB_LIB_CONTACTS ? PB_SYNC_C : (PB_SYNC_MC | PB_SYNC_RC | PB_SYNC_DC); }
/* synced(bit): 归属可信 && 本次开机这一步等到过 FINISH && 库自己的 LAST_SYNC_TYPE 也报了这个 STORAGE —— 两个独立信号都要成立 */
static int pbm_synced(const PbView *v, unsigned bit){
  int dbm = bit == PB_SYNC_C ? v->dbm_c : v->dbm_l;
  return v->fin_known && (v->fin & bit) && dbm >= 0 && (dbm & pbm_stv(bit));
}
static int pbm_fin_any(const PbView *v, int lib){ return (v->fin & pbm_lib_bits(lib)) != 0; }
static int pbm_fin_all(const PbView *v, int lib){
  if(lib == PB_LIB_CONTACTS) return pbm_synced(v, PB_SYNC_C);
  return pbm_synced(v, PB_SYNC_MC) && pbm_synced(v, PB_SYNC_RC) && pbm_synced(v, PB_SYNC_DC);
}
/* §5.4 列表视图状态(按表的顺序, 第一条满足的生效)。
 *   lib     PB_LIB_CALLS / PB_LIB_CONTACTS
 *   bind    B_*(§5.1, 场景每个入口算一次)
 *   filter  只看未接(只对通话)
 *   n_shown 筛选后要显示的行数(库 + 行程), 第 9 条用
 *   n_trip  要显示的本次行程行数(已按筛选过滤; 只对通话)
 *   p1      [P1] 同步中 / 失败(P0 恒 0)
 * 每一条文案都必须在它出现的条件下为真(§1-3): fin_known==0 时绝不说"还没同步", ok==0 时绝不说"没有未接来电"。 */
static void pbm_list_state(const PbView *v, int lib, int bind, int filter, int n_shown, int n_trip, int p1, PbState *o){
  int calls = lib == PB_LIB_CALLS, ok = calls ? v->ok_l : v->ok_c, n = calls ? v->nrec : v->ncon, st;
  o->panel1 = o->panel2 = o->band = o->lastsync = 0;
  if(!calls){ filter = 0; n_trip = 0; }
  if(!v->gen) st = PB_ST_NOTREAD;                                                          /* 1 */
  else if(bind == B_OTHER) st = PB_ST_OTHER;                                               /* 2 */
  else if(p1) st = PB_ST_P1;                                                               /* 3 [P1] */
  else if(!ok) st = v->fin_known ? (pbm_fin_any(v, lib) ? PB_ST_READFAIL : PB_ST_NOTSYNCED) : PB_ST_NOTREAD;   /* 4 5 6 */
  else if(!n) st = (v->fin_known && !pbm_fin_any(v, lib)) ? PB_ST_NOTSYNCED : PB_ST_EMPTY;  /* 7 8 */
  else if(filter && n_shown <= 0) st = PB_ST_NOMISSED;                                     /* 9 */
  else st = PB_ST_NORMAL;                                                                  /* 10 */
  o->st = st;
  switch(st){
  case PB_ST_NOTREAD:
    o->panel1 = calls ? PB_MSG_NOTREAD_CALLS : PB_MSG_NOTREAD_CONTACTS; o->panel2 = PB_MSG_ALLOW_HINT; o->band = PB_MSG_NOTREAD_CALLS; break;
  case PB_ST_OTHER:
    o->panel1 = PB_MSG_OTHER1; o->panel2 = PB_MSG_OTHER2; o->band = PB_MSG_OTHER_CALLS; break;
  case PB_ST_P1:
    o->panel1 = calls ? PB_MSG_P1_SYNC_CALLS : PB_MSG_P1_SYNC_CONTACTS; break;
  case PB_ST_NOTSYNCED:
    o->panel1 = calls ? PB_MSG_CALLS_NOTSYNCED : PB_MSG_CONTACTS_NOTSYNCED; o->panel2 = PB_MSG_ALLOW_HINT; o->band = PB_MSG_CALLS_NOTSYNCED; break;
  case PB_ST_READFAIL:
    o->panel1 = calls ? PB_MSG_EMPTY_CALLS : PB_MSG_EMPTY_CONTACTS; o->band = PB_MSG_EMPTY_CALLS; break;
  case PB_ST_EMPTY:
    o->panel1 = calls ? PB_MSG_EMPTY_CALLS : PB_MSG_EMPTY_CONTACTS; o->panel2 = pbm_fin_all(v, lib) ? PB_MSG_EMPTY_SUB : PB_MSG_ALLOW_HINT; break;
  case PB_ST_NOMISSED:
    o->panel1 = pbm_synced(v, PB_SYNC_RC) ? PB_MSG_EMPTY_MISSED
              : ((v->fin_known && !(v->fin & PB_SYNC_RC)) ? PB_MSG_MISSED_NOTSYNCED : PB_MSG_NOTREAD_MISSED); break;
  default: break;
  }
  /* §5.4 补充: 最近通话里只要有要显示的本次行程行, 第 1 2 4 5 6 7 8 条都不画面板, 改画行程行; 头带第 3 项写原因 */
  if(calls && n_trip > 0 && (st == PB_ST_NOTREAD || st == PB_ST_OTHER || st == PB_ST_NOTSYNCED || st == PB_ST_READFAIL || st == PB_ST_EMPTY)){
    o->panel1 = o->panel2 = 0;
  } else o->band = 0;
  /* §4.2 第 5 项: 画的是快照而且绑定是"没连"/"不知道"。"画的是快照" = 库行真的画出来了: 状态是正常列表, 而且要显示的行里
   * 除了本次行程行还有库行(n_shown > n_trip)。库读到了但确实 0 条、屏上只有"本次"行时不写 —— 那一屏上没有快照(评审 minor)。 */
  o->lastsync = (bind == B_NOCONN || bind == B_UNK) && v->gen && ok && !o->panel1 && !o->band
                && st == PB_ST_NORMAL && n_shown > n_trip;      /* 通讯录 n_trip 在开头已清 0 */
}

/* ═════════════ 同步归属记账(§7.7; pim 工作线程) ═════════════ */
/* 这一轮同步归属哪台手机: PimMgr 自己在 STATUS_CHANGED 里报的 btaddr > GAP 已连接集合正好一台 > ""(判不出) */
static void pbm_round_addr(const char *sess, const char (*conn)[13], int nconn, char out[13]){
  pbm_addr12(sess, out);
  if(out[0]) return;
  if(nconn == 1) pbm_addr12(conn[0], out); else out[0] = 0;
}
/* 一步(C / MC / RC / DC)等到本 id 本 obj 的 FINISH 之后记一笔 */
static void pbm_fin_account(PbFinAcc *a, const char *round_addr, unsigned bit){
  char r[13]; int j;
  pbm_addr12(round_addr, r);
  if(!r[0]){ a->unattr++; return; }                       /* 判不出归属: 不动 mask, 这次开机之后 fin_known 恒 0 */
  if(pbm_scmp(r, a->addr)){ for(j = 0; j < 13; j++) a->addr[j] = r[j]; a->mask = 0; }
  a->mask |= bit;
}
/* 建视图时: fin 只算归属到 src_addr 的; 本次开机出现过一次判不出归属的 FINISH ⇒ fin_known = 0(宁可说"还没读到") */
static void pbm_fin_for(const PbFinAcc *a, const char *src_addr, unsigned *fin, unsigned char *fin_known){
  char s[13]; pbm_addr12(src_addr, s);
  *fin = (s[0] && !pbm_scmp(s, a->addr)) ? a->mask : 0;
  *fin_known = (unsigned char)((s[0] && a->unattr == 0) ? 1 : 0);
}

/* ═════════════ 未看水位线文件(§7.10; pbio 线程读写, 这里只管格式) ═════════════ */
/* "YYYY-MM-DD HH:MM:SS"(19 字符, 只看形状: 数字 + 分隔符; "0000-00-00 00:00:00" 合格, 用来记"首次运行时一条未接都没有") */
static int pbm_when_ok(const char *w){
  int i;
  for(i = 0; i < 19; i++){
    char c = w[i];
    if(i == 4 || i == 7){ if(c != '-') return 0; }
    else if(i == 10){ if(c != ' ') return 0; }
    else if(i == 13 || i == 16){ if(c != ':') return 0; }
    else if(c < '0' || c > '9') return 0;
  }
  return w[19] == 0;
}
static int pbm_addr_ok(const char *a){
  int i; for(i = 0; i < 12; i++){ char c = a[i]; if(!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return 0; }
  return a[12] == 0;
}
/* 文件内容 "ADDR12 YYYY-MM-DD HH:MM:SS\n"(32 字节 + 可选换行)。返回 1 = 合格; 0 = 格式不对(调用方当作文件不存在) */
static int pbm_seen_parse(const char *buf, int n, char addr[13], char wm[20]){
  int i;
  addr[0] = 0; wm[0] = 0;
  if(n != 32 && !(n == 33 && buf[32] == '\n')) return 0;
  for(i = 0; i < 12; i++) addr[i] = buf[i];
  addr[12] = 0;
  if(!pbm_addr_ok(addr) || buf[12] != ' '){ addr[0] = 0; return 0; }
  for(i = 0; i < 19; i++) wm[i] = buf[13 + i];
  wm[19] = 0;
  if(!pbm_when_ok(wm)){ addr[0] = 0; wm[0] = 0; return 0; }
  return 1;
}
/* 写文件的内容; 返回字节数(33), 参数不合格 / 放不下 -1 */
static int pbm_seen_fmt(const char *addr, const char *wm, char *out, int cap){
  int i;
  if(!addr || !wm || cap < 34 || !pbm_addr_ok(addr) || !pbm_when_ok(wm)) return -1;
  for(i = 0; i < 12; i++) out[i] = addr[i];
  out[12] = ' ';
  for(i = 0; i < 19; i++) out[13 + i] = wm[i];
  out[32] = '\n'; out[33] = 0;
  return 33;
}

#endif /* PHONE_MODEL_C */
