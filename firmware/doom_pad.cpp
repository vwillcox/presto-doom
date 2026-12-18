#include "pad_keys.hpp"
#include "pico/time.h"

extern "C" void presto_post_key(int key, int down);

namespace {
presto::Pad pad;
presto::PadKeys keys;
bool connected;
absolute_time_t next_poll;
}

extern "C" void presto_pad_init()
{
    pad.init_bus();
}

#if PRESTO_BENCH
// Bench builds also take keys from USB serial, so tests can drive the game:
// w/a/s/d arrows, f fire, e use, k enter, q escape, b backspace, y/n and
// digits as themselves. Upper-case W/A/S/D/F hold for a second. ? prints the
// player's position and checks the flash, m mutes or unmutes the speaker.
#include <cctype>
#include "pico/stdio.h"
#include "bench.h"

extern "C" int presto_sound_muted;

namespace {
int remote_held;
absolute_time_t remote_release;

int remote_key(int c)
{
    switch (std::tolower(c)) {
    case 'w': return KEY_UPARROW;
    case 's': return KEY_DOWNARROW;
    case 'a': return KEY_LEFTARROW;
    case 'd': return KEY_RIGHTARROW;
    case 'f': return KEY_RCTRL;
    case 'e': return ' ';
    case 'k': return KEY_ENTER;
    case 'q': return KEY_ESCAPE;
    case 'b': return KEY_BACKSPACE;
    case 'y': return 'y';
    case 'n': return 'n';
    default: return c >= '0' && c <= '9' ? c : 0;
    }
}

void poll_remote()
{
    if (remote_held) {
        if (!time_reached(remote_release)) return;
        presto_post_key(remote_held, false);
        remote_held = 0;
    }
    int c = getchar_timeout_us(0);
    if (c == '?') presto_bench_report();
    if (c == 'm') presto_sound_muted = !presto_sound_muted;
    int key = c < 0 ? 0 : remote_key(c);
    if (!key) return;
    presto_post_key(key, true);
    remote_held = key;
    remote_release = make_timeout_time_ms(std::isupper(c) ? 1000 : 120);
}
}
#endif

extern "C" void presto_pad_poll(int menu, int prompt)
{
#if PRESTO_BENCH
    poll_remote();
#endif
    if (!time_reached(next_poll)) return;
    if (!connected) connected = pad.connect();
    uint16_t buttons = 0;
    if (connected) connected = pad.poll(buttons);
    auto mode = prompt ? presto::PadMode::Prompt :
                menu ? presto::PadMode::Menu : presto::PadMode::Game;
    keys.update(buttons, mode, presto_post_key);
    next_poll = make_timeout_time_ms(connected ? 4 : 500);
}
