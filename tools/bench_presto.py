#!/usr/bin/env python3
"""Flash a PRESTO_BENCH UF2 to one Presto and collect its BENCH reports.

The board is chosen by USB serial number only, so other RP2350 boards on the
same host are never touched. The Presto may be running MicroPython, a bench
build or the RP2350 bootloader; the script reboots it into BOOTSEL itself.

    tools/bench_presto.py --ser YOUR_SERIAL --runs 2 build/presto-doom-dma-piezo-crop-bench.uf2
"""
import argparse
import glob
import os
import subprocess
import sys
import time

import serial


def picotool(tool, *args, check=False):
    return subprocess.run([tool, *args], capture_output=True, text=True, check=check)


def serial_port(ser):
    for path in glob.glob("/dev/serial/by-id/*"):
        if ser.lower() in os.path.basename(path).lower():
            return path
    return None


def in_bootsel(tool, ser):
    result = picotool(tool, "info", "--ser", ser)
    return result.returncode == 0 and "not in BOOTSEL" not in result.stdout + result.stderr


def micropython_bootloader(port):
    with serial.Serial(port, 115200, timeout=0.5, write_timeout=1) as s:
        s.write(b"\r\x03\x03")
        time.sleep(0.3)
        s.read(4096)
        s.write(b"import machine;machine.bootloader()\r")
        time.sleep(0.3)


def enter_bootsel(tool, ser):
    if in_bootsel(tool, ser):
        return
    # SDK firmware with USB stdio exposes picotool's reset interface.
    # picotool requires --ser before -f.
    picotool(tool, "reboot", "-u", "--ser", ser, "-f")
    for _ in range(40):
        time.sleep(0.25)
        if in_bootsel(tool, ser):
            return
    port = serial_port(ser)
    if port and "MicroPython" in os.path.basename(port):
        micropython_bootloader(port)
    for _ in range(40):
        time.sleep(0.25)
        if in_bootsel(tool, ser):
            return
    sys.exit(f"Could not put {ser} into BOOTSEL mode")


def collect(ser, runs, timeout, log):
    deadline = time.time() + timeout
    port = None
    while not port and time.time() < deadline:
        time.sleep(0.25)
        port = serial_port(ser)
    if not port:
        sys.exit("Bench firmware did not enumerate a USB serial port")
    reports = []
    buffered = b""
    while time.time() < deadline and len(reports) < runs:
        try:
            with serial.Serial(port, 115200, timeout=1) as s:
                while time.time() < deadline and len(reports) < runs:
                    buffered += s.read(4096)
                    while b"\n" in buffered:
                        line, buffered = buffered.split(b"\n", 1)
                        text = line.decode(errors="replace").rstrip()
                        stamp = time.strftime("%H:%M:%S")
                        print(f"[{stamp}] {text}", flush=True)
                        if log:
                            log.write(text + "\n")
                            log.flush()
                        if text.startswith("BENCH run="):
                            reports.append(text)
        except serial.SerialException:
            time.sleep(0.5)
    return reports


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("uf2")
    parser.add_argument("--ser", required=True, help="Presto USB serial number")
    parser.add_argument("--runs", type=int, default=2, help="demo runs to collect")
    parser.add_argument("--timeout", type=float, default=600)
    parser.add_argument("--picotool", default=os.path.join(
        os.path.dirname(__file__), "..", "build", "picotool-usb", "picotool"))
    parser.add_argument("--log", help="append report lines to this file")
    args = parser.parse_args()

    enter_bootsel(args.picotool, args.ser)
    result = picotool(args.picotool, "load", "-x", args.uf2, "--ser", args.ser)
    if result.returncode:
        sys.exit(result.stdout + result.stderr)
    print(f"Loaded {args.uf2}", flush=True)
    log = open(args.log, "a") if args.log else None
    if log:
        log.write(f"# {os.path.basename(args.uf2)} {time.strftime('%Y-%m-%d %H:%M:%S')}\n")
    reports = collect(args.ser, args.runs, args.timeout, log)
    if len(reports) < args.runs:
        sys.exit(f"Only {len(reports)} of {args.runs} demo runs reported before the timeout")


if __name__ == "__main__":
    main()
