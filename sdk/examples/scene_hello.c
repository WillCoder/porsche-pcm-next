/*
 * scene_hello.c — Minimal Custom Scene Example for PCM Next UI SDK
 *
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Nimo Studio (WillCoder)
 *
 * Build with: ./sim/build.sh --with-hello
 * Run with:   STUDIO_SCENE=hello ./build/pcm_next_sim
 */
#ifndef SCENE_HELLO_C
#define SCENE_HELLO_C

#include "../../ui/scenes/gfx.c"
#include "../../ui/sys/shell_draw.c"
#include "../../ui/sys/pcm_shell.c"
#include "../../ui/scenes/v3_theme.h"
#include "../../ui/scenes/v3_icons.h"

#define HELLO_CARD_X   48
#define HELLO_CARD_Y   96
#define HELLO_CARD_W   (SCR_W - 96)
#define HELLO_CARD_H   240

#define HELLO_BTN_Y    364
#define HELLO_BTN_H    54
#define HELLO_BTN_W    210
#define HELLO_BTN1_X   48
#define HELLO_BTN2_X   (HELLO_BTN1_X + HELLO_BTN_W + 18)
#define HELLO_BTN3_X   (HELLO_BTN2_X + HELLO_BTN_W + 18)

enum {
    HELLO_PR_PLAY = 1,
    HELLO_PR_NEXT,
    HELLO_PR_BACK
};

static const char *hello_src_label(int src){
    switch(src){
        case SRC_BT:  return "Bluetooth Audio";
        case SRC_FM:  return "FM / AM Radio";
        case SRC_AUX: return "AUX Input";
        default:      return "Standby";
    }
}

static void hello_render(u16_ *fb, const PcmState *st, unsigned t_ms){
    int playing = (st->play_state == PLAY_PLAYING);
    const char *title = st->title[0] ? st->title : "No Track Metadata";
    const char *artist = st->artist[0] ? st->artist : "PCM Next UI SDK v1";
    (void)t_ms;

    gfx_target(fb);
    v3_chrome_b(st, "SDK Example", FS_FOOT, 1);

    /* Main info card */
    gfx_rrect(HELLO_CARD_X, HELLO_CARD_Y, HELLO_CARD_W, HELLO_CARD_H, 16, V3_CARD);
    gfx_rrect_ring(HELLO_CARD_X, HELLO_CARD_Y, HELLO_CARD_W, HELLO_CARD_H, 16, V3_LINE, 255);

    gfx_text_s(HELLO_CARD_X + 28, HELLO_CARD_Y + 26, "NIMO SDK SAMPLE SCENE", FS_FOOT, V3_RED);
    gfx_text_s(HELLO_CARD_X + 28, HELLO_CARD_Y + 58, title, FS_TITLE, V3_INK);
    gfx_text_s(HELLO_CARD_X + 28, HELLO_CARD_Y + 98, artist, FS_BODY, V3_SEC);

    gfx_rect(HELLO_CARD_X + 28, HELLO_CARD_Y + 142, HELLO_CARD_W - 56, 1, 34, 42, 54);
    gfx_text_s(HELLO_CARD_X + 28, HELLO_CARD_Y + 162, "Source:", FS_FOOT, V3_MUT);
    gfx_text_s(HELLO_CARD_X + 110, HELLO_CARD_Y + 162, hello_src_label(st->source), FS_FOOT, V3_INK);
    gfx_text_s(HELLO_CARD_X + 28, HELLO_CARD_Y + 190, "ABI:", FS_FOOT, V3_MUT);
    gfx_text_s(HELLO_CARD_X + 110, HELLO_CARD_Y + 190, "800x480 RGBA5551 SHM + IPC (v1)", FS_FOOT, V3_SEC);

    /* Three action buttons with press feedback */
    {
        const char *lbl[3];
        int bx[3], i;
        lbl[0] = playing ? "Pause" : "Play";
        lbl[1] = "Next Track";
        lbl[2] = "Back";
        bx[0] = HELLO_BTN1_X;
        bx[1] = HELLO_BTN2_X;
        bx[2] = HELLO_BTN3_X;
        for(i = 0; i < 3; i++){
            int pr = shell_press_on(HELLO_PR_PLAY + i);
            int accent = (i == 0);
            int w, tx, ty = HELLO_BTN_Y + HELLO_BTN_H / 2;
            if(accent){
                if(pr) gfx_rrect(bx[i], HELLO_BTN_Y, HELLO_BTN_W, HELLO_BTN_H, 12, V3_PRESSED_SOLID(V3_RED));
                else   gfx_rrect(bx[i], HELLO_BTN_Y, HELLO_BTN_W, HELLO_BTN_H, 12, V3_RED);
            } else {
                if(pr) gfx_rrect(bx[i], HELLO_BTN_Y, HELLO_BTN_W, HELLO_BTN_H, 12, V3_PRESSED(V3_CARD2));
                else   gfx_rrect(bx[i], HELLO_BTN_Y, HELLO_BTN_W, HELLO_BTN_H, 12, V3_CARD2);
                gfx_rrect_ring(bx[i], HELLO_BTN_Y, HELLO_BTN_W, HELLO_BTN_H, 12, V3_LINE, 255);
            }
            w = gfx_text_w_s(lbl[i], FS_BODY);
            tx = bx[i] + (HELLO_BTN_W - w) / 2;
            if(accent) gfx_text_cy(tx, ty, lbl[i], FS_BODY, 255, 255, 255);
            else       gfx_text_cy(tx, ty, lbl[i], FS_BODY, V3_INK);
        }
    }
}

static int hello_event(const PcmEvent *ev, const PcmState *st){
    if(ev->type == EV_TOUCH_DOWN && ev->y >= HELLO_BTN_Y && ev->y < HELLO_BTN_Y + HELLO_BTN_H){
        if(ev->x >= HELLO_BTN1_X && ev->x < HELLO_BTN1_X + HELLO_BTN_W){
            PRESS_ACT(HELLO_PR_PLAY);
            plat_command(st->play_state == PLAY_PLAYING ? CMD_PAUSE : CMD_PLAY, 0);
            return 1;
        }
        if(ev->x >= HELLO_BTN2_X && ev->x < HELLO_BTN2_X + HELLO_BTN_W){
            PRESS_ACT(HELLO_PR_NEXT);
            plat_command(CMD_NEXT, 0);
            return 1;
        }
        if(ev->x >= HELLO_BTN3_X && ev->x < HELLO_BTN3_X + HELLO_BTN_W){
            PRESS_ACT(HELLO_PR_BACK);
            shell_back();
            return 1;
        }
    }
    if(ev->type == EV_KEY_DOWN && ev->arg == K_BACK){
        shell_back();
        return 1;
    }
    return 0;
}

static const PcmScene SCENE_HELLO = {
    "hello", STR_SETTINGS, 0, 0, hello_render, hello_event, 0, 0, 0, 0
};

#endif /* SCENE_HELLO_C */
