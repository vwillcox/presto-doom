// Frame timing for PRESTO_BENCH builds, reported over USB serial.
// One BENCH line is printed per attract-mode demo run. Only level frames
// count: menus, wipes and intermission screens are excluded.
#include <stdio.h>
#include <string.h>

#include "pico/time.h"
#include "hardware/clocks.h"
#include "hardware/structs/qmi.h"
#include "hardware/vreg.h"

#include "doomstat.h"
#include "f_wipe.h"
#include "replay_stats.h"
#include "bench.h"

enum { PHASE_COUNT = 7, PHASES_SEEN = 0x7e };

static uint32_t phase_at[PHASE_COUNT];
static unsigned phases_seen;
static uint32_t last_done;
static bool have_last, run_active;
static unsigned run_number;
static ReplayStats stats;
static uint64_t phase_sum[PHASE_COUNT + 1];
static uint32_t phase_frames, over_30;

// Monotonic totals, each written by a single context.
static volatile uint32_t audio_total;    // mixer core
static volatile uint32_t core1_total;    // core 1
static volatile uint32_t underrun_total; // DMA IRQ
static volatile uint32_t torn_total;     // core 1, frames shown split
static uint32_t audio_start, core1_start, underrun_start, torn_start;

// Flash integrity: hash the whole image through the uncached XIP alias, so
// every word crosses the QSPI bus at the configured clock. The reference is
// taken at boot, before the flash is sped up.
extern char __flash_binary_end;
static uint32_t flash_reference;
static unsigned flash_checks, flash_failures;

static uint32_t flash_hash(void)
{
    const volatile uint32_t *word = (const volatile uint32_t *)XIP_NOCACHE_NOALLOC_BASE;
    uint32_t count = ((uintptr_t)&__flash_binary_end - XIP_BASE) / 4;
    uint32_t hash = 0x811c9dc5u;
    for (uint32_t i = 0; i < count; ++i) {
        hash ^= word[i];
        hash = ((hash << 5) | (hash >> 27)) * 0x9e3779b1u;
    }
    return hash;
}

void presto_bench_flash_reference(void) { flash_reference = flash_hash(); }

static const char *flash_check(void);

// On request from the remote keys: where the player is, and whether the
// firmware in flash is still intact (for example after a save game).
void presto_bench_report(void)
{
    const player_t *player = &players[consoleplayer];
    if (gamestate == GS_LEVEL && player->mo) {
        printf("BENCH status map=E%dM%d x=%ld y=%ld health=%d flash=%s\n", gameepisode, gamemap,
               (long)(player->mo->xy.x >> FRACBITS), (long)(player->mo->xy.y >> FRACBITS), player->health,
               flash_check());
    } else {
        printf("BENCH status gamestate=%d flash=%s\n", (int)gamestate, flash_check());
    }
}

static const char *flash_check(void)
{
    ++flash_checks;
    if (flash_hash() == flash_reference) return "ok";
    ++flash_failures;
    return "MISMATCH";
}

void presto_bench_phase(unsigned phase)
{
    if (phase >= PHASE_COUNT) return;
    phase_at[phase] = time_us_32();
    phases_seen |= 1u << phase;
}

void presto_bench_audio(uint32_t us) { audio_total += us; }
void presto_bench_core1(uint32_t us) { core1_total += us; }
void presto_bench_underrun(void) { ++underrun_total; }
void presto_bench_torn(void) { ++torn_total; }

static void print_banner(void)
{
    unsigned timing = qmi_hw->m[0].timing;
    printf("BENCH boot flash=%s clk_sys=%luMHz flash_div=%u rxdelay=%u vreg=%u\n", flash_check(),
           (unsigned long)(clock_get_hz(clk_sys) / 1000000),
           (timing & QMI_M0_TIMING_CLKDIV_BITS) >> QMI_M0_TIMING_CLKDIV_LSB,
           (timing & QMI_M0_TIMING_RXDELAY_BITS) >> QMI_M0_TIMING_RXDELAY_LSB,
           (unsigned)vreg_get_voltage());
}

