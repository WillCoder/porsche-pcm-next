/*
 * sim_main.c — Standalone Simulator Entry Point for PCM Next UI & SDK
 *
 * SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "../sdk/nimo_sdk.h"
#include "../ui/sys/font_cap.h"
#include "nimo_sim_host.c"
#include "../ui/scenes/scene_btplay.c"
#include "../ui/scenes/scene_source.c"
#include "../ui/scenes/scene_radio.c"
#include "../ui/scenes/scene_aux.c"
#include "../ui/scenes/scene_phone.c"
#include "../ui/scenes/scene_settings.c"

#ifdef NIMO_EXAMPLE_HELLO
#include "../sdk/examples/scene_hello.c"
#endif

static unsigned char __attribute__((aligned(4))) g_sim_fontbuf[STUDIO_FONT_CAP];

static void sim_load_fonts(void){
    const char *env_f = getenv("NIMO_FONT");
    const char *env_ko = getenv("NIMO_FONT_KO");
    const char *cands[] = { env_f, "fonts/studio_v3.fnt", 0 };
    const char *ko_cands[] = { env_ko, "fonts/studio_v3_ko.fnt", 0 };
    int i;

    for(i = 0; i < 2; i++){
        FILE *f;
        long flen;
        size_t n;
        if(!cands[i] || !cands[i][0]) continue;
        f = fopen(cands[i], "rb");
        if(!f) continue;
        fseek(f, 0, SEEK_END);
        flen = ftell(f);
        fseek(f, 0, SEEK_SET);
        if(flen <= 0 || flen > (long)sizeof g_sim_fontbuf){
            fclose(f);
            continue;
        }
        n = fread(g_sim_fontbuf, 1, (size_t)flen, f);
        fclose(f);
        if(n > 0 && gfx_font_use_blob(g_sim_fontbuf, (int)n)){
            int k, aligned_n = (int)((n + 15u) & ~15u);
            for(k = 0; k < 2; k++){
                FILE *fk;
                long klen;
                size_t kn;
                if(!ko_cands[k] || !ko_cands[k][0]) continue;
                fk = fopen(ko_cands[k], "rb");
                if(!fk) continue;
                fseek(fk, 0, SEEK_END);
                klen = ftell(fk);
                fseek(fk, 0, SEEK_SET);
                if(klen > 0 && aligned_n + klen <= (long)sizeof g_sim_fontbuf){
                    kn = fread(g_sim_fontbuf + aligned_n, 1, (size_t)klen, fk);
                    if(kn > 0) (void)gfx_font_use_supp(g_sim_fontbuf + aligned_n, (int)kn);
                }
                fclose(fk);
                break;
            }
            return;
        }
    }
    fprintf(stderr, "[sim] no .fnt font loaded; using built-in 5x7 ASCII fallback\n");
}

int main(void){
    const char *sc;
    const char *dump;

    if(plat_init() != 0) return 1;
    sim_load_fonts();

    shell_register(&SCENE_SOURCE);
    shell_register(&SCENE_BTPLAY);
    shell_register(&SCENE_RADIO);
    shell_register(&SCENE_AUX);
    shell_register(&SCENE_PHONE);
    shell_register(&SCENE_SETTINGS);
#ifdef NIMO_EXAMPLE_HELLO
    shell_register(&SCENE_HELLO);
#endif

    sc = getenv("STUDIO_SCENE");
    if(sc && *sc) shell_goto(sc);
    else if(!shell_home()) return 1;

    dump = getenv("STUDIO_DUMP_PPM");
    if(dump && *dump){
        shell_tick();
        g_sim_t0_ms -= 500u;
        shell_invalidate();
        shell_tick();
        sim_write_ppm(dump);
        plat_shutdown();
        return 0;
    }

    for(;;){
        shell_tick();
        usleep(33000);
    }
    return 0;
}
