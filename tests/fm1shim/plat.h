#pragma once
#include <stdint.h>
#define PLAT_POOL
static inline uint32_t plat_lock(void){return 0;} static inline void plat_unlock(uint32_t f){(void)f;}
static inline uint32_t plat_core(void){return 0;} static inline int plat_cpu2_on(void){return 0;}
static inline int plat_cpu2_run(void(*f)(uint32_t),uint32_t a){(void)f;(void)a;return 0;} static inline int plat_cpu2_wait(void){return 0;}
