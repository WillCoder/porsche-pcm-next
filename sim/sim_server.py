#!/usr/bin/env python3
"""sim/sim_server.py — PCM Next Simulator Console (browser preview + touch/knob/state panel)

Run:
  ./sim/build.sh && ./build/pcm_next_sim &
  python3 sim/sim_server.py            # open http://localhost:8770
"""
import subprocess
import http.server, socketserver, json, os, struct, zlib, time, hashlib

RUN = "/tmp/pcm_next_sim"
PORT = 8770

# Event types (aligned with ui/sys/pcm_sys.h)
EV_ROTARY, EV_KEY_DOWN, EV_KEY_UP, EV_TOUCH_DOWN, EV_TOUCH_UP = 1, 2, 3, 4, 5

_alive_cache = [0.0, True]
def renderer_alive():
    now = time.time()
    if now - _alive_cache[0] < 0.5: return _alive_cache[1]
    _alive_cache[0] = now; _alive_cache[1] = _renderer_alive()
    return _alive_cache[1]

def _renderer_alive():
    try:
        return subprocess.run(["pgrep", "-x", "pcm_next_sim"],
                              capture_output=True).returncode == 0
    except Exception:
        return True

def ppm_to_png():
    try:
        d = open(os.path.join(RUN, "frame.ppm"), "rb").read()
    except Exception:
        return None
    if not d.startswith(b"P6"):
        return None
    try:
        parts = d.split(b"\n", 3)
        w, h = map(int, parts[1].split())
        rgb = parts[3][:w*h*3]
        if len(rgb) < w*h*3:
            return None
    except Exception:
        return None
    raw = b"".join(b"\x00" + rgb[y*w*3:(y+1)*w*3] for y in range(h))
    def chunk(tag, data):
        c = tag + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xffffffff)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 1))
            + chunk(b"IEND", b""))

def push_event(t, which=0, arg=0, x=0, y=0):
    os.makedirs(RUN, exist_ok=True)
    with open(os.path.join(RUN, "events"), "a") as f:
        f.write("%d %d %d %d %d\n" % (t, which, arg, x, y))

SIM_CALL = "/tmp/pcm_next_sim/sim_call"
def write_sim_call(d):
    """Simulate incoming/active call list state atomically."""
    try: st = int(d.get("st", 0))
    except Exception: st = 0
    num = str(d.get("num") or "").strip()[:30] or "5550101"
    name = str(d.get("name") or "").strip()[:60]
    if st == -1:   txt = "nostate\n"
    elif st == -2: txt = "drop %d\n" % time.time_ns()
    elif st <= 0:  txt = "0\n"
    else:          txt = "%d\n%s\n" % (st, num) + (name + "\n" if name else "")
    os.makedirs(RUN, exist_ok=True)
    tmp = SIM_CALL + ".tmp"
    with open(tmp, "w") as f: f.write(txt)
    os.replace(tmp, SIM_CALL)

def write_state(d):
    os.makedirs(RUN, exist_ok=True)
    tmp = os.path.join(RUN, ".state.tmp")
    with open(tmp, "w") as f:
        json.dump(d, f, ensure_ascii=False)
    os.replace(tmp, os.path.join(RUN, "state.json"))


