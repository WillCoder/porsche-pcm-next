#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""bake_icons.py —— 把图标画成灰度覆盖位图, 追加进 .fnt 当作"图标档"。

🚨 为什么图标要走这条路(2026-09-19, Will: "你直接用图片不行吗？这种icon类的"):
   传输键原来是用画图原语在调用点现搭的, 一天之内踩了四个:
     · 三角形因为一个和注释对不上的比例常数, 一直比设计意图窄一倍多
     · 上/下一曲的两个箭头只留 1px 缝, 糊成一坨带缺口的色块
     · 随机图标的箭头和线是脱开的(斜线配水平箭头)
     · 重复图标的两条竖边放反了, 左边是断的
   全是"在 C 代码里手算几何"的同一个病根 —— 不报错、lint 看不见, 只能靠眼睛发现。
   ⇒ 图标离线画好、运行时只贴。几何错不了(所见即所得), 抗锯齿是光栅器给的。

**图标的源头是这个文件里的绘制代码, 不是二进制素材。**
   好处: 能 review、能 diff、进得了 git、不依赖任何外部素材库或 SVG 光栅器。
   画的时候用 SS 倍超采样, 缩回去就是干净的抗锯齿边(真曲线真圆角)。

产物追加进 studio_v3.fnt 当作**第 6 个档, px=0**。
   px=0 是给 gfx.c 的约定: "这一档不是字号档, 是图标图集, 永远 1:1 贴,
   不参与按目标字号选最近档"。见 gfx.c 的 SF_ICONS。
   ⇒ 台架部署仍然只推**一个文件**。

用法:
    python3 pcm-next/tools/bake_icons.py                 # 追加进 pcm-next/studio_v3.fnt
    python3 pcm-next/tools/bake_icons.py --preview out.png  # 只出一张预览图, 不改字库
