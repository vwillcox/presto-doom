// APS6404L PSRAM on the Presto: QMI chip select 1, GPIO 47. Follows the
// bring-up used by MicroPython's RP2350 port. Everything that drives the QMI
// in direct mode runs from SRAM with interrupts off, because the flash is
// unreachable until direct mode ends.
#include "psram.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/structs/qmi.h"
#include "hardware/structs/xip_ctrl.h"
#include "hardware/sync.h"

#define PSRAM_CS_PIN 47
#define PSRAM_MAX_HZ 133000000u

static void __no_inline_not_in_flash_func(wait_idle)(void)
{
    while (qmi_hw->direct_csr & QMI_DIRECT_CSR_BUSY_BITS) {}
}

// Leaves the chip in serial mode and returns its size, or 0 if none answers.
static size_t __no_inline_not_in_flash_func(detect)(void)
{
    qmi_hw->direct_csr = 30u << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS;
    wait_idle();

    // The chip keeps quad mode across a soft reset: leave it first.
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    qmi_hw->direct_tx = QMI_DIRECT_TX_OE_BITS | QMI_DIRECT_TX_IWIDTH_VALUE_Q << QMI_DIRECT_TX_IWIDTH_LSB | 0xf5;
    wait_idle();
    (void)qmi_hw->direct_rx;
    qmi_hw->direct_csr &= ~QMI_DIRECT_CSR_ASSERT_CS1N_BITS;

    // Read ID: command, three address bytes, manufacturer, known-good-die, EID.
    qmi_hw->direct_csr |= QMI_DIRECT_CSR_ASSERT_CS1N_BITS;
    uint8_t kgd = 0, eid = 0;
    for (unsigned i = 0; i < 7; ++i) {
        qmi_hw->direct_tx = i == 0 ? 0x9f : 0xff;
        while (!(qmi_hw->direct_csr & QMI_DIRECT_CSR_TXEMPTY_BITS)) {}
        wait_idle();
        uint8_t value = (uint8_t)qmi_hw->direct_rx;
        if (i == 5) kgd = value;
        if (i == 6) eid = value;
    }
    qmi_hw->direct_csr &= ~(QMI_DIRECT_CSR_ASSERT_CS1N_BITS | QMI_DIRECT_CSR_EN_BITS);

    if (kgd != 0x5d) return 0;
    unsigned size_id = eid >> 5;
    if (eid == 0x26 || size_id == 2) return 8u << 20;
    if (size_id == 1) return 4u << 20;
    return 2u << 20;
}

static size_t __no_inline_not_in_flash_func(setup)(uint32_t clock_hz)
{
    size_t size = detect();
    if (!size) return 0;

    // Quad mode for everything that follows.
    qmi_hw->direct_csr = 10u << QMI_DIRECT_CSR_CLKDIV_LSB | QMI_DIRECT_CSR_EN_BITS | QMI_DIRECT_CSR_AUTO_CS1N_BITS;
    wait_idle();
    qmi_hw->direct_tx = QMI_DIRECT_TX_NOPUSH_BITS | 0x35;
    wait_idle();

    // At most 133 MHz. Above 100 MHz the read data needs one more cycle of
    // delay than the divider. Chip select may stay low for at most 8 us
    // (refresh) and must stay high for at least 18 ns.
    uint32_t divisor = (clock_hz + PSRAM_MAX_HZ - 1) / PSRAM_MAX_HZ;
    if (divisor == 1 && clock_hz > 100000000u) divisor = 2;
    uint32_t rxdelay = divisor + (clock_hz / divisor > 100000000u);
    uint32_t period_fs = (uint32_t)(1000000000000000ull / clock_hz);
    uint32_t max_select = 125000000u / period_fs; // 8 us in units of 64 cycles
    uint32_t min_deselect = (18000000u + period_fs - 1) / period_fs - (divisor + 1) / 2;
    qmi_hw->m[1].timing = 1u << QMI_M1_TIMING_COOLDOWN_LSB |
                          QMI_M1_TIMING_PAGEBREAK_VALUE_1024 << QMI_M1_TIMING_PAGEBREAK_LSB |
                          max_select << QMI_M1_TIMING_MAX_SELECT_LSB |
                          min_deselect << QMI_M1_TIMING_MIN_DESELECT_LSB |
                          rxdelay << QMI_M1_TIMING_RXDELAY_LSB |
                          divisor << QMI_M1_TIMING_CLKDIV_LSB;

    // Quad fast read (EBh, six wait cycles) and quad write (38h).
    qmi_hw->m[1].rfmt = QMI_M1_RFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_RFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_RFMT_ADDR_WIDTH_LSB |
                        QMI_M1_RFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_RFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_RFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_RFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_RFMT_DATA_WIDTH_VALUE_Q << QMI_M1_RFMT_DATA_WIDTH_LSB |
                        QMI_M1_RFMT_PREFIX_LEN_VALUE_8 << QMI_M1_RFMT_PREFIX_LEN_LSB |
                        6u << QMI_M1_RFMT_DUMMY_LEN_LSB;
    qmi_hw->m[1].rcmd = 0xeb;
    qmi_hw->m[1].wfmt = QMI_M1_WFMT_PREFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_PREFIX_WIDTH_LSB |
                        QMI_M1_WFMT_ADDR_WIDTH_VALUE_Q << QMI_M1_WFMT_ADDR_WIDTH_LSB |
                        QMI_M1_WFMT_SUFFIX_WIDTH_VALUE_Q << QMI_M1_WFMT_SUFFIX_WIDTH_LSB |
                        QMI_M1_WFMT_DUMMY_WIDTH_VALUE_Q << QMI_M1_WFMT_DUMMY_WIDTH_LSB |
                        QMI_M1_WFMT_DATA_WIDTH_VALUE_Q << QMI_M1_WFMT_DATA_WIDTH_LSB |
                        QMI_M1_WFMT_PREFIX_LEN_VALUE_8 << QMI_M1_WFMT_PREFIX_LEN_LSB;
    qmi_hw->m[1].wcmd = 0x38;

    qmi_hw->direct_csr = 0;
    hw_set_bits(&xip_ctrl_hw->ctrl, XIP_CTRL_WRITABLE_M1_BITS);
    return size;
}

size_t presto_psram_init(void)
{
    gpio_set_function(PSRAM_CS_PIN, GPIO_FUNC_XIP_CS1);
    uint32_t clock_hz = clock_get_hz(clk_sys);
    uint32_t interrupts = save_and_disable_interrupts();
    size_t size = setup(clock_hz);
    restore_interrupts(interrupts);
    return size;
}
