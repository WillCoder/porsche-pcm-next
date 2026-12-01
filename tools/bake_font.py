#!/usr/bin/env python3
"""tools/bake_font.py — Bake anti-aliased multi-strike bitmap font (.fnt) for PCM Next UI.

Pre-rasterizes TrueType fonts into grayscale alpha bitmaps for low-overhead
rendering without requiring a runtime TTF engine.
"""
import sys, os, argparse, struct
from PIL import Image, ImageDraw, ImageFont

# 场景里会出现的字符集。汉字按需加(CJK 全集太大, 只烤用得到的)。
ASCII = ''.join(chr(c) for c in range(0x20, 0x7f))
CJK = (
    # 标点/符号(· 是分隔符, 到处在用)
    "·—…、。，：；？！《》（）℃°"
    # 通用 UI
    "蓝牙音频播放暂停上下曲目排序媒体选项设置返回确定取消关闭开启连接断开择机旋钮进入按压确认更多空"
    "首页音源收音电话导航信息车辆系统时间日期"
    # 状态/提示 + 系统会说的话(toast/对话框用字, 缺一个就露空框)
    "正在中已无未搜索列表当前无线设备名称电量信号强度"
    "这那面还做完成失败错误请稍候重试成功保存加载启动关机"
    "支持可用不可用第次个页项条最新旧同步等待准备就绪"
    "静音最大小声调节亮度屏幕"
    # 电台
    "频道存储自动预设波段立体声路况"
    # 常见歌名字(示例内容用)
    "扒伪黄帝新装的了是我你他她们不在有和就人都一个啊哦呀吧吗呢么什怎样好可以能会要想说看听走来去"
)

def scan_source_chars():
    """从 studio/ 的源码里扫出所有出现在字符串字面量里的汉字。
    ⚠️ 这条是必须的: 靠手写字符集猜"要哪些字"必然漏(2026-07-17 亲历:
    toast "这个页面还没做" 只有"个页"在库里, 屏幕上就剩两个字, 查了半天)。
    现在改成 —— 代码里写了什么字, 就烤什么字。"""
    import glob, re, os
    chars = set()
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    for f in glob.glob(os.path.join(root, '**', '*.c'), recursive=True) + \
             glob.glob(os.path.join(root, '**', '*.h'), recursive=True):
        if 'bake_' in f: continue
        try:
            src = open(f, encoding='utf-8', errors='ignore').read()
        except Exception:
            continue
        for lit in re.findall(r'"((?:[^"\\]|\\.)*)"', src):
            for ch in lit:
                if '\u4e00' <= ch <= '\u9fff' or ch in '·—…、。，：；？！《》（）℃°':
                    chars.add(ch)
    return ''.join(sorted(chars))

