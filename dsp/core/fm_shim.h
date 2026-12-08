/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (COLLAPSE) */
/* The FM-1's fast math and platform calls, for the plugin: the exact functions (no approximations: a decay
 * coefficient from a rough exp2 can cap every phase short) and a single core. */
#pragma once
#include <cmath>
#include <cstdint>

#define FM_PI 3.14159265358979f
#define FM_TWO_PI 6.28318530717959f
#define PLAT_POOL

inline float fm_minf(float a, float b) { return a < b ? a : b; }
inline float fm_maxf(float a, float b) { return a > b ? a : b; }
inline float fm_clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
inline float fm_fabsf(float x) { return std::fabs(x); }
inline float fm_expf(float x) { return std::exp(x); }
inline float fm_exp2f(float x) { return std::exp2(x); }
inline float fm_tanhf(float x) { return std::tanh(x); }
inline float fm_tanf(float x) { return std::tan(x); }
inline float fm_sqrtf(float x) { return std::sqrt(x); }
inline float fm_floorf(float x) { return std::floor(x); }
inline float fm_cosf(float x) { return std::cos(x); }
inline float fm_sin_turns(float x) { return std::sin(FM_TWO_PI * x); }   /* sin(2 pi x) */

inline uint32_t plat_lock() { return 0; }
inline void plat_unlock(uint32_t) {}
inline uint32_t plat_core() { return 0; }
inline int plat_cpu2_on() { return 0; }
inline int plat_cpu2_run(void (*)(uint32_t), uint32_t) { return 0; }
inline int plat_cpu2_wait() { return 0; }
inline int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
