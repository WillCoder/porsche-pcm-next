/*
 * pcm_i18n.h — PCM Studio · **界面文案的唯一出处**
 *
 * 【为什么是一张表而不是"哪里要就写哪里"】
 * 多语言最常见的坏死法不是翻错, 是**漏翻**: 加了个新按钮, 顺手写了中文,
 * 三个月后换成英文界面时那个按钮还是中文, 而且没人知道它在哪。
 * ⇒ 所以这里做了两件事, 缺一不可:
 *   ① 文案只能从这张表来(下面的 X 宏), 表里**一行就是一条**, 中英并排写, 漏一列编不过;
 *   ② `tools/build.sh` 有条 lint: **场景里的 gfx_text/shell_toast 不许出现中文字面量**。
 *      忘了走表的话构建当场红, 不用等到有人换语言才发现。
 *
 * 【enum 和表为什么不会对不齐】两者都由同一个 `I18N_LIST` 展开 ——
 * 结构上不存在"加了 enum 忘了加表项"这种事, 那是这类表最经典的段错误来源。
 *
 * 【默认英文】用户 2026-08-14 定的。中文是可选项, 不是基线。
 *
 * 📌 **日志和自检消息不进这张表**, 它们是给开发者看的、永远中文 ——
 *    翻译它们没有收益, 只会让表变长、让 lint 变吵。lint 也只看会画到屏上的那几个函数。
 */
#ifndef PCM_I18N_H
#define PCM_I18N_H

#include "pcm_sys.h"

/* 语言。**顺序就是配置文件里存的数字**, 别重排 —— 重排会把老用户的设置解释成另一种语言。 */
enum { LANG_EN = 0, LANG_ZH = 1, LANG_N };

