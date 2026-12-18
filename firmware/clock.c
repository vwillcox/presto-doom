// System clock, core voltage and flash timing, set before anything else runs.
//
// PRESTO_SYS_CLK_KHZ selects clk_sys. The QSPI flash divider is the smallest
// that keeps SCK at or below PRESTO_FLASH_MAX_KHZ, and the read sample delay
// tracks the divider. clk_peri moves to the 48 MHz USB PLL (SDK default), so
// SPI and I2C keep their configured rates.
#include "pico.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"
#include "hardware/vreg.h"
#include "pico/time.h"

#ifndef PRESTO_SYS_CLK_KHZ
#define PRESTO_SYS_CLK_KHZ 150000
#endif
#ifndef PRESTO_FLASH_MAX_KHZ
#define PRESTO_FLASH_MAX_KHZ 133000
#endif

#define FLASH_CLKDIV ((PRESTO_SYS_CLK_KHZ + PRESTO_FLASH_MAX_KHZ - 1) / PRESTO_FLASH_MAX_KHZ)
#define FLASH_RXDELAY FLASH_CLKDIV
_Static_assert(FLASH_CLKDIV >= 2 && FLASH_CLKDIV <= 255, "flash divider out of range");
_Static_assert(FLASH_RXDELAY <= 7, "flash read delay out of range");

static enum vreg_voltage core_voltage(void)
{
    if (PRESTO_SYS_CLK_KHZ <= 150000) return VREG_VOLTAGE_DEFAULT;
    if (PRESTO_SYS_CLK_KHZ <= 200000) return VREG_VOLTAGE_1_15;
    if (PRESTO_SYS_CLK_KHZ <= 266000) return VREG_VOLTAGE_1_20;
    if (PRESTO_SYS_CLK_KHZ <= 300000) return VREG_VOLTAGE_1_25;
    return VREG_VOLTAGE_1_30;
}

// Runs from SRAM: changing QMI timing while fetching from flash is unsafe.
// Also called after save-game writes, which restore the boot ROM timing.
void __no_inline_not_in_flash_func(presto_flash_timing)(void)
{
    uint32_t irq = save_and_disable_interrupts();
    hw_write_masked(&qmi_hw->m[0].timing,
                    (FLASH_CLKDIV << QMI_M0_TIMING_CLKDIV_LSB) |
                    (FLASH_RXDELAY << QMI_M0_TIMING_RXDELAY_LSB),
                    QMI_M0_TIMING_CLKDIV_BITS | QMI_M0_TIMING_RXDELAY_BITS);
    // Read back so the new timing is in place before returning to flash.
    (void)qmi_hw->m[0].timing;
    __dsb();
    __isb();
    restore_interrupts(irq);
}

void presto_clock_init(void)
{
    if (PRESTO_SYS_CLK_KHZ == 150000 && FLASH_CLKDIV == 3) return;
    // Raise the voltage first, then slow the flash for the new clock, then switch.
    if (core_voltage() > vreg_get_voltage()) {
        vreg_set_voltage(core_voltage());
        busy_wait_us(1000);
    }
    presto_flash_timing();
    set_sys_clock_khz(PRESTO_SYS_CLK_KHZ, true);
}
