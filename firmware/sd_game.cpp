// PRESTO_SD builds: load a converted game (.whd) from the SD card into PSRAM
// at boot, so registered and Ultimate DOOM or DOOM II can be played without
// building them into the firmware. tools/convert_wad.sh makes the files.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "ff.h"
#include "hardware/structs/qmi.h"
#include "hardware/watchdog.h"
#include "hardware/xip_cache.h"
#include "libraries/bitmap_fonts/font8_data.hpp"
#include "pico/stdlib.h"
#include "psram.h"
#include "qwst_pad.hpp"

extern "C" uint16_t *presto_panel_pixels();
extern "C" const uint8_t *whd_map_base;
extern "C" const uint8_t presto_whx[], presto_whx_end[];
extern "C" uint8_t frame_buffer[]; // Unused until DOOM starts: our read buffer.

namespace {
constexpr unsigned screen_size = 240;
constexpr uint32_t chunk_size = 32 * 1024;
constexpr unsigned max_games = 8;

constexpr uint16_t rgb(unsigned r, unsigned g, unsigned b)
{
    return __builtin_bswap16(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}
constexpr uint16_t white = rgb(255, 255, 255), grey = rgb(150, 150, 150);
constexpr uint16_t red = rgb(220, 40, 30), dark = rgb(50, 50, 50);

struct Game {
    char path[80];  // empty: the game built into the firmware
    char label[40];
    uint32_t size;
};
Game games[max_games];
unsigned game_count;
char wad_seen[40];
FATFS fs;

void log(const char *format, const char *text = "", unsigned long a = 0, unsigned long b = 0)
{
#if PRESTO_BENCH
    printf("BENCH sd ");
    printf(format, text, a, b);
    printf("\n");
#else
    (void)format; (void)text; (void)a; (void)b;
#endif
}

void fill(int x, int y, int w, int h, uint16_t color)
{
    uint16_t *panel = presto_panel_pixels();
    for (int row = std::max(y, 0); row < std::min(y + h, (int)screen_size); ++row)
        for (int col = std::max(x, 0); col < std::min(x + w, (int)screen_size); ++col)
            panel[row * screen_size + col] = color;
}

unsigned glyph(char c)
{
    unsigned index = static_cast<unsigned char>(c) - 32u;
    return index < bitmap::base_chars ? index : '?' - 32u;
}

int measure(const char *text, int scale)
{
    int width = 0;
    for (; *text; ++text) width += (font8.widths[glyph(*text)] + 1) * scale;
    return width ? width - scale : 0;
}

void text(int x, int y, const char *text, uint16_t color, int scale = 1)
{
    for (; *text; ++text) {
        unsigned g = glyph(*text);
        const uint8_t *columns = font8.data + g * font8.max_width;
        for (unsigned cx = 0; cx < font8.widths[g]; ++cx)
            for (unsigned cy = 0; cy < font8.height; ++cy)
                if (columns[cx] & (1u << cy)) fill(x + cx * scale, y + cy * scale, scale, scale, color);
        x += (font8.widths[g] + 1) * scale;
    }
}

void centred(int y, const char *line, uint16_t color, int scale = 1)
{
    text((screen_size - measure(line, scale)) / 2, y, line, color, scale);
}

void title()
{
    fill(0, 0, screen_size, screen_size, 0);
    centred(24, "PRESTO DOOM", red, 3);
}

void progress(uint32_t done, uint32_t total)
{
    fill(20, 140, 200, 10, dark);
    fill(20, 140, (int)(200ull * done / total), 10, white);
}

[[noreturn]] void halt(const char *line1, const char *line2)
{
    title();
    centred(100, line1, white);
    centred(116, line2, grey);
    for (;;) {
        log("halt: %s", line1);
        sleep_ms(2000); // Bench builds stay on USB, so picotool can reboot.
    }
}

bool has_extension(const char *name, const char *extension)
{
    size_t length = strlen(name), wanted = strlen(extension);
    if (length < wanted) return false;
    for (size_t i = 0; i < wanted; ++i)
        if (std::tolower(static_cast<unsigned char>(name[length - wanted + i])) != extension[i]) return false;
    return true;
}

void scan(const char *folder)
{
    DIR dir;
    FILINFO info;
    if (f_opendir(&dir, folder) != FR_OK) return;
    while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        // Skip folders, hidden files and macOS "._" metadata files.
        if (info.fattrib & (AM_DIR | AM_HID | AM_SYS) || !strncmp(info.fname, "._", 2)) continue;
        if (has_extension(info.fname, ".wad")) snprintf(wad_seen, sizeof(wad_seen), "%s", info.fname);
        if (!has_extension(info.fname, ".whd") || game_count == max_games) continue;
        Game &game = games[game_count++];
        snprintf(game.path, sizeof(game.path), "%s/%s", strcmp(folder, "/") ? folder : "", info.fname);
        snprintf(game.label, sizeof(game.label), "%s", info.fname);
        game.size = (uint32_t)info.fsize;
        log("found %s (%lu bytes)", game.path, game.size);
    }
    f_closedir(&dir);
}

void draw_choices(unsigned selected)
{
    title();
    centred(70, "Choose a game", white);
    for (unsigned i = 0; i < game_count; ++i) {
        int y = 92 + 14 * (int)i;
        if (i == selected) text(40, y, ">", red);
        text(52, y, games[i].label, i == selected ? white : grey);
    }
    centred(212, "Up and Down, then A to start", grey);
}

unsigned choose()
{
    if (game_count == 1) return 0;
    presto::Pad pad;
    pad.init_bus();
    bool connected = false;
    absolute_time_t next_connect = get_absolute_time();
    uint16_t previous = 0xffff; // Ignore buttons already held at power-on.
    unsigned selected = 0;
    draw_choices(selected);
    for (;;) {
        if (!connected && time_reached(next_connect)) {
            connected = pad.connect();
            next_connect = make_timeout_time_ms(500);
        }
        uint16_t buttons = 0;
        if (connected) connected = pad.poll(buttons);
        uint16_t pressed = buttons & ~previous;
        previous = buttons;
#if PRESTO_BENCH
        // Remote keys as in the game: w and s move, k chooses.
        int key = getchar_timeout_us(0);
        if (key == 'w') pressed |= presto::Up;
        if (key == 's') pressed |= presto::Down;
        if (key == 'k') pressed |= presto::A;
#endif
        unsigned moved = selected;
        if (pressed & presto::Up) moved = (selected + game_count - 1) % game_count;
        if (pressed & presto::Down) moved = (selected + 1) % game_count;
        if (pressed & (presto::A | presto::Plus)) return selected;
        if (moved != selected) draw_choices(selected = moved);
        sleep_ms(10);
    }
}

// FNV-1a over 32-bit words, then any trailing bytes.
uint32_t hash_words(uint32_t hash, const volatile uint32_t *words, size_t count)
{
    for (size_t i = 0; i < count; ++i) hash = (hash ^ words[i]) * 16777619u;
    return hash;
}

uint32_t hash_tail(uint32_t hash, const volatile uint8_t *bytes, size_t count)
{
    for (size_t i = 0; i < count; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

bool valid_header(const uint8_t *data, uint32_t file_size)
{
    uint32_t lumps, directory, size;
    memcpy(&lumps, data + 4, 4);
    memcpy(&directory, data + 8, 4);
    memcpy(&size, data + 12, 4);
    return !memcmp(data, "IWHD", 4) && size == file_size && directory == 36 && lumps &&
           lumps < (size - directory) / 4;
}

void load(const Game &game, size_t psram_size)
{
    FIL file;
    if (f_open(&file, game.path, FA_READ) != FR_OK) halt("Could not open", game.label);
    uint32_t size = (uint32_t)f_size(&file);
    if (size > psram_size) halt("Too big for PSRAM", game.label);
    if (size < 36) halt("Not a converted game", game.label);

    title();
    centred(100, "Loading", white);
    centred(116, game.label, grey);
    uint32_t start = time_us_32();
    uint8_t *buffer = frame_buffer;
    uint8_t *psram = reinterpret_cast<uint8_t *>(PRESTO_PSRAM_UNCACHED_BASE);
    uint32_t hash = 2166136261u;
    for (uint32_t offset = 0; offset < size;) {
        UINT wanted = std::min(chunk_size, size - offset), got = 0;
        if (f_read(&file, buffer, wanted, &got) != FR_OK || got != wanted) halt("SD card read failed", game.label);
        if (!offset && !valid_header(buffer, size)) halt("Not a converted game", game.label);
        hash = hash_words(hash, reinterpret_cast<const uint32_t *>(buffer), got / 4);
        hash = hash_tail(hash, buffer + got / 4 * 4, got % 4);
        memcpy(psram + offset, buffer, got);
        offset += got;
        progress(offset, size);
    }
    f_close(&file);
    uint32_t loaded = time_us_32();

    // Read it all back over the QSPI bus before trusting it.
    uint32_t check = hash_words(2166136261u, reinterpret_cast<const volatile uint32_t *>(psram), size / 4);
    check = hash_tail(check, psram + size / 4 * 4, size % 4);
    log("loaded %s in %lu ms, checked in %lu ms", game.path, (loaded - start) / 1000, (time_us_32() - loaded) / 1000);
    if (check != hash) halt("PSRAM check failed", game.label);

    // Reads go through the cache from here on; drop anything stale.
    xip_cache_invalidate_all();
    whd_map_base = reinterpret_cast<const uint8_t *>(PRESTO_PSRAM_BASE);
}

#if PRESTO_BENCH
// Bench builds only. tools/sd_upload.py stores game files on the card over
// USB serial, so tests need no card reader, and the PSRAM gets a full
// write and read-back check at the configured clock.
bool read_line(char *line, size_t size, uint32_t timeout_ms)
{
    absolute_time_t until = make_timeout_time_ms(timeout_ms);
    size_t length = 0;
    while (!time_reached(until)) {
        int c = getchar_timeout_us(1000);
        if (c < 0 || c == '\r') continue;
        if (c == '\n') {
            line[length] = 0;
            return true;
        }
        if (length + 1 < size) line[length++] = (char)c;
    }
    return false;
}

// Only plain .whd names in the card's root.
bool valid_name(const char *name)
{
    size_t length = strlen(name);
    if (!length || length > 32 || !has_extension(name, ".whd")) return false;
    for (const char *c = name; *c; ++c)
        if (!std::isalnum(static_cast<unsigned char>(*c)) && !strchr("._-", *c)) return false;
    return true;
}

uint32_t hash_chunk(uint32_t hash, const uint8_t *data, uint32_t size)
{
    hash = hash_words(hash, reinterpret_cast<const uint32_t *>(data), size / 4);
    return hash_tail(hash, data + size / 4 * 4, size % 4);
}

void store(const char *name, uint32_t size, uint32_t expected)
{
    char path[40];
    snprintf(path, sizeof(path), "/%s", name);
    FIL file;
    if (f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) return log("put failed: cannot create %s", name);
    title();
    centred(100, "Receiving over USB", white);
    centred(116, name, grey);
    uint32_t hash = 2166136261u, received = 0;
    bool ok = true;
    while (ok && received < size) {
        uint32_t wanted = std::min(chunk_size, size - received), got = 0;
        absolute_time_t until = make_timeout_time_ms(5000);
        while (got < wanted && !time_reached(until)) {
            int n = stdio_get_until(reinterpret_cast<char *>(frame_buffer) + got, wanted - got, make_timeout_time_ms(100));
            if (n > 0) {
                got += n;
                until = make_timeout_time_ms(5000);
            }
        }
        UINT written = 0;
        ok = got == wanted && f_write(&file, frame_buffer, got, &written) == FR_OK && written == got;
        hash = hash_chunk(hash, frame_buffer, got);
        received += got;
        progress(received, size);
    }
    ok = f_close(&file) == FR_OK && ok && hash == expected;
    if (!ok) {
        f_unlink(path);
        return log("put failed: %s (%lu of %lu bytes)", name, received, size);
    }
    // Read it back from the card.
    uint32_t check = 2166136261u;
    if (f_open(&file, path, FA_READ) == FR_OK) {
        for (uint32_t offset = 0; offset < size;) {
            UINT wanted = std::min(chunk_size, size - offset), got = 0;
            if (f_read(&file, frame_buffer, wanted, &got) != FR_OK || !got) break;
            check = hash_chunk(check, frame_buffer, got);
            offset += got;
        }
        f_close(&file);
    }
    log(check == expected ? "stored %s (%lu bytes), card read back ok" : "put failed: %s card read back differs (%lu)",
        name, size);
}

void serve_uploads()
{
    printf("BENCH sd ready\n");
    char line[96];
    while (read_line(line, sizeof(line), 1500)) {
        char name[40];
        unsigned long size, hash;
        if (sscanf(line, "PUT %39s %lu %lx", name, &size, &hash) == 3 && valid_name(name)) {
            store(name, size, hash);
        } else if (sscanf(line, "DEL %39s", name) == 1 && valid_name(name)) {
            char path[40];
            snprintf(path, sizeof(path), "/%s", name);
            log(f_unlink(path) == FR_OK ? "deleted %s" : "delete failed: %s", name);
        } else if (!strcmp(line, "GO")) {
            break;
        } else {
            log("unknown command: %s", line);
        }
    }
}

void test_psram()
{
    size_t size = presto_psram_init();
    if (!size) return log("psram test: no PSRAM");
    volatile uint32_t *words = reinterpret_cast<volatile uint32_t *>(PRESTO_PSRAM_UNCACHED_BASE);
    size_t count = size / 4;
    uint32_t start = time_us_32(), x = 0x12345678;
    for (size_t i = 0; i < count; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        words[i] = x ^ i;
    }
    uint32_t written = time_us_32();
    unsigned long bad = 0;
    x = 0x12345678;
    for (size_t i = 0; i < count; ++i) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        bad += words[i] != (x ^ i);
    }
    uint32_t read = time_us_32();
    printf("BENCH psram size=%u bad_words=%lu write=%lums read=%lums timing=%08lx\n", (unsigned)size, bad,
           (unsigned long)(written - start) / 1000, (unsigned long)(read - written) / 1000,
           (unsigned long)qmi_hw->m[1].timing);
}
#endif
}

extern "C" void presto_load_game()
{
    // The fault trace's 4 s watchdog is fed once per frame, and the picker
    // and loading take longer than that. Pause it until DOOM starts.
    bool watchdog_armed = watchdog_hw->ctrl & WATCHDOG_CTRL_ENABLE_BITS;
    watchdog_disable();
    bool built_in = presto_whx_end - presto_whx >= 36 && !memcmp(presto_whx, "IWHD", 4);
    title();
    centred(100, "Reading SD card", white);
    FRESULT mounted = f_mount(&fs, "", 1);
    log("mount %s (%lu)", mounted == FR_OK ? "ok" : "failed", mounted);
#if PRESTO_BENCH
    test_psram();
    if (mounted == FR_OK) serve_uploads();
#endif
    if (mounted == FR_OK) {
        scan("/");
        scan("/doom");
        // At most a handful: insertion sort by name.
        for (unsigned i = 1; i < game_count; ++i)
            for (unsigned j = i; j && strcmp(games[j - 1].label, games[j].label) > 0; --j)
                std::swap(games[j - 1], games[j]);
    }
    if (built_in && game_count < max_games) {
        Game &game = games[game_count++];
        game.path[0] = 0;
        snprintf(game.label, sizeof(game.label), "Built-in game");
    }
    if (!game_count) {
        if (mounted != FR_OK) halt("No SD card found", "Insert a card with a .whd game file");
        if (wad_seen[0]) halt("Convert WAD files first", "with tools/convert_wad.sh");
        halt("No game on the SD card", "Copy a .whd file to the card");
    }
    const Game &game = games[choose()];
    if (game.path[0]) {
        size_t psram_size = presto_psram_init();
        log("psram %s%lu bytes", "", psram_size);
        if (!psram_size) halt("No PSRAM found", "");
        load(game, psram_size);
    }
    if (mounted == FR_OK) f_unmount("");
    fill(0, 0, screen_size, screen_size, 0);
    if (watchdog_armed) watchdog_enable(4000, true);
}