static unsigned avg(uint64_t sum) { return phase_frames ? (unsigned)(sum / phase_frames) : 0; }

static void report(void)
{
    if (stats.frames < 2) return;
    uint32_t span = stats.last_us - stats.first_us;
    uint32_t intervals = stats.frames - 1;
    unsigned fps100 = (unsigned)((uint64_t)intervals * 100000000u / span);
    unsigned frames_out = intervals ? intervals : 1;
    printf("BENCH run=%u frames=%lu secs=%lu.%02lu fps=%u.%02u p50=%ums p90=%ums p99=%ums max=%luus "
           "over33ms=%lu(%lu.%lu%%) late35=%lu | avg_us pace=%u tics=%u snd=%u render=%u wait1=%u hud=%u present=%u "
           "| audio=%lu core1=%lu underruns=%lu torn=%lu | flash=%s (%u/%u bad)\n",
           run_number, (unsigned long)stats.frames,
           (unsigned long)(span / 1000000), (unsigned long)(span / 10000 % 100),
           fps100 / 100, fps100 % 100,
           replay_percentile(&stats, 50), replay_percentile(&stats, 90), replay_percentile(&stats, 99),
           (unsigned long)stats.worst_us, (unsigned long)over_30,
           (unsigned long)(over_30 * 100 / frames_out), (unsigned long)(over_30 * 1000 / frames_out % 10),
           (unsigned long)stats.late,
           avg(phase_sum[1]), avg(phase_sum[2]), avg(phase_sum[3]), avg(phase_sum[4]),
           avg(phase_sum[5]), avg(phase_sum[6]), avg(phase_sum[7]),
           (unsigned long)((audio_total - audio_start) / frames_out),
           (unsigned long)((core1_total - core1_start) / frames_out),
           (unsigned long)(underrun_total - underrun_start), (unsigned long)(torn_total - torn_start),
           flash_check(), flash_failures, flash_checks);
}

void presto_bench_frame(void)
{
    static bool banner;
    static uint32_t beat_start, beat_frames;
    uint32_t now = time_us_32();
    if (!banner) {
        banner = true;
        print_banner();
        beat_start = now;
    }
    // Liveness outside demo runs too, e.g. after a save game.
    ++beat_frames;
    if (now - beat_start >= 5000000) {
        printf("BENCH live gamestate=%d demo=%d map=E%dM%d fps=%lu\n", (int)gamestate, (int)demoplayback,
               gameepisode, gamemap, (unsigned long)((uint64_t)beat_frames * 1000000 / (now - beat_start)));
        beat_start = now;
        beat_frames = 0;
    }
    bool measured = demoplayback && gamestate == GS_LEVEL && wipestate == WIPESTATE_NONE
        && !menuactive && !paused;
    if (measured && !run_active) {
        run_active = true;
        ++run_number;
        memset(&stats, 0, sizeof(stats));
        memset(phase_sum, 0, sizeof(phase_sum));
        phase_frames = over_30 = 0;
        audio_start = audio_total;
        core1_start = core1_total;
        underrun_start = underrun_total;
        torn_start = torn_total;
        replay_frame(&stats, now);
    } else if (measured) {
        if (now - stats.last_us > 1000000 / 30) ++over_30;
        if (have_last && (phases_seen & PHASES_SEEN) == PHASES_SEEN) {
            // pace, tics, sound, render, wait for core 1, HUD, present
            phase_sum[1] += phase_at[1] - last_done;
            for (unsigned p = 2; p < PHASE_COUNT; ++p) phase_sum[p] += phase_at[p] - phase_at[p - 1];
            phase_sum[7] += now - phase_at[6];
            ++phase_frames;
        }
        replay_frame(&stats, now);
    } else if (run_active) {
        run_active = false;
        report();
    }
    phases_seen = 0;
    last_done = now;
    have_last = true;
}
