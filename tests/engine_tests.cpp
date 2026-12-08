/* COLLAPSE's engine tests:
 * - the plugin's engine plays the FM-1's patterns sample for sample as the firmware does (the sound kept);
 * - every pattern: finite, never over full scale (the limiter), never silent;
 * - PLATE and STRING sound, a long DECAY still rings a second on;
 * - a hit queued at a sample lands there; the host's sixteenths play the steps. */
#include "core/CollapseCore.h"
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); fails++; } } while (0)

static std::unique_ptr<collapse::Core> fresh()
{
    auto c = std::make_unique<collapse::Core>();
    c->eng_init();
    return c;
}

static void portMatchesFirmware(int P)
{
    auto c = fresh();
    static pattern_t p;
    factory_load(P, &p);
    for (int t = 6; t < 8; t++) {                /* (the new instruments silent and apart: the FM-1's six alone) */
        p.tr[t].steps[0] = p.tr[t].steps[1] = 0;
        p.tr[t].link = 0;
        p.tr[t].fx[FX_CHAOS] = 0;
    }
    for (int t = 0; t < 6; t++)                  /* (the touches the app applies are not on the reference) */
        for (int k = 0; k < 4; k++) {
            p.tr[t].exc[k] = k == 0 ? 10 : k == 3 ? 0 : 64;
            p.tr[t].mot[k] = k == 0 ? 64 : k == 1 ? 0 : 10;
        }
    c->eng_bind(&p);
    c->eng_play(1);
    char fn[512];
    std::snprintf(fn, sizeof fn, "%s/ref%d.raw", REF_DIR, P);
    FILE *f = std::fopen(fn, "rb");
    CHECK(f != nullptr, "no reference %s", fn);
    if (!f)
        return;
    float L[128], R[128], ref[256];
    double worst = 0.0;
    long firstBad = -1;
    for (int b = 0; b < 44100 * 6 / 128; b++) {
        c->eng_render(L, R, nullptr, 128, 1.0f);
        if (std::fread(ref, 4, 256, f) != 256)
            break;
        for (int i = 0; i < 128; i++)
            {
                const double dd = std::fabs(L[i] - ref[2 * i]) + std::fabs(R[i] - ref[2 * i + 1]);
                if (dd > 1e-4 && firstBad < 0)
                    firstBad = (long)b * 128 + i;
                worst = std::fmax(worst, dd);
            }
    }
    std::fclose(f);
    CHECK(worst < 1e-4, "pattern %d differs from the FM-1 by %g", P, worst);
    std::printf("pattern %d vs FM-1: max difference %.2g (from sample %ld)\n", P, worst, firstBad);
}

