#pragma once
#include <math.h>
#include <stdint.h>
#define FM_PI 3.14159265358979f
#define FM_TWO_PI 6.28318530717959f
static inline float fm_minf(float a,float b){return a<b?a:b;} static inline float fm_maxf(float a,float b){return a>b?a:b;}
static inline float fm_clampf(float x,float lo,float hi){return x<lo?lo:x>hi?hi:x;}
#define fm_fabsf fabsf
#define fm_expf expf
#define fm_exp2f exp2f
#define fm_tanhf tanhf
#define fm_tanf tanf
#define fm_sqrtf sqrtf
#define fm_floorf floorf
#define fm_cosf cosf
static inline float fm_sin_turns(float x){return sinf(FM_TWO_PI*x);}
static inline int clamp(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
