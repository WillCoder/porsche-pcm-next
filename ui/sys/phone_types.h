/* phone_types.h — Contacts and call-history data types for the Phone scene.
 *
 * Pure data types and address normalization helper, independent of libc.
 */
#ifndef PIM_TYPES_H
#define PIM_TYPES_H

#define PIMR_MAXCONTACT 2000
#define PIMR_MAXNUM     4          /* 每个联系人最多留几个号码(真实总数另记在 ntel) */
#define PIMR_MAXCALL    300
#define PIMR_NAME       64         /* 字节, UTF-8, 截断不切字符 */
#define PIMR_NUMLEN     32

/* 联系人。
 *   ntel       = TEL 表里挂在它名下的**非空**号码真实总数(可能 > nnum; UI 画 "只显示前 4 个")。
 *   name_trunc = 名字在读取端被截断过(超过 PIMR_NAME-1 字节) ⇒ UI 在末尾补省略号(§4.3)。 */
typedef struct {
  int id; char name[PIMR_NAME]; int nnum; char num[PIMR_MAXNUM][PIMR_NUMLEN];
  int ntel; unsigned char name_trunc;
} PimContact;

/* 通话方向(归一化)。🔴 CALLSTACKS.STORAGE 在库里是**位掩码式 2/4/8**, 不是 TLV 导出器的 0..5(round2 读取端那张表
 *   只对 TLV 成立)。台架真库(2026-09-23, 按 MC→RC→DC 顺序同步, ID 段不重叠 + 09-22 实拨实接的几通对得上):
 *   2 = DC 已拨   4 = MC 已接来电   8 = RC 未接   (1 = LD 推测, 没见过真样本 ⇒ 归 UNKNOWN)。
 * ⚠️ 规格 r3 附录 C 的表头写成 "4 = 未接（MC）、8 = 已接（RC）" —— 和这里(真库实证)相反。以这里为准;
 *   合成夹具 gen_phone_fixture.py 按**语义**写方向, 再按本映射落成 STORAGE 值。 */
#define PIM_DIR_UNKNOWN 0
#define PIM_DIR_OUT     1
#define PIM_DIR_IN      2
#define PIM_DIR_MISSED  3

/* 通话记录。
 *   raw        = STORAGE 原值(日志/排查用)。
 *   when       = "YYYY-MM-DD HH:MM:SS"(毫秒已截掉); 空串 = 库里没时间。
 *   utc        = 1: when 取自 TIMESTAMP 且 TIMESTAMP_IS_UTC=1(§7.8, UI 在后面标 " UTC", 不换算)。
 *   name_trunc = 名字(FN 或 姓+名)在读取端被截断过。 */
typedef struct {
  int id, dir, raw; char name[PIMR_NAME]; char num[PIMR_NUMLEN]; char when[20];
  unsigned char utc, name_trunc;
} PimCall;

/* 蓝牙地址归一化: 只留 12 个十六进制字符并转大写; 不足 12 个 ⇒ 输出 ""。
 * GAP 给 "0A:11:22:33:44:55", DEVICE_PROP 给 "xx:xx:…", 比较前两边都先过它(§7.7)。
 * 超过 12 个十六进制字符的只取前 12 个(不是合法地址也不会越界)。 */
static __inline__ void pim_addr12(const char *in, char out[13]){
  int n = 0;
  if(in) for(; *in && n < 12; in++){
    char c = *in;
    if(c >= 'a' && c <= 'f') c = (char)(c - 32);
    if((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) out[n++] = c;
  }
  out[n] = 0;
  if(n < 12) out[0] = 0;
}

#endif
