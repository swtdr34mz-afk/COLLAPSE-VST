/* A demo of COLLAPSE (a WAV, 44.1 kHz): four patterns, eight seconds each. render_demo out.wav */
#include "core/CollapseCore.h"
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>
int main(int argc, char **argv)
{
    std::vector<int16_t> out;
    for (int P : {0, 8, 13, 6}) {
        auto c = std::make_unique<collapse::Core>();
        c->eng_init();
        static pattern_t p;
        factory_load(P, &p);
        c->eng_bind(&p);
        c->eng_play(1);
        float L[128], R[128];
        for (int b = 0; b < 44100 * 8 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            for (int i = 0; i < 128; i++) {
                out.push_back((int16_t)(L[i] * 30000.0f));
                out.push_back((int16_t)(R[i] * 30000.0f));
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
