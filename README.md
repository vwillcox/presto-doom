# Presto Doom

## Update: 59 FPS without tearing

This fork more than doubles the frame rate, from an average of **23.2 FPS to 59.3 FPS** in DEMO1 on a Presto. 99% of frames now take 21 ms or less, gameplay no longer tears, and the speaker kept up throughout testing.

| | Original | This fork |
| --- | --- | --- |
| Average FPS | 23.2 | **59.3** |
| 99% of frames within | 69 ms | **21 ms** |
| Frames slower than 30 FPS | 78% | **0%** |
| Speaker underruns | 135 | **0** |

- **Overclocked to 250 MHz**, with the core voltage set to match and the flash read at 125 MHz instead of 50 MHz.
- **Sound on the second core.** Music and sound effects took 43% of the main core. The second core now mixes them in its spare time.
- **Tear-free screen updates.** Each gameplay frame is copied to the screen just behind the panel’s scan line, so every refresh shows one whole frame.
- **Benchmark builds** report frame timing, sound underruns, torn frames and a flash check over USB, and take keys over serial for automated tests.

Details: [Performance](#performance) · [Clock speed](#clock-speed) · [Benchmarking](#benchmarking-on-the-presto)

If you enjoy this, you can support my work on [GitHub Sponsors](https://github.com/sponsors/vwillcox).

**Can it run DOOM? Hell yea, the Presto can!** Plug in the Qw/ST Pad, hear the shotgun through the built-in speaker, watch the rear LEDs go red when you get shot, turn on God Mode through the Options menu and play DOOM across the entire square screen.

[![DOOM running on a Pimoroni Presto with the Qw/ST Pad connected](images/presto-doom.jpg)](https://youtu.be/rSuziINoNgs)

[Watch Presto Doom gameplay on YouTube](https://youtu.be/rSuziINoNgs)

- Native C and C++ DOOM port for the Presto’s RP2350B.
- Builds on Graham Sanderson’s embedded port of Chocolate Doom. [rp2040-doom](https://github.com/kilograham/rp2040-doom)
- Uses the Presto’s square display, Qw/ST Pad, built-in speaker and rear ambient lighting.
- Firmware and game data fit together in flash. Once it’s installed, all you need is USB power and the pad.
- Frame rate averaged **23.2 FPS at 150 MHz** in my DEMO1 test on the Presto. I’d like to get that up to 30 FPS.
- Coded with Codex using GPT-6.2 Astra Medium.

## Quick Play

The shareware UF2 contains DOOM’s first episode, **Knee-Deep in the Dead**. Use the playable file named `presto-doom-doom1.uf2`. If you’re starting from a source checkout, the [build steps](#building) put it in `firmware/`.

1. Plug in the Qw/ST Pad and connect the Presto to your computer with a USB data cable.
2. Hold **BOOT**, tap **RESET**, then release **BOOT**. A drive named **RP2350** appears.
3. Copy `presto-doom-doom1.uf2` onto **RP2350**. The drive disappears as the board restarts.
4. Press **+**, choose **New Game** and press **A**. Or leave it running to watch the demo.

## Controls, sound and cheats

| Qw/ST Pad | What it does |
| --- | --- |
| D-pad | Move and turn, or navigate menus |
| A | Fire or select |
| B | Open a door, use a switch, or go back |
| X | Cycle to the next owned weapon |
| Y + left or right | Strafe |
| + | Open or close the menu |
| − | Pause or resume |

Music starts at **10%** and sound effects at **50%**. Under **Options → Sound Volume**, use left and right to adjust either slider. Press **A** on **Mute** to silence both. **Unmute** brings them back at your chosen levels.

Want IDDQD? Start a game, open **Options → Cheats**, highlight **God Mode** and press **A**. You’re back in the game with the cheat applied. For IDKFA, choose **Arsenal and Keys**.

## Building

On macOS or Linux, put Git, Make, Python 3, a native C/C++ compiler, CMake 3.31.6 and Arm GNU Toolchain 13.3.Rel1 for `arm-none-eabi` on your PATH. Supply the menu artwork as `build/font.wad`, or set `PRESTO_MENU_FONT_WAD` to the path of your copy. The build checks its `DBIGFONT` glyphs against the lettering used for Cheats. From the repository root, run these commands in one shell.

```sh
tools/fetch_sources.sh
tools/build_display.sh
export PRESTO_TIMING_DMA=1 PRESTO_PIEZO_GAIN=1
tools/build_demo.sh
```

This fetches the pinned sources, builds picotool and the display diagnostic, and creates **`firmware/presto-doom-doom1.uf2`** with the shareware episode. The build checks the embedded game data and verifies every UF2 flash page.

### Using your own DOOM.WAD

Want to play **The Shores of Hell**? Use the original PC **DOOM.WAD** from your copy of registered or Ultimate DOOM. The levels go into flash with the firmware, so copying the WAD to an SD card won’t install them.

After the shareware build, run these commands in the same shell. Replace `/absolute/path/to/DOOM.WAD` with the path to your file.

```sh
cmake -S tools/whd_gen -B build/converter -DCMAKE_BUILD_TYPE=Release
cmake --build build/converter --target whd_gen --parallel
(cd build/converter && ./whd_gen/whd_gen "/absolute/path/to/DOOM.WAD" doom.whd -no-super-tiny)
PRESTO_WHD="$PWD/build/converter/doom.whd" tools/build_demo.sh
```

Flash the private UF2 named in the build’s final output, then choose **New Game → The Shores of Hell** to try Episode 2. To switch back, flash the shareware UF2. Keep your retail WAD, converted WHD and any UF2 containing them private.

### Clock speed

The firmware sets the system clock before anything else runs. `PRESTO_SYS_CLK_MHZ` chooses it, 250 MHz by default:

```sh
PRESTO_SYS_CLK_MHZ=300 tools/build_demo.sh
```

The core voltage follows the clock: 1.15 V up to 200 MHz, 1.20 V up to 266 MHz, 1.25 V up to 300 MHz and 1.30 V above. The QSPI flash runs at the fastest whole division of the clock that stays within 133 MHz (`PRESTO_FLASH_MAX_MHZ`), 125 MHz at 250 MHz. Choosing a clock other than the default adds it to the UF2 name.

## Performance

Measured on a Pimoroni Presto powered over USB, with the display, speaker, Qw/ST Pad port and rear lighting running, using `PRESTO_BENCH=1` builds of the shareware episode with `PRESTO_TIMING_DMA=1 PRESTO_PIEZO_GAIN=1`. Each row is one 143-second pass of the attract-mode DEMO1:

| Build | Average FPS | 99th percentile frame | Slowest frame | Frames over 33 ms | Speaker underruns |
| --- | --- | --- | --- | --- | --- |
| Original, 150 MHz | 23.2 | 69 ms | 84 ms | 78% | 135 |
| Audio on core 1, 150 MHz | 37.5 | 41 ms | 46 ms | 8.1% | 0 |
| Original audio, 300 MHz | 58.1 | 22 ms | 30 ms | 0% | 0 |
| Audio on core 1, 250 MHz | 58.7 | 22 ms | 30 ms | 0% | 0 |
| **Tear-free panel updates, 250 MHz** | **59.3** | **21 ms** | **30 ms** | **0%** | **0** |

FPS counts frames sent to the panel, which refreshes at 60 Hz. The game itself still advances at DOOM’s 35 tics per second, so some frames repeat a tic. The final build reported no torn frames, and the whole flash image read back intact at 125 MHz after every pass. A save game written to flash, followed by a load, restored the player’s position.

What changed:

- **Clock and flash.** 250 MHz instead of 150 MHz, with the flash at 125 MHz. The boot ROM leaves the flash at 50 MHz, and textures, sprites and most code are read from it.
- **Audio on core 1.** OPL music, sound effects and the speaker filter took 43% of core 0. Core 1 now mixes whenever it would otherwise wait. Locks cover the sound channels and the music player, and core 1 parks in SRAM while a save game writes flash.
- **Tear-free panel updates.** The panel reads out the same framebuffer the game writes into. At about 58 FPS nearly every refresh caught a frame half-written, so the picture tore, most visibly at the bottom of the screen. Core 1 now copies each finished gameplay frame just behind the panel’s scan line, or all at once during vertical blank, so every refresh shows one whole frame. Core 0 hands the frame over and goes straight on to the next one. The DMA panel driver reports its scan position for this. Menus, intermission screens and wipes are still drawn directly.

## Tests and diagnostics

Run `make check check-pad` after fetching the sources. GitHub Actions runs the host tests with GCC and Clang and checks that the WAD converter builds.

### Benchmarking on the Presto

`PRESTO_BENCH=1` builds report timing over USB serial. Each attract-mode DEMO1 pass prints one `BENCH run=` line: average FPS, frame-time percentiles, frames over 33 ms, time per frame phase, mixer and core 1 load, speaker underruns, torn frames, and a check that the whole flash image reads back intact at the configured clock. Bench builds fetch the Pico SDK’s TinyUSB submodule, and USB lets picotool reboot the board, so no buttons are needed between runs.

`tools/bench_presto.py` flashes a bench UF2 and collects the reports. It needs Python’s `pyserial` and a picotool built with libusb. Give it the Presto’s USB serial number, which `picotool info` shows in BOOTSEL mode. Other boards on the same computer are left alone.

```sh
cmake -S build/picotool -B build/picotool-usb -DPICO_SDK_PATH="$PWD/build/pico-sdk"
cmake --build build/picotool-usb --parallel
PRESTO_BENCH=1 tools/build_demo.sh
tools/bench_presto.py --ser YOUR_SERIAL --runs 2 build/presto-doom-dma-piezo-crop-bench.uf2
```

Bench builds also take keys over the serial port: `w` `a` `s` `d` for the arrows, `f` fire, `e` use, `k` enter, `q` escape, `b` backspace, `y`, `n` and digits. Upper-case `W` `A` `S` `D` `F` hold for a second. `?` prints the player’s position and checks the flash again. Bench builds start with the speaker muted, though they still mix the audio, and `m` toggles it.

If you change the engine in `build/engine-presto`, run `tools/update_engine_patch.sh` to save it to `patches/presto-demo.patch`.

For display troubleshooting, the build produces `build/device/presto_display_check.uf2`. Flash it to check the colour bars, then flash the game again to play. On stock Presto MicroPython, the SD-card check exercises touch, buttons, LEDs and speaker tones and writes its results to the card. [SD-card diagnostic](sd/presto_check.py)

## License

- Presto Doom is an independent, open-source port of DOOM for the Pimoroni Presto.
- DOOM-derived firmware is distributed under GNU GPL version 2. Project contributions retain their existing GPL-2.0-or-later permissions, and upstream later-version grants continue to apply. [GNU GPL v2](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
- The shareware game data belongs to id Software and has separate terms. The firmware embeds a converted copy. Public binary releases are pending confirmation that the conversion can be redistributed. [Shareware terms and redistribution correspondence](LICENSE-DOOM1.txt)
- DOOM and its associated trademarks belong to their respective owners. This project is unaffiliated with id Software and Pimoroni and has no endorsement or support from either.
