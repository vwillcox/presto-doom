#ifndef PRESTO_BENCH_H
#define PRESTO_BENCH_H

#include <stdint.h>

/* Timing hooks for PRESTO_BENCH builds. Release builds compile them away. */
#if PRESTO_BENCH
#ifdef __cplusplus
extern "C" {
#endif
void presto_bench_phase(unsigned phase);
void presto_bench_frame(void);
void presto_bench_audio(uint32_t us);
void presto_bench_core1(uint32_t us);
void presto_bench_underrun(void);
#ifdef __cplusplus
}
#endif
#else
static inline void presto_bench_phase(unsigned phase) { (void)phase; }
static inline void presto_bench_frame(void) {}
static inline void presto_bench_audio(uint32_t us) { (void)us; }
static inline void presto_bench_core1(uint32_t us) { (void)us; }
static inline void presto_bench_underrun(void) {}
#endif

#endif