"""
import argparse, math, os, struct, sys
from PIL import Image, ImageChops, ImageDraw

SS = 8          # 超采样倍数。8 倍足够让 26px 的圆角三角边缘干净。

# ── 码位: 私用区。改这里要同步改 pcm-next/scenes/v3_icons.h ──────────────────
ICONS = {}      # name -> (codepoint, size_px, draw_fn)


def icon(name, cp, size):
    def deco(fn):
        ICONS[name] = (cp, size, fn)
        return fn
    return deco


# ══ 绘制。坐标都在 S = size*SS 的画布里, 用 f(x) 把 0..1 映射过去 ═══════════
def _d(size):
    S = size * SS
    im = Image.new('L', (S, S), 0)
    return im, ImageDraw.Draw(im), S


def _unit(x, y):
    L = (x*x + y*y) ** 0.5
    return (x/L, y/L) if L > 1e-9 else (0.0, 0.0)


def _rpoly(dr, pts, rad):
    """圆角实心多边形。**方向无关** —— 不要再为"朝左的三角"写特例
    (第一版就是在那里糊成一团的)。
    做法: 顶点先沿角平分线内缩 rad/sin(θ/2), 再以 2*rad 描粗并填充 ——
    等价于对内缩后的多边形做半径 rad 的膨胀, 也就是圆角。
    不内缩的话圆角一大图形就跟着胀大, 而且胀得不均匀。"""
    n = len(pts)
    inner = []
    for i in range(n):
        p, a_, b_ = pts[i], pts[(i-1) % n], pts[(i+1) % n]
        va = _unit(a_[0]-p[0], a_[1]-p[1])
        vb = _unit(b_[0]-p[0], b_[1]-p[1])
        bis = _unit(va[0]+vb[0], va[1]+vb[1])
        cosT = va[0]*vb[0] + va[1]*vb[1]
        sinH = max(0.10, ((1.0 - cosT) / 2.0) ** 0.5)
        d = rad / sinH
        inner.append((p[0] + bis[0]*d, p[1] + bis[1]*d))
    dr.polygon(inner, fill=255)
    dr.line(inner + [inner[0]], fill=255, width=max(1, int(round(rad*2))), joint='curve')


def _tri(dr, back_x, tip_x, cy, half, rad):
    """等腰三角: 平边在 back_x(竖直), 尖端在 tip_x。tip_x < back_x 就是朝左。"""
    _rpoly(dr, [(back_x, cy-half), (back_x, cy+half), (tip_x, cy)], rad)


def _bar(dr, cx, cy, w, h, rad):
    dr.rounded_rectangle([cx - w/2, cy - h/2, cx + w/2, cy + h/2], radius=rad, fill=255)


# ── 传输键(26px 一格, 播放键单独 26) ────────────────────────────────────────
@icon('PLAY', 0xE000, 26)
def _play(dr, S):
    """播放三角。★ 按**重心**对齐画布中心(重心在距平边 w/3 处) ——
       按包围盒居中会视觉偏左, 这是播放键的经典光学修正。"""
    w, h, rad = 0.80*S, 0.90*S, 0.085*S
    x0 = S/2 - w/3                      # 重心落在画布中心
    _tri(dr, x0, x0 + w, S/2, h/2, rad)


@icon('PAUSE', 0xE001, 26)
def _pause(dr, S):
    _bar(dr, S*0.35, S/2, 0.19*S, 0.88*S, 0.075*S)
    _bar(dr, S*0.65, S/2, 0.19*S, 0.88*S, 0.075*S)


def _skip(dr, S, forward):
    """|◀ / ▶| —— 单个圆角三角 + 竖条。
    ★2026-09-24 Will: "我喜欢一个箭头的"(看了手机上 YouTube Music 的传输键), 原来是 |◀◀ ▶▶| 双三角。
    三角按常见 ▶ 的比例 宽:高 ≈ 0.83:1(太窄像箭头、太宽像楔子); 竖条贴近三角尖, 缝只留一线,
    两者读成一个整体。整组按包围盒居中(不是播放键那种重心修正: 竖条把视觉重量拉回来了)。"""
    h, rad = 0.72*S, 0.055*S
    triw, barw, gap = 0.60*S, 0.12*S, 0.065*S
    total = triw + gap + barw
    x = (S - total) / 2.0
    if forward:
        _tri(dr, x, x + triw, S/2, h/2, rad)
        _bar(dr, x + triw + gap + barw/2, S/2, barw, h, rad)
    else:
        _bar(dr, x + barw/2, S/2, barw, h, rad)
        _tri(dr, x + barw + gap + triw, x + barw + gap, S/2, h/2, rad)


@icon('PREV', 0xE002, 26)
def _prev(dr, S): _skip(dr, S, False)


@icon('NEXT', 0xE003, 26)
def _next(dr, S): _skip(dr, S, True)


# ── 随机 / 循环: ★2026-09-24 Will: "随机跟循环的两个图标, 我也要我发的那个样子"(手机上 YouTube Music) ──
# 那是 Google Material Icons 的 shuffle / repeat / repeat_one(Apache-2.0)。它们的轮廓**全是直线段**,
# 所以直接按官方 24 单位 viewBox 的顶点画实心多边形, 不手搓几何(本文件开头那四个坑就是手搓出来的)。
# 顶点由官方 path 逐条换算(相对坐标已展开), 每个多边形下面注了原 path 片段, 便于核对。
def _mpoly(dr, S, pts, org=0.0, vb=24.0):
    """官方 24 格顶点 -> 画布。org/vb = 取景框(左上角和边长): Material 在 24 格里四周留了 2~4 格空,
    原样放进 26px 的格子会显得小一号、线细一号(09-24 对比稿), 所以按图形本身取景, 让它撑满约 90%。"""
    k = S / vb
    dr.polygon([((x-org)*k, (y-org)*k) for x, y in pts], fill=255)


@icon('SHUFFLE', 0xE004, 26)
def _shuffle(dr, S):
    # M10.59 9.17L5.41 4 4 5.41l5.17 5.17 1.42-1.41z
    V = dict(org=3.0, vb=18.0)          # 图形占 4..20 -> 取景 3..21
    _mpoly(dr, S, [(10.59, 9.17), (5.41, 4), (4, 5.41), (9.17, 10.58)], **V)
    # M14.5 4l2.04 2.04L4 18.59 5.41 20 17.96 7.46 20 9.5V4h-5.5z
    _mpoly(dr, S, [(14.5, 4), (16.54, 6.04), (4, 18.59), (5.41, 20), (17.96, 7.46), (20, 9.5), (20, 4)], **V)
    # m.33 9.41l-1.41 1.41 3.13 3.13L14.5 20H20v-5.5l-2.04 2.04-3.13-3.13z
    _mpoly(dr, S, [(14.83, 13.41), (13.42, 14.82), (16.55, 17.95), (14.5, 20), (20, 20), (20, 14.5), (17.96, 16.54)], **V)


RV = dict(org=2.0, vb=20.0)             # 循环图形占 x 3..21 / y 2..22 -> 取景 2..22


def _repeat_loop(dr, S):
    # M7 7h10v3l4-4-4-4v3H5v6h2V7z
    _mpoly(dr, S, [(7, 7), (17, 7), (17, 10), (21, 6), (17, 2), (17, 5), (5, 5), (5, 11), (7, 11)], **RV)
    # m10 10H7v-3l-4 4 4 4v-3h12v-6h-2v4z
    _mpoly(dr, S, [(17, 17), (7, 17), (7, 14), (3, 18), (7, 22), (7, 19), (19, 19), (19, 13), (17, 13)], **RV)


@icon('REPEAT', 0xE005, 26)
def _repeat(dr, S):
    _repeat_loop(dr, S)


@icon('REPEAT_ONE', 0xE006, 26)
def _repeat_one(dr, S):
    """单曲循环 = 循环框里一个 "1"(Material repeat_one)。取代 v2.86 画在图标外面的红色角标 "1"。"""
    _repeat_loop(dr, S)
    # m-4-2V9h-1l-2 1v1h1.5v4H13z
    _mpoly(dr, S, [(13, 15), (13, 9), (12, 9), (10, 10), (10, 11), (11.5, 11), (11.5, 15)], **RV)


# ── 小号播放态标记(封面图右下角, 12px) ──────────────────────────────────────
# 一个图标只有一个尺寸(永远 1:1 贴, 不缩放 —— 缩放正是"字发糊"那一章的教训),
# 所以小尺寸要单独烤一份, 不是把大的缩小。
@icon('PLAY_S', 0xE010, 12)
def _play_s(dr, S):
    w, h, rad = 0.80*S, 0.90*S, 0.10*S
    x0 = S/2 - w/3
    _tri(dr, x0, x0 + w, S/2, h/2, rad)


@icon('PAUSE_S', 0xE011, 12)
def _pause_s(dr, S):
    _bar(dr, S*0.33, S/2, 0.22*S, 0.88*S, 0.08*S)
    _bar(dr, S*0.67, S/2, 0.22*S, 0.88*S, 0.08*S)


# ── 状态栏图标(14px) ────────────────────────────────────────────────────────
def _poly_line(dr, S, pts, lw):
    dr.line([(x*S, y*S) for x, y in pts], fill=255, width=int(lw*S), joint='curve')


BT_PATH = [(0.16, 0.30), (0.84, 0.70), (0.50, 0.99),
           (0.50, 0.01), (0.84, 0.30), (0.16, 0.70)]
# ↑ 蓝牙 ᛒ 符文的标准**单笔画**路径: 左下 -> 右下 -> 杆底 -> 杆顶 -> 右上 -> 左上。
#   手搓那版是拿 gfx_blend 一个像素一个像素点出来的, 14px 下完全认不出是什么。


@icon('BT', 0xE020, 14)
def _bt(dr, S):
    _poly_line(dr, S, BT_PATH, 0.13)


@icon('BT_OFF', 0xE021, 14)
def _bt_off(dr, S):
    """断开态: 符文 + 一道斜杠。
    🚨 **不靠颜色区分** —— 车里日照下颜色最先失真, 形状才靠得住
    (旧版靠"实心 vs 空心 + 透明度", 14px 下两者根本分不开)。"""
    _poly_line(dr, S, BT_PATH, 0.12)
    dr.line([(0.10*S, 0.90*S), (0.90*S, 0.10*S)], fill=255, width=int(0.13*S))


@icon('VOL', 0xE022, 14)
def _vol(dr, S):
    """小喇叭: 方箱 + 朝右张开的号角(一个梯形)。
    手搓那版是两个嵌套循环凑出来的, 号角和箱子接不上, 看着像一坨断的。"""
    dr.rectangle([0.06*S, 0.34*S, 0.34*S, 0.66*S], fill=255)
    dr.polygon([(0.34*S, 0.50*S), (0.78*S, 0.06*S), (0.78*S, 0.94*S)], fill=255)


@icon('VOL_MUTE', 0xE023, 14)
def _vol_mute(dr, S):
    _vol(dr, S)
    dr.line([(0.08*S, 0.92*S), (0.92*S, 0.08*S)], fill=255, width=int(0.13*S))


# ── 音源卡(34px) ───────────────────────────────────────────────────────────
@icon('SRC_BT', 0xE030, 34)
def _src_bt(dr, S): _poly_line(dr, S, BT_PATH, 0.095)


@icon('SRC_RADIO', 0xE031, 34)
def _src_radio(dr, S):
    """收音机: 机身 + 拉杆天线 + 调谐旋钮 + 扬声器格栅。"""
    lw = int(0.06*S)
    dr.line([(0.52*S, 0.34*S), (0.86*S, 0.06*S)], fill=255, width=lw)      # 天线
    dr.rounded_rectangle([0.06*S, 0.34*S, 0.94*S, 0.90*S], radius=0.09*S,
                         outline=255, width=lw)                            # 机身
    for i in range(3):                                                     # 格栅
        y = 0.47*S + i*0.14*S
        dr.line([(0.16*S, y), (0.52*S, y)], fill=255, width=int(0.045*S))
    dr.ellipse([0.66*S, 0.53*S, 0.84*S, 0.71*S], fill=255)                 # 旋钮


@icon('SRC_AUX', 0xE032, 34)
def _src_aux(dr, S):
    """3.5mm 插头: 插针 + 两道环 + 握柄。"""
    dr.rounded_rectangle([0.04*S, 0.44*S, 0.56*S, 0.56*S], radius=0.05*S, fill=255)
    dr.rounded_rectangle([0.60*S, 0.30*S, 0.96*S, 0.70*S], radius=0.09*S, fill=255)
    for x in (0.20, 0.32):                                                 # 环
        dr.rectangle([x*S, 0.36*S, (x+0.045)*S, 0.64*S], fill=0)


# ── 设置左栏 / 齿轮(18px) ──────────────────────────────────────────────────
def _sliders(dr, S):
    """三条横线 + 错位的滑块钮。
    ⚠️ 别改回真齿轮: 18px 下画不出方齿(圆角会把齿吞掉, 糊成一个圆环) —— 试过了。"""
    lw = int(0.075*S) or 1
    for i, (y, kx) in enumerate(((0.22, 0.36), (0.50, 0.66), (0.78, 0.28))):
        dr.line([(0.10*S, y*S), (0.90*S, y*S)], fill=255, width=lw)
        dr.ellipse([(kx-0.09)*S, (y-0.09)*S, (kx+0.09)*S, (y+0.09)*S], fill=255)


@icon('GEAR', 0xE033, 18)
def _gear(dr, S): _sliders(dr, S)


@icon('CAT_SYSTEM', 0xE034, 18)
def _cat_sys(dr, S): _sliders(dr, S)


@icon('CAT_DISPLAY', 0xE035, 18)
def _cat_disp(dr, S):
    lw = int(0.085*S) or 1
    dr.rounded_rectangle([0.06*S, 0.14*S, 0.94*S, 0.68*S], radius=0.08*S, outline=255, width=lw)
    dr.rounded_rectangle([0.36*S, 0.74*S, 0.64*S, 0.88*S], radius=0.04*S, fill=255)


@icon('CAT_SOUND', 0xE036, 18)
def _cat_sound(dr, S):
    for i, hgt in enumerate((0.34, 0.62, 0.44, 0.80)):
        x = 0.10*S + i*0.24*S
        dr.rounded_rectangle([x, (0.88-hgt)*S, x + 0.13*S, 0.88*S], radius=0.05*S, fill=255)


@icon('CAT_BT', 0xE037, 18)
def _cat_bt(dr, S): _poly_line(dr, S, BT_PATH, 0.115)


@icon('CAT_PARK', 0xE038, 18)
def _cat_park(dr, S):
    """倒车摄像头: 机身 + 镜头 + 顶上的小凸起。"""
    lw = int(0.085*S) or 1
    dr.rounded_rectangle([0.40*S, 0.06*S, 0.72*S, 0.20*S], radius=0.03*S, fill=255)
    dr.rounded_rectangle([0.06*S, 0.22*S, 0.94*S, 0.86*S], radius=0.10*S, outline=255, width=lw)
    dr.ellipse([0.36*S, 0.40*S, 0.64*S, 0.68*S], fill=255)


@icon('CAT_VEHICLE', 0xE039, 18)
def _cat_car(dr, S):
    """车: 车厢 + 车身 + 两个轮(轮子是空心的, 先挖空再画环)。"""
    dr.polygon([(0.26*S, 0.44*S), (0.36*S, 0.18*S), (0.64*S, 0.18*S), (0.74*S, 0.44*S)], fill=255)
    dr.rounded_rectangle([0.04*S, 0.42*S, 0.96*S, 0.68*S], radius=0.09*S, fill=255)
    for cx in (0.26, 0.74):
        dr.ellipse([(cx-0.14)*S, 0.58*S, (cx+0.14)*S, 0.86*S], fill=0)
        dr.ellipse([(cx-0.11)*S, 0.61*S, (cx+0.11)*S, 0.83*S], fill=255)
        dr.ellipse([(cx-0.045)*S, 0.675*S, (cx+0.045)*S, 0.765*S], fill=0)


@icon('CAT_STATUS', 0xE03A, 18)
def _cat_info(dr, S):
    dr.ellipse([0.38*S, 0.06*S, 0.62*S, 0.30*S], fill=255)
    dr.rounded_rectangle([0.39*S, 0.40*S, 0.61*S, 0.94*S], radius=0.10*S, fill=255)


# ── 导航(返回 / 尖角) ──────────────────────────────────────────────────────
@icon('BACK', 0xE03B, 20)
def _back(dr, S):
    dr.line([(0.72*S, 0.06*S), (0.24*S, 0.50*S), (0.72*S, 0.94*S)],
            fill=255, width=int(0.14*S), joint='curve')


@icon('CHEVRON', 0xE03C, 14)
def _chevron(dr, S):
    dr.line([(0.32*S, 0.10*S), (0.72*S, 0.50*S), (0.32*S, 0.90*S)],
            fill=255, width=int(0.14*S), joint='curve')


# ── 弹层里的大喇叭(20px, 带声波) ──────────────────────────────────────────
def _speaker(dr, S, waves):
    dr.rectangle([0.04*S, 0.36*S, 0.26*S, 0.64*S], fill=255)
    dr.polygon([(0.26*S, 0.50*S), (0.56*S, 0.10*S), (0.56*S, 0.90*S)], fill=255)
    if waves:
        lw = int(0.075*S) or 1
        for rr, ext in ((0.20, 46), (0.34, 56)):
            box = [(0.56-rr)*S, (0.50-rr)*S, (0.56+rr)*S, (0.50+rr)*S]
            dr.arc(box, -ext, ext, fill=255, width=lw)
    else:
        dr.line([(0.62*S, 0.28*S), (0.96*S, 0.72*S)], fill=255, width=int(0.085*S))
        dr.line([(0.96*S, 0.28*S), (0.62*S, 0.72*S)], fill=255, width=int(0.085*S))


@icon('SPEAKER', 0xE03D, 20)
def _spk(dr, S): _speaker(dr, S, True)


@icon('SPEAKER_MUTE', 0xE03E, 20)
def _spk_m(dr, S): _speaker(dr, S, False)


# ══ Phone scene icons (0xE040..0xE04B) ══════════════════════════════════════
# 0xE041 / 0xE042 reserved.
# Icons are grayscale coverage bitmaps tinted at draw time by the UI layer.

@icon('CALL_OUT', 0xE040, 14)          # 已拨 ↗(最近通话第二行标签前)
def _call_out(dr, S):
    _poly_line(dr, S, [(0.16, 0.84), (0.80, 0.20)], 0.14)
    _poly_line(dr, S, [(0.36, 0.20), (0.80, 0.20), (0.80, 0.64)], 0.14)


@icon('PG_UP', 0xE043, 20)             # 翻页列 ︿
def _pg_up(dr, S):
    _poly_line(dr, S, [(0.12, 0.68), (0.50, 0.30), (0.88, 0.68)], 0.13)


@icon('PG_DOWN', 0xE044, 20)           # 翻页列 ﹀
def _pg_down(dr, S):
    _poly_line(dr, S, [(0.12, 0.32), (0.50, 0.70), (0.88, 0.32)], 0.13)


# ── 听筒: iOS 造型, **自绘矢量**(不取用、不嵌入任何 Apple 字形文件) ──────────
# Will 2026-09-23: "听筒icon太丑了，用ios的"。上一版(r3 hs3: 等宽细柄 + 圆头垫)被否。
# 这一版是按 Will 给的 iOS 参考图**拟合出来的参数化几何**(软 IoU 0.937 @42px):
#   · 中线是一段圆弧(圆心 cx,cy, 半径 R, 角度 a0..a1, 单位是 0..1 画布坐标, y 朝下);
#   · 外缘(离圆心远的一侧)半厚恒为 wo —— 手柄背面是一条干净的弧;
#   · 内缘厚度沿弧变化: 两端各有一段"平台"(wp0 = 下端送话筒, wp1 = 上端听筒, 各占 fl 弧比例),
#     经 tr 长的 smoothstep 过渡收到颈部 wn —— 两端鼓成垫、中段细颈, 这就是 iOS 听筒的轮廓;
#   · 两端用半椭圆收口(cap0 / cap1 = 沿切向鼓出的长度) —— 端头是圆的, 不是楔形;
#   · 整体绕 (0.5,0.5) 顺时针转 rot 度, 最后把外接框缩放居中到 [0.02,0.98]
#     (所以墨迹永远占满字形框, 字形框大小 = 图标大小)。
# Hangup icon reuses the same parametric geometry rotated 135 deg.
# _HS_P holds the fitted parametric handset curve constants.
# 🚨 改这些数字前先出 1:1 + 放大预览(`--preview`)用眼睛看 —— 听筒在 23px 下差 0.01 就是另一种形状。
_HS_P = {'cx': 0.7836397241992684, 'cy': 0.34920010382485833, 'R': 0.6367610074244202,
         'a0': 95.73815614841916, 'a1': 164.74760239117114,
         'wo': 0.06373379223035786, 'wn': 0.0931772298129208,
         'wp0': 0.1913836955112045, 'wp1': 0.18010666664333946,
         'fl': 0.13189022277643428, 'tr': 0.14052208970009633,
         'cap0': 0.13463592267596994, 'cap1': 0.15959669900458154,
         'rot': 4.23779353818599}


def _hs_smooth(t):
    t = max(0.0, min(1.0, t))
    return t*t*(3 - 2*t)


def _hs_outline(P, extra_rot=0.0):
    """听筒外轮廓多边形(0..1 坐标)。extra_rot = 在 P['rot'] 之外再顺时针转的角度(挂断 = 135)。"""
    cx, cy, R = P['cx'], P['cy'], P['R']
    a0, a1 = math.radians(P['a0']), math.radians(P['a1'])
    wo, wn, fl, tr = P['wo'], P['wn'], P['fl'], P['tr']
    n = 240
    outer, inner = [], []
    for i in range(n + 1):
        t = i / n
        ang = a0 + (a1 - a0)*t
        e = min(t, 1 - t)                               # 到最近端点的弧比例
        wp = P['wp0'] if t < 0.5 else P['wp1']
        k = 1.0 - _hs_smooth((e - fl)/tr)               # 端部平台 1 -> 颈部 0
        win = wn + (wp - wn)*k
        c, s = math.cos(ang), math.sin(ang)
        outer.append((cx + (R + wo)*c, cy + (R + wo)*s))
        inner.append((cx + (R - win)*c, cy + (R - win)*s))

    def cap(ang, sign, wp, ext):                        # 半椭圆收口: 从外缘转到内缘, 沿切向鼓出 ext
        c, s = math.cos(ang), math.sin(ang)
        tx, ty = -s*sign, c*sign
        rin, rout = R - wp, R + wo
        mid, hr = (rin + rout)/2, (rout - rin)/2
        return [(cx + (mid + hr*math.cos(math.pi*j/32))*c + ext*math.sin(math.pi*j/32)*tx,
                 cy + (mid + hr*math.cos(math.pi*j/32))*s + ext*math.sin(math.pi*j/32)*ty)
                for j in range(1, 32)]

    poly = outer + cap(a1, 1, P['wp1'], P['cap1']) + inner[::-1] + cap(a0, -1, P['wp0'], P['cap0'])[::-1]
    r = math.radians(P.get('rot', 0.0) + extra_rot)
    if r:
        c, s = math.cos(r), math.sin(r)
        poly = [(0.5 + (x - 0.5)*c - (y - 0.5)*s, 0.5 + (x - 0.5)*s + (y - 0.5)*c) for x, y in poly]
    xs = [p[0] for p in poly]
    ys = [p[1] for p in poly]
    sc = 0.96/max(max(xs) - min(xs), max(ys) - min(ys))   # 外接框归一到 [0.02,0.98] 并居中
    ox = 0.5 - (min(xs) + max(xs))/2*sc
    oy = 0.5 - (min(ys) + max(ys))/2*sc
    return [(x*sc + ox, y*sc + oy) for x, y in poly]


def _handset(dr, S, rot=0.0):
    dr.polygon([(x*S, y*S) for x, y in _hs_outline(_HS_P, rot)], fill=255)


# 听筒按用处各烤一档(图标永远 1:1 贴, 不缩放)。字形框 = 占所在圆直径的约 43~52%。
@icon('HANDSET_S', 0xE045, 23)         # 最近通话行内呼叫按钮(圆 44)
def _hs_s(dr, S): _handset(dr, S)


@icon('HANDSET_M', 0xE046, 26)         # 详情号码卡(圆 56) / 联系人卡号码行(圆 48)
def _hs_m(dr, S): _handset(dr, S)


@icon('HANDSET_L', 0xE047, 34)         # 键盘主动作键: 拨号 / 接听(圆 72)
def _hs_l(dr, S): _handset(dr, S)


@icon('HANDSET_END', 0xE048, 36)       # 挂断: 同一听筒再转 135°(横放)
def _hs_end(dr, S): _handset(dr, S, 135.0)


@icon('BKSP', 0xE049, 26)              # 退格 ⌫
def _bksp(dr, S):
    lw = 0.085
    _poly_line(dr, S, [(0.06, 0.50), (0.33, 0.20), (0.94, 0.20), (0.94, 0.80),
                       (0.33, 0.80), (0.06, 0.50)], lw)
    _poly_line(dr, S, [(0.50, 0.37), (0.76, 0.63)], lw)
    _poly_line(dr, S, [(0.76, 0.37), (0.50, 0.63)], lw)


# ── 音源页第 2 页(34px 卡片图标, 和 SRC_* 同档) ─────────────────────────────────────
# Will 2026-09-23: "把电话, 通讯录, 设置, 都作为卡片放第二页"。电话卡直接用 HANDSET_L(34px, 同一个听筒)。
@icon('SRC_CONTACTS', 0xE04A, 34)
def _src_contacts(dr, S):
    """通讯录: 圆环里一个人像(头 + 肩), 肩膀被圆环内沿裁掉 —— iOS 联系人头像的通用造型。"""
    lw = 0.06*S
    dr.ellipse([0.04*S, 0.04*S, 0.96*S, 0.96*S], outline=255, width=int(lw))
    person = Image.new('L', (S, S), 0)
    pd = ImageDraw.Draw(person)
    pd.ellipse([0.35*S, 0.20*S, 0.65*S, 0.50*S], fill=255)                     # 头
    pd.ellipse([0.19*S, 0.56*S, 0.81*S, 1.10*S], fill=255)                     # 肩
    clip = Image.new('L', (S, S), 0)
    ImageDraw.Draw(clip).ellipse([0.04*S + lw*1.6, 0.04*S + lw*1.6, 0.96*S - lw*1.6, 0.96*S - lw*1.6], fill=255)
    person = ImageChops.multiply(person, clip)
    dr.bitmap((0, 0), person, fill=255)


@icon('SRC_SETTINGS', 0xE04B, 34)
def _src_settings(dr, S):
    """设置: 和全界面的设置图标同一个"滑块"造型(GEAR / CAT_SYSTEM), 放大到卡片档。
    ⚠️ 别换成齿轮: 设置在别处都是滑块, 同一个功能两种图标会让人以为是两个东西。"""
    lw = int(0.07*S) or 1
    for y, kx in ((0.22, 0.36), (0.50, 0.66), (0.78, 0.28)):
        dr.line([(0.08*S, y*S), (0.92*S, y*S)], fill=255, width=lw)
        dr.ellipse([(kx-0.10)*S, (y-0.10)*S, (kx+0.10)*S, (y+0.10)*S], fill=255)


# ══ 烘焙 ═══════════════════════════════════════════════════════════════════
def render(name):
    cp, size, fn = ICONS[name]
    im, dr, S = _d(size)
    fn(dr, S)
    return cp, im.resize((size, size), Image.LANCZOS)


def build_block(names):
    """打成一个 SFNT 块: px=0 标记这是图标档。"""
    recs, blob = [], bytearray()
    for n in names:
        cp, im = render(n)
        w, h = im.size
        px = im.tobytes()
        # 去掉四周全透明的边, 让图标尺寸就是墨迹尺寸(版式按它排)
        xs = [x for x in range(w) for y in range(h) if px[y*w+x]]
        ys = [y for y in range(h) for x in range(w) if px[y*w+x]]
        if not xs:
            sys.stderr.write('⚠️ %s 画出来是空的\n' % n); continue
        x0, x1, y0, y1 = min(xs), max(xs)+1, min(ys), max(ys)+1
        cim = im.crop((x0, y0, x1, y1))
        cw, ch = cim.size
        recs.append((cp, cw, ch, 0, 0, cw, len(blob)))
        blob += cim.tobytes()
    recs.sort(key=lambda r: r[0])                 # 运行时二分查找要求按码位升序
    hdr = b'SFNT' + struct.pack('<4I', len(recs), 0, 0, len(blob))   # asc=0 px=0
    tbl = b''.join(struct.pack('<i6hi', cp, w, h, xo, yo, adv, 0, off)
                   for cp, w, h, xo, yo, adv, off in recs)
    return hdr + tbl + bytes(blob), recs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--fnt', default='pcm-next/studio_v3.fnt')
    ap.add_argument('--preview')
    a = ap.parse_args()
    names = list(ICONS)

    if a.preview:
        pad, sc = 10, 6
        cells = [render(n)[1] for n in names]
        W = sum(c.width*sc + pad for c in cells) + pad
        H = max(c.height for c in cells)*sc + pad*2
        out = Image.new('L', (W, H), 0); x = pad
        for c in cells:
            out.paste(c.resize((c.width*sc, c.height*sc), Image.NEAREST), (x, pad)); x += c.width*sc + pad
        out.convert('RGB').save(a.preview)
        print('预览 %s: %s' % (a.preview, ' '.join(names)))
        return

    blk, recs = build_block(names)
    d = open(a.fnt, 'rb').read()
    if d[:4] != b'SFNM':
        sys.stderr.write('⛔ %s 不是 SFNM 多档字库\n' % a.fnt); sys.exit(1)
    n = struct.unpack('<I', d[4:8])[0]
    offs = list(struct.unpack('<%dI' % n, d[8:8+4*n]))
    # 已经有图标档就先摘掉(px==0), 免得重复追加
    keep = []
    for o in offs:
        px = struct.unpack('<I', d[o+12:o+16])[0]
        end = o + 20 + struct.unpack('<I', d[o+4:o+8])[0]*20 + struct.unpack('<I', d[o+16:o+20])[0]
        if px != 0: keep.append(d[o:end])
    blocks = keep + [blk]
    # 🚨 2026-09-20 **每块必须 4 字节对齐** —— 和 bake_font.py 里同一条理由:
    #   gfx.c 把"块起点+20"直接转成 SFontGlyph*(内含 32 位字段), SH-4 上未对齐 = SIGBUS。
    #   这个脚本是**重写整个 SFNM 索引**的, 所以即使 bake_font.py 那边补齐了,
    #   这里不补一样会把所有档重新推歪。(本次台架崩就是这么来的。)
    def _pad4(n): return (4 - (n & 3)) & 3
    idx_len = 8 + 4*len(blocks)
    idx_len += _pad4(idx_len)
    cur, noffs, padded = idx_len, [], []
    for b in blocks:
        noffs.append(cur); pad = _pad4(len(b))
        padded.append(b + b'\0'*pad); cur += len(b) + pad
    out = b'SFNM' + struct.pack('<I', len(blocks)) + b''.join(struct.pack('<I', o) for o in noffs)
    out += b'\0' * (idx_len - len(out))
    out += b''.join(padded)
    for i, o in enumerate(noffs):
        assert o % 4 == 0, '档 %d 偏移 %d 没对齐' % (i, o)
    open(a.fnt, 'wb').write(out)
    print('图标档: %d 个图标, %d 字节' % (len(recs), len(blk)))
    for cp, w, h, _xo, _yo, _adv, _off in recs:
        print('   U+%04X  %dx%d' % (cp, w, h))
    print('%s: %d 档, 合计 %.2f MB' % (a.fnt, len(blocks), len(out)/1048576.0))


if __name__ == '__main__':
    main()
