#pragma once
/* 16x oversampling for one nonlinear stage: four linear-phase halfband stages up,
 * the curve at 16x, four stages down. Kaiser-windowed (about 80 dB), passband to ~19 kHz
 * at 44.1 kHz. The delay is a whole number of samples (latency()), the same every call,
 * so the stage can be switched between a curve and a straight line without a jump. */
#include <cmath>

namespace collapse {

struct OsTaps {
    int M[4] = { 39, 11, 7, 5 };     /* centre of each halfband (odd); taps = 2M+1 */
    float h[4][40] = {};             /* the non-zero side taps h[2j], j = 0..M */
    int pad = 0, lat = 0;
    OsTaps()
    {
        for (int s = 0; s < 4; ++s) {
            const int m = M[s], n = 2 * m + 1;
            const double beta = 7.857;
            auto i0 = [](double x) { double a = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); a += t; } return a; };
            double sum = 0;
            for (int j = 0; j <= m; ++j) {
                const int i = 2 * j;
                const double d = (i - m) * 0.5, PI = 3.14159265358979323846;
                const double r = 2.0 * i / (n - 1) - 1.0;
                const double w = i0(beta * std::sqrt(std::fmax(0.0, 1.0 - r * r))) / i0(beta);
                h[s][j] = (float)(0.5 * std::sin(PI * d) / (PI * d) * w);
                sum += h[s][j];
            }
            for (int j = 0; j <= m; ++j)             /* side taps sum to 0.5: DC passes exactly */
                h[s][j] = (float)(h[s][j] * 0.5 / sum);
        }
        int t16 = 0;
        for (int s = 0; s < 4; ++s)
            t16 += 2 * M[s] * (8 >> s);              /* up + down, in 16x samples */
        pad = (16 - t16 % 16) % 16;
        lat = (t16 + pad) / 16;
    }
};
inline const OsTaps &osTaps() { static const OsTaps t; return t; }

/* a tanh good to ~1e-6, much cheaper than std::tanh (it runs 16 times per sample) */
inline float osTanh(float x)
{
    if (x > 4.97f) return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}

struct Os16 {
    struct Ring {
        float b[128] = {};
        int p = 0;
        void push(float x) { p = (p - 1) & 63; b[p] = b[p + 64] = x; }
        float at(int k) const { return b[p + k]; }   /* the sample k steps ago */
    };
    Ring up[4], de[4], dodd[4], pd;

    static int latency() { return osTaps().lat; }
    void reset() { *this = Os16(); }

    template <class F> float run(float x, F &&f)
    {
        const OsTaps &T = osTaps();
        float A[16], B[16], *a = A, *b = B;
        int n = 1;
        a[0] = x;
        for (int s = 0; s < 4; ++s, n *= 2) {
            const int m = T.M[s];
            for (int k = 0; k < n; ++k) {
                up[s].push(a[k]);
                float y = 0.0f;
                for (int j = 0; j <= m; ++j)
                    y += T.h[s][j] * up[s].at(j);
                b[2 * k] = 2.0f * y;
                b[2 * k + 1] = up[s].at((m - 1) / 2);
            }
            float *t = a; a = b; b = t;
        }
        for (int k = 0; k < 16; ++k) {
            float v = a[k];
            if (T.pad) { pd.push(v); v = pd.at(T.pad); }
            a[k] = f(v);
        }
        for (int s = 3; s >= 0; --s) {
            const int m = T.M[s];
            n /= 2;
            for (int k = 0; k < n; ++k) {
                de[s].push(a[2 * k]);
                dodd[s].push(a[2 * k + 1]);
                float y = 0.5f * dodd[s].at((m + 1) / 2);
                for (int j = 0; j <= m; ++j)
                    y += T.h[s][j] * de[s].at(j);
                b[k] = y;
            }
            float *t = a; a = b; b = t;
        }
        if (!(std::fabs(a[0]) < 1.0e6f)) {          /* a broken number never stays in the rings */
            reset();
            return 0.0f;
        }
        return a[0];
    }
};

} // namespace collapse