PAGE = r"""<!doctype html><html lang=zh-CN><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>PCM Next Simulator</title>
<style>
/* ============================================================================
   PCM Studio 控制台 —— 版式规格 v2 (2026-09-19 重做)

   旧版是"一列会流动的文档", 有四个连锁硬伤(全部实测, 不是观感):
     · 一段 11px 说明文字没有 max-width -> 把左栏撑到 1158.8px
       -> 右侧状态面板被挤到 y=985(视口高 900) -> 画面和状态面板在**任何**滚动位置
          都不可能同屏, 而这是一个"改状态 → 看画面反应"的工具
       -> 1000px 视口下还因此出现横向滚动条
       -> "适应窗口"读的是那段说明文字的宽度, 对窗口变宽毫无反应
     · 全页只有 11/12/13 三档字号, 最大的字(13px)和普通按钮一样大 => 层级为零
     · .row>*{flex:1} 缺 min-width:0 -> 三个输入框戳出卡片边框 36px
     · 控件排在画面**下方**的纵向流里 -> z>=4 时整个操作面被赶出屏幕
   现在是一台不滚动的仪表台: 顶栏(看) / 画面台 / 控制台(手) / 状态轨(喂数据)。

   ★ 结构定理: **没有任何一条轨道的宽度由内容决定。**
     主列写 minmax(0,1fr) 而不是 1fr —— 默认 1fr = minmax(auto,1fr), 轨道下限是
     内容的 min-content, 那正是上面第一条的机理。写成 minmax(0,1fr) 之后, 谁往里
     塞多宽的东西都撑不开列, 溢出的是 .stage 自己的滚动区。
============================================================================ */
:root{
  /* 面 —— ★ 亮度地板铁律: 除了 #scr 本身, 页面上不许有任何元素的背景比 --c-bg 更暗。
     整块纯黑 = 车。旧版把输入框做成 #0d121b(比页面底还暗), 于是画面的边界被溶掉了。 */
  --c-bg:#0f1218;      /* app 背景 = 亮度地板 */
  --c-stage:#141821;   /* 画面台(比 bg 亮, 让纯黑的画面浮起来) */
  --c-surf:#161a22;    /* 顶栏 / 控制台 / 状态轨 */
  --c-surf2:#1c212b;   /* 按钮面 */
  --c-ipt:#1a1f27;     /* 输入框(≥ bg, 见亮度地板) */
  --c-ring:#4a5464;    /* ★ 玻璃外 2px 亮环 = 画面与控制台的分界主承重件 */
  --c-edge:#333b48;    /* 结构边 */
  --c-line:#262d39;    /* 发丝线 */
  --c-ink:#eceff5;     /* 主文字 */
  --c-ink2:#a8b2c2;    /* 次要 */
  --c-ink3:#7e8899;    /* 三级/说明 —— 4.9:1, 旧版是 2.86:1, 读不动 */
  /* 彩色极度克制。红 = 车机的 V3_RED, 全页只出现三处: 实时点 / 音量填充 / 硬键按下。 */
  --c-red:#e2062a;
  --c-warn:#e9b24a;    /* 只给"真的不正常": 三态的"说不准" / DPR 非整数 */
  --c-live:#3fb96b;    /* ★2026-09-21 "在线"绿。原来这个点用 --c-red 表示 live,
                          和页面里"红=警告"的另一套含义打架(Will 一眼看成报警)。
                          红留给车机状态(音量/按下)和真警告, **在线状态一律用这个绿**。 */
  --c-focus:#4b9bff;   /* 车机 UI 全程无蓝 => 蓝框一定是浏览器的东西, 不会认错 */
  --bar-h:44px; --rail-w:364px; --pad:24px;
  --ui:-apple-system,BlinkMacSystemFont,"Segoe UI","PingFang SC","Hiragino Sans GB",
       "Microsoft YaHei","Noto Sans SC","Source Han Sans SC","Helvetica Neue",Arial,sans-serif;
  --mono:ui-monospace,SFMono-Regular,"SF Mono",Menlo,Consolas,"Liberation Mono",monospace;
}
@media (min-width:2200px){ :root{--rail-w:396px} }
*{box-sizing:border-box;margin:0;padding:0}
html,body{height:100%}
body{
  height:100vh; height:100dvh; overflow:hidden;
  background:var(--c-bg); color:var(--c-ink);
  font:400 13px/1.5 var(--ui);
  display:grid;
  grid-template-columns:minmax(0,1fr) var(--rail-w);   /* ★ 见上面的结构定理 */
  grid-template-rows:var(--bar-h) minmax(0,1fr);
  grid-template-areas:"bar bar" "main rail";
  -webkit-font-smoothing:antialiased;
}
:focus-visible{outline:2px solid var(--c-focus);outline-offset:2px;border-radius:4px}
button{font:inherit;color:inherit;background:none;border:0;cursor:pointer}

/* 窄窗口(< 1000px, 比如把窗口贴到半屏): 定宽轨道放不下了就**改成上下堆叠**并允许整页滚。
   ⚠️ 不是回到旧版那种 flex-wrap —— wrap 是"宽度由内容决定"的产物, 正是 A1 那条 bug 的
   机理。这里是显式换一套 grid 模板, 什么时候堆叠由**视口**说了算, 不由内容说了算。
   (设计基准仍是 1280–2560; 这一段只是保证更窄时是"能用的小屏版"而不是互相盖住。) */
@media (max-width:999px){
  body{grid-template-columns:minmax(0,1fr);
       grid-template-rows:var(--bar-h) minmax(320px,1fr) auto;
       grid-template-areas:"bar" "main" "rail";
       height:auto;min-height:100dvh;overflow:auto}
  .rail{border-left:0;border-top:1px solid var(--c-edge);overflow:visible}
  .deck-keys{grid-template-columns:repeat(4,1fr)}
  .deck-hands{flex-wrap:wrap;gap:14px}
}

/* ── 顶栏: 只放"看"的控制 ───────────────────────────────────────────── */
.bar{grid-area:bar;display:flex;align-items:center;gap:14px;
     padding:0 var(--pad);background:var(--c-surf);
     border-bottom:1px solid var(--c-edge);
     overflow-x:auto;overflow-y:hidden;scrollbar-width:none}
.bar::-webkit-scrollbar{display:none}
/* 🚨 窄窗口下宁可让顶栏自己横向滚, 也不能 overflow:hidden ——
   那会把"吸附整数倍"直接裁掉且无法触达。被裁掉的控件没有任何提示, 是最坏的一种失败。 */
.bar>*{flex:0 0 auto}
.live{width:7px;height:7px;border-radius:999px;background:var(--c-live);
      box-shadow:0 0 0 3px rgba(63,185,107,.18)}
.live[data-s="stale"]{background:var(--c-ink3);box-shadow:none}
.brand{display:flex;align-items:baseline;gap:9px}
.wm{font:700 13px/1 var(--ui);letter-spacing:.18em}      /* 纯拉丁, 可以拉字距 */
.fps{font:400 10px/1 var(--mono);color:var(--c-ink3)}
.brand-sub{font:400 12px/1 var(--ui);color:var(--c-ink3);white-space:nowrap}
@media (max-width:1180px){ .brand-sub{display:none} }
.bar-gap{flex:1 1 20px !important;min-width:8px}
.bar-div{width:1px;height:20px;background:var(--c-line)}
.view{display:flex;align-items:center;gap:8px}
/* ★ 容器语言只有一条规则, 而且不破例:
   **圆 = 连续/模拟量(旋钮、走带、缩放步进), 方 = 离散(模式硬键)。**
   所以顶栏的 −/+ 也是圆的。规则破例一次, 比没有规则更糟。 */
.k-sq{width:28px;height:28px;border-radius:999px;background:var(--c-surf2);
      border:1px solid var(--c-line);font-size:14px;line-height:1;
      display:grid;place-items:center}
.k-sq:hover,.k-ghost:hover{background:#242a35;border-color:#3f4858;color:var(--c-ink)}
.k-ghost{height:28px;padding:0 11px;border-radius:999px;border:1px solid var(--c-line);
         color:var(--c-ink2);font:400 12px/1 var(--ui);white-space:nowrap}
.zread{font:600 18px/1 var(--mono);font-variant-numeric:tabular-nums;
       min-width:76px;text-align:right}                  /* 定宽: 拖滑杆时不许抖 */
.chip{display:flex;align-items:center;gap:6px;font:400 11px/1 var(--ui);
      color:var(--c-ink3);white-space:nowrap}
/* ★ 精确/不匀用**形状**区分, 不用颜色: 实心点 = 像素精确, 空心环 = 笔画不匀。
   色盲安全, 而且把彩色省下来留给真正异常的情况。 */
.chip::before{content:'';width:8px;height:8px;border-radius:999px;
              border:2px solid var(--c-ink3);background:transparent}
.chip[data-exact="1"]{color:var(--c-ink2)}
.chip[data-exact="1"]::before{background:var(--c-ink);border-color:var(--c-ink)}
.snap{display:flex;align-items:center;gap:7px;font:400 12px/1 var(--ui);
      color:var(--c-ink2);cursor:pointer;user-select:none;white-space:nowrap}
.snap input{width:14px;height:14px;accent-color:#5a6577;cursor:pointer}

/* 滑杆(两条共用): 填充比例由 JS 写 --p。
   🚨 --p 是"长得像功能的装饰": JS 忘了写, 滑杆会定死在某个比例上, 看起来像坏了。
      所以默认值给 0%(读作"在最小端"), 而不是 50%。 */
input[type=range]{-webkit-appearance:none;appearance:none;height:18px;background:none;cursor:pointer}
input[type=range]::-webkit-slider-runnable-track{height:4px;border-radius:2px;
  background:linear-gradient(90deg,var(--fill,var(--c-ink2)) 0 var(--p,0%),var(--c-line) var(--p,0%) 100%)}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;appearance:none;
  width:13px;height:13px;margin-top:-4.5px;border-radius:999px;background:var(--c-ink);
  box-shadow:0 1px 2px rgba(0,0,0,.6)}
input[type=range]::-moz-range-track{height:4px;border-radius:2px;
  background:linear-gradient(90deg,var(--fill,var(--c-ink2)) 0 var(--p,0%),var(--c-line) var(--p,0%) 100%)}
input[type=range]::-moz-range-thumb{width:13px;height:13px;border:0;border-radius:999px;
  background:var(--c-ink);box-shadow:0 1px 2px rgba(0,0,0,.6)}
#zr{width:176px}

/* ── 画面台 ─────────────────────────────────────────────────────────── */
.main{grid-area:main;min-width:0;min-height:0;
      display:grid;grid-template-rows:minmax(0,1fr) auto}
.stage{overflow:auto;min-width:0;min-height:0;
  background:radial-gradient(1100px 640px at 50% 44%,var(--c-stage) 0%,#111520 62%,#0e1118 100%);
  scrollbar-width:thin;scrollbar-color:#2b323d transparent}
/* ★★★ 别删这一行: .si{min-width:min-content}
   画面比滚动口宽时(高缩放), 没有它 justify-content:center 会让**左半边画面永远
   滚不到**。症状是"画面左边缘少了一条", 极容易被误判成渲染 bug。
   .col 上的 margin:auto 是第二道保险(free space 为 0 时 auto 退化成 0, 不裁边)。 */
.si{min-width:min-content;min-height:min-content;width:100%;height:100%;
    display:flex;align-items:center;justify-content:center;padding:18px var(--pad)}
/* 🔴 2026-09-20 原来是 `margin:auto` 后面再跟 `margin-bottom:28px`。
   margin:auto 把四边都设成 auto, 然后 bottom 被覆盖成固定值 ——
   于是 **margin-top:auto 吃掉全部垂直余量**, 画面被顶到舞台底部(Will 看到的就是这个)。
   ⇒ 只让左右 auto(这是内容比滚动口宽时的居中保险), 纵向交给 align-items:center。 */
.col{position:relative;width:max-content;flex:0 0 auto;
     margin-left:auto;margin-right:auto;margin-bottom:28px}
/* 🚨 千万不要给 .col / .bezel 加 container-type:inline-size ——
   实测会让面框从 2422px 塌成 22px, 画面整个掉出框外。
   而它正是"低缩放时铭牌文字溢出"时最容易被伸手去加的那一条。 */
.bezel{padding:10px;border-radius:12px;background:var(--c-surf2);
       box-shadow:inset 0 0 0 1px #0b0e13, 0 24px 56px -28px #000;flex:0 0 auto}
.glass{display:block;width:max-content;background:#000;line-height:0;font-size:0;
       box-shadow:0 0 0 2px var(--c-ring);position:relative}
/* ★ 分界的主承重件就是上面这道 2px 亮环。明度台阶:
     画面台 #141821 -> 面框 #1c212b -> 亮环 #4a5464 -> 1px #0b0e13 -> 画面 #000。
     12px 宽度里五个可分辨的台阶 => 一眼能看出屏幕从哪儿开始。
   🚨 描边画在 .glass 上而**不是 #scr 上**: 给 #scr 加 border, 在全局
      box-sizing:border-box 下会把 content box 变成 798×478 —— 外框看着完全正常,
      实际 800px 的图已经被重采样进 798px, 像素栅格毁了还查不出来。 */
#scr{
  width:800px;height:480px;          /* 兜底: zoom 万一拿到非法值, 至少还有个尺寸 */
  image-rendering:pixelated;
  image-rendering:crisp-edges;       /* 两行, 顺序不能换 */
  max-width:none;max-height:none;    /* 显式写死: 09-19 那次抹糊就是被 max-width 重新武装的 */
  flex-shrink:0;                     /* 实测: 去掉它, 在受限 row flex 里宽度会被压到 0 */
  display:block;background:#000;cursor:crosshair;
  /* 明令禁止: border / padding / object-fit / aspect-ratio / 祖先 transform / 祖先 filter */
}
.noframe{position:absolute;inset:0;display:none;flex-direction:column;
  align-items:center;justify-content:center;gap:10px;text-align:center;
  background:rgba(10,12,16,.88);color:var(--c-ink2);font:400 12px/1.7 var(--ui);
  padding:20px;pointer-events:none}   /* pointer-events:none —— 别挡住触摸 */
.glass[data-s="stale"] .noframe{display:flex}
.noframe code{font:400 11px/1.6 var(--mono);color:var(--c-ink3);
  display:block;max-width:560px;word-break:break-all}
/* 铭牌: 绝对定位。它完全不参与 .col 的固有宽度计算, 所以铭牌文字再长也不可能
   把画面挤歪 —— 比 width:0;min-width:100% 那种"聪明写法"可靠。 */
.badge{position:absolute;left:2px;right:2px;top:100%;margin-top:9px;
       display:flex;align-items:baseline;justify-content:space-between;gap:16px}
.badge-id{font:600 11px/1 var(--ui);color:var(--c-ink2);white-space:nowrap}
.touch{font:400 11px/1 var(--mono);color:var(--c-ink3);font-variant-numeric:tabular-nums;
       margin-left:10px}
/* #zl 是冗余读数(顶栏那个 chip 才是主的), 所以窄的时候让它先截断, 别把铭牌挤歪。 */
#zl{font:400 11px/1 var(--ui);color:var(--c-ink3);white-space:nowrap;text-align:right;
    min-width:0;overflow:hidden;text-overflow:ellipsis}
.badge>span:first-child{display:flex;align-items:baseline;min-width:0;flex:0 1 auto}
@media (max-height:720px){ .si{padding:10px var(--pad)} .badge{display:none} }

/* ── 控制台(手): 钉在窗口底边, 永远不会被画面赶出屏 ──────────────────── */
.deck{background:var(--c-surf);border-top:1px solid var(--c-edge);
      box-shadow:0 -1px 0 #000,0 -18px 30px -26px #000;
      padding:12px var(--pad);display:grid;gap:10px;justify-items:center;user-select:none}
.deck-keys,.deck-hands{width:100%;max-width:880px}
/* ★ 整个控制台是**一个物件**: 键排和旋钮排共用同一个 880px 上限并居中。
   (不要给旋钮用 justify-self:start/end —— 2560 下两个旋钮会被甩到窗口两端、
    相距 1300px, 手要伸多远取决于显示器多宽。) */
/* ★2026-09-22 按键盘照**实物面板**排(记忆 pcm31-hardkey-full-table-2026-09-22):
   第一排 7 个 = TUNER MEDIA ☎接听 PHONE ☎挂断 NAVI MAP
   第二排 8 个 = SOURCE ◁ ▷ SOUND INFO CAR ↩返回 OPTION
   在这之前模拟器只有 7 个键(SOURCE/MEDIA/RADIO/PHONE/CAR/SETUP/BACK), 实物面板有 20 个 ——
   面板上按得到、模拟器里按不到的键, 等于永远测不到。 */
.deck-keys{display:grid;grid-template-columns:repeat(8,1fr);gap:8px}
.deck-keys.row1{grid-template-columns:repeat(7,1fr)}
.k-mode--dead{opacity:.45}                       /* 动作还没接的键: 按得到, 但一眼能看出没接 */
.k-mode--tel{color:#6fd08a}                      /* 接听 */
.k-mode--tel2{color:#e2877f}                     /* 挂断 */
.k-mode{position:relative;height:36px;min-width:0;border-radius:8px;
  background:var(--c-surf2);border:1px solid var(--c-line);
  font:600 12px/1 var(--ui);letter-spacing:.06em;
  box-shadow:inset 0 1px 0 rgba(255,255,255,.045)}
.k-mode:hover{background:#242a35;border-color:#3f4858}
.k-mode:active{transform:translateY(1px);background:#20262f;
               box-shadow:inset 0 -2px 0 var(--c-red)}   /* 红之三: 按下的一瞬 */
/* 键码印在键帽上 —— pcm_sys.h 的契约变成键的属性, 不再是脚注里一行跑马灯 */
.k-mode>i{position:absolute;top:4px;right:6px;font:400 9px/1 var(--mono);
          font-style:normal;color:var(--c-ink3)}
.k-mode--nav{background:transparent;font-weight:400;letter-spacing:0;color:var(--c-ink2)}
.deck-hands{display:flex;align-items:flex-end;justify-content:center;gap:28px}
.mod{display:grid;justify-items:center;gap:6px}
.mod-cap{font:400 10px/1.2 var(--ui);color:var(--c-ink3);white-space:nowrap}
.mod-body{display:flex;align-items:center;gap:6px;padding:5px;
  background:var(--c-surf2);border:1px solid var(--c-line);border-radius:999px;
  box-shadow:inset 0 1px 0 rgba(255,255,255,.045),0 1px 2px rgba(0,0,0,.5)}
.k-rd{width:34px;height:34px;border-radius:999px;display:grid;place-items:center;
  background:var(--c-surf);border:1px solid var(--c-edge);font-size:13px}
.k-rd:hover{background:#242a35;border-color:#3f4858}
.k-rd:active{transform:translateY(1px)}
.k-rd--wide{width:auto;padding:0 14px;font-size:12px}
@media (max-height:720px){ .deck{padding:8px var(--pad);gap:7px} .mod-cap{display:none} }

/* ── 状态轨 ─────────────────────────────────────────────────────────── */
.rail{grid-area:rail;background:var(--c-surf);border-left:1px solid var(--c-edge);
      overflow-y:auto;overflow-x:hidden;padding:0 20px 28px;
      scrollbar-width:thin;scrollbar-color:#2b323d transparent}
.presets{position:sticky;top:0;z-index:3;background:var(--c-surf);
         padding:14px 0 10px;display:flex;gap:8px;align-items:center;
         border-bottom:1px solid var(--c-line)}
.presets>span{font:400 11px/1 var(--ui);color:var(--c-ink3);margin-right:auto}
.grp>h2{position:sticky;top:45px;z-index:2;background:var(--c-surf);
  font:700 12px/1 var(--ui);color:var(--c-ink2);
  padding:16px 0 10px;display:flex;align-items:center;gap:8px}
.grp>h2::before{content:'';flex:0 0 auto;width:14px;height:2px;border-radius:1px;
                background:var(--c-edge)}
.grp>h2::after{content:'';flex:1 1 auto;height:1px;background:var(--c-line)}
.f{display:block;margin-bottom:10px}
.f>.lab{display:flex;align-items:baseline;justify-content:space-between;gap:8px;
        font:400 11px/1 var(--ui);color:var(--c-ink3);margin-bottom:5px}
.f>.lab em{font:400 10px/1 var(--mono);font-style:normal;color:#68717f}
.g2{display:grid;grid-template-columns:1fr 1fr;gap:8px}
.g3{display:grid;grid-template-columns:1fr 1fr auto;gap:8px;align-items:end}
.g2>*,.g3>*{min-width:0}       /* 🚨 缺这一条 = 旧版那三个戳出面板 36px 的输入框 */
input[type=text],input[type=number],select{
  width:100%;height:32px;padding:0 9px;border-radius:7px;
  background:var(--c-ipt);border:1px solid var(--c-line);color:var(--c-ink);
  font:400 13px/1 var(--ui);-webkit-appearance:none;appearance:none}
input[type=number]{font-family:var(--mono);font-variant-numeric:tabular-nums}
input:hover,select:hover{border-color:#39424f}
.sel{position:relative;display:block}
.sel::after{content:'';position:absolute;right:11px;top:12px;pointer-events:none;
  width:5px;height:5px;border:solid var(--c-ink3);border-width:0 1.5px 1.5px 0;
  transform:rotate(45deg)}
.sel select{padding-right:26px}
.f--range{margin-bottom:14px}
.f--range .lab b{font:600 13px/1 var(--mono);font-variant-numeric:tabular-nums;color:var(--c-ink)}
#vol{width:100%;--fill:var(--c-red)}        /* 红之二: 音量是车机状态 */
/* ★ 手机链路三态 —— 本项目 1 号经典错误, 必须一眼看见, 不许藏进折叠 */
.dot{display:inline-block;width:7px;height:7px;border-radius:999px;
     margin-left:6px;vertical-align:1px;background:var(--c-ink3)}
#btlkf[data-v="1"] .dot{background:var(--c-ink)}
#btlkf[data-v="0"] .dot{background:#454d5b}
#btlkf[data-v="-1"] .dot{background:var(--c-warn);box-shadow:0 0 0 3px rgba(233,178,74,.16)}
.f-note{display:none;font:400 11px/1.5 var(--ui);color:var(--c-warn);margin-top:6px;
        font-style:normal}
#btlkf[data-v="-1"] .f-note{display:block}
.pbar{height:3px;border-radius:2px;background:var(--c-line);overflow:hidden;margin:4px 0 6px}
.pbar>i{display:block;height:100%;background:var(--c-ink2);border-radius:2px}
.pbar[data-over="1"]>i{background:var(--c-warn)}
.derived{font:400 11px/1 var(--mono);color:var(--c-ink3);text-align:right;
         font-variant-numeric:tabular-nums}
.clockrd{font:600 15px/1 var(--mono);font-variant-numeric:tabular-nums;
         padding-bottom:9px;white-space:nowrap}

/* ── 参考(折叠): summary 写结论, body 写推理 ─────────────────────────
   648 字说明文字从主流里全部移走。它们**不是可以删的装饰**, 每一条都是踩过的坑;
   但它们的**宽度**曾经是整个布局塌掉的原因。放进 364px 定宽轨里, 结构上再也撑不开东西。 */
.doc details{border-top:1px solid var(--c-line)}
.doc details:first-of-type{border-top:0}
.doc summary{list-style:none;cursor:pointer;display:flex;gap:8px;align-items:flex-start;
  padding:11px 0;font:400 12px/1.45 var(--ui);color:var(--c-ink2)}
.doc summary::-webkit-details-marker{display:none}
.doc summary::before{content:'';flex:0 0 auto;margin-top:5px;width:5px;height:5px;
  border:solid var(--c-ink3);border-width:1.5px 1.5px 0 0;transform:rotate(45deg);
  transition:transform .12s}
.doc details[open] summary::before{transform:rotate(135deg);margin-top:3px}
.doc details[open] summary{color:var(--c-ink)}
.doc-body{padding:0 0 14px 13px;font:400 12px/1.7 var(--ui);color:var(--c-ink3)}
.doc-body b{color:var(--c-ink2);font-weight:600}
.doc-body p+p{margin-top:9px}
kbd{font:400 11px/1 var(--mono);background:var(--c-surf2);color:var(--c-ink2);
  border:1px solid var(--c-edge);border-bottom-color:#0a0d12;border-radius:4px;
  padding:3px 6px;margin:0 1px}
.kv{display:grid;grid-template-columns:auto 1fr;gap:3px 12px;margin-top:9px}
.kv dt{font:400 11px/1.5 var(--mono);color:var(--c-ink2);white-space:nowrap}
.kv dd{font-size:11px;line-height:1.5}
</style>

<header class=bar>
  <i class=live id=live></i>
  <span class=brand><b class=wm>PCM STUDIO</b><span class=fps id=fps title="取帧速率(不是渲染帧率 —— 画面不变时系统本来就不出新帧)"></span></span>
  <span class=brand-sub>800×480 实时预览</span>
  <span class=bar-gap></span>
  <div class=view>
    <button class=k-sq onclick="zstep(-1)" title="缩小一档 0.05">&minus;</button>
    <input type=range id=zr min=0.5 max=6 step=0.05 value=2 oninput="zoom(+this.value)">
    <button class=k-sq onclick="zstep(1)" title="放大一档 0.05">+</button>
    <b class=zread id=zread>2.00&times;</b>
    <span class=chip id=zx>像素精确</span>
  </div>
  <i class=bar-div></i>
  <div class=view>
    <button class=k-ghost onclick="zoom(1)">1&times;</button>
    <button class=k-ghost onclick="zoom(2)">2&times;</button>
    <button class=k-ghost onclick="zoom(3)">3&times;</button>
    <button class=k-ghost onclick="zfit()">适应窗口</button>
  </div>
  <i class=bar-div></i>
  <label class=snap><input type=checkbox id=zsnap onchange="zoom(Z)">吸附整数倍</label>
</header>

<main class=main>
  <!-- class="stage left" —— .left 这个类名是 zfit() 用 querySelector 抓的, 别改 -->
  <div class="stage left" id=stage>
    <div class=si>
      <div class=col>
        <div class=bezel>
          <span class=glass id=glass>
            <img id=scr alt="车机画面" width=800 height=480 draggable=false>
            <span class=noframe>没有画面 —— 渲染进程没在跑(或帧文件缺失)。拉回来:<code>./sim/build.sh &amp;&amp; ./build/pcm_next_sim &amp;</code></span>
          </span>
        </div>
        <div class=badge>
          <span><b class=badge-id>PCM 3.1 · 800×480 原生</b><span class=touch id=touch>触摸 —</span></span>
          <span id=zl></span>
        </div>
      </div>
    </div>
  </div>
  <div class=deck>
    <!-- Eject button kept visually present on the simulated deck (always no-op). -->
    <div class=deck-keys style="grid-template-columns:1fr auto">
      <i></i>
      <button class="k-mode k-mode--dead" onclick="key(24)" title="机械动作, studio 永不响应"
              style="min-width:86px">&#9167; 出碟<i>24</i></button>
    </div>
    <div class="deck-keys row1">
      <button class=k-mode onclick="key(2)">TUNER<i>2</i></button>
      <button class=k-mode onclick="key(1)">MEDIA<i>1</i></button>
      <button class="k-mode k-mode--tel" onclick="key(21)">&#9742; 接听<i>21</i></button>
      <button class=k-mode onclick="key(4)">PHONE<i>4</i></button>
      <button class="k-mode k-mode--tel2" onclick="key(22)">&#9742; 挂断<i>22</i></button>
      <button class="k-mode k-mode--dead" onclick="key(3)" title="导航不做: 提示“暂不支持”">NAVI<i>3</i></button>
      <button class="k-mode k-mode--dead" onclick="key(20)" title="地图不做: 提示“暂不支持”">MAP<i>20</i></button>
    </div>
    <div class=deck-keys>
      <button class=k-mode onclick="key(17)">SOURCE<i>17</i></button>
      <button class=k-mode onclick="key(14)">&#9664;&#9664;<i>14</i></button>
      <button class=k-mode onclick="key(15)">&#9654;&#9654;<i>15</i></button>
      <button class=k-mode onclick="key(18)" title="设置页 · 声音">SOUND<i>18</i></button>
      <button class=k-mode onclick="key(5)" title="设置页 · 状态">INFO<i>5</i></button>
      <button class=k-mode onclick="key(6)" title="设置页 · 车辆">CAR<i>6</i></button>
      <button class="k-mode k-mode--nav" onclick="key(8)">&#8617; 返回<i>8</i></button>
      <button class=k-mode onclick="key(19)" title="拉起设置页(在设置页再按=返回); 电话页焦点停在一行上时=详情 / 编辑后拨号">OPTION<i>19</i></button>
    </div>
    <div class=deck-hands>
      <div class=mod><span class=mod-cap>左旋钮 · 音量 / 按下静音</span>
        <div class=mod-body>
          <button class=k-rd onclick="knob(0,-1)">&minus;</button>
          <button class="k-rd k-rd--wide" onclick="key(23)">按下 · 静音</button>
          <button class=k-rd onclick="knob(0,1)">+</button>
        </div></div>
      <div class=mod><span class=mod-cap>走带(方向盘/面板)</span>
        <div class=mod-body>
          <button class="k-rd k-rd--wide" onclick="key(16)">⏯ 播放/暂停</button>
        </div></div>
      <div class=mod><span class=mod-cap>右旋钮 · 选择</span>
        <div class=mod-body>
          <button class=k-rd onclick="knob(1,-1)">◀</button>
          <button class=k-rd onclick="knob(1,1)">▶</button>
          <button class="k-rd k-rd--wide" onclick="key(9)">按下</button>
        </div></div>
    </div>
  </div>
</main>

<aside class=rail>
  <!-- 两个预设 = 把"两种都要看过"这条纪律变成两次点击 -->
  <div class=presets><span>模拟车机状态</span>
    <button class=k-ghost onclick="preset(0)">真机现状</button>
    <button class=k-ghost onclick="preset(1)">满信息</button>
  </div>

  <!-- 来电模拟: 写 /tmp/pcm_sim_call = 模拟器眼里的 CallList。
       屏上按接听 / 挂断 / 拨号, 模拟器会像手机一样把状态改回来(sim/nimo_sim_host.c mac_sim_phone_react)。 -->
  <section class=grp><h2>来电模拟</h2>
    <div class=g2>
      <label class=f><span class=lab>号码</span>
        <input type=text id=cnum value="13912345678"></label>
      <label class=f><span class=lab>名字<em>空=手机没给</em></span>
        <input type=text id=cname value=""></label>
    </div>
    <div class=g3>
      <button class=k-mode onclick="simcall(1)">&#9742; 来电响铃</button>
      <button class=k-mode onclick="simcall(4)">接通</button>
      <button class=k-mode onclick="simcall(0)">挂断/空闲</button>
    </div>
    <div class=g3>
      <button class=k-ghost onclick="simcall(2)">拨出中</button>
      <button class=k-ghost onclick="simcall(3)">对方振铃</button>
      <button class=k-ghost onclick="simcall(5)">保持</button>
    </div>
    <div class=g2>
      <button class=k-ghost onclick="simcall(-1)" title="CallList 读不到(台架上热重启后就是这样)">通话状态读不到</button>
      <button class=k-ghost onclick="simcall(-2)" title="收到一个解不开的包: 只加收包计数">丢一个包</button>
    </div>
    <div class=derived id=callrd>空闲</div>
  </section>

  <section class=grp><h2>播放传输</h2>
    <div class="f f--range"><span class=lab><span>音量</span><b id=vt>18</b></span>
      <input type=range id=vol min=0 max=40 value=18 oninput=push()></div>
    <div class=g2>
      <label class=f><span class=lab>播放状态</span><span class=sel><select id=play onchange=push()>
        <option value=1>播放中</option><option value=2>暂停</option><option value=0>停止</option>
      </select></span></label>
      <label class=f><span class=lab>音源</span><span class=sel><select id=src onchange=push()>
        <option value=1>蓝牙</option><option value=2>FM</option><option value=3>AUX</option>
      </select></span></label>
    </div>
    <div class=g2>
      <label class=f><span class=lab>随机</span><span class=sel><select id=shuf onchange=push()>
        <option value=-1>拿不到(真机现状)</option><option value=0>关</option><option value=1>开</option>
      </select></span></label>
      <label class=f><span class=lab>重复</span><span class=sel><select id=rept onchange=push()>
        <option value=-1>拿不到(真机现状)</option><option value=0>关</option><option value=2>全部</option>
      </select></span></label>
    </div>
  </section>

  <section class=grp><h2>链路与硬件</h2>
    <label class="f f--state" id=btlkf data-v="1">
      <span class=lab><span>手机链路<i class=dot></i></span></span>
      <span class=sel><select id=btlk onchange=push()>
        <option value=1>连着</option><option value=0>断开</option><option value=-1>说不准</option>
      </select></span>
      <em class=f-note>说不准 = 状态栏那个图标<b>整个不画</b>。当成"断开"是本项目第 1 号经典错误。</em>
    </label>
    <label class=f><span class=lab>设备名</span>
      <input type=text id=device value="嘟嘟 的 Z Flip3" oninput=push()></label>
    <div class=g2>
      <label class=f><span class=lab>功放</span><span class=sel><select id=amp onchange=push()>
        <option value=2>BOSE</option><option value=1>ASK</option>
        <option value=3>Burmester</option><option value=0>没检测到</option>
      </select></span></label>
      <label class=f><span class=lab>频率<em>kHz</em></span>
        <input type=number id=freq value=87500 step=100 oninput=push()></label>
    </div>
  </section>

  <section class=grp><h2>曲目</h2>
    <label class=f><span class=lab>歌名</span>
      <input type=text id=title value="扒下啊伪黄帝新装" oninput=push()></label>
    <label class=f><span class=lab>艺术家 / 副标题</span>
      <input type=text id=artist value="蓝牙音频" oninput=push()></label>
    <div class=g2>
      <label class=f><span class=lab>专辑</span>
        <input type=text id=album value="最伟大的作品" oninput=push()></label>
      <label class=f><span class=lab>流派</span>
        <input type=text id=genre value="" oninput=push()></label>
    </div>
    <div class=g2>
      <label class=f><span class=lab>曲号</span>
        <input type=number id=trkc value=0 oninput=push()></label>
      <label class=f><span class=lab>共几首</span>
        <input type=number id=trkt value=0 oninput=push()></label>
    </div>
  </section>

  <section class=grp><h2>进度</h2>
    <div class=g2>
      <label class=f><span class=lab>进度<em>ms</em></span>
        <input type=number id=pos value=67000 oninput=push()></label>
      <label class=f><span class=lab>时长<em>ms</em></span>
        <input type=number id=dur value=233013 oninput=push()></label>
    </div>
    <div class=pbar id=pbar><i id=pbarf></i></div>
    <div class=derived id=posrd></div>
  </section>

  <section class=grp><h2>时钟</h2>
    <div class=g3>
      <label class=f><span class=lab>时</span>
        <input type=number id=hh value=3 min=0 max=23 oninput=push()></label>
      <label class=f><span class=lab>分</span>
        <input type=number id=mm value=0 min=0 max=59 oninput=push()></label>
      <b class=clockrd id=clkrd>03:00</b>
    </div>
  </section>

  <section class="grp doc"><h2>参考</h2>
    <details><summary>缩放的单位是设备像素倍数, 不是 CSS 倍数</summary>
      <div class=doc-body><p>CSS 宽 = 800 × 倍数 ÷ DPR。Retina 的 DPR=2, 所以
      <b>1× 档的 CSS 宽度只有 400px</b> —— 但它才是真正的 1:1。
      旧版那个"1x 原尺寸"(CSS 800px)在 Retina 上其实是 2×。</p></div></details>
    <details><summary>〜 不是糊, 是笔画粗细不匀</summary>
      <div class=doc-body>
      <p>整数倍 = <b>像素精确</b>(1 车机像素 = 整数个物理像素)。中间档走最近邻
      (<b>image-rendering:pixelated</b>), 表现是某些行列被复制、<b>笔画粗细不匀</b>,
      跟"插值抹糊"是两回事。随便看没问题, <b>判字形/对齐请回到整数倍</b>。</p>
      <p>2026-09-19 的教训: 当时 <b>max-width:92vw</b> 加 Retina 双重插值把 UI 抹糊了很久,
      而我量的是原始 PNG, 量出来"不糊" —— <b>判据和现象对不上时, 先怀疑量具。</b></p></div></details>
    <details><summary>-1 不是"关", 是"没有这个值"</summary>
      <div class=doc-body>
      <p>右边几项的默认值<b>就是真机的样子</b>: 曲号 0/0、随机重复"拿不到"、电量没有。
      <b>-1 不是关, 是没有这个值</b> —— 图标整个不画。</p>
      <p>想看"有值"的版式点顶上那个"满信息", 但<b>两种都要看过</b>,
      不然在模拟器里调好的版式一上车就缺元素。</p></div></details>
    <details><summary>键盘与触摸 · ui/sys/pcm_sys.h 键码</summary>
      <div class=doc-body>
      <p>点画面 = 触摸 · <kbd>←</kbd><kbd>→</kbd> 左旋钮(音量) ·
      <kbd>↑</kbd><kbd>↓</kbd> 右旋钮(选择) · <kbd>Enter</kbd> 旋钮按下 ·
      <kbd>空格</kbd> 播放/暂停 · <kbd>Esc</kbd> 返回 ·
      <kbd>-</kbd><kbd>=</kbd> 缩放微调 · <kbd>Shift</kbd> 加它们跳整数倍。</p>
      <p>焦点在右边输入框里时快捷键<b>全部让路</b>, 中文输入法也一样 ——
      否则打个空格就发一次播放/暂停。</p>
      <dl class=kv><dt>键码</dt><dd>已经印在每个键帽右上角</dd>
        <dt>旋钮</dt><dd>which 0 = 左/音量, 1 = 右/选择</dd>
        <dt>事件</dt><dd>1 旋钮 · 2 按下 · 3 抬起 · 4 触摸</dd></dl></div></details>
    <details><summary>这里跑的是真正的 UI 系统代码</summary>
      <div class=doc-body><p><code>ui/sys/</code> + <code>ui/scenes/</code> 直接编译为独立桌面模拟器。
      改场景代码 → 重编 → 这里立刻能看能点。</p>
      <p>画面是系统自己渲染的 RGBA5551 帧, 跟台架硬件层格式一致 ⇒ 所见即所得。</p></div></details>
  </section>
</aside>

<script>
/* 🚨 这个 script 必须保持: 经典脚本(非 module)、不加 defer、放在 body 末尾、不写 'use strict'。
   理由不是风格 —— 页面里有 40+ 个 inline on* 处理器要求这些函数挂在 window 上,
   push() 又靠 id 的隐式全局引用 19 个控件。改成 module / defer / strict 会让它们
   **同时静默失效**, 而且只有点下去才报错。 */
var img = document.getElementById('scr');
var glass = document.getElementById('glass');

/* ── 缩放 ──────────────────────────────────────────────────────────────
 * 档位单位是**设备像素倍数**: CSS 宽 = 800*z/DPR。
 * 整数 z = 像素精确; 分数 z = 最近邻, 笔画粗细不匀(不是糊)。 */
var Z = 2;
function zoom(z){
  var DPR = window.devicePixelRatio || 1;
  var el = document.getElementById('zsnap');
  var snap = !!(el && el.checked);                     /* null-safe: 少了这个 ?? 首帧就崩 */
  if(!isFinite(z)) z = 2;                              /* 🚨 没有这道闸, zoom(NaN) 会把 "NaN"
                                                          写进 localStorage 并跨重启卡死 */
  if(z < 0.5) z = 0.5; if(z > 6) z = 6;                /* ★ 先夹再吸附。反过来会吸出 0.5 这种
                                                          "勾着吸附整数倍却停在半档"的怪事 */
  if(snap) z = Math.round(z);
  z = Math.round(z*20)/20;
  Z = z;
  var cw = 800*z/DPR, ch = 480*z/DPR;
  img.style.width = cw+'px'; img.style.height = ch+'px';
  var exact = (Math.abs(z - Math.round(z)) < 1e-9);
  var zr = document.getElementById('zr');
  if(zr){ zr.value = z; zr.style.setProperty('--p', ((z-0.5)/5.5*100)+'%'); }
  document.getElementById('zread').textContent = z.toFixed(2)+'×';
  var zx = document.getElementById('zx');
  zx.textContent = exact ? '像素精确' : '笔画不匀';
  zx.dataset.exact = exact ? '1' : '0';
  /* #zl 的字符串**逐字保留**(验收脚本断言它以 ✅/〜 开头) */
  document.getElementById('zl').textContent =
    (exact ? '✅ ' : '〜 ') + z.toFixed(2).replace(/\.?0+$/,'') + 'x 设备像素 · 屏上 '
    + Math.round(cw) + '×' + Math.round(ch) + ' CSS px'
    + (exact ? ' · 像素精确' : ' · 笔画粗细不匀')
    + (DPR === Math.round(DPR) ? '' : ' ⚠️ DPR=' + DPR + ' 非整数');
  if(isFinite(z)){ try{ localStorage.setItem('pcmzoom', z); }catch(e){} }
}
function zstep(d, big){
  /* 🚨 勾了"吸附整数倍"时, 细调必须**改成整数步**, 不能还按 0.05 走 ——
     那样 zoom() 里的 Math.round 会把它四舍五入回原值, 于是 −/+ 和 -/= 变成
     **点了完全没反应且没有任何提示**的死键(旧版就是这样, 实测 2→2→2)。 */
  var el = document.getElementById('zsnap');
  if(big || (el && el.checked)){ zoom(d > 0 ? Math.floor(Z)+1 : Math.ceil(Z)-1); return; }
  zoom(Z + d*0.05);
}
/* 适应窗口: 放得下的最大**整数**档。量具全部来自实测尺寸, 零魔法常数。
 * (旧版读的是 .left 的 clientWidth —— 而那个宽度是被一段说明文字撑出来的,
 *  所以"适应窗口"实际上是在适应一段注释; 高度那边还硬编码了一个 -220。) */
function zfit(){
  var DPR = window.devicePixelRatio || 1;
  var st = document.querySelector('.left');
  var col = document.querySelector('.col'), bez = document.querySelector('.bezel');
  var si = document.querySelector('.si');
  if(!st || !col || !bez || !si) return;
  var cs = getComputedStyle(si);
  var padX = parseFloat(cs.paddingLeft) + parseFloat(cs.paddingRight);
  var padY = parseFloat(cs.paddingTop) + parseFloat(cs.paddingBottom);
  var frameW = bez.offsetWidth  - img.offsetWidth;     /* 面框 + 亮环, 左右合计 */
  var frameH = col.offsetHeight - img.offsetHeight;    /* 面框上下 + 铭牌占位 */
  var z = Math.floor(Math.min((st.clientWidth  - padX - frameW)*DPR/800,
                              (st.clientHeight - padY - frameH)*DPR/480));
  if(!isFinite(z) || z < 1) z = 1;
  if(z > 6) z = 6;
  zoom(z);
}
(function(){ var v = null;
  try{ v = localStorage.getItem('pcmzoom'); }catch(e){}
  var n = parseFloat(v);
  zoom(isFinite(n) ? n : 2); })();      /* 读出来也要过一遍 isFinite: 旧值可能是 "NaN" */

/* 窗口变了要重算(居中、铭牌、DPR 都跟着走)。这条路径上**不写 localStorage**。 */
var rzT = 0;
window.addEventListener('resize', function(){
  clearTimeout(rzT); rzT = setTimeout(function(){ zoom(Z); }, 80);
});

/* ── 帧循环 + 看门狗 ──────────────────────────────────────────────────
 * 旧版只靠 onload/onerror 自己接自己: 漏掉一次事件(bfcache 回来、decode 中止)
 * 画面就永久冻住, 而且哪儿都不报错。现在 1.2 秒一次自查, 卡住了自己把自己救回来。
 *
 * 🚨 **"帧不动"不等于"模拟器死了", 所以不许拿它当死活判据。**
 *   pcm_shell 只在 g_dirty 时才 plat_present() —— 一个静止的页面本来就**不产新帧**,
 *   frame.ppm 的 mtime 会一直停在那儿。拿"多久没有新帧"去点亮"模拟器挂了",
 *   会在最正常的情况下天天误报。
 *   唯一立得住的判据是: 取 /frame.png 直接失败(503, 即 frame.ppm 不存在或不完整)。
 *   ⇒ 红点和断帧覆盖层都只认 503; fps 那个数是**取帧速率**, 不是渲染帧率。 */
var frames = 0, lastEventAt = Date.now(), pending = false;
/* ★2026-09-23 页面版本: 服务器换了新网页代码, 旧页面 1.2 秒内自己刷新。
   🚨 起因: Will 的浏览器一直跑着旧网页(松手才发"按下"、从不发"抬起"), 服务器早换成新代码了,
   而"记得刷新"写在对话里拦不住 —— 旧页面自己查版本才拦得住。 */
var PAGE_VER = '__PAGE_VER__';
function tick(){ pending = true; img.src = '/frame.png?' + Date.now(); }
img.addEventListener('load', function(){
  pending = false; frames++; lastEventAt = Date.now();
  glass.dataset.s = 'live';
  document.getElementById('live').dataset.s = 'live';
  setTimeout(tick, 30);        /* ★2026-09-23 100 -> 30ms: 按下反馈从"按"到"看见"少等一截 */
});
img.addEventListener('error', function(){
  pending = false; lastEventAt = Date.now();
  glass.dataset.s = 'stale';                      /* 503 => 盖上"没有画面" */
  document.getElementById('live').dataset.s = 'stale';
  setTimeout(tick, 400);
});
setInterval(function(){
  document.getElementById('fps').textContent = frames + ' fps';
  frames = 0;
  /* 只在**连 load 和 error 都收不到**时才算循环卡死, 那时候才需要踢一脚 */
  if(!pending && (Date.now() - lastEventAt) > 2500) tick();
  fetch('/ver',{cache:'no-store'}).then(function(r){ return r.text(); })
    .then(function(v){ if(v && v !== PAGE_VER) location.reload(); }).catch(function(){});
}, 1200);
tick();

/* ── 事件 ─────────────────────────────────────────────────────────── */
function ev(t,which,arg,x,y){ fetch('/ev',{method:'POST',body:JSON.stringify({t,which,arg,x,y})}); }
function knob(w,d){ ev(1,w,d,0,0); }
var CALL_NAMES = {'-2':'丢了一个包','-1':'通话状态读不到','0':'空闲','1':'来电响铃','2':'拨出中','3':'对方振铃','4':'通话中','5':'保持'};
function simcall(st){
  var num = document.getElementById('cnum').value.trim(), name = document.getElementById('cname').value.trim();
  fetch('/call',{method:'POST',body:JSON.stringify({st:st,num:num,name:name})});
  document.getElementById('callrd').textContent = CALL_NAMES[String(st)] + (st > 0 ? ' · ' + num + (name ? ' · ' + name : '') : '');
}
function key(k){ ev(2,0,k,0,0); }
/* ★2026-09-23 触摸 = pointerdown 发按下(4) / pointerup 发抬起(5)。
   🚨 以前用 'click': 浏览器在**松开鼠标之后**才触发 click ⇒ 程序晚收到"按下", 按下反馈变成松手才亮
   (Will: "不应该是按下去就有反馈吗？为什么是抬起来才有反馈"); 而且从来不发抬起, 收音机长按、
   "按住一直亮"这些依赖抬起的行为在模拟器里都测不到。现在和车机触摸屏一样: 按下一个事件、抬起一个事件。 */
function touchXY(e){
  var r = img.getBoundingClientRect();
  var x = Math.round((e.clientX-r.left)/r.width*800);   /* 除以 rect 宽 => 与缩放无关 */
  var y = Math.round((e.clientY-r.top)/r.height*480);
  /* 🚨 钳位。不钳的话右下角实测会发出 (800,480)、左上角在低缩放下发出 (0,-1) ——
     越界坐标会一路进到场景的命中判定里。 */
  x = x < 0 ? 0 : (x > 799 ? 799 : x);
  y = y < 0 ? 0 : (y > 479 ? 479 : y);
  return [x, y];
}
var touchDown = false;
img.addEventListener('dragstart', function(e){ e.preventDefault(); });   /* 别让浏览器把图片当拖拽源 */
img.addEventListener('pointerdown', function(e){
  if(e.button !== 0) return;
  e.preventDefault();
  try{ img.setPointerCapture(e.pointerId); }catch(_){}                   /* 拖出图片再松手也收得到抬起 */
  var p = touchXY(e); touchDown = true;
  document.getElementById('touch').textContent = '触摸 ' + p[0] + ', ' + p[1];
  ev(4,0,0,p[0],p[1]);
});
function touchUp(e){
  if(!touchDown) return;
  touchDown = false;
  var p = touchXY(e);
  ev(5,0,0,p[0],p[1]);
}
img.addEventListener('pointerup', touchUp);
/* 浏览器取消了手势(被系统手势 / 滚动抢走)= 不是一次点击: 在屏幕外抬起 ⇒ studio 判"抬起时不在按下的目标上", 这一下作废 */
img.addEventListener('pointercancel', function(e){ if(!touchDown) return; touchDown = false; ev(5,0,0,9999,9999); });   /* 别用 -1,-1: 落在左上角隐形返回键(x<70,y<52)里 */

/* 🚨 焦点守卫。右边有 19 个输入框, 没有这一段的话:
     空格打不进歌名、负号打不进任何数字框、上下键把每个 select 打废、
     中文输入法**每确认一个字**就发一次 播放/暂停 + 旋钮按下。
   面板做得再好看, 打不了字就是废的。 */
function typing(t){
  return !t ? false : (t.isContentEditable || /^(INPUT|SELECT|TEXTAREA)$/.test(t.tagName));
}
document.addEventListener('keydown', function(e){
  if(e.isComposing || e.keyCode === 229) return;        /* 输入法组字中 */
  if(e.metaKey || e.ctrlKey || e.altKey) return;        /* Cmd+- 是浏览器缩放, 不是我们的 */
  if(e.repeat) return;                                  /* 按住方向键别刷屏 */
  if(typing(e.target)) return;
  if(e.key=='ArrowRight')knob(0,1); else if(e.key=='ArrowLeft')knob(0,-1);
  else if(e.key=='ArrowDown'){e.preventDefault();knob(1,1);} else if(e.key=='ArrowUp'){e.preventDefault();knob(1,-1);}
  else if(e.key=='Enter'){e.preventDefault();key(9);}
  else if(e.key==' '){e.preventDefault();key(16);} else if(e.key=='Escape')key(8);
  else if(e.key=='-'){e.preventDefault();zstep(-1);}
  else if(e.key=='='){e.preventDefault();zstep(1);}
  else if(e.key=='_'){e.preventDefault();zstep(-1,1);}
  else if(e.key=='+'){e.preventDefault();zstep(1,1);}
});

/* ── 状态面板 ─────────────────────────────────────────────────────── */
function mmss(ms){
  var s = Math.max(0, Math.round(ms/1000)), m = Math.floor(s/60);
  return m + ':' + ('0'+(s%60)).slice(-2);
}
function push(){
  document.getElementById('vt').textContent = vol.value;
  vol.style.setProperty('--p', (vol.value/40*100)+'%');
  /* 派生读数: ms 是机器单位, 人读 mm:ss —— 省掉每次心算 */
  var p = +pos.value, d = +dur.value, r = (d>0) ? p/d : 0;
  document.getElementById('pbarf').style.width = (Math.min(1,Math.max(0,r))*100)+'%';
  document.getElementById('pbar').dataset.over = (d>0 && p>d) ? '1' : '0';
  document.getElementById('posrd').textContent =
    d>0 ? (mmss(p) + ' / ' + mmss(d) + ' · ' + (r*100).toFixed(1) + '%') : '时长为 0';
  document.getElementById('clkrd').textContent =
    ('0'+hh.value).slice(-2) + ':' + ('0'+mm.value).slice(-2);
  document.getElementById('btlkf').dataset.v = btlk.value;
  /* ⛔ 下面这 19 个 key 的拼写和引号是**和 C 侧的契约**(sim/nimo_sim_host.c 的 read_str/read_int
     靠 strstr 找 "key")。顺序可以动, 拼写一个字母都不能动。 */
  var s={volume:+vol.value, play_state:+play.value, source:+src.value,
    hour:+hh.value, minute:+mm.value,
    title:title.value, artist:artist.value, device:device.value,
    album:album.value, genre:genre.value,
    pos_ms:+pos.value, dur_ms:+dur.value,
    trk_cur:+trkc.value, trk_total:+trkt.value,
    shuffle:+shuf.value, repeat:+rept.value,
    bt_link:+btlk.value, freq_khz:+freq.value, amp:+amp.value};
  fetch('/state',{method:'POST',body:JSON.stringify(s)});
}
/* 两个预设 = 把"两种都要看过"这条纪律变成两次点击。只改控件的值, 不碰 19 个 key 的形状。 */
function preset(full){
  trkc.value = full ? 3 : 0;   trkt.value = full ? 12 : 0;
  shuf.value = full ? 1 : -1;  rept.value = full ? 2 : -1;
  btlk.value = full ? 1 : -1;
  genre.value = full ? '流行' : '';
  push();
}
push();
</script>
"""