/*  X(标识,                英文,                                   简体中文)  */
#define I18N_LIST(X) \
    /* ---- 通用: 音源名(三处共用, 别各写各的) ---- */ \
    X(STR_BLUETOOTH,   "Bluetooth",                       "蓝牙") \
    X(STR_RADIO,       "Radio",                           "收音机") \
    X(STR_SEEK,        "Seek",                            "搜台") \
    X(STR_AUX,         "AUX",                             "AUX") \
    X(STR_UNKNOWN,     "Unknown",                         "未知") \
    X(STR_VOLUME,      "Volume",                          "音量") \
    /* ---- 音源页 ---- */ \
    X(STR_SOURCE,      "Source",                          "音源") \
    X(STR_STOCK,       "Stock",                           "原厂") \
    X(STR_SRC_HINT,    "Tap a card to switch source",     "点卡片切换音源") \
    X(STR_NOW_PLAYING, "Now playing",                     "正在播放") \
    X(STR_TRACK,       "Track",                           "曲目") \
    X(STR_CUR_FREQ,    "Frequency",                       "当前频率") \
    X(STR_STATUS,      "Status",                          "状态") \
    X(STR_SRC_FAIL,    "Switch failed, source unchanged", "切换失败, 音源没变") \
    /* ---- 设置页 ---- */ \
    X(STR_SETTINGS,    "Settings",                        "设置") \
    X(STR_SET_SUB,     "Pages Studio takes over",         "哪些页面由 Studio 接管") \
    X(STR_STUDIO,      "Studio",                          "Studio") \
    X(STR_STOCK_UI,    "Stock UI",                        "原厂界面") \
    X(STR_HINT_BT,     "Studio's UI for Bluetooth",       "蓝牙播放页用 Studio 的界面") \
    X(STR_HINT_FM,     "Studio's UI for the radio",       "收音机页用 Studio 的界面") \
    X(STR_HINT_AUX,    "Studio's UI for AUX",             "AUX 页用 Studio 的界面") \
    X(STR_LANGUAGE,    "Language",                        "语言") \
    X(STR_HINT_LANG,   "Interface language",              "界面语言") \
    X(STR_STOCK_STATE, "Stock state (read-only)",         "原厂状态(只读)") \
    X(STR_CUR_SOURCE,  "Source",                          "当前音源") \
    X(STR_SRC_APP,     "src app",                         "音源 app") \
    X(STR_SRC_SLOT,    "src slot",                        "音源 slot") \
    X(STR_PAGE_ID,     "page id",                         "页 id") \
    X(STR_TK_STATE,    "takeover",                        "接管状态") \
    X(STR_STEREO    , "Stereo"                          , "立体声") \
    X(STR_PRESETS   , "Presets"                         , "预设") \
    X(STR_ACTIVE,      "active",                          "生效中") \
    X(STR_YIELDED,     "yielded",                         "已让开") \
    X(STR_VERSION,     "version",                         "版本") \
    X(STR_BT_LINK,     "phone link",                      "手机链路") \
    X(STR_LK_ON,       "connected",                       "连着") \
    X(STR_LK_OFF,      "gone",                            "不在") \
    X(STR_LK_UNK,      "unknown",                         "说不准") \
    /* ---- 声音(2026-09-19, 项目名来自原厂菜单树 SOUND_APP_* / SOUND_OPTION_*) ---- */ \
    X(STR_AMP,         "amplifier",                       "功放") \
    X(STR_AMP_ASK,     "ASK",                             "ASK") \
    X(STR_AMP_BOSE,    "BOSE",                            "BOSE") \
    X(STR_AMP_BURM,    "Burmester",                       "Burmester") \
    X(STR_AMP_UNK,     "not detected",                    "没检测到") \
    X(STR_VOL_OFFSET,  "volume offsets",                  "音量偏移") \
    X(STR_VO_GAL,      "speed-adaptive",                  "速度自适应") \
    X(STR_VO_NAVI,     "navigation",                      "导航提示") \
    X(STR_VO_RING,     "ringtone",                        "来电铃声") \
    X(STR_VO_TA,       "traffic news",                    "交通播报") \
    /* 🚨 这个标记是给**控件**用的, 不是装饰: 带它的控件必须画成禁用态且点了不发命令。 */ \
    X(STR_NOT_WIRED,   "not wired yet",                   "尚未接通") \
    X(STR_SOUND_NOTE,  "EQ does not reach the amp yet",   "均衡还没送到功放") \
    /* ---- Vehicle / Comfort Settings ---- */ \
    X(STR_CAR_LIGHT,   "Light & visibility",              "车灯与能见度") \
    X(STR_CAR_OUTLIGHT,"Exterior lights",                 "外部车灯") \
    X(STR_CAR_INLIGHT, "Interior lights",                 "车内灯") \
    X(STR_CAR_LRDRIVE, "L/R driving",                     "左/右行车灯") \
    X(STR_CAR_REVOPT,  "Reversing options",               "倒车选项") \
    X(STR_CAR_MIRLOW,  "Lowering mirror",                 "降低后视镜") \
    X(STR_CAR_MIRFOLD, "Mirror retract",                  "折叠后视镜") \
    X(STR_CAR_BLIND,   "Blind Opening",                   "打开后窗遮阳帘") \
    X(STR_CAR_LOCKING, "Door unlock",                     "车门解锁") \
    X(STR_CAR_DOORLOCK,"Door lock",                       "车门锁定") \
    X(STR_CAR_RELOCK,  "Relock time",                     "重新锁定时间") \
    X(STR_CAR_ENTRY,   "Comfort Entry",                   "进车辅助") \
    X(STR_CAR_WIPER,   "Wiper",                           "雨刷器") \
    X(STR_CAR_SECTLOCK,"Locking",                         "车门锁定与解锁") \
    X(STR_CAR_RAIN,    "Rain sensor",                     "雨量传感器") \
    X(STR_CAR_REARWIPE,"Rear wiper",                      "后雨刷器") \
    X(STR_CAR_AIRCON,  "Air conditioning",                "空调") \
    X(STR_CAR_ACSTYLE, "A/C style",                       "温控模式") \
    X(STR_CAR_VENT,    "Vent. panel",                     "通风区") \
    X(STR_CAR_CENTVENT,"Cent vent temp.",                 "中央冷却器") \
    X(STR_CAR_AIRCIRC, "Auto air circ.",                  "自动循环空气") \
    X(STR_PK_PDC,      "ParkAssist",                      "停车辅助系统") \
    X(STR_PK_PDC_SHOW, "Show ParkAssist",                 "显示停车辅助") \
    X(STR_PK_AUTO,     "Show ParkAssist in reverse",      "倒挡自动显示驻车辅助") \
    X(STR_PK_RVC,      "Rear view camera",                "后视摄像头") \
    X(STR_PK_RVC_ON,   "Activate rear view camera",       "打开后视摄像头") \
    X(STR_PK_GRID,     "RVC guide lines",                 "RVC 参考线") \
    X(STR_PK_MODE,     "Camera view mode",                "影像显示模式") \
    X(STR_PK_CAR,      "Vehicle model",                   "车型") \
    X(STR_CAR_UNSET,   "not set (factory default)",       "未设置(用原厂默认)") \
    X(STR_CAR_NOIMG,   "no image on this unit",           "本机无此车图") \
    X(STR_ON,          "On",                              "开") \
    X(STR_OFF,         "Off",                             "关") \
    X(STR_READONLY,    "read-only",                       "只读") \
    X(STR_SND_EXTAMP,  "external amp, not wired",         "外置功放, 尚未接通") \
    X(STR_SND_SURROUND,"Surround",                        "环绕声") \
    X(STR_SND_LINEAR,  "Linear",                          "Linear 平直") \
    X(STR_SND_PILOT,   "AudioPilot",                      "AudioPilot") \
    X(STR_SND_LOUDNESS,"Loudness",                        "响度") \
    X(STR_SND_SMOOTH,  "Smooth",                          "Smooth 柔和") \
    X(STR_SND_ANALOG,  "Analogue",                        "Analogue 模拟") \
    X(STR_SND_COND,    "Sound Conditioner",               "路况声音补偿") \
    X(STR_SND_51,      "5.1 Surround",                    "5.1 环绕声") \
    X(STR_SND_POS,     "Listening position",              "听音位置") \
    X(STR_SND_NOAMP,   "not on this amplifier",           "这台功放没有这项") \
    X(STR_SND_EFFECT,  "Effects",                         "音效") \
    X(STR_SND_TONE,    "Tone",                            "音调") \
    X(STR_SND_RDONLY,  "read-only for now",               "暂只读") \
    X(STR_CAR_SRC,     "setting names from stock firmware","设置项名称取自原厂固件") \
    X(STR_TK_BT,       "Bluetooth takeover",              "蓝牙接管") \
    X(STR_TK_FM,       "Radio takeover",                  "收音机接管") \
    X(STR_TK_AUX,      "AUX takeover",                    "AUX 接管") \
    X(STR_AUX_INPUT,   "3.5MM audio in",                  "3.5MM 音频输入") \
    X(STR_STOCK_PAGE,  "stock page id",                   "原厂页 id") \
    X(STR_SLOT_APP,    "src slot / app",                  "音源槽 / app") \
    X(STR_ABOUT,       "PCM Studio",                      "PCM Studio") \
    /* ---- 分层设置(二级, master-detail)---- */ \
    X(STR_CAT_DISPLAY,  "Display",                        "显示") \
    X(STR_CAT_SOUND,    "Sound",                          "声音") \
    X(STR_CAT_PARK,     "Park & Camera",                  "驻车影像") \
    X(STR_CAT_VEHICLE,  "Vehicle",                        "车辆") \
    X(STR_CAT_SYSTEM,   "System",                         "系统") \
    X(STR_CAT_TAKEOVER, "Takeover",                       "接管") \
    X(STR_CAT_STATUS,   "Status",                         "状态") \
    X(STR_SOON,         "Coming soon",                    "开发中") \
    X(STR_SOON_HINT,    "Backend integration in progress","后端接入中, 敬请期待") \
    X(STR_HINT_DISPLAY, "Brightness, day & night, theme", "亮度 · 昼夜 · 主题") \
    X(STR_HINT_SOUND,   "Bass, treble, balance, amp EQ",  "低音 · 高音 · 平衡 · 功放EQ") \
    X(STR_HINT_BTCAT,   "Devices, auto-connect",          "设备管理 · 自动连接") \
    X(STR_HINT_PARK,    "ParkAssist, rear view camera",   "停车辅助 · 后视摄像头") \
    X(STR_HINT_VEHICLE, "Lights, locking, wipers",        "灯光 · 落锁 · 雨刮 · 空调") \
    X(STR_HINT_SYSTEM,  "Language, units, date & time",   "语言 · 单位 · 日期时间") \
    X(STR_HINT_TAKEOVER,"Which pages Studio replaces",    "Studio 接管哪些页面") \
    X(STR_HINT_STATUS,  "Live stock state (read-only)",   "原厂实时状态(只读)") \
    X(STR_UNITS,        "Units",                          "单位") \
    X(STR_DATETIME,     "Date & time",                    "日期时间") \
    X(STR_RESET,        "Reset Studio settings",          "重置 Studio 设置") \
    X(STR_RESET_Q,      "Reset all Studio settings to defaults? Paired phones are kept.", "把 Studio 的全部设置恢复为默认? 已配对手机保留。") \
    X(STR_RESET_DO,     "Reset",                          "重置") \
    /* ---- 本机本次安装前恢复(D1, 不是 Studio 配置重置) ---- */ \
    X(STR_DR_ENTRY,     "Restore pre-install system",     "恢复安装前系统") \
    X(STR_DR_BIND,      "This unit, this installation",   "本机本次安装前") \
    X(STR_DR_CHECK,     "Checking installation record",   "正在核对安装记录") \
    X(STR_DR_CHECK_NOTE,"Checking this unit's saved record and recovery entry", "核对本机安装记录与恢复入口") \
    X(STR_DR_RECORD_OK, "Installation record verified",   "本机安装记录已核对") \
    X(STR_DR_META_ONLY, "Image readback will run during recovery preparation", "完整镜像读取将在恢复准备时执行") \
    X(STR_DR_TITLE,     "Restore this installation",      "恢复到本次安装前") \
    X(STR_DR_SUB,       "Return to this unit's saved pre-install system", "退回本机本次安装前的系统") \
    X(STR_DR_SCOPE,     "Restore scope",                  "恢复范围") \
    X(STR_DR_IFS1,      "Saved system partition (IFS1)",  "安装前系统区 IFS1") \
    X(STR_DR_IFS2,      "Saved application partition (IFS2)", "安装前应用区 IFS2") \
    X(STR_DR_FILES,     "Files changed by this installation", "本次安装改动的文件及自启入口") \
    X(STR_DR_RECORD,    "Unit-bound record",              "本机安装记录") \
    X(STR_DR_VERIFIED,  "Verified",                       "已核对") \
    X(STR_DR_POWER,     "Keep the engine running and remain with the vehicle", "保持发动机运转，人在车内") \
    X(STR_DR_NEXT,      "Next",                           "下一步") \
    X(STR_DR_FINAL,     "Final confirmation",             "最后确认") \
    X(STR_DR_STEP1,     "Step 1 of 2",                    "第 1 步 / 共 2 步") \
    X(STR_DR_STEP2,     "Step 2 of 2",                    "第 2 步 / 共 2 步") \
    X(STR_DR_INTENT,    "Save the request, then select Restart now", "先保存恢复请求，再点击立即重启") \
    X(STR_DR_EARLY,     "Firmware is restored by the early startup program", "固件由下次启动的早期程序恢复") \
    X(STR_DR_HOLD,      "Hold 3 seconds to restore",       "长按 3 秒 开始恢复") \
    X(STR_DR_HOLDING,   "Keep holding",                   "请继续按住") \
    X(STR_DR_RELEASE,   "Release to confirm",             "松手提交恢复") \
    X(STR_DR_HOLD_NOTE, "Fill the ring, then release",     "圆环走满后松手才提交") \
    X(STR_DR_CANCEL_HOLD,"Release early or slide out to cancel the hold", "提前松手或滑出按钮，本次确认作废") \
    X(STR_DR_SAVING,    "Saving recovery request",         "正在保存恢复请求") \
    X(STR_DR_SAVING_NOTE,"Keep power on; do not operate the screen", "保持供电，请勿操作屏幕") \
    X(STR_DR_NO_FLASH,  "This page prepares recovery; it does not write firmware", "本页只做恢复准备，不直接写入固件") \
    X(STR_DR_COLD,      "Request saved. Waiting for restart", "请求已保存，等待重启") \
    X(STR_DR_WAIT_USER, "Restarting now",                  "正在重启") \
    X(STR_DR_COLD1,     "Recovery request saved on this unit", "恢复请求已保存到本机") \
    X(STR_DR_COLD2,     "Restart now",                     "立即重启") \
    X(STR_DR_COLD3,     "Both saved firmware images will be restored together", "将在同一次恢复中写回两份安装前固件") \
    X(STR_DR_COLD4,     "If a USB drive is inserted, remove it first", "若插有 U 盘，请先拔出") \
    X(STR_DR_COLD5,     "Select Restart now below to begin recovery", "点击下方立即重启，开始恢复") \
    X(STR_DR_BENCH,     "Keep power connected",            "请勿断电") \
    X(STR_DR_FAIL,      "Recovery preparation incomplete", "恢复准备未完成") \
    X(STR_DR_FAIL_NOTE, "Keep the installation record and contact support", "请保留安装记录，联系维护者处理") \
    X(STR_DR_ERROR,     "Error code",                      "错误代码") \
    X(STR_CLK_FROM_CAR, "from the car",                   "来自车辆") \
    X(STR_NO_CONSUMER,  "nothing in Studio uses it yet",  "Studio 里还没有用到它的地方") \
    X(STR_BRIGHTNESS,   "Brightness",                     "亮度") \
    X(STR_DAYNIGHT,     "Day / Night",                    "昼夜模式") \
    X(STR_AUTO,         "Auto",                           "自动") \
    X(STR_DAY,          "Day",                            "白天") \
    X(STR_NIGHT,        "Night",                          "夜间") \
    X(STR_BASS,         "Bass",                           "低音") \
    X(STR_TREBLE,       "Treble",                         "高音") \
    X(STR_BALANCE,      "Balance",                        "平衡") \
    X(STR_FADER,        "Fader",                          "前后") \
    X(STR_BT_AUTOCONN,  "Auto-connect",                   "自动连接") \
    X(STR_BT_TAP_CONN,  "Tap to connect",                 "点击连接") \
    /* ---- 蓝牙播放页 ---- */ \
    X(STR_BT_TITLE,    "Bluetooth",                       "蓝牙播放") \
    X(STR_BT_CONNECT,  "Waiting for a phone",             "等待手机连接") \
    X(STR_BT_CONNECT2, "Pair this unit from your phone",  "在手机的蓝牙设置里选择本机") \
    X(STR_BT_IDLE,     "Start playing on your phone",     "在手机上开始播放") \
    X(STR_BT_WRONG,    "Source is not Bluetooth",         "音源不是蓝牙") \
    X(STR_BT_WRONG2,   "Pick Bluetooth on the source page","在音源页选择蓝牙") \
    X(STR_CONNECTED,   "Connected",                       "已连接") \
    /* ---- 电话页(2026-09-19) ---- */ \
    X(STR_PHONE_TITLE, "Phone",                           "电话") \
    X(STR_PH_DIAL,     "Call",                            "拨号") \
    X(STR_PH_ANSWER,   "Answer",                          "接听") \
    X(STR_PH_DECLINE,  "Decline",                         "拒绝") \
    X(STR_PH_ENDED,    "Call ended",                      "通话结束") \
    X(STR_PH_CLEAR,    "Clear",                           "清除") \
    X(STR_PH_HINT,     "Enter a number, then Call",       "输入号码后按拨号") \
    /* Call status strings */ \
    X(STR_PH_NOSTATE,  "Call status unavailable",         "通话状态读不到") \
    X(STR_PH_INCOMING, "Incoming call",                   "来电") \
    X(STR_PH_DIALLING, "Dialling",                        "正在拨出") \
    X(STR_PH_ALERTING, "Ringing",                         "对方振铃") \
    X(STR_PH_ACTIVE,   "In call",                         "通话中") \
    X(STR_PH_ONHOLD,   "On hold",                         "已保持") \
    X(STR_PH_WAITING,  "Call waiting",                    "呼叫等待") \
    X(STR_PH_HANGUP,   "End call",                        "挂断") \
    X(STR_PH_UNKNOWN,  "Unknown number",                  "未知号码") \
    /* ---- Phone tabs, filters & labels ---- */ \
    /* 省略号: 中文串用 U+2026, 英文串用三个 ASCII 句点(字库的 U+2026 是 CJK 居中字形, 跟在拉丁字母后像乱码)。 */ \
    /* 纯 ASCII 的数据和记号((N) +K p/N HH:MM ABC 99+ UTC)和连接符 "  ·  " 不进表(规格 §1-5)。 */ \
    X(STR_PH_TAB_RECENT,        "Recents",                    "最近通话") \
    X(STR_PH_TAB_CONTACTS,      "Contacts",                   "通讯录") \
    X(STR_PH_TAB_KEYPAD,        "Keypad",                     "拨号键盘") \
    X(STR_PH_FILTER_ALL,        "All",                        "全部") \
    X(STR_PH_MISSED,            "Missed",                     "未接") \
    X(STR_PH_OUT,               "Outgoing",                   "已拨") \
    X(STR_PH_IN,                "Incoming",                   "已接") \
    X(STR_PH_THIS_TRIP,         "This trip",                  "本次") \
    X(STR_PH_EDIT,              "Edit before calling",        "编辑后拨号") \
    X(STR_PH_DIAL_NORESP,       "Call did not start",         "拨号没有反应") \
    X(STR_PH_NODTMF,            "Keys only edit the number; no tones are sent", "按键只用于输入号码，不会发给对方") \
    X(STR_PB_BUSY,              "On a call, can't dial now",  "通话中，暂不能拨号") \
    X(STR_PB_NUMS_SFX,          " numbers",                   " 个号码") \
    X(STR_PB_NONUM,             "No number",                  "无号码") \
    X(STR_PB_FIRST4,            "First 4 shown",              "只显示前 4 个") \
    X(STR_PB_JUMP,              "Jump to letter",             "按首字母跳转") \
    X(STR_PB_ALLOW_HINT,        "If your phone asks, allow access to contacts and call history", "如手机弹出提示，请允许访问通讯录和通话记录") \
    X(STR_PB_EMPTY_CALLS,       "No call history received",   "没有读到通话记录") \
    X(STR_PB_EMPTY_CONTACTS,    "No contacts received",       "没有读到联系人") \
    X(STR_PB_EMPTY_SUB,         "If your phone has them, allow access on the phone and reconnect", "如手机上有记录，请在手机上允许访问后重新连接") \
    X(STR_PB_EMPTY_MISSED,      "No missed calls",            "没有未接来电") \
    X(STR_PB_MISSED_NOTSYNCED,  "Missed calls not synced yet", "未接来电还没同步") \
    X(STR_PB_CALLS_NOTSYNCED,   "Call history not synced yet", "通话记录还没同步") \
    X(STR_PB_CONTACTS_NOTSYNCED,"Contacts not synced yet",    "通讯录还没同步") \
    X(STR_PB_NOTREAD_CALLS,     "Call history not loaded yet", "还没读到通话记录") \
    X(STR_PB_NOTREAD_CONTACTS,  "Contacts not loaded yet",    "还没读到联系人") \
    X(STR_PB_NOTREAD_MISSED,    "Missed calls not loaded",    "没有读到未接来电") \
    X(STR_PB_OTHER_CALLS,       "Call history from this phone isn't loaded yet", "还没读到当前手机的通话记录") \
    X(STR_PB_LASTSYNC,          "Last synced data",           "上次同步的数据") \
    X(STR_PB_OTHER1,            "Nothing loaded from this phone yet", "还没读到当前手机的数据") \
    X(STR_PB_OTHER2,            "The previous phone's contacts and calls are hidden", "上一部手机的通讯录和通话记录已隐藏") \
    X(STR_PB_UPDATED,           "List updated",               "列表已更新") \
    X(STR_PB_DIAL_REQ,          "Call requested...",          "已发出拨号请求…") \
    /* 下面 3 条只在 CAP_PHONE_LINK=1 之后才许上屏(pcm_caps.h): 引用它们的场景代码必须包在 #if CAP_PHONE_LINK 里。在那之前 UI 如实表达"不知道", 不说"手机未连接"。 */ \
    X(STR_PB_OFFLINE,           "Phone not connected",        "手机未连接") \
    X(STR_PB_OFFLINE_SUB,       "Contacts and calls sync automatically when your phone connects", "手机连上后会自动同步通讯录和通话记录") \
    X(STR_PB_OFFLINE_BAR,       "Phone not connected · can't call", "手机未连接 · 暂不能拨号") \
    /* ---- 蓝牙设置流程 ---- */ \
    X(STR_BT_MYDEV,    "My Devices",                      "我的设备") \
    X(STR_BT_ADDDEV,   "Add Device",                      "添加设备") \
    X(STR_BT_NODEV,    "No paired devices",               "暂无配对设备") \
    X(STR_BT_DISCOVER, "Discoverable — pick this unit on your phone","可被发现 · 请在手机蓝牙里选择本机") \
    X(STR_BT_STOP,     "Stop",                            "停止") \
    X(STR_BT_PAIRREQ,  "Pairing Request",                 "配对请求") \
    X(STR_BT_PAIRMATCH,"Confirm this code matches your phone","确认此码与手机显示一致") \
    X(STR_BT_PAIR,     "Pair",                            "配对") \
    X(STR_CANCEL,      "Cancel",                          "取消") \
    X(STR_BT_FORGET,   "Forget",                          "忘记") \
    X(STR_BT_DISCONN,  "Disconnect",                      "断开") \
    X(STR_BT_DOCONN,   "Connect",                         "连接") \
    X(STR_BT_FORGET_Q, "Forget this device? It will need pairing again.", "忘记此设备? 下次需要重新配对。") \
    /* ---- 收音机页 ---- */ \
    X(STR_FM_HINT,     "Turn to tune, press for presets", "旋钮调台 · 确定选择预设") \
    X(STR_EMPTY,       "empty",                           "空") \
    X(STR_READING,     "reading",                         "读取中") \
    /* ---- AUX 页 ---- */ \
    X(STR_AUX_TITLE,   "AUX input",                       "AUX 输入") \
    X(STR_AUX_SUB,     "External source",                 "外部音源") \
    X(STR_AUX_ON,      "AUX selected",                    "已选中 AUX") \
    X(STR_AUX_OFF,     "Not on AUX",                      "当前不是 AUX") \
    X(STR_AUX_HINT,    "No track info on AUX, volume only","AUX 没有曲目信息, 只能调音量") \
    /* ---- 外壳 ---- */ \
    X(STR_NOT_BUILT,   "This page isn't built yet",       "这个页面还没做") \
    X(STR_NOT_SUPPORTED,"Not supported yet",              "暂不支持") \
    /* ---- 音源页第 2 页(电话 / 通讯录 / 设置 卡片的副标题) ---- */ \
    X(STR_SRC_PHONE_SUB,"Recents · Keypad",                "最近通话 · 拨号键盘") \
    X(STR_SRC_CON_SUB,  "Phone contacts",                  "手机通讯录") \
    X(STR_SRC_SET_SUB,  "Sound · Display · Car",           "声音 · 显示 · 车辆") \
    /* ---- ★v2.106 BOSE 试接: 屏上问答条(外壳) + 声音设置第 3 页(只在车用 + BOSE 时出现) ---- */ \
    X(STR_BQ_TAG,       "BOSE test",                       "BOSE 试接") \
    X(STR_BQ_BASE_Q,    "Before the test: is the radio audible?", "试蓝牙之前: 收音机有声音吗?") \
    X(STR_BQ_RESULT_Q,  "What do you hear now?",           "现在听到的是?") \
    X(STR_BQ_AFTER_Q,   "Is the radio back?",              "收音机回来了吗?") \
    X(STR_BQ_YES,       "Yes",                             "有") \
    X(STR_BQ_NO,        "No",                              "没有") \
    X(STR_BQ_BACK,      "It's back",                       "回来了") \
    X(STR_BQ_BT,        "Bluetooth music",                 "蓝牙音乐") \
    X(STR_BQ_FM,        "Still radio",                     "还是收音机") \
    X(STR_BQ_SILENT,    "Silence",                         "没声音") \
    X(STR_BQ_NOISE,     "Noise",                           "有杂音") \
    X(STR_BOSE_PAGE,    "BOSE Bluetooth audio",            "BOSE 蓝牙出声") \
    X(STR_BOSE_TRY,     "Try Bluetooth audio on BOSE",     "BOSE 上试蓝牙出声") \
    X(STR_BOSE_LAST,    "Last result",                     "上次结果") \
    X(STR_BOSE_TRYNOW,  "Try now",                         "现在试一次") \
    X(STR_BOSE_HINT,    "Turn the phone volume down first", "先把手机音量调低") \
    X(STR_BR_NONE,      "None yet",                        "还没有") \
    X(STR_BR_RUN,       "Testing…",                        "正在试") \
    X(STR_BR_OK,        "Sound OK",                        "出声") \
    X(STR_BR_FAIL,      "No sound (reverted)",             "没声/被拒(已退回)") \
    X(STR_BR_RBFAIL,    "Revert failed, power cycle",      "退回失败, 请冷启") \
    X(STR_BR_SKIP,      "Skipped (conditions)",            "跳过(条件不满足)") \
    X(STR_BOSE_OFF_TOAST,"BOSE Bluetooth audio is off (Settings)", "BOSE 蓝牙出声已关闭(设置里可开)") \
    X(STR_SCREEN_OFF,   "Screen off",                      "息屏") \
    X(STR_SCREEN_OFF_SUB,"Tap screen or key to wake",      "点击屏幕或按任意键唤醒") \
    X(STR_DIAG_LOG,     "Key Logs",                        "关键日志") \
    X(STR_DIAG_EMPTY,   "No key logs yet",                 "暂无关键日志") \
    /* ---- ★v2.131 调试日志模式(设置->系统第2页 + USB 自动导出弹窗) ---- */ \
    X(STR_SYS_MAINT,    "Recovery & Diagnostics",          "系统恢复与调试") \
    X(STR_DBG_MODE,     "Debug Log Mode",                  "调试日志模式") \
    X(STR_DBG_SUB_ON,   "Recording · ",                    "记录中 · ") \
    X(STR_DBG_SUB_OFF,  "24h HDD cache · USB auto-export", "开启后缓存 24h 日志 · 插 U 盘自动导出") \
    X(STR_DBG_BOOTS_SFX," runs",                           " 次") \
    X(STR_DBG_HINT,     "When ON, plug in any FAT32 USB to auto-export", "开启后插入任意 FAT32 U 盘自动导出，完成提示后拔出") \
    X(STR_DBG_TOAST_ING,"Exporting debug logs...",         "正在导出调试日志…") \
    X(STR_DBG_TOAST_OK, "Logs exported · Safe to unplug",  "日志已导出，可拔U盘") \
    X(STR_DBG_TOAST_ERR,"Debug log export failed",         "调试日志导出失败")

