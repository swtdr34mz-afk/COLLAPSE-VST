/* A demo of COLLAPSE (a WAV, 44.1 kHz): four patterns, eight seconds each, voiced as the plugin plays them (its
 * voicing, WEIGHT at its default: +4.5 dB at 70 Hz). render_demo out.wav */
#include "core/CollapseCore.h"
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>
#include <cmath>
int main(int argc, char **argv)
{
    std::vector<int16_t> out;
    /* WEIGHT's shelf, as the plugin has it */
    const double A = std::pow(10.0, 4.5 / 40.0), w = 2.0 * 3.14159265358979 * 70.0 / 44100.0, cs = std::cos(w);
    const double al = std::sin(w) / 2.0 * std::sqrt(2.0), sa = 2.0 * std::sqrt(A) * al, a0 = (A + 1) + (A - 1) * cs + sa;
    const float b0 = (float)(A * ((A + 1) - (A - 1) * cs + sa) / a0), b1 = (float)(2 * A * ((A - 1) - (A + 1) * cs) / a0);
    const float b2 = (float)(A * ((A + 1) - (A - 1) * cs - sa) / a0), a1 = (float)(-2 * ((A - 1) + (A + 1) * cs) / a0);
    const float a2 = (float)(((A + 1) + (A - 1) * cs - sa) / a0);
    float z[2][2] = {};
    auto weight = [&](int ch, float x) {
        const float y = b0 * x + z[ch][0];
        z[ch][0] = b1 * x - a1 * y + z[ch][1];
        z[ch][1] = b2 * x - a2 * y;
        return std::fabs(y) < 0.7f ? y : (y > 0 ? 1.0f : -1.0f) * (0.7f + 0.3f * std::tanh((std::fabs(y) - 0.7f) / 0.3f));
    };
    for (int P : {0, 2, 6, 8}) {
        auto c = std::make_unique<collapse::Core>();
        c->eng_init();
        c->eng_width(0.75f);   /* (the plugin's defaults: stereo, its room) */
        c->eng_hq_space(true);
        c->eng_aa(true);
        c->eng_guard(true);
        static pattern_t p;
        factory_load(P, &p);
        plugin_voicing(&p);
        c->eng_bind(&p);
        c->eng_play(1);
        float L[128], R[128];
        for (int b = 0; b < 44100 * 8 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            for (int i = 0; i < 128; i++) {
                out.push_back((int16_t)(weight(0, L[i]) * 30000.0f));
                out.push_back((int16_t)(weight(1, R[i]) * 30000.0f));
            }
        }
    }
    FILE *f = std::fopen(argc > 1 ? argv[1] : "COLLAPSE-demo.wav", "wb");
    const uint32_t n = (uint32_t)(out.size() * 2);
    const uint32_t h[] = {0x46464952u, 36u + n, 0x45564157u, 0x20746d66u, 16u, 0x00020001u, 44100u, 44100u * 4u, 0x00100004u, 0x61746164u, n};
    std::fwrite(h, 4, 11, f);
    std::fwrite(out.data(), 2, out.size(), f);
    std::fclose(f);
    return 0;
}
