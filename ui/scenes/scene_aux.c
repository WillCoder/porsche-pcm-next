/*
 * scene_aux.c — 场景: AUX(V3 设计, 极简居中)
 * 规格见 v3-studio-port-spec-2026-08-25 的 ⑤: 圆徽章(插头图标+右上红点) + "AUX" + 副标题。
 * AUX 只有音量一个维度, 故意克制 —— 不塞进度条/曲目(那是假的)。
 */
#ifndef SCENE_AUX_C
#define SCENE_AUX_C

#include "gfx.c"
#include "../sys/shell_draw.c"
#include "../sys/pcm_shell.c"
#include "v3_theme.h"


static void aux_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    int cx=SCR_W/2, by=118+75, r, i; (void)t_ms;
    gfx_target(fb);
    v3_chrome_b(st, T(STR_AUX), FS_FOOT, 1);     /* ★2026-09-20 画出返回箭头 */

    /* 圆徽章: 150 直径, 单圆 #121926 + line 边圈(不做双圈, 免得看着像甜甜圈) */
    gfx_circle(cx, by, 75, 18,25,38);
    gfx_rrect_ring(cx-75, by-75, 150,150, 75, V3_LINE, 255);
    /* 竖向 3.5mm 插头(和设计稿一致): 顶部尖 + 身体 + 两道触点线 */
    { int R=223,G=230,B=240;
      for(i=-20;i<=-8;i++) for(r=-2;r<=2;r++) gfx_blend(cx+r, by+i, R,G,B,235);   /* 上柄 */
      { float body[4]={cx,by-8,cx,by+16}; gfx_shape(body,2,6.0f,0,0,R,G,B,235); } /* 身体(粗) */
      for(r=-8;r<=8;r++){ gfx_blend(cx+r, by-2, 12,16,25,255); gfx_blend(cx+r, by+3, 12,16,25,255); } /* 触点缝 */
    }
    /* 🔴 2026-09-19 **红点也删了**(注释自己写着"已连接")。
     *   跟那行"Connected"是同一件事: 我们观测不到 AUX 插没插, 画一个状态点就是在断言它。
     *   一个红点比一行字更糟 —— 字还能读出是什么意思, 点只会让人以为"它知道"。 */

    /* 名字 "AUX" 34px 居中 */
    { const char *nm=T(STR_AUX); int w=gfx_text_w_s(nm,FS_NUM);
      gfx_text_s(cx-w/2, 300, nm, FS_NUM, V3_INK); }
    /* 副标题: 只写输入类型。
     * 🔴 2026-09-19 **删掉了"已连接"**。它原来是个**硬编码字面量**, 跟任何状态都没关系 ——
     *   而我们**根本观测不到 AUX 插没插**(没有插入检测的通路, 台架连线都没接)。
     *   屏幕上写"已连接"就是在断言一件我们不知道的事, 正是本项目那条
     *   「**不许假渲染**」要拦的东西。
     * ⇒ 真要显示连接状态, 先找到插入检测的落点并做两态验证(插/拔各看一次), 在那之前什么都不写。 */
    { const char *sub=T(STR_AUX_INPUT);
      int ws=gfx_text_w_s(sub,FS_FOOT);
      gfx_text_s(cx-ws/2,346,sub,FS_FOOT,V3_MUT); }
}

static const PcmScene SCENE_AUX = {
    "aux", STR_AUX, 0, 0, aux_render, 0
};

#endif /* SCENE_AUX_C */
