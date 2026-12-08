/* The FM-1 firmware's engine (dsp/fm1) renders patterns 1 and 8 as the device does: the reference for engine_tests. */
#include "engine.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static void one(int P, const char *dir)
{
    static pattern_t p;
    const factory_t *f = &FACTORY[P];
    static int32_t lr[256];
    char fn[512];
    FILE *o;
    int t, k, s, b, i;
    memset(&p, 0, sizeof p);
    eng_init();
    p.bpm = f->bpm; p.mass = f->mass; p.chaos = f->chaos; p.drift = f->drift; p.drive = f->drive; p.space = f->space;
    p.pitch = f->pitch; p.swing = f->swing; p.glitch = f->glitch;
    for (t = 0; t < 6; t++) {
        track_t *tr = &p.tr[t];
        for (k = 0; k < 4; k++) { tr->p[k] = f->p[t][k]; tr->fx[k] = f->fx[t][k]; }
        tr->level = f->level[t];
        for (s = 0; f->steps[t][s]; s++) {
            if (f->steps[t][s] != '.') tr->steps[s >> 5] |= 1u << (s & 31);
            if (f->steps[t][s] == 'X') tr->acc[s >> 5] |= 1u << (s & 31);
        }
        tr->len = (uint8_t)s; tr->exc[0] = 10; tr->exc[1] = tr->exc[2] = 64; tr->mot[0] = 64; tr->mot[2] = 10; tr->mot[3] = 10; tr->link = 64;
    }
    p.web[0] = p.web[1] = p.web[2] = 64;
    eng_bind(&p);
    eng_play(1);
    snprintf(fn, sizeof fn, "%s/ref%d.raw", dir, P);
    o = fopen(fn, "wb");
    for (b = 0; b < 44100 * 6 / 128; b++) {
        float fl[256];
        eng_render(lr, 128, 8388608.0f);
        for (i = 0; i < 256; i++) fl[i] = (float)lr[i] / 8388608.0f;
        fwrite(fl, 4, 256, o);
    }
    fclose(o);
}
/* one pattern a run: the engine is the device's, all statics (a second pattern would start where the first left off) */
int main(int argc, char **argv) { one(argc > 2 ? atoi(argv[2]) : 0, argc > 1 ? argv[1] : "."); return 0; }
