/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's sound engine (engine.h): the instruments, the web, the sequencer, the master. No libc here: the device
 * builds this unit on its own. */

#define RGB565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))

#define NBP(t) (sizeof(t) / sizeof((t)[0]))
#define CURVE(t, x) curve((t), NBP(t), (x))

float curve(const bp_t *t, uint32_t n, float x)
{
    uint32_t i;
    if (x <= (float)t[0].x)
        return t[0].y;
    for (i = 1; i < n; i++)
        if (x <= (float)t[i].x) {
            float a = (x - (float)t[i - 1].x) / (float)(t[i].x - t[i - 1].x);
            return t[i - 1].y + a * (t[i].y - t[i - 1].y);
        }
    return t[n - 1].y;
}

/* the zone nearest a value (for the knobs that choose: a type, a wave, a target) */
int nearest(const macro_t *k, float v)
{
    uint32_t z;
    int best = 0;
    float d = 1e9f;
    for (z = 0; z < k->nzones; z++) {
        float e = fm_fabsf(v - (float)k->centre[z]);
        if (e < d) {
            d = e;
            best = (int)z;
        }
    }
    return best;
}

float coef(float tau_s) { return tau_s <= 0.0f ? 0.0f : fm_expf(-1.0f / (tau_s * ENG_SR)); }
float onepole(float hz) { return 1.0f - fm_expf(-FM_TWO_PI * fm_clampf(hz, 5.0f, 18000.0f) / ENG_SR); }

/* white noise: each machine has its own generator (the two cores render machines at once), the sequencer its own */
inline float white(uint32_t *ns)
{
    uint32_t n = *ns;
    n ^= n << 13;
    n ^= n >> 17;
    n ^= n << 5;
    *ns = n;
    return (float)(int32_t)n * (1.0f / 2147483648.0f);
}
uint32_t seq_noise = 0x2545F491u;
inline float rnd01(void) { return 0.5f + 0.5f * white(&seq_noise); }

/* a soft clip that starts clean: drive 1 is untouched, the first 0.5 of drive blends tanh in */
inline float drive_clip(float x, float drive)
{
    float y = x * drive, sat = fm_clampf((drive - 1.0f) * 2.0f, 0.0f, 1.0f);
    if (aaOn)                            /* HQ: the same curve, at 16x (no aliasing) */
        return aaB[aaT].run(y, [sat](float u) { return u + sat * (osTanh(u) - u); });
    return sat > 0.0f ? y + sat * (fm_tanhf(y) - y) : y;
}