#define I18N_ENUM(id, en, zh) id,
enum { I18N_LIST(I18N_ENUM) STR_N };
#undef I18N_ENUM

#define I18N_ROW(id, en, zh) { en, zh },
static const char *const I18N_TAB[STR_N][LANG_N] = { I18N_LIST(I18N_ROW) };
#undef I18N_ROW

/* 取一条文案。
 * 🚨 越界返回 "?" 而不是崩 —— 屏上一个问号比一次空指针解引用好查一百倍,
 *   而且这里是**每帧都在跑**的路径, 一个坏 id 会让整台车黑屏。
 * 语言每次现查(plat_cfg_get 首次之后就是内存读), 所以设置一改当场生效, 不用重启。 */
static const char *T(int id){
    int lang;
    if(id < 0 || id >= STR_N) return "?";
    lang = plat_cfg_get(CFG_LANG);
    if(lang < 0 || lang >= LANG_N) lang = LANG_EN;
    return I18N_TAB[id][lang];
}

/* 语言自己的名字**永远用它自己的语言写**(英文行就写 English, 中文行就写 简体中文) ——
 * 这是国际惯例, 而且用户在看不懂当前界面语言时正是靠它找回来的。 */
static const char *lang_name(int lang){
    return (lang == LANG_ZH) ? "简体中文" : "English";
}

#endif /* PCM_I18N_H */