# 页面版本 = 网页代码的哈希(代码一改就变); 网页每 1.2 秒问一次 /ver, 不一样就自己刷新
PAGE_VER = hashlib.sha1(PAGE.encode()).hexdigest()[:12]
PAGE_OUT = PAGE.replace("__PAGE_VER__", PAGE_VER)

class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def _send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)
    def do_GET(self):
        if self.path.startswith("/frame.png"):
            # 🚨 2026-09-20 **渲染进程死了 ≠ 画面不动。**
            #   frame.ppm 是磁盘文件, 进程没了它照样完好地躺在那儿 —— 于是网页
            #   一直显示最后一帧, 看上去"studio 卡死了", 实际是根本没在跑。
            #   (今天就这么骗了一次: 我为了测字库对齐 pkill 掉模拟器忘了拉回来。)
            #   shots.sh 顶部早就写过这个坑, 但**写在注释里拦不住** —— 判据得在代码里:
            #   服务端自己看进程在不在, 不在就当作"没有画面"回 503。
            if not renderer_alive():
                self._send(503, "text/plain", b"renderer not running"); return
            png = ppm_to_png()
            if png: self._send(200, "image/png", png)
            else:   self._send(503, "text/plain", b"no frame")
        elif self.path.startswith("/ver"):
            self._send(200, "text/plain", PAGE_VER.encode())
        else:
            self._send(200, "text/html; charset=utf-8", PAGE_OUT.encode())
    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        try: d = json.loads(self.rfile.read(n) or b"{}")
        except Exception: d = {}
        if self.path == "/ev":
            push_event(d.get("t",0), d.get("which",0), d.get("arg",0), d.get("x",0), d.get("y",0))
        elif self.path == "/state":
            write_state(d)
        elif self.path == "/call":
            write_sim_call(d)
        self._send(200, "application/json", b"{}")

if __name__ == "__main__":
    os.makedirs(RUN, exist_ok=True)
    # ★2026-09-23 多线程: 以前单线程, 网页发来的"按下"要排在正在处理的取帧请求后面。
    socketserver.ThreadingTCPServer.allow_reuse_address = True
    socketserver.ThreadingTCPServer.daemon_threads = True
    print("PCM Studio 控制台: http://localhost:%d  (页面版本 %s)" % (PORT, PAGE_VER))
    socketserver.ThreadingTCPServer(("127.0.0.1", PORT), H).serve_forever()
