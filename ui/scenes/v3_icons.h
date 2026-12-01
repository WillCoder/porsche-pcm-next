/*
 * v3_icons.h — 图标码位(私用区)。**和 tools/bake_icons.py 里的 @icon(...) 一一对应。**
 *
 * 🚨 图标是**离线画好的图片**, 不是运行时用画图原语搭的。
 *   为什么: 2026-09-19 一天之内, 手搭的传输键踩了四个几何错(三角比设计意图窄一倍多、
 *   两个箭头只留 1px 糊成一坨、随机的箭头和线脱开、重复的两条竖边放反)。
 *   这类错不报错、lint 看不见, 只能靠眼睛发现 —— 而眼睛已经漏了好几周。
 *   ⇒ 画图这件事交给光栅器, C 这边只负责贴。
 *
 * 用法:  gfx_icon(cx, cy, ICON_PLAY, V3_INK);     // 以 (cx,cy) 为图标中心
 *        gfx_icon_w(ICON_PLAY) / gfx_icon_h(...)  // 版式按它排, 别手写尺寸
 *
 * 改图标: 改 tools/bake_icons.py 里那段绘制代码 -> 跑 tools/bake_v3.sh -> 完事, C 不用动。
 * 加图标: 这里加一个码位, bake_icons.py 里加一个 @icon 函数。两处**必须同名同码位**,
 *         build.sh 的 lint ⑫ 会比对(它是代码, 不是这段注释)。
 */
#ifndef V3_ICONS_H
#define V3_ICONS_H

#define ICON_PLAY     0xE000
#define ICON_PAUSE    0xE001
#define ICON_PREV     0xE002
#define ICON_NEXT     0xE003
#define ICON_SHUFFLE  0xE004
#define ICON_REPEAT   0xE005
#define ICON_REPEAT_ONE 0xE006   /* 单曲循环(Material repeat_one: 循环框里一个 1) */

#define ICON_PLAY_S   0xE010   /* 12px 小号: 封面右下角的播放态标记 */
#define ICON_PAUSE_S  0xE011

#define ICON_BT       0xE020   /* 14px 状态栏: 蓝牙符文 */
#define ICON_BT_OFF   0xE021   /* 同上 + 斜杠(不靠颜色分辨) */
#define ICON_VOL      0xE022
#define ICON_VOL_MUTE 0xE023

#define ICON_SRC_BT      0xE030   /* 34px 音源卡 */
#define ICON_SRC_RADIO   0xE031
#define ICON_SRC_AUX     0xE032
#define ICON_GEAR        0xE033   /* 18px 设置(滑块样式, 不是齿轮 —— 见 bake_icons.py) */
#define ICON_CAT_SYSTEM  0xE034   /* 18px 设置左栏分类 */
#define ICON_CAT_DISPLAY 0xE035
#define ICON_CAT_SOUND   0xE036
#define ICON_CAT_BT      0xE037
#define ICON_CAT_PARK    0xE038
#define ICON_CAT_VEHICLE 0xE039
#define ICON_CAT_STATUS  0xE03A
#define ICON_BACK        0xE03B   /* 20px 返回 */
#define ICON_CHEVRON     0xE03C   /* 14px 列表右侧的 > */
#define ICON_SPEAKER     0xE03D   /* 20px 弹层里的大喇叭(带声波) */
#define ICON_SPEAKER_MUTE 0xE03E

/* Phone scene icons (0xE041 / 0xE042 intentionally reserved). */
#define ICON_CALL_OUT    0xE040   /* 14px ↗ 已拨(第二行标签前) */
#define ICON_PG_UP       0xE043   /* 20px 翻页列 ︿ */
#define ICON_PG_DOWN     0xE044   /* 20px 翻页列 ﹀ */
#define ICON_HANDSET_S   0xE045   /* 23px iOS 造型实心听筒: 行内呼叫按钮(圆 44) */
#define ICON_HANDSET_M   0xE046   /* 26px 同上: 详情号码卡(圆 56) / 联系人卡号码行(圆 48) */
#define ICON_HANDSET_L   0xE047   /* 34px 同上: 键盘主动作键 拨号 / 接听(圆 72) */
#define ICON_HANDSET_END 0xE048   /* 36px 挂断 = 同一听筒转 135°(横放) */
#define ICON_BKSP        0xE049   /* 26px ⌫ 退格 */

/* ── 音源页第 2 页(Will 2026-09-23: 电话 / 通讯录 / 设置 作为卡片放第二页)。电话卡用 ICON_HANDSET_L。 */
#define ICON_SRC_CONTACTS 0xE04A  /* 34px 通讯录卡: 圆环 + 人像 */
#define ICON_SRC_SETTINGS 0xE04B  /* 34px 设置卡: 滑块(和 ICON_GEAR 同造型) */

#endif /* V3_ICONS_H */