int main()
{
    portMatchesFirmware(0);
    portMatchesFirmware(7);
    for (int P = 0; P < NPATTERNS; P++) {        /* every pattern: finite, under full scale, not silent */
        auto c = fresh();
        static pattern_t p;
        factory_load(P, &p);
        c->eng_bind(&p);
        c->eng_play(1);
        float L[128], R[128];
        double pk = 0.0, e = 0.0;
        bool bad = false;
        for (int b = 0; b < 44100 * 6 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            for (int i = 0; i < 128; i++) {
                bad = bad || !std::isfinite(L[i]) || !std::isfinite(R[i]);
                pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
                e += L[i] * L[i];
            }
        }
        CHECK(!bad, "pattern %d: not finite", P);
        CHECK(pk <= 1.0, "pattern %d: over full scale (%.3f)", P, pk);
        CHECK(e > 1.0, "pattern %d: silent", P);
    }
    for (int inst : {I_PLATE, I_STRING}) {      /* the new bodies sound, and a long decay rings on */
        auto c = fresh();
        static pattern_t p;
        factory_load(15, &p);
        for (auto &t : p.tr)
            t.steps[0] = t.steps[1] = 0;
        p.tr[inst].p[1] = 127;
        p.tr[inst].level = 110;
        p.space = 0;
        c->eng_bind(&p);
        c->eng_hit_at(inst, 1.0f, 0);
        float L[128], R[128];
        double early = 0.0, late = 0.0;
        for (int b = 0; b < 44100 * 2 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            for (int i = 0; i < 128; i++)
                (b * 128 < 22050 ? early : late) = std::fmax(b * 128 < 22050 ? early : late, std::fabs(L[i]));
        }
        CHECK(early > 0.05, "instrument %d: no sound (%.3f)", inst, early);
        CHECK(late > 0.002, "instrument %d: DECAY at full dies within a second (%.4f)", inst, late);
    }
    {   /* a hit queued at sample 77 of the block starts there, not before */
        auto c = fresh();
        static pattern_t p;
        factory_load(15, &p);
        for (auto &t : p.tr)
            t.steps[0] = t.steps[1] = 0;
        p.space = 0;
        c->eng_bind(&p);
        static float d[16][128];
        float *dp[16];
        for (int k = 0; k < 16; k++)
            dp[k] = d[k];
        float L[128], R[128];
        c->eng_render(L, R, dp, 128, 1.0f);      /* (settled) */
        c->eng_hit_at(I_KICK, 1.0f, 77);
        c->eng_render(L, R, dp, 128, 1.0f);
        int first = -1;
        for (int i = 0; i < 128 && first < 0; i++)
            if (std::fabs(d[0][i]) > 1e-4f)
                first = i;
        CHECK(first >= 77 && first <= 80, "a hit at 77 sounds at %d", first);
    }
    {   /* the host's sixteenths: a step at sample 30 of a block plays it */
        auto c = fresh();
        static pattern_t p;
        factory_load(15, &p);
        p.space = 0;
        c->eng_bind(&p);
        c->eng_host(1, 120.0f);
        float L[128], R[128];
        c->eng_host_step(30, 0);
        c->eng_render(L, R, nullptr, 128, 1.0f);
        CHECK(c->eng_step() == 0, "the host's step 0 not played (%d)", c->eng_step());
        c->eng_host_step(10, 1);
        c->eng_render(L, R, nullptr, 128, 1.0f);
        CHECK(c->eng_step() == 1, "the host's step 1 not played (%d)", c->eng_step());
    }
    for (int P = 0; P < NPATTERNS; P++) {        /* the plugin's sound (stereo, its room): finite, under full scale, wide (BLANK WEB: a kick alone, kept narrow) */
        auto c = fresh();
        c->eng_width(0.75f);
        c->eng_hq_space(true);
        c->eng_aa(true);
        static pattern_t p;
        factory_load(P, &p);
        plugin_voicing(&p);
        c->eng_bind(&p);
        c->eng_play(1);
        float L[128], R[128];
        double pk = 0.0, mid = 0.0, side = 0.0;
        bool bad = false;
        for (int b = 0; b < 44100 * 4 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            for (int i = 0; i < 128; i++) {
                bad = bad || !std::isfinite(L[i]) || !std::isfinite(R[i]);
                pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
                mid += (L[i] + R[i]) * (L[i] + R[i]);
                side += (L[i] - R[i]) * (L[i] - R[i]);
            }
        }
        CHECK(!bad && pk <= 1.0, "pattern %d in stereo: not finite or over (%.3f)", P, pk);
        CHECK(P == 15 || (side > mid * 0.005 && side < mid), "pattern %d in stereo: width %.3f", P, side / std::max(mid, 1e-9));
    }
    for (int P = 0; P < NPATTERNS; P++) {        /* STOP (plugin, guard on): quiet within 3 s, no whistle left ringing */
        auto c = fresh();
        c->eng_width(0.75f);
        c->eng_hq_space(true);
        c->eng_aa(true);
        c->eng_guard(true);
        static pattern_t p;
        factory_load(P, &p);
        plugin_voicing(&p);
        c->eng_bind(&p);
        c->eng_play(1);
        float L[128], R[128];
        for (int b = 0; b < 44100 * 3 / 128; b++)
            c->eng_render(L, R, nullptr, 128, 1.0f);
        c->eng_play(0);
        double pk = 0.0;
        for (int b = 0; b < 44100 * 4 / 128; b++) {
            c->eng_render(L, R, nullptr, 128, 1.0f);
            if (b > 44100 * 7 / 2 / 128)                  /* (the room's tail may still fade out over the last half second) */
                for (int i = 0; i < 128; i++)
                    pk = std::fmax(pk, std::fmax(std::fabs(L[i]), std::fabs(R[i])));
        }
        CHECK(pk < 0.01, "pattern %d: still sounding 3.5 s after STOP (%.4f)", P, pk);
    }
    {   /* 16x: a straight line comes out as the same signal, latency() later; a hard tanh at 15 kHz leaves no mirror at 900 Hz */
        collapse::Os16 a, b;
        const int d = collapse::Os16::latency(), n = 44100;
        std::vector<float> in(n), lin(n), os(n), raw(n);
        double err = 0.0;
        for (int i = 0; i < n; i++) {
            in[i] = 0.5f * std::sin(2.0 * 3.14159265358979 * 1000.0 * i / 44100.0);
            lin[i] = a.run(in[i], [](float x) { return x; });
            if (i >= d)
                err = std::fmax(err, std::fabs(lin[i] - in[i - d]));
            const float x = 0.9f * (float)std::sin(2.0 * 3.14159265358979 * 15000.0 * i / 44100.0);
            os[i] = b.run(x, [](float u) { return collapse::osTanh(4.0f * u); });
            raw[i] = std::tanh(4.0f * x);
        }
        CHECK(err < 1e-3, "16x: the straight line is not the signal (%.5f)", err);
        auto at = [&](const std::vector<float> &v, double f) {
            double re = 0, im = 0;
            for (int i = 4096; i < n; i++) {
                const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979 * (i - 4096) / (n - 4096));
                re += w * v[i] * std::cos(2.0 * 3.14159265358979 * f * i / 44100.0);
                im += w * v[i] * std::sin(2.0 * 3.14159265358979 * f * i / 44100.0);
            }
            return std::sqrt(re * re + im * im);
        };
        const double dbOs = 20 * std::log10(at(os, 900) / at(os, 15000)), dbRaw = 20 * std::log10(at(raw, 900) / at(raw, 15000));
        std::printf("aliasing at 900 Hz: plain %.1f dB, 16x %.1f dB\n", dbRaw, dbOs);
        CHECK(dbOs < -70.0 && dbRaw > -40.0, "16x: aliasing %.1f dB (plain %.1f dB)", dbOs, dbRaw);
    }
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