/* a TPT state variable filter (Zavalishin): stable when its frequency moves */
typedef struct {
    float a1, a2, a3, k;
} svf_c;
typedef struct {
    float ic1, ic2;
} svf_s;
void svf_set(svf_c *c, float hz, float q)
{
    float g = fm_tanf(FM_PI * fm_clampf(hz, 10.0f, 19000.0f) / ENG_SR);
    c->k = 1.0f / q;
    c->a1 = 1.0f / (1.0f + g * (g + c->k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}
/* one sample: the low-pass in *lp, the band-pass in *bp; returns the high-pass */
inline float svf_run(const svf_c *c, svf_s *s, float x, float *lp, float *bp)
{
    float v3 = x - s->ic2, v1 = c->a1 * s->ic1 + c->a2 * v3, v2 = s->ic2 + c->a2 * s->ic1 + c->a3 * v3;
    s->ic1 = 2.0f * v1 - s->ic1;
    s->ic2 = 2.0f * v2 - s->ic2;
    *lp = v2;
    *bp = v1;
    return x - c->k * v1 - v2;
}


/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's sound engine, the PHYSICAL BODIES: instruments that are not oscillators but masses on springs, simulated
 * at the sample rate (44.1 kHz), as Anukari does. A mallet pushes a mass for a moment; the springs carry the push
 * around the body; a microphone picks up how fast the masses move. Nothing is played back: the sound is the body
 * moving. A new hit on a body still ringing just pushes it again (as on a real drum), and the bodies push each other:
 * the kick shakes the snare's head (its wires buzz), the snare shakes the hats.
 *
 * Units: one time step is one sample, so a spring's stiffness over its mass is w^2, w = 2 pi f / 44100 (f the
 * frequency it rings at on its own). Integrated with symplectic Euler (velocity first, then position): stable while
 * w < 2, which every spring here stays well under.
 *
 * A DRUM HEAD (KICK, SNARE): a heavy centre on a NONLINEAR spring (it stiffens the further it is pushed: a hard hit
 * starts high and falls to its note as it rings out, the pitch sweep, with nobody drawing an envelope; a drag takes
 * the big swings out fast) and a ring of six light masses round it, each on the rim, tied to the centre and to its
 * neighbours (the overtones, the knock). Where the mallet lands moves between the centre and the ring at each hit.
 * The SNARE adds its wires: eight tiny masses under the head that the head slaps (a contact spring that only pushes),
 * each ringing on its own and scraping (rough contact: a little noise while they touch): the rattle.
 * The HATS: a metal plate, eight stiff masses at inharmonic pitches tied by springs that harden (cubic): the energy
 * of a hit spreads from mode to mode, a shimmer (ties that give way when stretched: the force stays bounded).
 * The PERC: three masses tuned to a struck object's modes (wood, skin, metal, glass), tied loosely: an LXR's modal
 * voice, built from springs.
 * The BASS: a string, sixteen masses in a row between two fixed ends, plucked near one end; its tension rises with how
 * far it is pulled (a hard pluck starts sharp and growls); the WOBBLE moves the pickup along the string in time.
 * The GLITCH: a ball dropped on a small plate. It bounces, each bounce shorter than the last (an accelerating stutter);
 * every impact strikes the plate (a click at the plate's pitch); at DATA each impact retunes the plate. When another
 * body shakes the plate, the ball dances on it.
 * Part of dsp/engine.c (included there). */
/* ============================================================ the bodies === */
float g_step;                     /* samples a step, now (the render's: the BASS's wobble follows it) */
/* PITCH, as Anukari's: time in the bodies runs faster or slower. Every frequency is scaled by it and every decay
 * shortened by it, as if the body were played back faster: (w = 2 pi f g_wscale, a decay of tau seconds lasts
 * tau g_tscale samples) */
float g_wsc[2] = {1.0f / ENG_SR, 1.0f / ENG_SR}, g_tsc[2] = {ENG_SR, ENG_SR};   /* (each core its own: a hit
                                          * may be tuned for itself, MOTION's PITCH, while the other core strikes) */
#define g_wscale g_wsc[plat_core() & 1u]
#define g_tscale g_tsc[plat_core() & 1u]
#define WMAX 1.2f                        /* (a spring never rings above this w, whatever PITCH does: stable) */
inline float k01(float v) { return fm_clampf(v, 0.0f, 127.0f) * (1.0f / 127.0f); }


typedef struct {
    float x0, v0;                        /* the centre */
    float x[KR], v[KR];                  /* the ring */
    float k0, kg, nl, nd, kr, ks, kn;    /* stiffness: w0^2, the centre's to ground, its nonlinearity; drag; ring to
                                          * rim, ring to centre, ring to ring */
    float inv_r;                         /* 1 / a ring mass's mass (the centre's is 1) */
    float d0, dr;                        /* damping each sample: the centre's, the ring's */
    float w0;
    float m_amp, m_len, m_left, m_pos;   /* the mallet: a raised cosine of force; m_pos 0 the centre .. 1 the ring */
    int m_mass;                          /* the ring mass it lands by */
    float mic_ring;                      /* how much of the ring the microphone hears */
} head_t;

/* a head tuned to f0 (Hz), its ring at ratio x f0, a full hit at most `sweep` times above its note, drag, decay (s),
 * the ring's decay (s) */
/* a body retuned while it rings keeps its energy: its swing scaled by sqrt(k before / k now) (a stiffer spring with
 * the same swing would hold more energy: retuned often, a body would be pumped up) */
inline float keep(float k_was, float k_now) { return k_was > 0.0f && k_now > 0.0f ? fm_sqrtf(k_was / k_now) : 1.0f; }

void head_set(head_t *b, float f0, float ratio, float sweep, float drag, float decay, float ring_decay)
{
    float w0 = FM_TWO_PI * f0 * g_wscale, wr = w0 * ratio, r2 = sweep * sweep, k0_was = b->k0, kr_was = b->kr, c, cr;
    int i;
    b->w0 = w0;
    b->k0 = w0 * w0;
    b->nl = (r2 - 1.0f) * r2 * r2 / (0.81f * 0.81f);   /* y^2 (1 + nl y^4) = v^2 at the top of a full hit (v ~0.9) */
    b->nd = drag;
    b->inv_r = 1.0f / 0.25f;
    b->kr = wr * wr * 0.25f;
    b->ks = b->k0 * 0.06f;
    b->kg = b->k0 - (float)KR * b->ks;   /* (the ties to the ring stiffen the centre: the ground less) */
    b->kn = b->kr * 0.4f;
    c = keep(k0_was, b->k0);
    cr = keep(kr_was, b->kr);
    b->x0 *= c;
    for (i = 0; i < KR; i++)
        b->x[i] *= cr;
    b->d0 = fm_expf(-1.0f / (decay * g_tscale));
    b->dr = fm_expf(-1.0f / (ring_decay * g_tscale));
}

void head_strike(head_t *b, float vel, float len, float pos, uint32_t *ns)
{
    b->m_len = b->m_left = len;
    b->m_amp = 2.0f * 0.9f * vel / len;  /* its impulse: the centre's speed ~0.9 * vel */
    b->m_pos = fm_clampf(pos, 0.0f, 0.9f);
    b->m_mass = (int)((0.5f + 0.5f * white(ns)) * (float)KR) % KR;
}

/* one sample: push is a force from outside on the centre (another body); f_ring[i] more on ring mass i (0: none) */
inline void head_run(head_t *b, float push, const float *f_ring)
{
    float f0 = push, f[KR], y, k;
    int i;
    y = b->x0 * b->w0;                   /* the centre's spring: stiffer the further out (clamped inside stability) */
    y *= y;
    k = b->kg + b->k0 * b->nl * y * y;
    if (k > 0.5f)
        k = 0.5f;
    f0 -= k * b->x0;
    for (i = 0; i < KR; i++) {           /* each ring mass: to the rim, to the centre, to its two neighbours */
        float l = b->x[i == 0 ? KR - 1 : i - 1], r = b->x[i + 1 == KR ? 0 : i + 1], d = b->x[i] - b->x0;
        f[i] = -b->kr * b->x[i] - b->ks * d - b->kn * (2.0f * b->x[i] - l - r);
        f0 += b->ks * d;
        if (f_ring)
            f[i] += f_ring[i];
    }
    if (b->m_left > 0.0f) {              /* the mallet */
        float ph = 1.0f - b->m_left / b->m_len, m = b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        f0 += m * (1.0f - b->m_pos);
        f[b->m_mass] += m * b->m_pos * 0.25f;
        b->m_left -= 1.0f;
    }
    b->v0 = (b->v0 + f0) * b->d0;
    b->v0 /= 1.0f + b->nd * b->v0 * b->v0;
    b->x0 += b->v0;
    for (i = 0; i < KR; i++) {
        b->v[i] = (b->v[i] + f[i] * b->inv_r) * b->dr;
        b->x[i] += b->v[i];
    }
}

inline float head_mic(const head_t *b) { return b->v0 + b->mic_ring * b->v[b->m_mass]; }

int body_bad(float out, float x)  /* a body that ran away (never: but then it is stopped); looked at every 64th */
{
    static uint32_t n;
    if (++n & 63u)
        return 0;
    return !(out == out) || fm_fabsf(x) > 1e5f;
}
void zero(void *p, uint32_t n)
{
    uint8_t *z = (uint8_t *)p;
    while (n--)
        *z++ = 0;
}

/* ----------------------------------------------------------------- KICK --- */
typedef struct {
    head_t h;
    float drive, makeup;
} kick_body_t;

void kick_body_hit(kick_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float tune = k01(p[0]), punch = k01(p[1]), decay = k01(p[2]), dirt = k01(p[3]);
    float f0 = 34.0f * fm_exp2f(tune * 1.35f);
    head_set(&b->h, f0, 2.2f + 1.6f * punch, 1.6f + 5.4f * punch, 0.002f + 0.02f * punch,
             0.06f + 1.4f * decay * decay, 0.008f + 0.05f * punch);
    b->h.mic_ring = 0.15f + 0.6f * punch;
    b->drive = 1.0f + 9.0f * dirt * dirt;
    b->makeup = 1.0f / (1.0f + 0.85f * dirt);
    head_strike(&b->h, vel, 2.0f + (1.0f - punch) * 180.0f,
                0.08f + 0.25f * (0.5f + 0.5f * white(ns)) + 0.004f * (p[1] - 64.0f), ns);
}

inline float kick_body_sample(kick_body_t *b, float push)
{
    float out;
    head_run(&b->h, push, 0);
    out = drive_clip(head_mic(&b->h), b->drive) * b->makeup;
    if (body_bad(out, b->h.x0)) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* ---------------------------------------------------------------- SNARE --- */


typedef struct {
    head_t h;
    float wx[NW], wv[NW];                /* the wires (in the head's units scaled by w0: ~1 at a full hit) */
    float wk[NW];                        /* their springs (w^2) */
    float wd;                            /* their damping a sample */
    float kc;                            /* the contact's stiffness */
    float gap;                           /* how far under the head they hang */
    float rough;                         /* the scrape: noise while touching */
    float snap;                          /* how loud the wires are */
    float drive, makeup;
    uint32_t ns;
} snare_body_t;

void snare_body_hit(snare_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float tune = k01(p[0]), snap = k01(p[1]), decay = k01(p[2]), dirt = k01(p[3]);
    float f0 = 150.0f * fm_exp2f((tune - 0.4f) * 1.6f), wt = fm_exp2f((tune - 0.4f) * 0.8f);
    int i;
    head_set(&b->h, f0, 1.59f, 1.35f, 0.01f, 0.05f + 0.25f * decay, 0.03f + 0.08f * decay);
    b->h.mic_ring = 0.5f;
    for (i = 0; i < NW; i++) {
        float w = fm_minf(FM_TWO_PI * WIRE_HZ[i] * wt * g_wscale, 0.7f);   /* (under 5 kHz: a contact switching
                                          * on and off near the sample rate would pump energy in) */
        b->wk[i] = w * w;
    }
    b->wd = fm_expf(-1.0f / ((0.004f + 0.03f * decay + 0.02f * snap) * g_tscale));
    b->kc = 0.6f;
    b->gap = 0.02f * (1.0f - snap);      /* tight wires (SNAP up): touching at once */
    b->rough = 0.3f + 1.2f * snap;
    b->snap = 1.2f + 3.5f * snap;
    b->drive = 1.0f + 9.0f * dirt * dirt;
    b->makeup = 0.8f / (1.0f + 0.85f * dirt);
    b->ns = *ns;
    head_strike(&b->h, vel, 6.0f + (1.0f - snap) * 30.0f, 0.2f + 0.4f * (0.5f + 0.5f * white(ns)), ns);
}

inline float snare_body_sample(snare_body_t *b, float push)
{
    float wire = 0.0f, scrape = 0.0f, out;
    int i;
    head_run(&b->h, push, 0);
    for (i = 0; i < NW; i++) {           /* each wire under ring mass i % 6: the head slaps it down, never pulls it
                                          * (a wire is so light the head does not feel it) */
        float hy = b->h.x[i % KR] * b->h.w0, pen = hy - b->wx[i] + b->gap, f = 0.0f;
        if (pen < 0.0f) {                /* touching: the contact pushes the wire down (with a loss), and it scrapes */
            f = b->kc * pen - 0.15f * b->wv[i];
            scrape -= pen;
        }
        b->wv[i] = (b->wv[i] - b->wk[i] * b->wx[i] + f) * b->wd;
        b->wv[i] *= 1.0f - fm_minf(0.05f * b->wv[i] * b->wv[i], 0.5f);
        b->wx[i] += b->wv[i];
        wire += b->wv[i];
    }
    out = head_mic(&b->h) + (wire * (4.0f / NW) + scrape * b->rough * white(&b->ns) * 0.05f) * b->snap;
    out = drive_clip(out, b->drive) * b->makeup;
    if (body_bad(out, b->h.x0) || body_bad(wire, b->wx[0])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* ----------------------------------------------------------------- HATS --- */


typedef struct {
    float x[NP], v[NP];
    float k[NP];                         /* each to its ground (w^2) */
    float kc, nl, lim, nl3;              /* the ties along the plate; how far they pull before they give way */
    float d;                             /* damping a sample */
    float m_amp, m_len, m_left;          /* the stick */
    float hp, hp_a;                      /* the microphone's high-pass */
    float sizzle, ring;                  /* the noise the moving plate makes, how much of the plate itself */
    float s_env, s_hp;
    uint32_t ns;
    float drive, makeup;
} hats_body_t;

void hats_body_hit(hats_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float tune = k01(p[0]), decay = k01(p[1]), metal = k01(p[2]), dirt = k01(p[3]);
    float t = fm_exp2f((tune - 0.5f) * 1.0f);
    int i;
    for (i = 0; i < NP; i++) {
        float w = fm_minf(FM_TWO_PI * PLATE_HZ[i] * t * (1.0f + 0.01f * white(ns)) * g_wscale, WMAX);
        b->x[i] *= keep(b->k[i], w * w);
        b->k[i] = w * w;
    }
    b->kc = 0.01f + 0.08f * metal;
    b->nl = 2.0f + 60.0f * metal * metal;
    b->lim = 1.0f / fm_sqrtf(b->nl);
    b->nl3 = b->nl * (1.0f / 3.0f);
    b->d = fm_expf(-1.0f / ((0.012f + 0.6f * decay * decay * decay) * g_tscale));
    b->m_len = b->m_left = 3.0f;
    b->m_amp = 2.0f * 1.6f * vel / 3.0f;
    b->hp_a = onepole(3000.0f * t);
    b->sizzle = 2.6f * (1.0f - metal) * fm_sqrtf(1.0f - metal);   /* (RING: none left) */
    b->ring = 0.35f + 0.9f * metal;
    b->ns = *ns;
    b->drive = 1.0f + 9.0f * dirt * dirt;
    b->makeup = 1.0f / (1.0f + 0.85f * dirt);
}

inline float hats_body_sample(hats_body_t *b, float push)
{
    float f[NP], m = 0.0f, out, ph = 0.0f;
    int i;
    for (i = 0; i < NP; i++)
        f[i] = -b->k[i] * b->x[i];
    for (i = 0; i < NP; i++) {           /* the ties across the plate (to the next and the third), nonlinear: the
                                          * energy spreads from mode to mode, the shimmer */
        int j;
        for (j = 1; j <= 3; j += 2) {
            int o = (i + j) % NP;
            float d = fm_clampf(b->x[i] - b->x[o], -b->lim, b->lim), t = b->kc * d * (1.0f - b->nl3 * d * d);
                                          /* (it gives way smoothly when stretched: d - nl d^3 / 3 up to lim =
                                          * 1 / sqrt(nl), flat past it; bounded, and without a kink a coarse step could
                                          * pump energy through) */
            f[i] -= t;
            f[o] += t;
        }
    }
    f[0] += push;
    if (b->m_left > 0.0f) {              /* the stick, on two masses */
        ph = 1.0f - b->m_left / b->m_len;
        ph = b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        f[0] += ph;
        f[3] += 0.5f * ph;
        b->m_left -= 1.0f;
    }
    for (i = 0; i < NP; i++) {           /* (and a drag: the air takes the big swings out fast, the small ones
                                          * hardly; the nonlinear ties alone can hold a big swing up) */
        float v = (b->v[i] + f[i]) * b->d;
        b->v[i] = v * (1.0f - fm_minf(0.01f * v * v, 0.5f));
        b->x[i] += b->v[i];
        m += b->v[i] * PLATE_MIC[i];
    }
    b->hp += b->hp_a * (m - b->hp);
    m -= b->hp;
    /* the sizzle: noise as loud as the plate moves (its many small modes, the air), high-passed */
    b->s_env += 0.01f * (fm_fabsf(m) - b->s_env);
    {
        float n = white(&b->ns) * b->s_env;
        b->s_hp += 0.35f * (n - b->s_hp);
        n -= b->s_hp;
        out = drive_clip((m * b->ring + n * b->sizzle) * 0.85f, b->drive) * b->makeup;   /* (x2.8: the drag's loss) */
    }
    if (body_bad(out, b->x[0])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

typedef struct {
    float x[3], v[3], k[3], d[3], kc;
    float m_amp, m_len, m_left, m_pos;
    float drive, makeup;
} perc_body_t;

void perc_body_hit(perc_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float tune = k01(p[0]), decay = k01(p[1]), dirt = k01(p[3]), f = 70.0f * fm_exp2f(tune * 5.0f);
    float r[3], tau = (0.02f + 0.8f * decay * decay) * CURVE(P_RING, p[2]);
    int i;
    r[0] = 1.0f;
    r[1] = CURVE(P_R1, p[2]);
    r[2] = CURVE(P_R2, p[2]);
    for (i = 0; i < 3; i++) {
        float w = fm_minf(FM_TWO_PI * f * r[i] * g_wscale, WMAX);
        b->x[i] *= keep(b->k[i], w * w);
        b->k[i] = w * w;
        b->d[i] = fm_expf(-1.0f / (tau / fm_sqrtf(r[i]) * g_tscale));   /* the higher modes die sooner */
    }
    b->kc = b->k[0] * 0.05f;
    b->m_len = b->m_left = 2.0f + 30.0f * (1.0f - k01(p[2]));        /* glass: a hard little stick, wood: soft */
    b->m_amp = 2.0f * 0.9f * vel / b->m_len;
    b->m_pos = 0.3f + 0.5f * (0.5f + 0.5f * white(ns));
    b->drive = 1.0f + 9.0f * dirt * dirt;
    b->makeup = 1.0f / (1.0f + 0.85f * dirt);
}

inline float perc_body_sample(perc_body_t *b, float push)
{
    float f[3], out;
    int i;
    for (i = 0; i < 3; i++)
        f[i] = -b->k[i] * b->x[i];
    f[0] -= b->kc * (b->x[0] - b->x[1]) - push;
    f[1] += b->kc * (b->x[0] - b->x[1]) - b->kc * (b->x[1] - b->x[2]);
    f[2] += b->kc * (b->x[1] - b->x[2]);
    if (b->m_left > 0.0f) {
        float ph = 1.0f - b->m_left / b->m_len, m = b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        f[0] += m;
        f[1] += m * b->m_pos;
        f[2] += m * b->m_pos * 0.6f;
        b->m_left -= 1.0f;
    }
    for (i = 0; i < 3; i++) {
        float v = (b->v[i] + f[i]) * b->d[i];
        b->v[i] = v * (1.0f - fm_minf(0.02f * v * v, 0.5f));   /* (the air, as the string's) */
        b->x[i] += b->v[i];
    }
    out = drive_clip((b->v[0] + 0.7f * b->v[1] + 0.5f * b->v[2]) * 0.8f, b->drive) * b->makeup;
    if (body_bad(out, b->x[0])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* ----------------------------------------------------------------- BASS --- */


typedef struct {
    float x[NS], v[NS];
    float k, nl, d, dh;                  /* tension (w^2 between neighbours), its rise with the pull, damping, the
                                          * highs' damping */
    float kt;                            /* the tension now */
    uint32_t n;
    float m_amp, m_len, m_left;
    int m_at;
    float lfo_ph, lfo_steps, lfo_depth, mic;   /* the pickup: where, how far the wobble moves it */
    float drive, makeup;
} bass_body_t;

void bass_body_hit(bass_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float semi = fm_floorf(CURVE(B_NOTE, p[0]) + 0.5f), decay = k01(p[1]), wo = k01(p[2]), dirt = k01(p[3]);
    float f = 41.2034f * fm_exp2f(semi / 12.0f), w1 = FM_TWO_PI * f * g_wscale, sk = w1 * (float)(NS + 1) / FM_PI;
    (void)ns;
    {
        float k = fm_minf(sk * sk, 0.25f);   /* (its highest mode, 2 sqrt(k), kept well under 2: stable, whatever the
                                          * pitch is moved to) */
        float c = keep(b->k, k);
        int i;
        for (i = 0; i < NS; i++)
            b->x[i] *= c;
        b->kt = b->kt > 0.0f ? b->kt * k / fm_maxf(b->k, 1e-9f) : k;
        b->k = k;
    }
    b->nl = 0.3f + 2.5f * dirt;
    b->d = fm_expf(-1.0f / ((0.15f + 3.5f * decay * decay) * g_tscale));
    b->dh = 0.0002f + 0.004f * (1.0f - dirt);   /* clean: the highs die fast (round); dirty: they ring (growl) */
    b->m_at = 2;
    b->m_len = b->m_left = 30.0f - 22.0f * dirt;
    b->m_amp = 2.0f * 0.5f * vel / b->m_len;
    b->lfo_depth = wo < 0.1f ? 0.0f : 0.3f + 0.7f * wo;
    b->lfo_steps = wo < 0.37f ? 4.0f : wo < 0.63f ? 2.0f : wo < 0.88f ? 1.0f : 0.5f;
    b->lfo_ph = 0.25f;
    b->mic = (float)NS * 0.45f;
    b->drive = 1.0f + 5.0f * dirt * dirt;
    b->makeup = 1.0f / (1.0f + 0.6f * dirt);
}

inline float bass_body_sample(bass_body_t *b, float push)
{
    float f[NS], k, prev = 0.0f, pos, out;
    int i, j;
    if (!(b->n++ & 7u)) {                /* the pull: how far the string is stretched (~1 at a hard pluck), every 8th */
        float e = b->x[0] * b->x[0] + b->x[NS - 1] * b->x[NS - 1];
        for (i = 0; i < NS - 1; i++) {
            float d = b->x[i + 1] - b->x[i];
            e += d * d;
        }
        e *= b->k * (1.0f / NS) * 4.0f;
        b->kt = fm_minf(b->k * (1.0f + fm_minf(b->nl * e, 3.0f)), 0.6f);
    }
    k = b->kt;
    for (i = 0; i < NS; i++) {           /* each mass between its neighbours (the ends fixed) */
        float next = i + 1 < NS ? b->x[i + 1] : 0.0f;
        f[i] = k * (prev + next - 2.0f * b->x[i]);
        prev = b->x[i];
    }
    f[NS / 2] += push;
    if (b->m_left > 0.0f) {              /* the pluck */
        float ph = 1.0f - b->m_left / b->m_len;
        f[b->m_at] += b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        b->m_left -= 1.0f;
    }
    prev = 0.0f;
    for (i = 0; i < NS; i++) {           /* velocities, the highs damped by the string's bending */
        float next = i + 1 < NS ? b->v[i + 1] : 0.0f, nv = (b->v[i] + f[i]) * b->d;
        nv += b->dh * (prev + next - 2.0f * b->v[i]);
        if (!(b->n & 3u))                /* (the air, every 4th sample: a string driven at its note by the others
                                          * never runs away) */
            nv *= 1.0f - fm_minf(0.08f * nv * nv, 0.5f);
        prev = b->v[i];
        b->v[i] = nv;
    }
    for (i = 0; i < NS; i++)
        b->x[i] += b->v[i];
    /* the pickup: between two masses, moved along the string by the wobble, in time */
    pos = b->mic;
    if (b->lfo_depth > 0.0f) {
        b->lfo_ph += 1.0f / (b->lfo_steps * fm_maxf(g_step, 1000.0f));
        if (b->lfo_ph >= 1.0f)
            b->lfo_ph -= 1.0f;
        pos = 1.0f + ((float)NS * 0.5f - 1.0f) * (1.0f - b->lfo_depth * (0.5f + 0.5f * fm_sin_turns(b->lfo_ph)));
    }
    j = (int)pos;
    pos -= (float)j;
    out = b->v[j] + pos * (b->v[j + 1] - b->v[j]);
    out = drive_clip(out * 2.2f, b->drive) * b->makeup;
    if (body_bad(out, b->x[NS / 2])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* --------------------------------------------------------------- GLITCH --- */
typedef struct {
    float y, vy, g, e;                   /* the ball: height, speed, gravity, its bounce */
    float x0, v0, x1, v1, k0, k1, kc, d0, d1;   /* the plate's two modes */
    float data;                          /* DATA: each impact retunes the plate this far */
    float k0_set;
    float crush_hold, crush_q, crush_n, crush_s, makeup;
    uint32_t ns;
} glitch_body_t;

#define GL_MB 0.3f                       /* the ball's mass (the plate's: 1) */

void glitch_body_hit(glitch_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float rate = k01(p[0]), pitch = k01(p[1]), len = k01(p[2]), crush = k01(p[3]);
    float ts = (0.003f + 0.07f * (1.0f - rate) * (1.0f - rate)) * g_tscale, vimp = 0.4f + 1.0f * vel;
    float f = 150.0f * fm_exp2f(pitch * 5.2f), w = fm_minf(FM_TWO_PI * f * g_wscale, 0.9f);
    float w1 = fm_minf(FM_TWO_PI * f * 2.71f * g_wscale, WMAX);
    b->k0 = b->k0_set = w * w;
    b->k1 = w1 * w1;
    b->kc = b->k0 * 0.08f;
    b->d0 = fm_expf(-1.0f / ((0.008f + 0.12f * len) * g_tscale));
    b->d1 = fm_expf(-1.0f / ((0.004f + 0.05f * len) * g_tscale));
    b->e = 0.45f + 0.5f * len;
    b->g = vimp / ts;                    /* dropped from rest: it lands after ts samples at vimp */
    if (vel > 0.0f) {
        b->y = b->x0 + 0.5f * vimp * ts;
        b->vy = 0.0f;
    }
    b->data = pitch > 0.75f ? (pitch - 0.75f) * 4.0f : 0.0f;
    b->crush_hold = 1.0f + 10.0f * crush * crush;
    b->crush_q = crush > 0.05f ? 96.0f - 88.0f * crush : 0.0f;
    b->makeup = 1.0f / (1.0f + 0.5f * crush);
    b->ns = *ns;
}

inline float glitch_body_sample(glitch_body_t *b, float push)
{
    float f0 = -b->k0 * b->x0 - b->kc * (b->x0 - b->x1) + push, f1 = -b->k1 * b->x1 + b->kc * (b->x0 - b->x1), out;
    b->v0 = (b->v0 + f0) * b->d0;
    b->x0 += b->v0;
    b->v1 = (b->v1 + f1) * b->d1;
    b->x1 += b->v1;
    if (b->g > 0.0f) {                   /* the ball */
        b->vy -= b->g;
        b->y += b->vy;
        if (b->y <= b->x0) {
            float vr = b->vy - b->v0;
            b->y = b->x0;
            if (vr < -0.02f) {           /* an impact: momentum shared, some of it bounced back (e) */
                float j = -(1.0f + b->e) * vr / (1.0f / GL_MB + 1.0f);
                b->vy += j / GL_MB;
                b->v0 -= j;
                if (b->data > 0.0f && vr < -0.06f) {   /* DATA: the plate retuned at each real impact (its energy
                                          * kept: the swing scaled, so a retune never pumps it up) */
                    float k = b->k0_set * fm_exp2f(b->data * 2.0f * white(&b->ns));
                    b->x0 *= fm_sqrtf(b->k0 / k);
                    b->k0 = k;
                }
            } else {                     /* lying on the plate: carried along, silently (a plate shaken down faster
                                          * than the ball falls throws it up again: it dances) */
                b->vy = b->v0;
            }
        }
    }
    out = b->v0 + 0.6f * b->v1;
    if (b->crush_q > 0.0f) {             /* CRUSH: fewer samples, fewer levels */
        b->crush_n += 1.0f;
        if (b->crush_n >= b->crush_hold) {
            b->crush_n -= b->crush_hold;
            b->crush_s = fm_floorf(out * b->crush_q + 0.5f) / b->crush_q;
        }
        out = b->crush_s;
    }
    out = (aaOn ? aaB[aaT].run(out * 1.4f, [](float u) { return osTanh(u); }) : fm_tanhf(out * 1.4f)) * b->makeup;
    if (body_bad(out, b->x0) || body_bad(out, b->y)) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* ---------------------------------------------------------------- PLATE --- */
/* The PLATE (the plugin's own): a big sheet of metal, from a gong to a bell. Twelve masses tuned to a free plate's
 * modes, tied to each other by springs that give way (cubic, as the HATS'): a hard hit pours energy from the low modes
 * into the high ones, the swell a struck gong has. WARP stiffens the whole plate with how far it swings: hit hard, it
 * starts sharp and sinks to its note (SWELL), at ROAR it groans. Part of the engine (dsp/core/CollapseCore.h). */

typedef struct {
    float x[NG], v[NG];
    float k[NG], kt[NG];                 /* each mode's spring (w^2) as tuned, and now (WARP) */
    float d[NG];                         /* damping a sample (the high modes die sooner) */
    float kc, nl3, lim;                  /* the ties between neighbouring modes */
    float warp, e;                       /* WARP: how much the swing stiffens it; the swing now */
    float m_amp, m_len, m_left, m_w[NG]; /* the mallet, how it lands on each mode */
    float hp, hp_a;
    uint32_t n;
    float drive, makeup;
} plate_body_t;

void plate_body_hit(plate_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float size = k01(p[0]), decay = k01(p[1]), warp = k01(p[2]), dirt = k01(p[3]);
    float f = 48.0f * fm_exp2f(size * 3.9f), tau = 0.12f + 9.0f * decay * decay * decay + 0.4f * decay;
    float pos = 0.5f + 0.5f * white(ns);  /* where the mallet lands: the centre .. the rim */
    int i;
    for (i = 0; i < NG; i++) {
        float w = fm_minf(FM_TWO_PI * f * PG_RATIO[i] * (1.0f + 0.004f * white(ns)) * g_wscale, WMAX);
        float c = keep(b->k[i], w * w);
        b->x[i] *= c;
        b->k[i] = w * w;
        if (b->kt[i] <= 0.0f)
            b->kt[i] = b->k[i];
        b->d[i] = fm_expf(-1.0f / (tau / fm_sqrtf(PG_RATIO[i]) * g_tscale));
        /* the centre strikes the low modes, the rim the high ones */
        b->m_w[i] = (i & 1 ? pos : 1.0f - 0.6f * pos) / (1.0f + 0.15f * (float)i);
    }
    b->kc = b->k[0] * (0.01f + 0.25f * warp);
    {
        float nl = 2.0f + 70.0f * warp * warp;
        b->lim = 1.0f / fm_sqrtf(nl);
        b->nl3 = nl * (1.0f / 3.0f);
    }
    b->warp = 0.15f + 3.5f * warp * warp;
    b->m_len = b->m_left = fm_clampf(70.0f - 60.0f * size, 4.0f, 70.0f) * (1.2f - 0.4f * vel);   /* a gong's soft
                                          * beater, a bell's hard one; harder the harder it is hit */
    b->m_amp = 2.0f * 0.7f * vel / b->m_len;
    b->hp_a = onepole(25.0f + 60.0f * size);
    b->drive = 1.0f + 9.0f * dirt * dirt;
    b->makeup = 1.0f / (1.0f + 0.85f * dirt);
}

inline float plate_body_sample(plate_body_t *b, float push)
{
    float f[NG], m = 0.0f, out;
    int i;
    if (!(b->n++ & 7u)) {                /* WARP: the swing now (every 8th): the springs stiffen with it */
        float e = 0.0f;
        for (i = 0; i < NG; i++)
            e += b->x[i] * b->x[i] * b->k[i] + b->v[i] * b->v[i];
        b->e = e;
        for (i = 0; i < NG; i++)
            b->kt[i] = fm_minf(b->k[i] * (1.0f + fm_minf(b->warp * e * 4.0f, 1.2f)), WMAX * WMAX);
    }
    for (i = 0; i < NG; i++)
        f[i] = -b->kt[i] * b->x[i];
    for (i = 0; i + 1 < NG; i++) {       /* neighbouring modes tied (bounded: they give way when stretched) */
        float d = fm_clampf(b->x[i] - b->x[i + 1], -b->lim, b->lim), t = b->kc * d * (1.0f - b->nl3 * d * d);
        f[i] -= t;
        f[i + 1] += t;
    }
    f[0] += push;
    f[2] += 0.5f * push;
    if (b->m_left > 0.0f) {
        float ph = 1.0f - b->m_left / b->m_len, mm = b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        for (i = 0; i < NG; i++)
            f[i] += mm * b->m_w[i];
        b->m_left -= 1.0f;
    }
    for (i = 0; i < NG; i++) {
        float v = (b->v[i] + f[i]) * b->d[i];
        b->v[i] = v * (1.0f - fm_minf(0.01f * v * v, 0.5f));   /* (the air) */
        b->x[i] += b->v[i];
        m += b->v[i] * PG_MIC[i];
    }
    b->hp += b->hp_a * (m - b->hp);
    out = drive_clip((m - b->hp) * 0.9f, b->drive) * b->makeup;
    if (body_bad(out, b->x[0])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}

/* --------------------------------------------------------------- STRING --- */
/* The STRING (the plugin's own): twelve masses in a row between two fixed ends, as the BASS's string but higher and
 * tuned to a note, plucked where TONE says (the middle with felt: round; near the end with a wire: bright). BUZZ lays
 * the string on a curved bridge at one end (a contact that only pushes, as the snare's wires): it slaps against it
 * and buzzes, a sitar's jawari; at FUZZ it is driven hard too. */

typedef struct {
    float x[NT], v[NT];
    float k, d, dh;                      /* tension (w^2 between neighbours), damping, the highs' damping */
    float m_amp, m_len, m_left;
    int m_at;
    float bridge, gap;                   /* the bridge: how stiff, how far under the string */
    float drive, makeup;
    uint32_t ns;
} string_body_t;

void string_body_hit(string_body_t *b, const float *p, float vel, uint32_t *ns)
{
    float semi = fm_floorf(CURVE(S_NOTE, p[0]) + 0.5f), decay = k01(p[1]), tone = k01(p[2]), buzz = k01(p[3]);
    float f = 82.4069f * fm_exp2f(semi / 12.0f), w1 = FM_TWO_PI * f * g_wscale, sk = w1 * (float)(NT + 1) / FM_PI;
    float k = fm_minf(sk * sk, 0.25f), c = keep(b->k, k);
    int i;
    for (i = 0; i < NT; i++)
        b->x[i] *= c;
    b->k = k;
    b->d = fm_expf(-1.0f / ((0.06f + 6.0f * decay * decay) * g_tscale));
    b->dh = 0.00004f + 0.0016f * (1.0f - tone) * (1.0f - tone);   /* felt: the highs gone at once (small: the note itself must ring as long as DECAY says) */
    b->m_at = tone > 0.75f ? 0 : tone > 0.4f ? 1 : tone > 0.15f ? 2 : NT / 2 - 1;
    b->m_len = b->m_left = 2.0f + 40.0f * (1.0f - tone) * (1.0f - tone);
    b->m_amp = 2.0f * 0.45f * vel / b->m_len;
    b->bridge = buzz < 0.05f ? 0.0f : 0.3f + 0.6f * buzz;
    b->gap = 0.02f * (1.0f - buzz);
    b->drive = 1.0f + (buzz > 0.75f ? 14.0f * (buzz - 0.75f) * 4.0f : 0.0f);
    b->makeup = 1.0f / (1.0f + 0.5f * (b->drive - 1.0f) * 0.1f);
    b->ns = *ns;
}

inline float string_body_sample(string_body_t *b, float push)
{
    float f[NT], prev = 0.0f, out;
    int i;
    for (i = 0; i < NT; i++) {
        float next = i + 1 < NT ? b->x[i + 1] : 0.0f;
        f[i] = b->k * (prev + next - 2.0f * b->x[i]);
        prev = b->x[i];
    }
    if (b->bridge > 0.0f) {              /* the bridge under the first mass: it only pushes, and it rasps */
        float pen = b->x[0] + b->gap;
        if (pen < 0.0f)
            f[0] -= b->bridge * pen + 0.02f * pen * white(&b->ns);
    }
    f[NT / 2] += push;
    if (b->m_left > 0.0f) {
        float ph = 1.0f - b->m_left / b->m_len;
        f[b->m_at] += b->m_amp * (0.5f - 0.5f * fm_cosf(FM_TWO_PI * ph));
        b->m_left -= 1.0f;
    }
    prev = 0.0f;
    for (i = 0; i < NT; i++) {
        float next = i + 1 < NT ? b->v[i + 1] : 0.0f, nv = (b->v[i] + f[i]) * b->d;
        nv += b->dh * (prev + next - 2.0f * b->v[i]);
        nv *= 1.0f - fm_minf(0.05f * nv * nv, 0.5f);
        prev = b->v[i];
        b->v[i] = nv;
    }
    for (i = 0; i < NT; i++)
        b->x[i] += b->v[i];
    out = (b->v[NT - 3] + 0.5f * b->v[1]) * 4.2f;
    out = drive_clip(out, b->drive) * b->makeup;
    if (body_bad(out, b->x[NT / 2])) {
        zero(b, sizeof *b);
        return 0.0f;
    }
    return out;
}


/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* COLLAPSE's sound engine, the PHYSICS WEB. Each instrument is a mass on four springs, one per knob: its displacement
 * is how far the web has pushed that knob from where it was set. A hit kicks the instrument struck (a random way) and
 * shoves its neighbours (each tie its own way, always the same: a kick on the snare always pulls the bass the same
 * way, so the web has a character); springs between tied instruments carry the push on, and the springs home pull
 * everything back. Integrated once a block (2.9 ms), 24 values: almost free.
 *
 * MASS (SELECT): the inertia, 0.35 (FEATHER: big fast jumps that settle at once) .. 3.5 (BLACK HOLE: slow, long swings);
 * it also moves every instrument at once: heavy is lower, longer and dirtier, light is higher, shorter and cleaner.
 * CHAOS (ALGORITHM): the topology (CHAIN, RING, STAR around the kick, MESH: all with all) and, inside each, how hard
 * the hits push and how loosely the springs hold; at the top it ratchets (a hit sometimes stutters).
 * Part of dsp/engine.c (included there). */
/* ================================================================== the web === */
float wd[NINST][4], wv[NINST][4];   /* displacement (knob units), velocity (units a second) */
float wtie[NINST][NINST];           /* the ties now (0: none) */
int w_topo = -1;
/* the WEB page: TENSION, DAMPING, REACH (x, 1 as made), each instrument's LINK (0 apart .. 1 as made .. 2 welded) */
float g_tens = 1.0f, g_damp = 1.0f, g_reach = 1.0f, g_lk[NINST] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
uint32_t web_noise = 0x6C8E9CF5u;

/* the way a push travels along a tie, i to j, on knob k: fixed, -1 .. 1, never small */
float tie_sign(int i, int j, int k)
{
    uint32_t h = (uint32_t)(i * 73 + j * 151 + k * 19 + 7) * 2654435761u;
    float s = 0.5f + 0.5f * (float)((h >> 16) & 255u) / 255.0f;
    return (h >> 9 & 1u) ? s : -s;
}

void web_topology(int topo)
{
    int i, j;
    if (topo == w_topo)
        return;
    w_topo = topo;
    for (i = 0; i < NINST; i++)
        for (j = 0; j < NINST; j++)
            wtie[i][j] = 0.0f;
    switch (topo) {
    case 0:                              /* CHAIN: KICK - SNARE - HATS - GLITCH - PERC - BASS - PLATE - STRING */
    case 1:                              /* RING: the chain closed, STRING back to KICK (and the BASS on it, as ever) */
        for (i = 0; i < NINST - 1; i++)
            wtie[i][i + 1] = wtie[i + 1][i] = 1.0f;
        if (topo == 1)
            wtie[I_BASS][I_KICK] = wtie[I_KICK][I_BASS] = wtie[I_STRING][I_KICK] = wtie[I_KICK][I_STRING] = 1.0f;
        break;
    case 2:                              /* STAR: everything on the kick, the bass hardest */
        for (i = 1; i < NINST; i++)
            wtie[0][i] = wtie[i][0] = i == I_BASS ? 1.3f : 0.9f;
        break;
    default:                             /* MESH: all with all */
        for (i = 0; i < NINST; i++)
            for (j = 0; j < NINST; j++)
                if (i != j)
                    wtie[i][j] = 0.6f;
        break;
    }
}

float w_mass(int mass) { return 0.35f * fm_exp2f((float)mass * (3.32f / 127.0f)); }

/* instrument i struck at vel: its kick and its neighbours' shove */
void web_push(int i, float vel, int mass, int chaos)
{
    float m = w_mass(mass), a = (45.0f + 1.6f * (float)chaos) * vel / m;
    int j, k;
    web_topology(eng_topology(chaos));
    for (k = 0; k < 4; k++)
        wv[i][k] += a * 0.8f * white(&web_noise) * fm_minf(g_lk[i], 1.0f);
    for (j = 0; j < NINST; j++)
        if (wtie[i][j] > 0.0f)
            for (k = 0; k < 4; k++)
                wv[j][k] += a * wtie[i][j] * g_lk[i] * g_lk[j] * tie_sign(i, j, k);
}

/* everything shoved at once, hard (the intro's collapse) */
void web_slam(void)
{
    int i, k;
    for (i = 0; i < NINST; i++)
        for (k = 0; k < 4; k++)
            wv[i][k] += 260.0f * white(&web_noise);
}

void web_step(float dt, int mass, int chaos)
{
    float m = w_mass(mass), K = 40.0f * g_tens, ch = (float)chaos / 127.0f;
    float zeta = (0.12f + 0.38f * (1.0f - ch)) * g_damp, c = 2.0f * zeta * fm_sqrtf(K * m), kc = 12.0f + 40.0f * ch;
    float acc[NINST][4];
    int i, j, k;
    web_topology(eng_topology(chaos));
    for (i = 0; i < NINST; i++)
        for (k = 0; k < 4; k++) {
            float f = -K * wd[i][k] - c * wv[i][k];
            for (j = 0; j < NINST; j++)
                if (wtie[i][j] > 0.0f)
                    f += kc * wtie[i][j] * g_lk[i] * g_lk[j] * (wd[j][k] - wd[i][k]);
            acc[i][k] = f / m;
        }
    for (i = 0; i < NINST; i++)
        for (k = 0; k < 4; k++) {
            wv[i][k] += acc[i][k] * dt;
            wd[i][k] = fm_clampf(wd[i][k] + wv[i][k] * dt, -64.0f, 64.0f);
            if (fm_fabsf(wd[i][k]) >= 64.0f)
                wv[i][k] *= -0.3f;       /* the wall: it bounces back */
        }
}

/* instrument t's four knobs for a hit now: as set, pushed by the web, moved by MASS */
void web_knobs(int t, const uint8_t *set, int mass, float *out)
{
    float mm = (float)(mass - 64) / 63.0f;
    int k;
    for (k = 0; k < 4; k++)
        out[k] = (float)set[k] + wd[t][k] * g_reach;
    if (W_TUNE[t] != 255u)
        out[W_TUNE[t]] -= mm * (t == I_GLITCH ? 30.0f : 22.0f);
    out[W_DECAY[t]] += mm * 30.0f;
    if (mm > 0.0f)
        out[3] += mm * 35.0f;
    for (k = 0; k < 4; k++)
        out[k] = fm_clampf(out[k], 0.0f, 127.0f);
}

float web_energy(int t)
{
    float e = 0.0f;
    int k;
    for (k = 0; k < 4; k++)
        e += fm_fabsf(wv[t][k]) * 0.004f + fm_fabsf(wd[t][k]) * 0.012f;
    return fm_clampf(e, 0.0f, 1.0f);
}


const pattern_t *pat_next;
pattern_t pat0;                   /* (until the app binds its own) */

const pattern_t *PAT;
typedef struct {                         /* an instrument: its body, the block's peak (the screen's), its noise */
    union {
        kick_body_t k;
        snare_body_t s;
        hats_body_t h;
        glitch_body_t g;
        perc_body_t p;
        bass_body_t b;
        plate_body_t pl;
        string_body_t st;
    } body;
    float peak;
    uint32_t noise;
    uint16_t quiet;                      /* blocks it has been silent: past SLEEP_BLOCKS it sleeps (not computed) */
} inst_state_t;
#define SLEEP_BLOCKS 30u                 /* 87 ms: longer than any effect's memory (GRAIN keeps 46 ms) */
#define QUIET 3e-5f                      /* -90 dB */
inst_state_t S[NINST];
uint8_t muted;

/* the hits of a block: when, how hard, with which knobs (worked out where they are queued, on this core) */
#define NEV 8
typedef struct {
    uint16_t at;
    float vel, p[4];
    float semi;                          /* MOTION's PITCH: this hit tuned up or down (semitones) */
} ev_t;
ev_t ev[NINST][NEV];
uint8_t nev[NINST];

/* ------------------------------------------------------------ the sequencer --- */
int8_t play_req = -1;    /* -1 nothing asked, 0 stop, 1 start */
uint8_t hit_req, slam_req;
float hit_vel[NINST];
int32_t step_now = -1;
uint32_t hits;
float env_out[NINST], energy_out[NINST], disp_out[NINST][4];
float step_left;                  /* samples to the next step */
int32_t step_pos;                 /* the next step to play */
int8_t running;                   /* the internal clock runs */
/* MIDI clock in */
uint8_t ext_clocks;      /* clocks arrived, not yet counted */
int8_t ext_req = -1;     /* -1 nothing, 0 stop, 1 start, 2 continue */
float ext_bpm;
int8_t ext_run;
uint32_t ext_count;               /* clocks since START: a step every 6 */
uint32_t ext_quiet = 0xFFFFFFFFu; /* samples since the last clock */
float gain_now;

void eng_bind(const pattern_t *p)
{
    uint32_t f = plat_lock();
    PAT = p;
    pat_next = 0;
    plat_unlock(f);
}
void eng_bind_next(const pattern_t *p)
{
    if (step_now < 0) {
        eng_bind(p);
        return;
    }
    pat_next = p;
}
int eng_next_pending(void) { return pat_next != 0; }
void eng_mute(int inst, int on)
{
    uint32_t f = plat_lock();
    if (on)
        muted |= (uint8_t)(1u << inst);
    else
        muted &= (uint8_t)~(1u << inst);
    plat_unlock(f);
}
void eng_play(int on) { play_req = (int8_t)(on ? 1 : 0); }
void eng_ext_start(int cont)             /* (the tick's: the clocks after it count from here) */
{
    ext_clocks = 0;
    ext_req = (int8_t)(cont ? 2 : 1);
}
void eng_ext_stop(void) { ext_req = 0; }
void eng_ext_clock(void)
{
    if (ext_clocks < 250u)
        ext_clocks++;
}
void eng_ext_bpm(float bpm) { ext_bpm = bpm; }
int eng_ext(void) { return host_run || ext_quiet < (uint32_t)(ENG_SR * 0.5f); }
/* ---------------------------------------------------------- the plugin's inputs --- */
/* hits at a sample of the next block (MIDI notes, the pads on the panel): sample-accurate, not at the block's top */
#define NXQ 64
struct { uint8_t inst; uint16_t at; float vel, semi; } xq[NXQ];
float x_semi = 0.0f;                     /* (the hit being queued: tuned up or down, the STRING's keys) */
int nxq = 0;
void eng_hit_at(int inst, float vel, uint32_t at, float semi = 0.0f)
{
    if (inst < 0 || inst >= NINST || nxq >= NXQ)
        return;
    xq[nxq].inst = (uint8_t)inst;
    xq[nxq].at = (uint16_t)at;
    xq[nxq].vel = vel;
    xq[nxq].semi = semi;
    nxq++;
}
/* the host's transport: a sixteenth (its number since the song's top) at a sample of the next block; the engine
 * then follows the host (no clock of its own), at the host's tempo */
#define NHQ 64
struct { uint16_t at; int32_t step; int8_t inst; } hq[NHQ];   /* inst: a led hit of that instrument (-1: the clock's step) */
int nhq = 0;
int8_t host_run = 0;
void eng_host(int on, float bpm)
{
    if (on && !host_run) {
        running = 0;
        ext_run = 0;
    }
    if (!on && host_run)
        step_now = -1;
    host_run = (int8_t)(on ? 1 : 0);
    if (bpm > 20.0f)
        ext_bpm = bpm;
}
void eng_host_step(uint32_t at, int32_t step)
{
    if (nhq < NHQ) {
        hq[nhq].at = (uint16_t)at;
        hq[nhq].step = step;
        hq[nhq].inst = -1;
        nhq++;
    }
}
/* A HOST LEADS (D4WN's BEAT): its notes are the steps' hits, everything that follows a hit stays the engine's. The clock's
 * steps go on without hits - except while a pad (REPEAT, HALF TIME) plays with them: then they are the engine's again */
int8_t led = 0;
uint32_t step_hits[NINST] = {};   /* the sequencer's hits so far (for the tests) */
void eng_led_hit(uint32_t at, int32_t step, int inst)
{
    if (nhq < NHQ && inst >= 0 && inst < NINST) {
        hq[nhq].at = (uint16_t)at;
        hq[nhq].step = step;
        hq[nhq].inst = (int8_t)inst;
        nhq++;
    }
}
void eng_hit(int inst, float vel)
{
    uint32_t f;
    if (inst < 0 || inst >= NINST)
        return;
    f = plat_lock();
    hit_vel[inst] = vel;
    hit_req |= (uint8_t)(1u << inst);
    plat_unlock(f);
}
void eng_kick_web(void) { slam_req = 1; }
/* ------------------------------------------------------------- the pads --- */
uint32_t pads;           /* held now (the main loop's) */
uint32_t pads_was;
float g_mass = 64.0f, g_chaos = 64.0f, g_drift, g_dil = 1.0f, g_fxchaos, g_couple_x = 1.0f;   /* the pattern's,
                                          * as the pads move them now (smoothed) */
int32_t rep_start = -1, rep_len, half_start = -1;
uint8_t rep_twice;                /* REPEAT 1/32: each hit twice */
float pad_t[NPADS];               /* how long each has been held (samples) */
void eng_pads(uint32_t held) { pads = held; }

/* ----------------------------------------------------------------- MUTATE --- */
uint8_t mut[4];          /* the knobs (the main loop's) */
uint8_t mut_was[4];
void eng_mutate(int k, int v)
{
    if (k >= 0 && k < 4)
        mut[k] = (uint8_t)clamp(v, 0, 127);
}
/* ERODE: per track, the steps the acid has eaten (bit s); it spreads each bar, heals when turned back */
uint32_t rot[NINST][2];
uint32_t mu_noise = 0x1B873593u;
inline float mrnd(void) { return 0.5f + 0.5f * white(&mu_noise); }
int rotten(int t, int32_t s) { return (rot[t][(s >> 5) & 1] >> (s & 31) & 1u) != 0; }
void rot_set(int t, int32_t s, int on)
{
    uint32_t b = 1u << (s & 31);
    if (on)
        rot[t][(s >> 5) & 1] |= b;
    else
        rot[t][(s >> 5) & 1] &= ~b;
}
/* the acid now: seeded at once when turned up (so a click is heard), spreading to the neighbours once a bar, healing
 * when turned down */
void erode(int grow)
{
    float a = (float)mut[MU_ERODE] / 127.0f, seed = a > 0.0f ? 0.12f + 0.6f * a : 0.0f;   /* (a click eats at once) */
    int t;
    int32_t s;
    for (t = 0; t < NINST; t++) {
        int32_t len = PAT ? (PAT->tr[t].len >= 1u && PAT->tr[t].len <= 64u ? PAT->tr[t].len : 16) : 16;
        uint32_t was[2] = {rot[t][0], rot[t][1]};
        for (s = 0; s < len; s++) {
            int r = (was[(s >> 5) & 1] >> (s & 31) & 1u) != 0;
            if (r && mrnd() > 0.35f + 0.65f * a)   /* healing: less acid, more heals */
                rot_set(t, s, 0);
            else if (!r && mrnd() < seed)          /* new pits */
                rot_set(t, s, 1);
            else if (!r && grow) {                  /* the spread: a neighbour eaten */
                int32_t l = (s + len - 1) % len, n = (s + 1) % len;
                int nb = ((was[(l >> 5) & 1] >> (l & 31)) & 1u) || ((was[(n >> 5) & 1] >> (n & 31)) & 1u);
                if (nb && mrnd() < a * 0.7f)
                    rot_set(t, s, 1);
            }
        }
        if (a <= 0.0f)
            rot[t][0] = rot[t][1] = 0;
    }
}
float morph_w(int *i)             /* the world's segment (0: as set -> TOY .. 3: RUBBER -> BRUTAL), how far */
{
    float m = (float)mut[MU_MORPH] * (4.0f / 127.0f);
    int k = (int)m;
    if (k > 3)
        k = 3;
    *i = k;
    return m - (float)k;
}
float morph_lerp(const float *tab)
{
    int i;
    float f = morph_w(&i);
    return tab[i] + f * (tab[i + 1] - tab[i]);
}
void morph_knobs(int t, float *p)
{
    int i, k;
    float f;
    if (!mut[MU_MORPH])
        return;
    f = morph_w(&i);
    for (k = 0; k < 4; k++) {
        float a = i == 0 ? p[k] : (float)WORLD[i - 1][t][k], b = (float)WORLD[i][t][k];
        p[k] = a + f * (b - a);
    }
}
int entangle(int t)
{
    float e = (float)mut[MU_ENTANGLE] / 127.0f, r = mrnd();
    if (e <= 0.0f)
        return t;
    if (e < 0.25f)
        return r < 0.3f + e * 2.8f ? PARTNER[t] : t;
    if (e < 0.5f)
        return r < (e - 0.25f) * 4.0f ? (t + 1) % NINST : PARTNER[t];
    if (e < 0.85f)
        return r < (e - 0.5f) * 2.8f ? (int)(mrnd() * (float)NINST) % NINST : (t + 1 + (int)(e * 4.0f)) % NINST;
    return (int)(mrnd() * (float)NINST) % NINST;
}
float sweep_x, gate_g = 1.0f;
uint32_t gate_n;
float gate_inv;                   /* 1 / a thirty-second, in samples */
struct {                          /* the buffer's readers */
    float speed, lag, frz_len, frz_pos, mix, last_lag, slice_e, frz_start;
} bf = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f};
#define HELD(p) ((pads >> (p) & 1u) != 0)
uint32_t shed;           /* blocks left of the emergency brake (overload) */
void eng_overload(void) { shed = 344u; }
int eng_step(void) { return step_now; }
int eng_playing(void) { return step_now >= 0 || ext_run || host_run; }
float eng_env(int inst) { return inst >= 0 && inst < NINST ? env_out[inst] : 0.0f; }
float eng_energy(int inst) { return inst >= 0 && inst < NINST ? energy_out[inst] : 0.0f; }
void eng_disp(int inst, float out[4])
{
    int k;
    for (k = 0; k < 4; k++)
        out[k] = disp_out[inst][k];
}
uint32_t eng_hits(void) { return hits; }
void eng_panic(void)
{
    uint32_t t;
    for (t = 0; t < NINST; t++) {        /* still, but tuned (another body may shake it before its first hit) */
        float p[4] = {64.0f, 64.0f, 64.0f, 30.0f};
        uint32_t ns = 1;
        if (PAT)
            for (ns = 0; ns < 4u; ns++)
                p[ns] = (float)PAT->tr[t].p[ns];
        zero(&S[t].body, sizeof S[t].body);
        ns = 1;
        body_hit((int)t, p, 0.0f, &ns);
    }
}

/* MOTION: each instrument's slow movement, on its own clock in steps (from PLAY) */
float mo_pos;                     /* steps since PLAY, at the top of the block */
int32_t mo_cycle[NINST];          /* RANDOM: the turn its value is for */
float mo_val[NINST];
uint32_t mo_noise = 0x68E31DA4u;
float motion(int t, uint32_t at, int *target)   /* -1 .. 1 x DEPTH now, and where it goes (0..3 a knob, 4 PITCH) */
{
    const uint8_t *m = PAT->tr[t].mot;
    float d = (float)m[MO_DEPTH] / 127.0f, cyc, x, v;
    int32_t turn;
    if (d <= 0.0f)
        return 0.0f;
    cyc = 4.0f * fm_exp2f((float)m[MO_RATE] * (6.0f / 127.0f));     /* 4 .. 256 steps */
    x = (mo_pos + (float)at / fm_maxf(g_step, 1.0f)) / cyc;
    turn = (int32_t)x;
    x -= (float)turn;
    switch (exc_type(m[MO_SHAPE])) {     /* (the same four zones as EXCITE's TYPE) */
    case 0: v = fm_sin_turns(x); break;
    case 1: v = 2.0f * x - 1.0f; break;
    case 2:
        if (turn != mo_cycle[t]) {
            mo_cycle[t] = turn;
            mo_val[t] = white(&mo_noise);
        }
        v = mo_val[t];
        break;
    default: {                           /* BOUNCE: a ball's hops, lower and quicker each */
        float y = 1.0f - (1.0f - x) * (1.0f - x);
        v = 2.0f * (1.0f - x) * fm_fabsf(fm_sin_turns(y * 2.5f)) - 1.0f;
        break;
    }
    }
    *target = m[MO_TARGET] / 26 > 4 ? 4 : m[MO_TARGET] / 26;
    return v * d;
}

/* a hit queued at sample `at` of the block: its knobs now (as set, pushed by the web, moved by MASS), then its push */
void push_ev(int t, uint32_t at, float vel)
{
    ev_t *e;
    if (nev[t] >= NEV)
        return;
    e = &ev[t][nev[t]++];
    e->at = (uint16_t)at;
    e->vel = vel;
    web_knobs(t, PAT->tr[t].p, (int)g_mass, e->p);
    morph_knobs(t, e->p);
    e->semi = x_semi;
    {                                    /* MOTION: a knob moved, or the pitch */
        int tg = 0;
        float mv = motion(t, at, &tg);
        if (mv != 0.0f) {
            if (tg < 4)
                e->p[tg] = fm_clampf(e->p[tg] + mv * 64.0f, 0.0f, 127.0f);
            else
                e->semi += mv * 12.0f;
        }
    }
    {                                    /* EXCITE's BOUNCE: the mallet springs back: a flam, a rattle, a buzz */
        float b = (float)PAT->tr[t].exc[EX_BOUNCE] / 127.0f;
        if (b > 0.02f && vel > 0.2f)
            later(t, (float)at + (30.0f + 260.0f * (1.0f - b)) * (0.7f + 0.6f * rnd01()), vel * (0.25f + 0.35f * b));
    }
    web_push(t, vel, (int)g_mass, (int)g_chaos);
    hits++;
}

float step_base(void)             /* samples a step (a sixteenth) */
{
    float bpm = (host_run || eng_ext()) && ext_bpm > 20.0f ? ext_bpm : (float)PAT->bpm;
    return ENG_SR * 15.0f / fm_clampf(bpm, 30.0f, 300.0f);
}
float step_len(int32_t s)         /* swing: the even sixteenths long, the odd ones short */
{
    float sw = (float)PAT->swing * (0.33f / 127.0f);
    return step_base() * ((s & 1) ? 1.0f - sw : 1.0f + sw);
}
int32_t trk_len(const track_t *tr) { return tr->len >= 1u && tr->len <= 64u ? tr->len : 16; }
int eng_track_step(int inst)
{
    int32_t s = step_now;
    return s < 0 || !PAT ? -1 : (int)(s % trk_len(&PAT->tr[inst]));
}

/* What follows a hit, the physics of the rhythm (the sample's: no grid, clusters):
 * DRIFT: the hit itself lands late, as far as the web has pushed the instrument (and a little chance): off the grid.
 * BOUNCE: the instrument's own CHAOS (ENGINE page) is the chance that a hit bounces: it strikes again and again, each
 * time sooner and softer, like a ball coming to rest (how soon the first, how many: MASS and its CHAOS). */
#define NPEND 6
float pend_wait[NINST][NPEND], pend_vel[NINST][NPEND];
float bc_wait[NINST], bc_gap[NINST], bc_vel[NINST], bc_e[NINST];

uint8_t waiting;                  /* bit t: something drifting or bouncing on instrument t (else: not looked at) */
void later(int t, float wait, float vel)
{
    int k;
    for (k = 0; k < NPEND; k++)
        if (pend_wait[t][k] <= 0.0f) {
            pend_wait[t][k] = wait;
            pend_vel[t][k] = vel;
            waiting |= (uint8_t)(1u << t);
            return;
        }
}

void play_step(int32_t s, uint32_t at, int only = -1)
{
    uint32_t t;
    float sb = step_base(), dr = g_drift / 127.0f, mass = g_mass / 127.0f;
    const int own = !led || rep_start >= 0 || half_start >= 0;
    if (only < 0)
        step_now = s;
    if (only >= 0 && own)
        return;                          /* (a pad plays with the steps: they are the engine's) */
    if (rep_start >= 0) {                /* REPEAT: the window's steps, round */
        s = rep_start + (s - rep_start) % rep_len;
    } else if (half_start >= 0) {        /* HALF TIME: every step twice as long (the odd ones rest) */
        int32_t d = s - half_start;
        if (d & 1)
            return;
        s = half_start + d / 2;
    }
    for (t = 0; t < NINST; t++) {
        const track_t *tr = &PAT->tr[t];
        int32_t ts = s % trk_len(tr);
        float vel, delay, c = fm_maxf(fm_maxf((float)tr->fx[FX_CHAOS], g_fxchaos), morph_lerp(W_BOUNCE)) / 127.0f;
        int b;
        if (only >= 0 ? (int)t != only : !own)
            continue;
        if (!step_on(tr, ts) || (muted >> t & 1u) || (HELD(P_BREAK) && (t == I_KICK || t == I_BASS)))
            continue;
        vel = step_acc(tr, ts) ? 1.0f : 0.68f;
        if (mut[MU_ERODE]) {             /* ERODE: eaten, or brittle next to a hole */
            int32_t len = trk_len(tr);
            if (rotten((int)t, ts))
                continue;
            if (rotten((int)t, (ts + 1) % len) || rotten((int)t, (ts + len - 1) % len))
                vel *= 0.25f + 0.6f * mrnd();
        }
        step_hits[t]++;
        b = entangle((int)t);            /* ENTANGLE: the body that plays it */
        delay = sb * 0.6f * dr * dr
                * fm_clampf(0.35f * rnd01() + 0.65f * (fm_fabsf(wd[t][1]) + fm_fabsf(wd[t][2])) * (1.0f / 40.0f), 0.0f, 1.0f);
        if (mut[MU_ERODE] && rotten((int)t, (ts + 1) % trk_len(tr)))
            delay += sb * 0.3f * mrnd();   /* (brittle: a little late too) */
        if (delay < 1.0f)
            push_ev(b, at, vel);
        else
            later(b, (float)at + delay, vel);
        if (rep_twice)                   /* REPEAT 1/32: again half a step on */
            later(b, (float)at + delay + sb * 0.5f, vel * 0.8f);
        if (mut[MU_RIPPLE]) {            /* RIPPLE: the hit runs through the web, the tied ones echo it */
            float r = (float)mut[MU_RIPPLE] / 127.0f;
            uint32_t j;
            for (j = 0; j < NINST; j++)
                if ((int)j != b && wtie[b][j] > 0.0f && mrnd() < 0.5f + 0.5f * r) {
                    float d = sb * (r < 0.5f ? (float)(1 + (int)(mrnd() * 3.0f)) * 0.5f   /* echoes on the grid */
                                             : 0.3f + 2.2f * mrnd());                        /* waves: off it */
                    later((int)j, (float)at + delay + d, vel * (0.5f + 0.4f * r) * fm_minf(wtie[b][j] * 1.4f, 1.0f));
                    if (r > 0.6f)        /* SWARM: the echo echoes */
                        later((int)((j + 1 + (uint32_t)(mrnd() * 4.0f)) % NINST), (float)at + delay + d * 1.8f,
                              vel * 0.35f * r);
                }
        }
        if (c > 0.0f && rnd01() < c * c * 0.9f + 0.1f * c) {   /* a bounce: its first rebound, its fall */
            bc_gap[b] = sb * (1.1f - 0.7f * mass) * (0.55f + 0.45f * rnd01());
            bc_e[b] = 0.5f + 0.42f * c - 0.1f * mass;
            bc_vel[b] = vel * (0.6f + 0.3f * c);
            bc_wait[b] = delay + bc_gap[b];
            waiting |= (uint8_t)(1u << b);
        }
    }
}

int next_pattern(void)            /* on a beat: the pattern waiting takes over, from its top (1: it did) */
{
    if (!pat_next)
        return 0;
    PAT = (const pattern_t *)pat_next;
    pat_next = 0;
    return 1;
}

/* the pads: what changed since the last block, and where they move the pattern's values now */
void pads_block(uint32_t n)
{
    uint32_t p = pads, on = p & ~pads_was, k;
    float a = 1.0f - fm_expf(-(float)n / (0.08f * ENG_SR)), mass, chaos, drift, dil, fxc, cx;
    static const bp_t P_PITCH[] = {{0, -12.0f}, {32, -5.0f}, {64, 0.0f}, {96, 7.0f}, {127, 12.0f}};
    for (k = 0; k < NPADS; k++)
        pad_t[k] = (p >> k & 1u) ? pad_t[k] + (float)n : 0.0f;
    /* REPEAT: the shortest held wins; its window from where it was pressed */
    {
        int r = HELD(P_REP32) ? 2 : HELD(P_REP16) ? 1 : HELD(P_REP8) ? 0 : -1;
        if (r >= 0 && step_now >= 0) {
            int32_t l = r == 0 ? 2 : 1;
            if (rep_start < 0 || l != rep_len)
                rep_start = step_now - step_now % l, rep_len = l;
            rep_twice = r == 2;
        } else {
            rep_start = -1;
            rep_twice = 0;
        }
    }
    if (!HELD(P_HALF))
        half_start = -1;
    else if (half_start < 0)
        half_start = step_now >= 0 ? step_now : 0;
    if ((on >> P_COLLAPSE & 1u) || (on >> P_DROP & 1u)) {   /* the collapse: everything shoved, everything struck */
        uint32_t t;
        web_slam();
        for (t = 0; t < NINST; t++)
            if (!(muted >> t & 1u))
                hit_req |= (uint8_t)(1u << t), hit_vel[t] = 1.0f;
    }
    if (on >> P_REWIND & 1u)              /* REWIND: from a standstill */
        bf.speed = 0.0f;
    if ((on >> P_DROP & 1u) && step_now >= 0) {   /* DROP: from the top, now */
        step_pos = 0;
        step_left = 0.0f;
    }
    /* where they move the values: each glides there (80 ms) */
    mass = (float)PAT->mass;
    chaos = (float)PAT->chaos;
    drift = (float)PAT->drift;
    dil = CURVE(P_PITCH, PAT->pitch);
    fxc = 0.0f;
    cx = 1.0f;
    dil += morph_lerp(W_SEMI);           /* MORPH's world: its pitch */
    if (HELD(P_ZEROG)) {
        mass = 0.0f;
        fxc = 110.0f;
        dil += 5.0f;
    }
    if (HELD(P_BLACKHOLE)) {
        mass = 127.0f;
        dil -= 7.0f;
    }
    if (HELD(P_COLLAPSE)) {              /* the springs torn: everything shakes everything, the pitch falls, then
                                          * (let go) it springs back */
        chaos = 127.0f;
        cx = 6.0f;
        dil -= 12.0f * fm_minf(pad_t[P_COLLAPSE] / (2.0f * 16.0f * step_base()), 1.0f);
    }
    if (HELD(P_AVALANCHE)) {
        chaos = 127.0f;
        fxc = 127.0f;
    }
    if (HELD(P_DRIFT))
        drift = 127.0f;
    if (HELD(P_UP))
        dil += 12.0f;
    if (HELD(P_DOWN))
        dil -= 12.0f;
    g_mass += (mass - g_mass) * a;
    g_chaos += (chaos - g_chaos) * a;
    g_drift += (drift - g_drift) * a;
    g_fxchaos = fxc;
    g_couple_x += (cx - g_couple_x) * a;
    g_dil += (fm_exp2f(fm_clampf(dil, -24.0f, 19.0f) / 12.0f) - g_dil) * (HELD(P_COLLAPSE) ? 1.0f : a);
    pads_was = p;
}

/* GLITCH (the master's): at a step, by chance (more the further it is turned), the last slice of the mix is caught
 * and repeated for a step or two, sometimes backwards; turned up the slices get shorter (SKIP, STUTTER, SHRED) */
#define GL_N 16384u                      /* 0.37 s: GLITCH, TAPE STOP, REWIND, FREEZE */
int16_t gl_buf[2][GL_N];
uint32_t gl_w, gl_start, gl_len, gl_pos, gl_left, gl_at = 0xFFFFu;
uint8_t gl_rev;
uint32_t gl_noise = 0x7F4A7C15u;
void glitch_maybe(uint32_t at)
{
    float g = HELD(P_STUTTER) ? 1.0f : (float)PAT->glitch / 127.0f, r = 0.5f + 0.5f * white(&gl_noise), sb = step_base(), len;
    if (g < 0.02f || gl_left || r > 0.08f + 0.5f * g * g)
        return;
    r = 0.5f + 0.5f * white(&gl_noise);
    len = sb * (r < 0.5f - 0.3f * g ? 0.5f : r < 0.85f - 0.2f * g ? 0.25f : 0.125f);
    gl_len = (uint32_t)fm_clampf(len, 256.0f, (float)GL_N * 0.9f);
    gl_left = (uint32_t)(sb * (r < 0.6f ? 1.0f : 2.0f));
    gl_rev = (0.5f + 0.5f * white(&gl_noise)) < 0.25f * g;
    gl_at = at;
}

/* one step of the clock (internal or MIDI): the next pattern on a beat, then the step */
void clock_step(uint32_t at)
{
    glitch_maybe(at);
    if (mut[MU_ERODE] && (step_pos & 15) == 0)   /* ERODE: the acid spreads, once a bar */
        erode(1);
    if (pat_next && (step_pos & 3) == 0 && next_pattern())
        step_pos = 0;
    play_step(step_pos, at);
    step_pos++;
    if (step_pos >= 0x40000000)
        step_pos = 0;
}

/* the sequencer over the block: where each instrument is struck */
void sequence(uint32_t n)
{
    uint32_t i, t;
    int k;
    for (t = 0; t < NINST; t++)
        nev[t] = 0;
    if (hit_req) {
        for (t = 0; t < NINST; t++)
            if (hit_req >> t & 1u)
                push_ev((int)t, 0, hit_vel[t]);
        hit_req = 0;
    }
    for (k = 0; k < nxq; k++)
    {
        x_semi = xq[k].semi;
        push_ev((int)xq[k].inst, xq[k].at < n ? xq[k].at : n - 1u, xq[k].vel);
        x_semi = 0.0f;
    }
    nxq = 0;
    /* MIDI clock in: each clock counted at the top of the block (a 1 kHz tick and a 2.9 ms block: within ~3 ms) */
    if (mut[MU_ERODE] != mut_was[MU_ERODE]) {   /* ERODE turned: the acid now, not at the next bar */
        erode(0);
        mut_was[MU_ERODE] = mut[MU_ERODE];
    }
    if (ext_req >= 0) {
        if (ext_req == 0) {
            ext_run = 0;
            step_now = -1;
        } else {
            ext_run = 1;
            running = 0;
            ext_count = 0;
            if (ext_req == 1)
                step_pos = 0;
        }
        ext_req = -1;
    }
    if (ext_clocks) {
        uint32_t f = plat_lock(), c = ext_clocks;
        ext_clocks = 0;
        plat_unlock(f);
        ext_quiet = 0;
        while (c--) {
            if (ext_run && ext_count % 6u == 0u)
                clock_step(0);
            ext_count++;
        }
    } else if (ext_quiet < 0x7FFFFFFFu) {
        ext_quiet += n;
    }
    for (i = 0; i < n; i++) {
        if (waiting)
            for (t = 0; t < NINST; t++) {
                int left = 0;
                if (!(waiting >> t & 1u))
                    continue;
                for (k = 0; k < NPEND; k++)   /* the hits drifted late */
                    if (pend_wait[t][k] > 0.0f) {
                        if ((pend_wait[t][k] -= 1.0f) <= 0.0f)
                            push_ev((int)t, i, pend_vel[t][k]);
                        else
                            left = 1;
                    }
                if (bc_wait[t] > 0.0f) {      /* a bounce */
                    if ((bc_wait[t] -= 1.0f) <= 0.0f) {
                        if (shed && bc_vel[t] < 0.4f)   /* braking: the soft bounces are let go */
                            bc_vel[t] = 0.0f;
                        else
                            push_ev((int)t, i, bc_vel[t]);
                        bc_gap[t] *= bc_e[t];
                        bc_vel[t] *= 0.55f + 0.4f * bc_e[t];
                        bc_wait[t] = bc_vel[t] < 0.08f || bc_gap[t] < 250.0f ? 0.0f : bc_gap[t];
                    }
                    if (bc_wait[t] > 0.0f)
                        left = 1;
                }
                if (!left)
                    waiting &= (uint8_t)~(1u << t);
            }
        if (host_run) {                  /* the host's sixteenths: where it says, numbered as it says */
            for (k = 0; k < nhq; k++)
                if (hq[k].at == i && hq[k].inst >= 0)
                    play_step(hq[k].step, i, hq[k].inst);
                else if (hq[k].at == i) {
                    int32_t st = hq[k].step;
                    if (step_now < 0 || st != step_pos)
                        step_pos = st < 0 ? 0 : st;
                    clock_step(i);
                }
            continue;
        }
        if (!running)
            continue;
        step_left -= 1.0f;
        if (step_left <= 0.0f) {
            clock_step(i);
            step_left += step_len(step_pos - 1);
        }
    }
    nhq = 0;
    for (t = 0; t < NINST; t++)          /* (the hits from outside came first: each list in time order again) */
        for (k = 1; k < nev[t]; k++) {
            ev_t e = ev[t][k];
            int j = k - 1;
            while (j >= 0 && ev[t][j].at > e.at) {
                ev[t][j + 1] = ev[t][j];
                j--;
            }
            ev[t][j + 1] = e;
        }
}

/* ------------------------------------------------------------- the master --- */
#define PRE_N 1800u
float rv_comb0[1116], rv_comb1[1188], rv_comb2[1277], rv_comb3[1356];
float rv_ap0[556], rv_ap1[441], rv_ap2[579], rv_ap3[464];
float rv_pre[PRE_N];
struct {
    uint32_t ci[4], ai[4], pi;
    float cf[4], fb, damp, ret;
    float d_g, d_norm;
    float kick_env;
    svf_c sw;                            /* SWEEP */
    svf_s sws[2];
    uint32_t lf_n;                       /* LO-FI */
    float lf_s[2];
} fx;

inline float comb(float *buf, uint32_t n, uint32_t *i, float *f, float x)
{
    float y = buf[*i];
    *f = y + fx.damp * (*f - y);
    buf[*i] = x + *f * fx.fb;
    if (++*i >= n)
        *i = 0;
    return y;
}
inline float allpass(float *buf, uint32_t n, uint32_t *i, float x)
{
    float b = buf[*i], y = b - x;
    buf[*i] = x + b * 0.5f;
    if (++*i >= n)
        *i = 0;
    return y;
}
float gl[NINST], gr[NINST];

void master_block(void)
{
    float sp = fm_minf((float)PAT->space + morph_lerp(W_SPACE), 127.0f) / 127.0f;
    float dr = fm_minf((float)PAT->drive + morph_lerp(W_DRIVE), 127.0f) / 127.0f;
    uint32_t t;
    fx.fb = 0.62f + 0.3f * sp;
    fx.damp = 0.45f - 0.25f * sp;
    fx.ret = sp < 0.02f ? 0.0f : 0.25f + 0.9f * sp;
    if (HELD(P_THROW)) {                 /* SPACE THROW: the room opened wide */
        fx.ret = 1.6f;
        fx.fb = 0.93f;
    }
    gate_inv = 1.0f / fm_maxf(step_base() * 0.5f, 1.0f);
    if (!HELD(P_GATE))
        gate_n = 0;
    if (HELD(P_SWEEP))                   /* SWEEP: closes over a bar, opens in a beat */
        sweep_x = fm_minf(sweep_x + 128.0f / (16.0f * step_base()), 1.0f);
    else
        sweep_x = fm_maxf(sweep_x - 128.0f / (4.0f * step_base()), 0.0f);
    if (sweep_x > 0.0f)
        svf_set(&fx.sw, 18000.0f * fm_exp2f(-sweep_x * 6.5f), 1.8f);
    fx.d_g = 1.0f + 5.0f * dr * dr;
    fx.d_norm = 1.0f / fm_tanhf(fx.d_g * 0.6f) * 0.6f;
    for (t = 0; t < NINST; t++) {
        float lv = (float)PAT->tr[t].level / 127.0f;
        if (guard)                       /* (plugin: LEVEL in decibels, 0.3 dB a step, 100 = as before, 127 = +8 dB) */
            lv = PAT->tr[t].level == 0 ? 0.0f : 0.99f * fm_exp2f((float)((int)PAT->tr[t].level - 100) * 0.0498f) * TRIM[t];
        else
            lv = lv * lv * TRIM[t] * 1.6f;
        sendLv[t] = guard && TRIM[t] > 0.0f ? lv / (0.99f * TRIM[t]) : 1.0f;   /* (plugin: its room follows its LEVEL too) */
        gl[t] = lv * (1.0f - fm_maxf(PAN[t], 0.0f));
        gr[t] = lv * (1.0f + fm_minf(PAN[t], 0.0f));
    }
}

/* =============================================================== the render === */
void eng_init(void)
{
    uint32_t t;
    for (t = 0; t < NINST; t++) {
        pat0.tr[t].p[0] = pat0.tr[t].p[1] = pat0.tr[t].p[2] = 64;
        pat0.tr[t].level = 100;
        S[t].noise = 0x2545F491u + 0x9E3779B9u * (t + 1u);
    }
    pat0.mass = pat0.chaos = 64;
    pat0.bpm = 124;
    for (t = 0; t < NINST; t++) {
        pat0.tr[t].len = 16;
        pat0.tr[t].fx[FX_FILTER] = 64;
        pat0.tr[t].exc[EX_TYPE] = 10;
        pat0.tr[t].exc[EX_HARD] = pat0.tr[t].exc[EX_POS] = 64;
        pat0.tr[t].mot[MO_RATE] = 64;
        pat0.tr[t].link = 64;
    }
    pat0.pitch = 64;
    pat0.web[0] = pat0.web[1] = pat0.web[2] = 64;
    PAT = &pat0;
    web_topology(eng_topology(64));
    {                                    /* the bodies tuned before their first hit: another may shake them first */
        float p[4] = {64.0f, 64.0f, 64.0f, 30.0f};
        uint32_t ns = 1;
        for (t = 0; t < NINST; t++)
            body_hit((int)t, p, 0.0f, &ns);
    }
}

#define BLK_MAX 256u
float ibuf[NINST][BLK_MAX];
/* ---------------------------------------------------------- the plugin's sound --- */
/* STEREO: a second microphone on each body, somewhere else on it (the ring's far side, the plate's other modes, the
 * string's other end): the difference between the two, as the side of a mid/side pair. width 0: the FM-1's mono
 * bodies exactly. */
float sbuf[NINST][BLK_MAX];
float width = 0.0f;
void eng_width(float w) { width = w; }
float side_mic(int t)
{
    inst_state_t *st = &S[t];
    switch (t) {
    case I_KICK: { const head_t *h = &st->body.k.h; return h->mic_ring * (h->v[(h->m_mass + 3) % KR] - h->v[h->m_mass]) * 1.4f; }
    case I_SNARE: {
        const snare_body_t *b = &st->body.s;
        float w = 0.0f;
        for (int i = 0; i < NW; i++)
            w += (i & 1) ? b->wv[i] : -b->wv[i];
        return 0.5f * (b->h.v[(b->h.m_mass + 3) % KR] - b->h.v[b->h.m_mass]) + w * (4.0f / NW) * b->snap * 0.8f;
    }
    case I_HATS: {
        const hats_body_t *b = &st->body.h;
        float m = 0.0f;
        for (int i = 0; i < NP; i++)
            m += b->v[i] * (PLATE_MIC[(i + 3) % NP] - PLATE_MIC[i]);
        return m * b->ring * 0.6f;
    }
    case I_GLITCH: return -1.1f * st->body.g.v1;
    case I_PERC: return st->body.p.v[2] * 0.9f - st->body.p.v[1] * 0.7f;
    case I_BASS: {
        const bass_body_t *b = &st->body.b;
        const int j = juce_clamp_int((int)b->mic, 1, NS - 2);
        return (b->v[NS - 1 - j] - b->v[j]) * 1.6f;
    }
    case I_PLATE: {
        const plate_body_t *b = &st->body.pl;
        float m = 0.0f;
        for (int i = 0; i < NG; i++)
            m += b->v[i] * (PG_MIC[(i + 5) % NG] - PG_MIC[i]);
        return m * 0.7f;
    }
    default: { const string_body_t *b = &st->body.st; return (b->v[2] - b->v[NT - 3]) * 2.6f; }
    }
}
static int juce_clamp_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
/* SPACE (hq): instead of the FM-1's small room (four combs, two all-passes: what its chip could do), eight lines fed
 * back through a Householder matrix, damped as the old one was, decorrelated left and right: dense, dark, wide. */
bool hqSpace = false;
/* HQ anti-aliasing: every body's saturation and the master DRIVE at 16x (Oversample.h). Off = the device's
 * exact samples. On adds aa_latency() samples to everything (the instrument outs are delayed to match). */
/* the guard (plugin): a body not struck for a while fades out and is reset, so nothing rings or whistles on its
 * own (the web can keep a hi-hat singing forever); off = the device's exact behaviour */
bool guard = false;
float sendLv[NINST] = {1, 1, 1, 1, 1, 1, 1, 1};
float gdSince[NINST] = {}, gdGate[NINST] = {};
void eng_guard(bool on)
{
    guard = on;
    for (int k = 0; k < NINST; k++)
        gdSince[k] = 0.0f, gdGate[k] = 1.0f;
}
bool aaOn = false;
int aaT = 0;
Os16 aaB[NINST], aaM[2];
float aaDry[2 * NINST][128];
int aaW = 0;
void eng_aa(bool on) { aaOn = on; }
static int aa_latency() { return 2 * Os16::latency(); }
void eng_hq_space(bool on) { hqSpace = on; }
#define FDN_N 8
#define FDN_LEN 4096u
float fdn_buf[FDN_N][FDN_LEN];
uint32_t fdn_w = 0;
float fdn_lp[FDN_N];
float fdn_mod = 0.0f;
uint32_t blk_n;
float couple;                     /* how hard the bodies shake each other (CHAOS) */

/* ------------------------------------------------- each instrument's effects --- */
/* The ENGINE page, after the body:
 * FM: the sound read from a short line whose length swings at audio rate (phase modulation: sidebands); turned up the
 *     swing gets faster and deeper, from a warble to bells to noise.
 * GRAIN: the last 46 ms kept, two grains read from it at random places, at half, the same or twice the speed, in
 *     windows: a haze, a cloud, a spray.
 * FILTER: a state variable filter, low-pass below the middle, high-pass above, a little resonance at the ends. */
#define FM_N 256u
#define GR_N 2048u
typedef struct {
    float fm_buf[FM_N];
    uint32_t fm_w;
    float fm_ph, fm_inc, fm_depth;
    int16_t gr_buf[GR_N];
    uint32_t gr_w;
    float g_pos[2], g_rate[2], g_ph[2], g_inc, g_mix;
    svf_c flt;
    svf_s flt_s;
    int flt_mode;                        /* 0 none, 1 low-pass, 2 high-pass */
    uint32_t ns;
} inst_fx_t;
inst_fx_t IFX[NINST];

void ifx_block(int t)             /* the knobs to coefficients, once a block */
{
    inst_fx_t *x = &IFX[t];
    const uint8_t *f = PAT->tr[t].fx;
    float fm = (float)f[FX_FM] / 127.0f, gr = (float)f[FX_GRAIN] / 127.0f, fl = (float)f[FX_FILTER];
    if (!x->ns)
        x->ns = 0x51ED270Bu + 0x9E3779B9u * (uint32_t)t;
    x->fm_depth = fm < 0.02f ? 0.0f : 2.0f + 60.0f * fm * fm;                    /* samples */
    x->fm_inc = (6.0f * fm_exp2f(fm * 9.0f)) / ENG_SR;                       /* 6 Hz .. 3 kHz */
    x->g_mix = gr < 0.02f || shed ? 0.0f : 0.3f + 0.7f * gr;
    x->g_inc = (8.0f + 50.0f * gr) / ENG_SR;                                 /* grains a second, each */
    if (fl < 60.0f) {
        x->flt_mode = 1;
        svf_set(&x->flt, 150.0f * fm_exp2f(fl / 60.0f * 7.0f), fl < 20.0f ? 2.0f : 0.8f);
    } else if (fl > 68.0f) {
        x->flt_mode = 2;
        svf_set(&x->flt, 40.0f * fm_exp2f((fl - 68.0f) / 59.0f * 7.0f), fl > 110.0f ? 2.0f : 0.8f);
    } else {
        x->flt_mode = 0;
    }
}

inline float ifx_run(int t, float y)
{
    inst_fx_t *x = &IFX[t];
    if (x->fm_depth > 0.0f) {            /* FM: a line swung at audio rate */
        float d, fr, a, b;
        uint32_t r0;
        x->fm_buf[x->fm_w] = y;
        x->fm_ph += x->fm_inc;
        if (x->fm_ph >= 1.0f)
            x->fm_ph -= 1.0f;
        d = 1.0f + x->fm_depth * (1.0f + fm_sin_turns(x->fm_ph));
        d = (float)x->fm_w - d + (float)FM_N;
        r0 = (uint32_t)d;
        fr = d - (float)r0;
        a = x->fm_buf[r0 & (FM_N - 1u)];
        b = x->fm_buf[(r0 + 1u) & (FM_N - 1u)];
        x->fm_w = (x->fm_w + 1u) & (FM_N - 1u);
        y = a + fr * (b - a);
    }
    if (x->g_mix > 0.0f) {               /* GRAIN: two grains from the last 46 ms */
        float g = 0.0f;
        int k;
        x->gr_buf[x->gr_w] = (int16_t)(fm_clampf(y, -1.0f, 1.0f) * 32767.0f);
        for (k = 0; k < 2; k++) {
            float w, pos;
            uint32_t r0;
            x->g_ph[k] += x->g_inc;
            if (x->g_ph[k] >= 1.0f) {    /* a new grain: somewhere behind, a speed of half, one or two */
                float r = 0.5f + 0.5f * white(&x->ns);
                x->g_ph[k] -= 1.0f;
                x->g_pos[k] = (float)x->gr_w - 200.0f - r * 1500.0f;
                x->g_rate[k] = r < 0.3f ? 0.5f : r < 0.75f ? 1.0f : 2.0f;
            }
            pos = x->g_pos[k];
            x->g_pos[k] += x->g_rate[k];
            while (pos < 0.0f)
                pos += (float)GR_N;
            r0 = (uint32_t)pos & (GR_N - 1u);
            w = 1.0f - fm_fabsf(2.0f * x->g_ph[k] - 1.0f);   /* the window: a smoothed triangle */
            g += (float)x->gr_buf[r0] * (1.0f / 32768.0f) * w * w * (3.0f - 2.0f * w);
        }
        x->gr_w = (x->gr_w + 1u) & (GR_N - 1u);
        y += x->g_mix * (g * 1.2f - 0.5f * y);
    }
    if (x->flt_mode) {
        float lp, bp, hp = svf_run(&x->flt, &x->flt_s, y, &lp, &bp);
        y = x->flt_mode == 1 ? lp : hp;
        if (!(y == y)) {                 /* (never: but a filter that ever held a NaN is cleared, not kept) */
            x->flt_s.ic1 = x->flt_s.ic2 = 0.0f;
            y = 0.0f;
        }
    }
    return y;
}

/* ------------------------------------------------------------- EXCITE --- */
/* How a body is struck (the EXCITE page). The body's own mallet, made softer or harder and moved (HARDNESS, POSITION),
 * or instead:
 * PLUCK: a push of a sample or two at the rim: bright, thin;
 * BOW: friction: a bow drawn across the body for a beat. It pulls the mass it touches along until it slips (a force
 * that falls as the two speeds part: P dv k / (1 + (k dv)^2), dv the bow's speed less the mass's): stick and slip, the
 * body sings on its own note for as long as the bow is drawn;
 * BRUSH: a scrape: noise pushing the body, fading over 30 .. 120 ms.
 * The pushes go where the web's do (the mass a body is pushed at). */
typedef struct {
    uint8_t type;
    float env, att, rel, left;           /* the bow's and the brush's envelope: rising, held `left` samples, falling */
    float pres, vb, k;                   /* the bow */
    float brush;                         /* the brush's level */
    uint32_t ns;
} exc_t;
exc_t EXC[NINST];

float *contact_v(int t)           /* the speed of the mass a body is pushed at */
{
    inst_state_t *s = &S[t];
    switch (t) {
    case I_KICK: return &s->body.k.h.v0;
    case I_SNARE: return &s->body.s.h.v0;
    case I_HATS: return &s->body.h.v[0];
    case I_GLITCH: return &s->body.g.v0;
    case I_PERC: return &s->body.p.v[0];
    case I_BASS: return &s->body.b.v[NS / 2];
    case I_PLATE: return &s->body.pl.v[0];
    default: return &s->body.st.v[NT / 2];
    }
}

/* the body's own mallet, softer or harder (f: its length x f, the same push in all; ampf: the push x ampf), moved
 * (pos 0 centre .. 1 rim, < 0 as it was) */
void mallet_shape(int t, float f, float pos, float ampf)
{
    inst_state_t *s = &S[t];
    float *len, *left, *amp;
    switch (t) {
    case I_KICK: len = &s->body.k.h.m_len; left = &s->body.k.h.m_left; amp = &s->body.k.h.m_amp;
        if (pos >= 0.0f)
            s->body.k.h.m_pos = pos * 0.9f;
        break;
    case I_SNARE: len = &s->body.s.h.m_len; left = &s->body.s.h.m_left; amp = &s->body.s.h.m_amp;
        if (pos >= 0.0f)
            s->body.s.h.m_pos = pos * 0.9f;
        break;
    case I_HATS: len = &s->body.h.m_len; left = &s->body.h.m_left; amp = &s->body.h.m_amp; break;
    case I_PERC: len = &s->body.p.m_len; left = &s->body.p.m_left; amp = &s->body.p.m_amp;
        if (pos >= 0.0f)
            s->body.p.m_pos = pos;
        break;
    case I_BASS: len = &s->body.b.m_len; left = &s->body.b.m_left; amp = &s->body.b.m_amp;
        if (pos >= 0.0f)
            s->body.b.m_at = 1 + (int)(pos * (float)(NS / 2 - 1));
        break;
    case I_PLATE: len = &s->body.pl.m_len; left = &s->body.pl.m_left; amp = &s->body.pl.m_amp; break;
    case I_STRING: len = &s->body.st.m_len; left = &s->body.st.m_left; amp = &s->body.st.m_amp;
        if (pos >= 0.0f)
            s->body.st.m_at = (int)(pos * (float)(NT / 2 - 1));
        break;
    default: return;                     /* (the GLITCH's ball is its own mallet) */
    }
    if (*len <= 0.0f)
        return;
    {
        float nl = fm_clampf(*len * f, 2.0f, 600.0f);   /* (two samples at least: one is no push at all) */
        *amp *= *len / nl * ampf;
        *len = *left = nl;
    }
}

/* a hit with its EXCITE: after the body's own strike */
void excite(int t, float vel)
{
    gdSince[t] = 0.0f, gdGate[t] = 1.0f;   /* (struck: heard again) */
    const uint8_t *x = PAT->tr[t].exc;
    exc_t *e = &EXC[t];
    float hard = fm_exp2f(((float)x[EX_HARD] - 64.0f) / 32.0f);   /* 0.25 .. 4 */
    float pos = fm_fabsf((float)x[EX_POS] - 64.0f) < 3.0f ? -1.0f : (float)x[EX_POS] / 127.0f;
    e->type = (uint8_t)exc_type(x[EX_TYPE]);
    if (!e->ns)
        e->ns = 0x2F6B1C3Du + 977u * (uint32_t)t;
    switch (e->type) {
    case XT_PLUCK:
        mallet_shape(t, 0.12f / hard, pos >= 0.0f ? pos : 0.9f, 1.0f);
        break;
    case XT_BOW:                         /* the mallet barely; the bow drawn for a beat */
        mallet_shape(t, 4.0f, pos, 1.0f);
        if (t == I_GLITCH)
            S[t].body.g.g = 0.0f;        /* (a bowed plate: no ball) */
        e->att = 1.0f / (0.015f * ENG_SR);
        e->rel = 1.0f / (0.06f * ENG_SR);
        e->left = 4.0f * g_step;
        {                                /* (how hard each body takes a bow: the string is easy to drive) */
            static const float BOWP[NINST] = {1.0f, 1.0f, 1.2f, 0.8f, 1.0f, 0.3f, 0.9f, 0.35f};
            e->pres = 0.004f * vel * hard * BOWP[t];
        }
        e->vb = 0.08f + 0.1f * vel;
        e->k = 14.0f;
        break;
    case XT_BRUSH:
        mallet_shape(t, 3.0f, pos, 0.25f);   /* (the brush instead of most of the hit) */
        e->brush = 0.05f * vel;
        e->env = 1.0f;
        e->rel = 1.0f / ((0.03f + 0.09f / hard) * ENG_SR);
        break;
    default:
        mallet_shape(t, 1.0f / hard, pos, 1.0f);
        break;
    }
    if (e->type != XT_BOW && e->type != XT_BRUSH)
        e->env = 0.0f;
}

inline float excite_push(int t)   /* the bow's or the brush's push now */
{
    exc_t *e = &EXC[t];
    if (e->env <= 0.0f && e->left <= 0.0f)
        return 0.0f;
    if (e->type == XT_BOW) {
        float dv, kd;
        if (e->left > 0.0f) {
            e->left -= 1.0f;
            e->env = fm_minf(e->env + e->att, 1.0f);
        } else {
            e->env -= e->rel;
            if (e->env <= 0.0f) {
                e->env = 0.0f;
                return 0.0f;
            }
        }
        dv = e->vb - *contact_v(t);
        kd = e->k * dv;
        return e->env * e->pres * kd / (1.0f + kd * kd);
    }
    if (e->type == XT_BRUSH) {
        e->env -= e->rel;
        if (e->env <= 0.0f) {
            e->env = 0.0f;
            return 0.0f;
        }
        return e->env * e->env * e->brush * white(&e->ns);
    }
    return 0.0f;
}

void body_hit(int t, const float *p, float vel, uint32_t *ns)
{
    inst_state_t *s = &S[t];
    switch (t) {
    case I_KICK: kick_body_hit(&s->body.k, p, vel, ns); break;
    case I_SNARE: snare_body_hit(&s->body.s, p, vel, ns); break;
    case I_HATS: hats_body_hit(&s->body.h, p, vel, ns); break;
    case I_GLITCH: glitch_body_hit(&s->body.g, p, vel, ns); break;
    case I_PERC: perc_body_hit(&s->body.p, p, vel, ns); break;
    case I_BASS: bass_body_hit(&s->body.b, p, vel, ns); break;
    case I_PLATE: plate_body_hit(&s->body.pl, p, vel, ns); break;
    default: string_body_hit(&s->body.st, p, vel, ns); break;
    }
}   /* KICK first (both cores use it), then SNARE, GLITCH |
                                                           * PERC, HATS, BASS (about even, with the master on the first) */
float prevbuf[NINST][BLK_MAX], prevpeak[NINST];   /* KICK, SNARE, PERC, HATS, GLITCH, BASS */

void render_inst(int t)
{
    aaT = t;
    inst_state_t *s = &S[t];
    float *out = ibuf[t], pk = 0.0f, gain[NINST];
    const float *src[NINST];
    uint32_t i, e = 0, n = blk_n, ns = 0, a;
    float own = 0.25f + 1.5f * (float)PAT->tr[t].fx[FX_CHAOS] / 127.0f;   /* its CHAOS: how easily it is pushed */
    float pmax = 0.0f;
    int fx_on;
    for (a = 0; a < NINST; a++)          /* who pushes it */
        if (RANK[a] < RANK[t] && wtie[a][t] > 0.0f) {
            int now = a == I_KICK || (CORE_OF[a] == CORE_OF[t] && ORDER[a] < ORDER[t]);
            src[ns] = now ? ibuf[a] : prevbuf[a];
            gain[ns] = couple * SENS[t] * wtie[a][t] * own * g_lk[a] * g_lk[t];
            if (guard && a == I_KICK && (t == I_HATS || t == I_GLITCH))
                gain[ns] *= 0.3f;        /* (plugin: the kick's long low tail must not set the small bodies whistling) */
            pmax += gain[ns] * (now ? S[a].peak : prevpeak[a]);
            ns++;
        }
    float gdStep = 0.0f;
    if (guard) {                         /* not struck for its time: fade out (0.4 s), then held silent and reset */
        static const float HOLD[NINST] = {4.0f, 3.0f, 1.0f, 1.2f, 2.0f, 4.0f, 8.0f, 8.0f};
        float hold = HOLD[t];
        if (step_now < 0 && hold > 2.5f)
            hold = 2.5f;                 /* (stopped: everything is quiet within 3 s) */
        gdSince[t] += (float)n / (float)ENG_SR;
        if (gdSince[t] > hold) {
            if (gdGate[t] <= 0.0f && !nev[t]) {
                zero(&s->body, sizeof s->body);
                for (i = 0; i < n; i++)
                    out[i] = 0.0f, sbuf[t][i] = 0.0f;
                s->peak = 0.0f;
                return;
            }
            gdStep = 1.0f / (0.4f * (float)ENG_SR);
        }
    }
    /* asleep (silent a while, nothing struck, nothing pushing it): not computed at all */
    if (s->quiet >= SLEEP_BLOCKS && !nev[t] && pmax < 1e-6f && EXC[t].left <= 0.0f && EXC[t].env <= 0.0f) {
        for (i = 0; i < n; i++)
            out[i] = 0.0f, sbuf[t][i] = 0.0f;
        s->peak = 0.0f;
        return;
    }
    ifx_block(t);
    fx_on = IFX[t].fm_depth > 0.0f || IFX[t].g_mix > 0.0f || IFX[t].flt_mode;
    for (i = 0; i < n; i++) {
        float y, m, push = 0.0f;
        uint32_t j;
        while (e < nev[t] && ev[t][e].at <= i) {
            uint32_t c = plat_core() & 1u;
            float ws = g_wsc[c], ts = g_tsc[c];
            if (ev[t][e].semi != 0.0f) { /* MOTION's PITCH: this hit's time faster or slower */
                float d = fm_exp2f(ev[t][e].semi / 12.0f);
                g_wsc[c] = ws * d;
                g_tsc[c] = ts / d;
            }
            body_hit(t, ev[t][e].p, ev[t][e].vel, &s->noise);
            excite(t, ev[t][e].vel);
            g_wsc[c] = ws;
            g_tsc[c] = ts;
            e++;
        }
        for (j = 0; j < ns; j++)
            push += gain[j] * src[j][i];
        if (EXC[t].env > 0.0f || EXC[t].left > 0.0f)
            push += excite_push(t);
        switch (t) {
        case I_KICK: y = kick_body_sample(&s->body.k, push); break;
        case I_SNARE: y = snare_body_sample(&s->body.s, push); break;
        case I_HATS: y = hats_body_sample(&s->body.h, push); break;
        case I_GLITCH: y = glitch_body_sample(&s->body.g, push); break;
        case I_PERC: y = perc_body_sample(&s->body.p, push); break;
        case I_BASS: y = bass_body_sample(&s->body.b, push); break;
        case I_PLATE: y = plate_body_sample(&s->body.pl, push); break;
        default: y = string_body_sample(&s->body.st, push); break;
        }
        sbuf[t][i] = width > 0.0f ? side_mic(t) : 0.0f;
        if (fm_fabsf(y) > 1.5f)          /* (a safety: whatever a body does, never far over full scale) */
            y = 1.5f * fm_tanhf(y * (1.0f / 1.5f));
        if (fx_on)
            y = ifx_run(t, y);
        if (guard) {
            if (gdStep > 0.0f && gdSince[t] > 0.0f)
                gdGate[t] = gdGate[t] > gdStep ? gdGate[t] - gdStep : 0.0f;
            y *= gdGate[t];
            sbuf[t][i] *= gdGate[t];
        }
        m = fm_fabsf(y);
        if (m > pk)
            pk = m;
        out[i] = y;
    }
    s->peak = pk;
    if (pk < QUIET && !nev[t]) {
        if (s->quiet < SLEEP_BLOCKS)
            s->quiet++;
    } else {
        s->quiet = 0;
    }
}

/* the second core's share: PERC, HATS, BASS (the first renders KICK, SNARE, GLITCH and the master) */
/* the block: the mix (L, R, after the master: its effects, the pads, the limiter) and, if asked (dry: 8 x 2
 * buffers or null), each instrument on its own, after its level and pan, before the master (the outputs of its own) */
void eng_render(float *outL, float *outR, float *const *dry, uint32_t n, float gain)
{
    uint32_t i, t;
    int k;
    float x;
    if (n > BLK_MAX)
        n = BLK_MAX;
    blk_n = n;
    if (play_req >= 0) {
        if (play_req) {
            step_pos = 0;
            step_left = 0.0f;
            running = 1;
            ext_run = 0;
            step_now = 0;
        } else {
            running = 0;
            ext_run = 0;
            step_now = -1;
        }
        play_req = -1;
    }
    if (!running && !ext_run && !host_run)
        step_now = -1;
    if (step_now < 0 && pat_next)
        next_pattern();
    if (step_now < 0)                    /* stopped: what was drifting or bouncing is let go */
        for (t = 0; t < NINST; t++) {
            bc_wait[t] = 0.0f;
            for (k = 0; k < NPEND; k++)
                pend_wait[t][k] = 0.0f;
            waiting = 0;
        }
    g_step = step_base();
    if (shed)
        shed--;
    if (step_now >= 0)                   /* MOTION's clock */
        mo_pos += (float)n / fm_maxf(g_step, 1.0f);
    else
        mo_pos = 0.0f;
    g_tens = fm_exp2f(((float)PAT->web[WB_TENSION] - 64.0f) / 32.0f);   /* WEB: 0.25 .. 4 */
    g_damp = fm_exp2f(((float)PAT->web[WB_DAMPING] - 64.0f) / 40.0f);
    g_reach = fm_exp2f(((float)PAT->web[WB_REACH] - 64.0f) / 32.0f);
    for (t = 0; t < NINST; t++)
        g_lk[t] = (float)PAT->tr[t].link / 64.0f;
    master_block();
    pads_block(n);
    g_wsc[0] = g_wsc[1] = g_dil / ENG_SR;   /* PITCH (and the pads): time in the bodies, faster or slower */
    g_tsc[0] = g_tsc[1] = ENG_SR / g_dil;
    sequence(n);
    if (slam_req) {
        slam_req = 0;
        web_slam();
    }
    web_step((float)n / ENG_SR, (int)g_mass, (int)g_chaos);
    {
        float ch = g_chaos / 127.0f;
        couple = (0.0003f + 0.012f * ch * ch) * g_couple_x;   /* (gentle in the middle, wild at the top) */
    }
    /* the instruments, in the FM-1's order: the first core's (KICK, SNARE, GLITCH, PLATE), then the second's (PERC,
     * HATS, BASS, STRING): the same ties, the same delays between them */
    render_inst(I_KICK);
    render_inst(I_SNARE);
    render_inst(I_GLITCH);
    render_inst(I_PLATE);
    render_inst(I_PERC);
    render_inst(I_HATS);
    render_inst(I_BASS);
    render_inst(I_STRING);
    for (t = 0; t < NINST; t++) {
        for (i = 0; i < n; i++)          /* the next block's pushes from this one */
            prevbuf[t][i] = ibuf[t][i];
        prevpeak[t] = S[t].peak;
        env_out[t] = S[t].peak > env_out[t] ? S[t].peak : env_out[t] * 0.85f;
        energy_out[t] = web_energy((int)t);
        for (k = 0; k < 4; k++)
            disp_out[t][k] = wd[t][k];
    }
    /* the mix and the master */
    for (i = 0; i < n; i++) {
        float L = 0.0f, R = 0.0f, rv = 0.0f, kick = ibuf[I_KICK][i], duck, ka = fm_fabsf(kick);
        fx.kick_env += (ka - fx.kick_env) * (ka > fx.kick_env ? 0.05f : 0.0003f);
        duck = 1.0f - 0.55f * fm_clampf(fx.kick_env * 2.0f, 0.0f, 1.0f);   /* the bass and the room under the kick */
        if (dry)
            for (t = 0; t < NINST; t++)
                dry[2 * t][i] = dry[2 * t + 1][i] = 0.0f;
        for (t = 0; t < NINST; t++) {
            float y = ibuf[t][i];
            if (y == 0.0f)
                continue;
            float sd = width > 0.0f ? fm_tanhf(sbuf[t][i]) * width : 0.0f;   /* (the second microphone: the side) */
            if (t == I_BASS)
                y *= duck, sd *= duck * 0.4f;     /* (the bass stays mostly in the middle) */
            if (t == I_KICK)
                sd *= 0.3f;                      /* (and the kick) */
            if (dry) {
                dry[2 * t][i] = (y + sd) * gl[t];
                dry[2 * t + 1][i] = (y - sd) * gr[t];
            }
            L += (y + sd) * gl[t];
            R += (y - sd) * gr[t];
            rv += y * SEND[t] * sendLv[t];
        }
        if (fx.ret > 0.0f) {             /* the reverb: pre-delay, four combs, two all-passes a side */
            float in, c0, c1, c2, c3;
            uint32_t pr = (fx.pi + PRE_N - 900u) % PRE_N;
            rv_pre[fx.pi] = rv * (HELD(P_THROW) ? 0.6f : 0.25f);
            in = rv_pre[pr];
            if (++fx.pi >= PRE_N)
                fx.pi = 0;
            if (hqSpace) {                   /* the eight lines */
                static const uint32_t LEN[FDN_N] = {1499u, 1873u, 2069u, 2399u, 2687u, 2999u, 3301u, 3607u};
                float y[FDN_N], sum = 0.0f;
                fdn_mod += 0.00011f;
                if (fdn_mod > 1.0f)
                    fdn_mod -= 1.0f;
                for (uint32_t k = 0; k < FDN_N; k++) {
                    const float m = k < 2 ? 6.0f * fm_sin_turns(fdn_mod + 0.5f * (float)k) : 0.0f;   /* (two lines drift: no ringing) */
                    const float rp = (float)fdn_w - (float)LEN[k] + m + (float)FDN_LEN;
                    const uint32_t r0 = (uint32_t)rp;
                    const float fr = rp - (float)r0;
                    const float a = fdn_buf[k][r0 & (FDN_LEN - 1u)], b = fdn_buf[k][(r0 + 1u) & (FDN_LEN - 1u)];
                    fdn_lp[k] = (a + fr * (b - a)) + fx.damp * (fdn_lp[k] - (a + fr * (b - a)));
                    y[k] = fdn_lp[k];
                    sum += y[k];
                }
                sum *= 2.0f / FDN_N;
                const float fb = fm_minf(fx.fb + 0.03f, 0.95f);
                for (uint32_t k = 0; k < FDN_N; k++)
                    fdn_buf[k][fdn_w] = in * ((k & 1) ? 0.55f : -0.55f) + fb * (y[k] - sum);
                fdn_w = (fdn_w + 1u) & (FDN_LEN - 1u);
                L += 0.55f * (y[0] - y[3] + y[4] - y[7] + 0.5f * y[2]) * fx.ret * duck;
                R += 0.55f * (y[1] - y[2] + y[5] - y[6] + 0.5f * y[3]) * fx.ret * duck;
            } else {
            c0 = comb(rv_comb0, 1116u, &fx.ci[0], &fx.cf[0], in);
            c1 = comb(rv_comb1, 1188u, &fx.ci[1], &fx.cf[1], in);
            c2 = comb(rv_comb2, 1277u, &fx.ci[2], &fx.cf[2], in);
            c3 = comb(rv_comb3, 1356u, &fx.ci[3], &fx.cf[3], in);
            L += allpass(rv_ap1, 441u, &fx.ai[1], allpass(rv_ap0, 556u, &fx.ai[0], c0 + c2 - 0.3f * c1)) * fx.ret * duck;
            R += allpass(rv_ap3, 464u, &fx.ai[3], allpass(rv_ap2, 579u, &fx.ai[2], c1 + c3 - 0.3f * c2)) * fx.ret * duck;
            }
        }
        if (aaOn) {                      /* HQ: DRIVE at 16x, always through (the same delay on or off) */
            const float g = fx.d_g, nm = fx.d_norm;
            const bool on = g > 1.01f;
            auto f = [g, nm, on](float u) { return on ? osTanh(u * g) * nm : u; };
            L = aaM[0].run(L, f);
            R = aaM[1].run(R, f);
        } else if (fx.d_g > 1.01f) {     /* DRIVE: the whole beat into a tanh */
            L = fm_tanhf(L * fx.d_g) * fx.d_norm;
            R = fm_tanhf(R * fx.d_g) * fx.d_norm;
        }
        /* SWEEP: a low-pass closing while held, opening when let go */
        if (sweep_x > 0.001f) {
            float lp, bp;
            svf_run(&fx.sw, &fx.sws[0], L, &lp, &bp);
            L = L + sweep_x * (lp - L);
            svf_run(&fx.sw, &fx.sws[1], R, &lp, &bp);
            R = R + sweep_x * (lp - R);
        }
        /* LO-FI: a quarter of the rate, 5 bits */
        if (HELD(P_LOFI)) {
            if (++fx.lf_n >= 4u) {
                fx.lf_n = 0;
                fx.lf_s[0] = fm_floorf(L * 16.0f + 0.5f) * (1.0f / 16.0f);
                fx.lf_s[1] = fm_floorf(R * 16.0f + 0.5f) * (1.0f / 16.0f);
            }
            L = fx.lf_s[0];
            R = fx.lf_s[1];
        }
        /* GATE: open the first half of each thirty-second */
        {
            float ph = (float)(gate_n++) * gate_inv, tg;
            ph -= fm_floorf(ph);
            tg = (!HELD(P_GATE) || ph < 0.5f) ? 1.0f : 0.0f;
            gate_g += (tg - gate_g) * 0.08f;
            L *= gate_g;
            R *= gate_g;
        }
        /* the mix kept (0.37 s): GLITCH's slices, TAPE STOP, REWIND, FREEZE read it back */
        gl_buf[0][gl_w] = (int16_t)(fm_clampf(L, -1.0f, 1.0f) * 32767.0f);
        gl_buf[1][gl_w] = (int16_t)(fm_clampf(R, -1.0f, 1.0f) * 32767.0f);
        {
            float lag = -1.0f;           /* how far behind the read is (-1: the live sound) */
            if (HELD(P_TAPE)) {          /* slower and slower, as a tape stopping */
                bf.speed = fm_maxf(bf.speed - 1.0f / (0.7f * ENG_SR), 0.0f);
                bf.lag = fm_minf(bf.lag + 1.0f - bf.speed, (float)GL_N - 4.0f);
                lag = bf.lag;
            } else if (HELD(P_REWIND)) { /* backwards, faster and faster */
                bf.speed = fm_minf(bf.speed + 1.0f / (0.25f * ENG_SR), 1.0f);
                bf.lag = fm_minf(bf.lag + 1.0f + bf.speed, (float)GL_N - 4.0f);
                lag = bf.lag;
            } else if (HELD(P_FREEZE)) { /* the last sixteenth, round and round */
                if (bf.frz_len == 0.0f) {   /* caught: the sixteenth that just went by */
                    bf.frz_len = fm_clampf(step_base(), 512.0f, (float)GL_N * 0.45f);
                    bf.frz_pos = 0.0f;
                    bf.frz_start = (float)gl_w - bf.frz_len;
                }
                bf.frz_pos += 1.0f;
                if (bf.frz_pos >= bf.frz_len)
                    bf.frz_pos -= bf.frz_len;
                lag = (float)gl_w - (bf.frz_start + bf.frz_pos);
                while (lag < 0.0f)
                    lag += (float)GL_N;
                while (lag >= (float)GL_N)
                    lag -= (float)GL_N;
                bf.slice_e = fm_minf(1.0f, fm_minf(bf.frz_pos, bf.frz_len - bf.frz_pos) * (1.0f / 48.0f));
            } else {                     /* none: the live sound */
                bf.speed = 1.0f;
                bf.lag = 0.0f;
                bf.frz_len = 0.0f;
            }
            if (lag < 0.0f && gl_left) {  /* GLITCH: a slice repeated */
                if (gl_at == i) {
                    gl_start = (gl_w + GL_N - gl_len) % GL_N;
                    gl_pos = 0;
                    gl_at = 0xFFFFu;
                }
                if (gl_at == 0xFFFFu) {
                    uint32_t o = gl_rev ? gl_len - 1u - gl_pos : gl_pos;
                    lag = (float)((gl_w + GL_N - (gl_start + o) % GL_N) % GL_N);
                    bf.slice_e = fm_minf(1.0f, fm_minf((float)gl_pos, (float)(gl_len - gl_pos)) * (1.0f / 64.0f));
                    if (++gl_pos >= gl_len)
                        gl_pos = 0;
                    gl_left--;
                }
            } else if (!HELD(P_FREEZE)) {
                bf.slice_e = 1.0f;
            }
            bf.mix += ((lag >= 0.0f ? 1.0f : 0.0f) - bf.mix) * 0.01f;   /* in and out in ~2 ms */
            if (lag >= 0.0f)
                bf.last_lag = lag;
            if (bf.mix > 0.001f) {
                float pos = (float)gl_w - bf.last_lag, fr, l, r, g;
                uint32_t r0, r1;
                while (pos < 0.0f)
                    pos += (float)GL_N;
                r0 = (uint32_t)pos % GL_N;
                fr = pos - fm_floorf(pos);
                r1 = (r0 + 1u) % GL_N;
                g = (HELD(P_TAPE) ? fm_minf(1.0f, bf.speed * 4.0f) : 1.0f) * bf.slice_e * (1.0f / 32768.0f);
                l = ((float)gl_buf[0][r0] + fr * (float)(gl_buf[0][r1] - gl_buf[0][r0])) * g;
                r = ((float)gl_buf[1][r0] + fr * (float)(gl_buf[1][r1] - gl_buf[1][r0])) * g;
                L += bf.mix * (l - L);
                R += bf.mix * (r - R);
            }
            if (++gl_w >= GL_N)
                gl_w = 0;
        }
        /* the limiter: clean below 0.6, rounded off above, never over full scale */
        if (fm_fabsf(L) > 0.6f) {
            x = 0.6f + 0.4f * fm_tanhf((fm_fabsf(L) - 0.6f) * 2.5f);
            L = L > 0.0f ? x : -x;
        }
        if (fm_fabsf(R) > 0.6f) {
            x = 0.6f + 0.4f * fm_tanhf((fm_fabsf(R) - 0.6f) * 2.5f);
            R = R > 0.0f ? x : -x;
        }
        gain_now += (gain - gain_now) * 0.004f;
        outL[i] = L * gain_now;
        outR[i] = R * gain_now;
    }
    if (aaOn && dry) {                   /* HQ: the instrument outs wait for the master's 16x stage */
        const int d = Os16::latency();
        for (i = 0; i < n; i++) {
            aaW = (aaW + 1) & 127;
            for (k = 0; k < 2 * NINST; k++) {
                float v = dry[k][i];
                dry[k][i] = aaDry[k][(aaW - d) & 127];
                aaDry[k][aaW] = v;
            }
        }
    }
}
