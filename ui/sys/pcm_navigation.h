#ifndef PCM_NAVIGATION_H
#define PCM_NAVIGATION_H

/* Studio scene IDs, independent of stock menu IDs and backend processes. */
#ifndef STUDIO_HOME_SCENE
#define STUDIO_HOME_SCENE "source"
#endif

static const char *pcm_source_scene(int source){
    switch(source){
        case SRC_BT:  return "btplay";
        case SRC_FM:  return "radio";
        case SRC_AUX: return "aux";
        default:     return 0;
    }
}

/* ★2026-09-20 **反向映射: 场景 -> 音源**。
 * Will: "这个音源一定要跟着页面走 —— 我在导航选中哪个, 音源肯定要跟着切"。
 * 不是音源页(source/settings/boot/phone)就返回 SRC_NONE。 */
static int pcm_scene_source(const char *id){
    if(!id) return SRC_NONE;
    if(id[0]=='b' && id[1]=='t') return SRC_BT;       /* btplay */
    if(id[0]=='r' && id[1]=='a') return SRC_FM;       /* radio  */
    if(id[0]=='a' && id[1]=='u') return SRC_AUX;      /* aux    */
    return SRC_NONE;
}

/* ★2026-09-18 MEDIA 键的下一个音源(Will: "按 source 回到导航页, 按 media 切换源")。
 * 循环 蓝牙 -> 收音机 -> AUX -> 蓝牙。这台车上就这三个源。
 * ⚠️ 返回的是**音源**不是场景 —— 调用方拿到之后既要真切源也要跳页, 两件事都要做。
 *   只跳页不切源就是"屏幕切过去了、喇叭没变", 那正是今天修掉的一类 bug。 */
static int pcm_next_source(int cur){
    switch(cur){
        case SRC_BT:  return SRC_FM;
        case SRC_FM:  return SRC_AUX;
        default:      return SRC_BT;      /* AUX / 未知 都回蓝牙 */
    }
}

static const char *pcm_key_scene(int key){
    switch(key){
        case K_SOURCE: return "source";
        /* K_MEDIA 不在这儿处理 —— 它有副作用(真切源), 见 pcm_shell.c 的主循环。
         * 放在这张纯映射表里会变成"只跳页不切源"。 */
        /* K_RADIO 不在这儿 —— 和 K_MEDIA 同理, 它有副作用(要真切源), 见 pcm_shell.c 主循环。
         * 留在这张**纯映射表**里会退化成"只跳页不切源"。 */
        case K_PHONE:  return "phone";
        case K_SETUP:  return "settings";
        /* ★2026-09-23 Will: 设置页由 OPTION 拉起(source 页的齿轮已删)。在设置页再按 OPTION = 返回, 见
         *   pcm_shell.c shell_global_key。场景优先: 电话页焦点停在某一行时 OPTION 仍是"详情"(规格 §6.5)。 */
        case K_OPTION: return "settings";
        /* ★2026-09-23 Will: "SOUND 直接切到声音设置, INFO 切状态, CAR 切车辆"。三个键都进设置页, 落到哪个分类
         *   由设置页自己决定(scene_settings.c settings_key_cat): 外壳换页后把同一个键补发给它(pcm_key_redeliver)。 */
        case K_SOUND:  return "settings";
        case K_INFO:   return "settings";
        case K_CAR:    return "settings";
        default:      return 0;
    }
}
/* 进页意图(shell_goto_intent 带过去, 目标页 enter() 里 shell_intent() 读一次)。0 = 没有, 按页面自己的默认。 */
enum { INTENT_NONE = 0, INTENT_PHONE_CONTACTS };
/* 直达键: 换到 pcm_key_scene 给的那一页之后, 把**同一个键**再交给新页一次, 让它选到对应的分类。
 *   只给这几个键 —— 别的导航键(比如 PHONE)的页面自己也处理这个键(PHONE 在电话页 = 换页签),
 *   补发会变成"进页 + 多做一步"。已经在那一页时场景优先, 键直接到场景, 不经这里。 */
static int pcm_key_redeliver(int key){
    return key == K_SOUND || key == K_INFO || key == K_CAR;
}

/* 优先事件(来电/倒车/PDC)让出去抖决策 —— 纯逻辑无副作用, 可单元测。
 *   prio_active=此刻有优先事件, is_yield=当前是否已让出给原厂, *since=连续无事件计数(调用者持有),
 *   exit_hold=夺回前需连续多少拍无事件(去抖, 防来电建立期信号抖动)。
 *   返回: 0=保持不动, 1=应 yield(让出原厂), 2=应 reclaim(夺回盖屏)。
 * 语义: 有事件→立刻让出且清零计数(即使抖回也不夺回); 无事件→累计, 满 exit_hold 才夺回。 */
static int pcm_yield_decide(int prio_active, int is_yield, int *since, int exit_hold){
    if(prio_active){ *since = 0; return is_yield ? 0 : 1; }
    if(is_yield){ if(++(*since) >= exit_hold){ *since = 0; return 2; } }
    return 0;
}

#endif
