#pragma once
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
extern uint32_t host_us;
void host_sleep(uint32_t us);
#ifdef __cplusplus
}
#endif
typedef uint32_t absolute_time_t;
static inline absolute_time_t get_absolute_time(void) { return host_us; }
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return t / 1000; }
static inline uint32_t time_us_32(void) { return host_us; }
static inline void sleep_ms(uint32_t ms) { host_sleep(ms * 1000); }
static inline int getchar_timeout_us(uint32_t) { return -1; }
#define __not_in_flash_func(f) f
#define __builtin_arm_ssat(v, b) ((v) > 32767 ? 32767 : (v) < -32768 ? -32768 : (v))
