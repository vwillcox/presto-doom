// Retain a small failure record across the RP2350 watchdog reset.
#include "demo_trace.h"
#include "bench.h"
#include "hardware/structs/m33.h"
#include "hardware/watchdog.h"
#include "hardware/structs/watchdog.h"
#include "pico/platform.h"

namespace {
constexpr uint32_t trace_magic = 0x50524432;
// This SRAM section survives watchdog reset and is excluded from BSS clearing.
volatile DemoFaultReport retained __attribute__((section(".uninitialized_data.demo_trace")));

}

extern "C" void presto_map_loaded(const uint32_t *bitmap)
{
    retained.initial_bitmap = reinterpret_cast<uintptr_t>(bitmap);
}

// A strong exception vector replaces the SDK's default breakpoint loop.
// Preserve the hardware stack pointer before the compiler creates a frame.
extern "C" __attribute__((naked)) void isr_hardfault()
{
    asm volatile("tst lr, #4\n"
                 "ite eq\n"
                 "mrseq r0, msp\n"
                 "mrsne r0, psp\n"
                 "b presto_fault_record\n");
}

extern "C" __attribute__((noreturn)) void presto_fault_record(const uint32_t *frame)
{
    retained.cfsr = m33_hw->cfsr;
    retained.bfar = m33_hw->bfar;
    uintptr_t sp = reinterpret_cast<uintptr_t>(frame);
    if (!(sp & 3) && sp >= 0x20000000 && sp <= 0x20082000 - 32) {
        retained.r0 = frame[0];
        retained.r1 = frame[1];
        retained.lr = frame[5];
        watchdog_hw->scratch[2] = frame[6];
    }
    hw_set_bits(&watchdog_hw->scratch[1], 0x80000000u | (get_core_num() << 24));
    for (;;) tight_loop_contents();
}

extern "C" bool presto_trace_begin(DemoFaultReport *report)
{
    if (watchdog_enable_caused_reboot() && watchdog_hw->scratch[0] == trace_magic) {
        *report = {watchdog_hw->scratch[1], watchdog_hw->scratch[2], watchdog_hw->scratch[3],
                   retained.cfsr, retained.bfar, retained.r0, retained.r1, retained.lr,
                   retained.initial_bitmap};
        watchdog_hw->scratch[0] = 0;
        return true;
    }
    retained.cfsr = retained.bfar = retained.r0 = retained.r1 = retained.lr = 0;
    retained.initial_bitmap = 0;
    watchdog_hw->scratch[0] = trace_magic;
    for (unsigned i = 1; i <= 3; ++i) watchdog_hw->scratch[i] = 0;
    watchdog_enable(4000, true);
    return false;
}


extern "C" void presto_trace_phase(unsigned phase)
{
    // Keep the core and fault bits if the other core has already faulted.
    hw_write_masked(&watchdog_hw->scratch[1], phase, 0x00ffffffu);
    presto_bench_phase(phase);
}

extern "C" void presto_trace_frame()
{
    ++watchdog_hw->scratch[3];
    if (!(watchdog_hw->scratch[1] & 0x80000000u)) watchdog_update();
}