def font_cmap(path, face_index=0):
    """字体文件的 cmap 表里映射到字形的全部码位(format 12 优先, 否则 format 4)。本机没有 fontTools, 自带最小解析器。
    ★2026-09-24 给 --charset font-all 用: Will "既然有 2GB, 搞个完整字库" —— 字体里有的字全烤, 不再手挑字符集。"""
    import struct
    d = open(path, 'rb').read()
    base = 0
    if d[:4] == b'ttcf':
        base = struct.unpack('>I', d[12 + 4*face_index:16 + 4*face_index])[0]
    ntab = struct.unpack('>H', d[base+4:base+6])[0]
    tabs = {}
    for i in range(ntab):
        tag, _, off, ln = struct.unpack('>4sIII', d[base+12+16*i:base+28+16*i])
        tabs[tag] = (off, ln)
    off, _ = tabs[b'cmap']
    n = struct.unpack('>H', d[off+2:off+4])[0]
    subs = []
    for i in range(n):
        pid, eid, so = struct.unpack('>HHI', d[off+4+8*i:off+12+8*i])
        subs.append((struct.unpack('>H', d[off+so:off+so+2])[0], off + so))
    cps = set()
    f12 = [a for f, a in subs if f == 12]
    if f12:
        a = f12[0]
        ng = struct.unpack('>I', d[a+12:a+16])[0]
        for g in range(ng):
            c0, c1, gid = struct.unpack('>III', d[a+16+12*g:a+28+12*g])
            for c in range(c0, c1 + 1):
                if gid + (c - c0): cps.add(c)
        return cps
    a = [a for f, a in subs if f == 4][0]
    segx2 = struct.unpack('>H', d[a+6:a+8])[0]; seg = segx2 // 2
    ends = struct.unpack('>%dH' % seg, d[a+14:a+14+segx2])
    starts = struct.unpack('>%dH' % seg, d[a+16+segx2:a+16+2*segx2])
    for i in range(seg):
        for c in range(starts[i], ends[i] + 1):
            if c != 0xFFFF: cps.add(c)
    return cps


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--body-font', default='/System/Library/Fonts/Supplemental/Arial Unicode.ttf')
    ap.add_argument('--body-px', type=int, default=22)
    ap.add_argument('--face-index', type=int, default=0,
                    help='.ttc 里第几个字面(PingFang.ttc: 3=SC Regular, 7=SC Medium)')
    ap.add_argument('--weight', default='',
                    help='可变字体的命名字重, 例 Medium。**思源黑体可变版默认是 Thin(100),\n                          不指定就会烘出发丝一样细的字**')
    ap.add_argument('--extra', default='')
    ap.add_argument('--charset', default='',
                    help='额外字符集: gb2312-1 = GB2312 一级字(3755, 覆盖现代中文约 99.7%% 用字), '
                         'gb2312 = 一级+二级(6763), cjk = 全部 U+4E00..U+9FFF(20992, **别用**)')
    ap.add_argument('--alt-font', action='append', default=[], metavar='PATH:CHARSET[:FACE]',
                    help='副字体(可重复): CHARSET(同 --charset 的名字, 可用 + 取并集)里的字**收进字库**, '
                         '其中主字体 cmap 里没有的, 从 PATH 按同一 px / 同一字重光栅化; 主字体有的仍用主字体(汉字风格不混)。'
                         '副字体里也没有的码位不收(cmap + .notdef 两道闸)。CHARSET 里的 font-all 指**这个副字体**的 cmap。'
                         'FACE = .ttc 里第几个字面(同 --face-index, 不写 = 0); 静态字面套不上字重, 按字面本身的字重烤(会打印)。'
                         '例: --alt-font references/fonts/NotoSansKR-var.ttf:hangul')
    ap.add_argument('--bin', help='输出二进制字库(运行时加载), 不走 stdout')
    ap.add_argument('--supplement', action='store_true',
                    help='★2026-09-28 烤**补充字库**(magic SFNK, 例: 韩文 studio_v3_ko.fnt): 只收 --charset / --alt-font / --extra '
                         '点名的字(不收 ASCII / 内建常用字 / 源码扫描出来的字), 运行时挂在基础字库同 px 的档后面'
                         '(gfx.c gfx_font_use_supp, 加载见 platform/font_ko.c)。要配 --sizes + --bin, 不追加图标档。')
    ap.add_argument('--sizes', default='',
                    help='多档字号(逗号分隔)。每档 px[:子集][@字重], 字重可数字(450)可名字(Medium)。'
                         '"px" = 全字符集, '
                         '"px:ascii" = 只烤 ASCII, "px:digits" = 只烤数字和常用标点。'
                         '例: "12,16,24,40:ascii,72:digits"。'
                         '给了就烤 SFNM 多档格式; 不给 = 单档(--body-px)。')

    a = ap.parse_args()

    def _apply_weight(f, w):
        """字重可以是**名字**(Medium)也可以是**数字**(450)。
        🚨 数字很重要: Will 说"稍微有一点点粗"时, 要的是 500->450 这种半档,
           而命名字重只有 100/200/.../900, 跳一档(Medium->Regular)往往过头。"""
        if not w: return
        w = str(w).strip()
        if not w: return
        try:
            f.set_variation_by_axes([float(w)])
        except (ValueError, TypeError):
            f.set_variation_by_name(w)

    def charset_chars(name, font_path=None, face_index=0):
        """🚨 为什么需要它: 曲名/歌手是**任意中文**, 手挑字符集必漏。
        漏掉的会渲成占位框 —— 诚实, 但要尽量少。
        ★2026-09-24 支持用 '+' 取并集(例 gb2312+big5-1+trad-gb+punct-zh):
          09-19 收字阶时只烤了 gb2312(纯简体), 台架真屏上繁体曲名 "也許不易(電影…)" 的 許/電 出了方框。
          · big5-1   = Big5 一级常用字(首字节 0xA4..0xC6, 5401 字, 台湾常用繁体)
          · trad-gb  = GB2312 汉字的繁体对应字(冻结字表 pcm-next/tools/charsets/trad_of_gb2312.txt, 含港式写法)
          · punct-zh = 弯引号 / 书名号 / 波浪号(以前任何一档都没有, 曲名里常见)
        ★2026-09-26 · hangul = 韩文谚文音节 U+AC00..U+D7A3(11172, 现代韩文全部音节)+ 兼容字母 U+3131..U+318E 去掉 U+3164(93, ㅋㅋ / ㅠㅠ 这类单独字母)。
          NotoSansSC 没有谚文音节 ⇒ 要配 --alt-font NotoSansKR-var.ttf:hangul。
          ⚠️ U+3164 故意**不收**(评审 hangul ⑦): 它是 HANGUL FILLER(韩文填充符), 不是字母 —— Unicode 把它列为 Default_Ignorable,
          规定默认不显示。收进来是一个没墨迹、却有 11/15/22px 宽的空白字形(只有 NotoSansKR 有, 主字体没有),
          曲名里夹一个就平白空出一段; 不收 = 运行时画空心占位框(和其它字库里没有的字一样, 看得见、不假装)。
          联系人名字两种都判"画不出"(空白字形不算可绘), 没有差别。正确做法是运行时把 Default_Ignorable 码位当零宽跳过(后续项, 没做)。
          ⚠️ 故意**不收** U+1100..U+11FF 组合字母(NFD 分解形): 运行时逐码位贴图、没有字形组合(shaping),
          组合字母单独画出来是 初声 / 中声 / 终声 各占一格的碎片(实测 "봄날" 的 NFD 画成 6 格残片), 不比方框好认;
          要支持 NFD 该在运行时把 L+V(+T) 按 Unicode 算法合成音节(11172 个音节都在库里), 不是烤这 256 个字形。
        font_path: 'font-all' 取**哪一个字体**的 cmap(副字体的字集要按副字体自己算); 不给 = 主字体。
        🚨 未知名字**直接失败退出**(以前只警告一句、退出码 0, bake_v3.sh 的 set -e 拦不住, 烤出一个缺字的字库还全是绿灯)。"""
        out = []
        for one in [x for x in name.split('+') if x]:
            if one in ('gb2312-1', 'gb2312'):
                lo, hi = 0xB0, (0xD7 if one == 'gb2312-1' else 0xF7)
                for b1 in range(lo, hi + 1):
                    for b2 in range(0xA1, 0xFF):
                        try:
                            ch = bytes([b1, b2]).decode('gb2312')
                        except Exception:
                            continue
                        if '\u4e00' <= ch <= '\u9fff':
                            out.append(ch)
            elif one == 'big5-1':
                for b1 in range(0xA4, 0xC7):
                    for b2 in list(range(0x40, 0x7F)) + list(range(0xA1, 0xFF)):
                        try:
                            ch = bytes([b1, b2]).decode('big5')
                        except Exception:
                            continue
                        if '\u4e00' <= ch <= '\u9fff':
                            out.append(ch)
            elif one == 'trad-gb':
                fn = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'charsets', 'trad_of_gb2312.txt')
                for ln in open(fn, encoding='utf-8'):
                    ln = ln.rstrip('\n')
                    if ln and not ln.startswith('#'):
                        out.append(ln)
            elif one == 'punct-zh':
                out.extend('\u201c\u201d\u2018\u2019\u300c\u300d\u300e\u300f\u3008\u3009\uff5e')   # “”‘’「」『』〈〉～
            elif one == 'cjk':
                out.extend(chr(c) for c in range(0x4e00, 0xa000))
            elif one == 'hangul':
                out.extend(chr(c) for c in range(0xAC00, 0xD7A4))     # 가..힣 11172
                out.extend(chr(c) for c in range(0x3131, 0x318F) if c != 0x3164)   # ㄱ..ㆎ 93(U+3164 填充符不收, 见上)
            elif one == 'font-all':
                # 字体 cmap 里的全部**可见**码位: 去掉控制字符 / 代理区 / 私用区(E000–F8FF 归图标档, bake_icons.py; 平面 15/16 也是私用)。
                # NotoSansSC: 简繁汉字 20976 + 扩展 A 6582 + 日文假名全套 + 拉丁 / 希腊 / 西里尔基本字符 + 扩展 B~F 里
                #   《通用规范汉字表》的人名用字(𬇕 𫓧 𬬭 …, 评审 wf_5485e328: 运行时 UTF-8 四字节和 int 码位都支持), 共约 3 万(没有韩文谚文)。
                fp = font_path or a.body_font
                for c in sorted(font_cmap(fp, face_index if font_path else a.face_index)):
                    if c < 0x20 or 0x7f <= c < 0xa0 or 0xd800 <= c <= 0xf8ff or c >= 0xf0000:
                        continue
                    out.append(chr(c))
            else:
                sys.stderr.write('‼️ 未知 --charset %s (有: gb2312-1 gb2312 big5-1 trad-gb punct-zh hangul font-all cjk)\n' % one)
                sys.exit(1)
        return ''.join(out)

    if a.supplement and not (a.bin and a.sizes):
        sys.stderr.write('‼️ --supplement 要配 --sizes 和 --bin(补充字库只有多档二进制这一种格式)\n'); sys.exit(1)
    # ★2026-09-28 补充字库只收点名的字: 基础字库里已有的 ASCII / 常用字 / 源码用字不重复烤(运行时只在基础档查不到时才查补充档)
    src_chars = '' if a.supplement else scan_source_chars()
    cs_chars = charset_chars(a.charset)
    if cs_chars:
        sys.stderr.write('字符集 %s: %d 个汉字\n' % (a.charset, len(cs_chars)))
    # ---- ★2026-09-26 副字体(--alt-font PATH:CHARSET) ----
    # Will: "可以下载韩文字库" —— NotoSansSC 没有谚文音节, 韩文歌名 / 歌手 / 联系人全是方框。
    # 规则: CHARSET 里的字收进字库; **主字体 cmap 里有的仍用主字体**(不让同一个汉字 / 假名在两种字形之间跳),
    #   主字体没有、副字体有的 → 副字体按同一 px / 同一字重光栅化; 两边都没有的不收(不塞 .notdef 方框)。
    # 两套字体同源(思源黑体 / Noto Sans CJK 的 SC 与 KR 区域版)时纵向度量一致; 不一致时按 ascent 差把字形挪回主字体的基线(见 bake_one)。
    ALTS = []          # [(path, 字集名, cmap, 字面序号)]
    route = {}         # 码位 -> ALTS 下标(只收"主字体没有、副字体有"的)
    alt_chars = []
    if a.alt_font:
        main_cmap = font_cmap(a.body_font, a.face_index)
        for spec in a.alt_font:
            if ':' not in spec:
                sys.stderr.write('‼️ --alt-font 要写成 PATH:CHARSET[:字面序号], 收到 %r\n' % spec); sys.exit(1)
            # PATH:CHARSET[:FACE] —— FACE = .ttc 里第几个字面(同 --face-index), 不写 = 0。字集名里没有 ':' 也不会是纯数字,
            #   所以"最后一段是纯数字"就是字面序号; 路径里带 ':' 也不会被拆错(从右边拆)。
            parts = spec.rsplit(':', 2)
            if len(parts) == 3 and parts[2].isascii() and parts[2].isdigit():   # '²'.isdigit() 也是真, int() 会炸
                path, cs, face = parts[0], parts[1], int(parts[2])
            else:
                (path, cs), face = spec.rsplit(':', 1), 0
            if not os.path.isfile(path):
                sys.stderr.write('‼️ 副字体文件不存在: %s\n' % path); sys.exit(1)
            with open(path, 'rb') as fh:
                head = fh.read(12)
            nfaces = struct.unpack('>I', head[8:12])[0] if head[:4] == b'ttcf' and len(head) == 12 else 1
            if face >= nfaces:
                sys.stderr.write('‼️ 副字体 %s 只有 %d 个字面(序号 0..%d), 要的是第 %d 个\n' % (path, nfaces, nfaces - 1, face))
                sys.exit(1)
            cmap = font_cmap(path, face)
            want = []; wseen = set()
            for ch in charset_chars(cs, path, face):     # 未知字集名在里面 sys.exit(1)
                if ch not in wseen: wseen.add(ch); want.append(ch)
            if not want:
                sys.stderr.write('‼️ --alt-font %s: 字集 %r 是空的\n' % (path, cs)); sys.exit(1)
            n_main = n_alt = n_none = 0
            for ch in want:
                c = ord(ch)
                if c in main_cmap:
                    n_main += 1; alt_chars.append(ch)
                elif c in route:
                    alt_chars.append(ch)              # 前一个副字体已经认领
                elif c in cmap:
                    route[c] = len(ALTS); n_alt += 1; alt_chars.append(ch)
                else:
                    n_none += 1
            ALTS.append((path, cs, cmap, face))
            sys.stderr.write('副字体 %s%s [%s]: %d 字 = 主字体已有 %d(仍用主字体) + 副字体出 %d + 两边都没有 %d(不收)\n'
                             % (os.path.basename(path), ('#%d' % face) if nfaces > 1 else '', cs,
                                len(want), n_main, n_alt, n_none))
    chars = []
    seen = set()
    for ch in ('' if a.supplement else ASCII + CJK) + src_chars + cs_chars + ''.join(alt_chars) + a.extra:
        if ch not in seen:
            seen.add(ch); chars.append(ch)
    if not chars:
        sys.stderr.write('‼️ 一个字都没有(--supplement 要用 --charset / --alt-font / --extra 点名收哪些字)\n'); sys.exit(1)

    chars.sort(key=ord)          # 按 codepoint 升序 -> 运行时可二分查找

    # ★★2026-09-19 **每档可以有自己的字符集。**
    # 这是"收字阶"能塞进 7MB 缓冲的关键: 全 gb2312 的一档成本 ≈ 字形数×0.97×px²,
    # 24px 就要 3.8MB, 所以全字集最多只装得下 3 档。而大字号**根本不需要全字集** ——
    # 72px 只画收音机频率(数字和小数点), 40px 只画电话号码/配对码。
    # 于是 72px 档从 3.4MB 降到 0.08MB, 白赚两个档位。
    SUBSETS = {
        'ascii':  ''.join(chr(c) for c in range(0x20, 0x7f)),
        # 'H' 不是用来显示的 —— 它是 gfx_cap_y / gfx_cap_bottom 的**大写字高基准字形**。
        # 少了它, 那两个函数会静默退回近似值, 表现成"单位/标签错位"(2026-09-19 踩过)。
        'digits': '0123456789.:%+-/ H',
    }
    def bake_one(px, subset=None, wght=None):
        """按 px 光栅化整套字符, 返回 (asc, glyphs, blob)。
        🚨 **为什么要按目标字号分别烤, 而不是烤一档再缩**(2026-09-19 Will 指出"字糊了"):
          原来只烤 24px, 而界面正文全在 **12~16px** = 缩到 **0.50~0.62 倍**。
          汉字一个字十几二十笔, 24px 下笔画本来就 1~2px、缝隙 1px;
          缩一半之后**笔画和缝隙一起变成半个像素**, 面积平均出来就是一团灰。
          拉丁字母两三笔, 缩了还认得出 —— 所以"Track"看着还行、汉字发虚。
          **这在物理上不可解**: 24px 的字模里没有 12px 需要的信息, 换什么滤波都没用。
          正解是让光栅器在目标字号上直接排版(它会把笔画对齐到像素网格)。"""
        f = ImageFont.truetype(a.body_font, px, index=a.face_index)
        _apply_weight(f, wght if wght is not None else a.weight)
        asc_, _ = f.getmetrics()
        gl = []; bl = bytearray()
        use = chars if subset is None else [c for c in chars if c in subset]
        # ★2026-09-24 .notdef 闸: 字体里没有的码位, PIL 会光栅化出一个"缺字方框"(.notdef), 看着像个真字形。
        #   收进表里, 运行时就以为"有这个字", 画出一个我们自己都不认的框(还挡掉了回退)。
        #   参照: U+9FFF 在 NotoSansSC 里没有(工作流 wf_2c88a849-ee9 解 cmap 核过)。尺寸 + 字节都一样就不收。
        try:
            nd = f.getmask('\u9fff', mode='L'); nd_key = (nd.size, bytes(nd))
        except Exception as e:
            # ★2026-09-26 探针失败 = .notdef 闸悄悄关掉, 缺字方框会被当成真字形收进去 ⇒ 不许吞, 直接退出(副字体同一条规矩)
            sys.exit('‼️ 主字体 .notdef 探针(U+9FFF)光栅化失败, .notdef 闸没法工作: %r' % (e,))
        # ★2026-09-26 副字体: 同一 px、同一字重各开一份。每个副字体有**自己的** .notdef 参照(取它 cmap 里没有的码位),
        #   dy = 主字体 ascent - 副字体 ascent: PIL 的 getbbox 纵坐标从**本字体**的 ascent 线量起, 两边 ascent 不同时
        #   要挪这么多才落在同一条基线上(Noto Sans SC / KR 在 12/16/24 × Medium / 450 下 ascent 相同, dy = 0)。
        #   ★字面序号(PATH:CHARSET:N): 可变字体照常套字重; **静态字面**(.ttc 里一个字重一个字面, 例 AppleSDGothicNeo.ttc)
        #   套不上字重(PIL 报 OSError), 字重由选哪个字面决定 —— 明说一句, 不假装套上了。
        alt_f = []
        for path, cs, cmap, face in ALTS:
            fa = ImageFont.truetype(path, px, index=face)
            want_w = wght if wght is not None else a.weight
            try:
                fa.get_variation_axes(); is_var = True
            except OSError:
                is_var = False
            if is_var:
                _apply_weight(fa, want_w)
            elif want_w:
                sys.stderr.write('  %dpx 副字体 %s#%d 是静态字面(%s), 字重 %s 套不上, 按字面本身的字重烤\n'
                                 % (px, os.path.basename(path), face, ' '.join(fa.getname()), want_w))
            aasc, _ = fa.getmetrics()
            # .notdef 参照: 取一个副字体 cmap 里**没有**的码位光栅化出来的"缺字方框"。
            #   🚨 评审 hangul ⑨: 以前取不到(探针码位全在 cmap 里 / 光栅化抛异常)时 akey = None, 这道闸就**悄悄关了**,
            #   副字体里没有的字会以方框的样子收进字库、还挡掉运行时回退。⇒ 取不到就报错退出, 不烤。
            probe = next((c for c in (0x9FFF, 0x0378, 0xFFFE, 0x10FFFD) if c not in cmap), None)
            if probe is None:
                sys.stderr.write('‼️ 副字体 %s: 探针码位 U+9FFF / U+0378 / U+FFFE / U+10FFFD 全在它的 cmap 里, '
                                 '取不到 .notdef 参照 —— 缺字闸没法开, 不烤\n' % path)
                sys.exit(1)
            try:
                m = fa.getmask(chr(probe), mode='L'); akey = (m.size, bytes(m))
            except Exception as e:
                sys.stderr.write('‼️ 副字体 %s: 光栅化 .notdef 参照(U+%04X)失败: %s —— 缺字闸没法开, 不烤\n' % (path, probe, e))
                sys.exit(1)
            if aasc != asc_:
                sys.stderr.write('  %dpx 副字体 %s: ascent %d ≠ 主字体 %d, 字形纵向挪 %+d 对齐基线\n'
                                 % (px, os.path.basename(path), aasc, asc_, asc_ - aasc))
            alt_f.append((fa, akey, asc_ - aasc))
        n_alt = [0] * len(ALTS)
        n_notdef = 0
        for ch in use:
            k = route.get(ord(ch)) if alt_f else None
            if k is None:
                fu, key, dy = f, nd_key, 0
            else:
                fu, key, dy = alt_f[k]
            try: mask = fu.getmask(ch, mode='L')
            except Exception: continue
            if key and ord(ch) > 0x7f and (mask.size, bytes(mask)) == key:
                n_notdef += 1; continue
            w, h = mask.size
            bbox = fu.getbbox(ch); adv = int(fu.getlength(ch))
            xo = bbox[0] if bbox else 0
            yo = (bbox[1] if bbox else 0) + dy
            gl.append((ord(ch), w, h, xo, yo, adv, len(bl)))
            bl += bytes(mask) if w and h else b''
            if k is not None: n_alt[k] += 1
        if n_notdef:
            sys.stderr.write('⚠ %dpx: %d 个码位字体里没有(和 .notdef 方框逐字节相同), 没收\n' % (px, n_notdef))
        for k, (path, cs, _c, _f) in enumerate(ALTS):
            if n_alt[k]:
                sys.stderr.write('  %dpx: %d 字形来自副字体 %s [%s]\n' % (px, n_alt[k], os.path.basename(path), cs))
        return asc_, gl, bl

    if a.weight: sys.stderr.write('可变字重 -> %s\n' % a.weight)

    # ---- --bin: 输出运行时可加载的二进制字库 ----
    # 为什么要它: 字库占了 SH4 二进制的 211KB/263KB, 而它很少变。拆出去之后
    # 改代码只推 ~52KB(串口 2.5 分钟), 字库只推一次 —— 迭代成本降 5 倍。
    # 布局(全部小端, 与 SFontGlyph 的 C 结构逐字节一致):
    #   magic "SFNT" | u32 ng | u32 asc | u32 px | u32 datalen
    #   ng × 20 字节: i32 cp, i16 w,h,xo,yo,adv, i16 pad, i32 off
    #   datalen 字节覆盖数据
    # ---- --sizes: 多档(SFNM) ----
    # 布局: magic "SFNM" | u32 nstrike | nstrike × u32 每档 SFNT 块在文件里的偏移
    #       然后是 nstrike 个**完整的 SFNT 块**(运行时复用同一个单档解析器)。
    # 运行时按目标字号挑**最近的一档**再做最小缩放 —— 见 gfx.c 的 gfx_pick_strike。
    if a.bin and a.sizes:
        import struct as _st
        specs = []
        for tok in a.sizes.split(','):
            tok = tok.strip()
            if not tok: continue
            # px[:子集][@字重]  例: 16@450 / 40:ascii / 72:digits@350
            wght = None
            if '@' in tok:
                tok, wght = tok.split('@', 1); tok = tok.strip(); wght = wght.strip()
            if ':' in tok:
                pxs_, sub = tok.split(':', 1)
                sub = sub.strip()
                if sub not in SUBSETS:
                    sys.stderr.write('‼️ 未知子集 %s (只有 %s)\n' % (sub, '/'.join(SUBSETS)))
                    sys.exit(1)             # 以前是 return(退出码 0): 不写文件, 后面照样给旧字库追加图标、全是绿灯
                specs.append((int(pxs_), set(SUBSETS[sub]), sub, wght))
            else:
                specs.append((int(tok), None, '全', wght))
        specs.sort(key=lambda t: t[0])
        pxs = [t[0] for t in specs]
        blocks = []
        for px, sub, subname, wght in specs:
            asc_, gl, bl = bake_one(px, sub, wght)
            hdr = b'SFNT' + _st.pack('<4I', len(gl), asc_, px, len(bl))
            tbl = b''.join(_st.pack('<i6hi', cp,w,h,xo,yo,adv,0,off) for cp,w,h,xo,yo,adv,off in gl)
            blocks.append(hdr + tbl + bytes(bl))
            sys.stderr.write("  档 %2dpx [%s] 字重%s: %d 字形, %.2f MB\n"
                             % (px, subname, wght if wght else (a.weight or '默认'),
                                len(gl), len(blocks[-1])/1048576.0))
        # 🚨 2026-09-20 **每个 SFNT 块必须落在 4 字节边界上。**
        #   运行时 gfx.c 是 `(SFontGlyph*)(块起点+20)` 直接转指针的, 而该结构里有 32 位字段。
        #   x86 读未对齐地址无所谓, **SH-4 直接 SIGBUS** —— 台架上表现为 studio 一离开
        #   splash 进第一个真页就静默退出(见 ‼️[安全网] 收到信号 10)。块长度是任意的,
        #   所以不补齐的话 3/4 的概率歪掉。索引头 8+4n 也要一起对齐。
        #   ⚠️ 这里补齐了**不等于安全** —— gfx.c 里还有一道硬闸会拒收歪掉的档, 两边都得在。
        def _pad4(n): return (4 - (n & 3)) & 3
        idx_len = 8 + 4*len(blocks)
        idx_len += _pad4(idx_len)
        offs = []; cur = idx_len; padded = []
        for b in blocks:
            offs.append(cur)
            pad = _pad4(len(b))
            padded.append(b + b'\0'*pad)
            cur += len(b) + pad
        # ★2026-09-28 补充字库 magic = SFNK(布局和 SFNM 逐字节同构): 明确标记"这是补充档" ——
        #   基础字库加载器(gfx_font_use_blob)不认它(误放到基础库路径上不会被当成一份只有韩文的字库收下),
        #   补充库加载器(gfx_font_use_supp)也不认 SFNM(误把基础库拷成补充库路径不会被挂上)。
        magic = b'SFNK' if a.supplement else b'SFNM'
        out = magic + _st.pack('<I', len(blocks)) + b''.join(_st.pack('<I', o) for o in offs)
        out += b'\0' * (idx_len - len(out))
        out += b''.join(padded)
        for i, o in enumerate(offs):
            assert o % 4 == 0, "档 %d 偏移 %d 没对齐" % (i, o)
        open(a.bin,'wb').write(out)
        sys.stderr.write("wrote %s%s: %d 档 %s, 合计 %.2f MB\n"
                         % (a.bin, ' (补充字库 SFNK)' if a.supplement else '', len(pxs), pxs, len(out)/1048576.0))
        return

    # 单档(--body-px)只在不走 --sizes 时才烤(★2026-09-26 以前放在 --sizes 分支前面无条件先烤一遍 22px 全字集、烤完就扔,
    #   白占约 27~30% 的烤制时间(两次实测 24.8s -> 17.6s、29.4s -> 21.4s, 绝对秒数随机器负载变); 输出逐字节不变)。
    asc, glyphs, blob = bake_one(a.body_px)
    if a.bin:
        import struct as _st
        hdr = b'SFNT' + _st.pack('<4I', len(glyphs), asc, a.body_px, len(blob))
        tbl = b''.join(_st.pack('<i6hi', cp, w, h, xo, yo, adv, 0, off)
                       for cp,w,h,xo,yo,adv,off in glyphs)
        open(a.bin,'wb').write(hdr + tbl + bytes(blob))
        sys.stderr.write("wrote %s: %d 字形, 表 %d B, 数据 %d B, 合计 %d B\n"
                         % (a.bin, len(glyphs), len(tbl), len(blob), len(hdr)+len(tbl)+len(blob)))
        return

    out = sys.stdout
    out.write("/* 自动生成: pcm-next/tools/bake_font.py | 正文=%s@%dpx | %d 字形 */\n"
              % (a.body_font.split('/')[-1], a.body_px, len(glyphs)))
    out.write("#ifndef STUDIO_FONT_H\n#define STUDIO_FONT_H\n\n")
    out.write("#define SFONT_ASC %d\n#define SFONT_PX %d\n" % (asc, a.body_px))
    out.write("#define SFONT_NG %d\n\n" % len(glyphs))
    out.write("typedef struct { int cp; short w,h,xo,yo,adv; int off; } SFontGlyph;\n")
    out.write("static const SFontGlyph SFONT_G[SFONT_NG]={\n")
    for cp,w,h,xo,yo,adv,off in glyphs:
        out.write(" {%d,%d,%d,%d,%d,%d,%d},\n" % (cp,w,h,xo,yo,adv,off))
    out.write("};\n\n")
    out.write("static const unsigned char SFONT_DATA[%d]={" % max(len(blob),1))
    out.write(','.join(str(b) for b in blob) if blob else '0')
    out.write("};\n\n#endif\n")
    sys.stderr.write("baked %d glyphs (%d 个来自源码扫描), %d bytes\n" % (len(glyphs), len(src_chars), len(blob)))

if __name__ == '__main__':
    main()

# Note: --weight Medium (450-500) is recommended for variable Noto Sans fonts on dark UI backgrounds.
