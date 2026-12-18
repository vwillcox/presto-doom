#include "demo_video.h"
#include "demo_trace.h"
#include "bench.h"
#include "st7701.hpp"
#include "pico/time.h"
#if PRESTO_BENCH
#include <cstdio>
#endif

void presto_rear_init();
void presto_rear_update(const uint16_t *panel);

extern "C" bool presto_trace_begin(DemoFaultReport *report);
extern "C" void presto_trace_frame();

namespace {
using namespace pimoroni;
alignas(4) uint16_t panel[240 * 240];
ST7701 display(240, 240, ROTATE_0,
               {spi1, 28, 26, 27, PIN_UNUSED, PIN_UNUSED, 45}, panel);

// Keep fixed-width rows so a photograph preserves leading zeroes.
void draw_report(const DemoFaultReport &report)
{
    constexpr uint16_t glyphs[] = {
        0x7b6f, 0x2492, 0x73e7, 0x73cf, 0x5bc9, 0x79cf, 0x79ef, 0x7249,
        0x7bef, 0x7bcf, 0x7bed, 0x69ae, 0x7927, 0x6b6e, 0x79e7, 0x79e4
    };
    std::fill_n(panel, 240 * 240, 0);
    const uint32_t rows[] = {report.phase, report.pc, report.frames, report.cfsr, report.bfar,
                             report.r0, report.r1, report.lr, report.initial_bitmap};
    for (unsigned r = 0; r < sizeof(rows) / sizeof(rows[0]); ++r) {
        for (unsigned d = 0; d < 8; ++d) {
            unsigned glyph = glyphs[(rows[r] >> (28 - d * 4)) & 15];
            for (unsigned y = 0; y < 20; ++y)
                for (unsigned x = 0; x < 12; ++x)
                    if (glyph & (1u << (14 - (y / 4 * 3 + x / 4))))
                        panel[(12 + 25 * r + y) * 240 + 36 + 21 * d + x] = 0xffff;
        }
    }
}
}

// White blocks stay visible until the first composed frame.
extern "C" void presto_boot_stage(unsigned stage)
{
#if PRESTO_BENCH
    printf("BENCH stage %u\n", stage);
#endif
    for (unsigned y = 12; y < 20; ++y)
        for (unsigned x = 8 + stage * 12; x < 16 + stage * 12; ++x)
            panel[y * 240 + x] = 0xffff;
}

extern "C" void presto_panel_init()
{
    DemoFaultReport report;
    bool recovered = presto_trace_begin(&report);
    // An audible boot marker works even if panel initialization stalls.
    constexpr unsigned speaker = 43;
    gpio_init(speaker);
    gpio_set_dir(speaker, GPIO_OUT);
    for (unsigned cycle = 0; cycle < 100; ++cycle) {
        gpio_put(speaker, true);
        busy_wait_us_32(500);
        gpio_put(speaker, false);
        busy_wait_us_32(500);
    }
    gpio_set_dir(speaker, GPIO_IN);

    gpio_init(28);
    gpio_put(28, true);
    gpio_set_dir(28, GPIO_OUT);
    display.init();
    display.set_backlight(160);
    presto_rear_init();
    if (recovered) {
        draw_report(report);
#if PRESTO_BENCH
        // USB stays up here, so picotool can still reboot the board.
        for (;;) {
            printf("BENCH fault phase=%08lx pc=%08lx frames=%lu cfsr=%08lx bfar=%08lx r0=%08lx r1=%08lx lr=%08lx\n",
                   (unsigned long)report.phase, (unsigned long)report.pc, (unsigned long)report.frames,
                   (unsigned long)report.cfsr, (unsigned long)report.bfar, (unsigned long)report.r0,
                   (unsigned long)report.r1, (unsigned long)report.lr);
            sleep_ms(2000);
        }
#endif
        for (;;) tight_loop_contents();
    }
}

extern "C" void presto_panel_row(unsigned y, const uint16_t *source, bool has_status_bar)
{
    demo_scale_row(panel, y, source, has_status_bar);

}

extern "C" uint16_t *presto_panel_pixels()
{
    return panel;
}


extern "C" void presto_frame_done()
{
    presto_rear_update(panel);
    presto_trace_frame();
    presto_bench_frame();
}
