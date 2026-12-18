#ifndef PRESTO_PSRAM_H
#define PRESTO_PSRAM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The Presto's QSPI PSRAM on QMI chip select 1. Reads through the cached XIP
// window; bulk writes go through the uncached alias so they never evict code
// from the shared XIP cache.
#define PRESTO_PSRAM_BASE 0x11000000u
#define PRESTO_PSRAM_UNCACHED_BASE 0x15000000u

// Detects the chip, switches it to quad mode and maps it for reads and
// writes at the current system clock. Returns its size, or 0 if none.
size_t presto_psram_init(void);

#ifdef __cplusplus
}
#endif

#endif
