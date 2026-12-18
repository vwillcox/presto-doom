#!/usr/bin/env python3
"""Store .whd game files on a Presto's SD card over USB.

Needs a PRESTO_SD=1 PRESTO_BENCH=1 build running on the Presto. The board
reboots, and its loader takes the files before it scans the card:

    tools/sd_upload.py --ser YOUR_SERIAL build/sd-card/doom1.whd
    tools/sd_upload.py --ser YOUR_SERIAL --delete doom1.whd
"""
import argparse
import glob
import os
import struct
import sys
import time

import serial

from bench_presto import enter_bootsel, picotool

PICOTOOL = os.path.join(os.path.dirname(__file__), "..", "build", "picotool-usb", "picotool")


def fnv_words(data):
    """The loader's check: FNV-1a over 32-bit words, then trailing bytes."""
    value = 2166136261
    whole = len(data) // 4 * 4
    for (word,) in struct.iter_unpack("<I", data[:whole]):
        value = ((value ^ word) * 16777619) & 0xFFFFFFFF
    for byte in data[whole:]:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def find_port(ser, timeout):
    deadline = time.time() + timeout
    while time.time() < deadline:
        for path in glob.glob("/dev/serial/by-id/*"):
            if ser.lower() in path.lower() and "MicroPython" not in path:
                return path
        time.sleep(0.2)
    sys.exit(f"No bench firmware serial port for {ser}")


def wait_for(port, prefixes, timeout):
    deadline = time.time() + timeout
    buffer = b""
    while time.time() < deadline:
        buffer += port.read(4096)
        while b"\n" in buffer:
            line, buffer = buffer.split(b"\n", 1)
            text = line.decode(errors="replace").strip()
            if text.startswith("BENCH"):
                print(text)
            for prefix in prefixes:
                if text.startswith(prefix):
                    return text
    sys.exit(f"Timed out waiting for {prefixes[0]!r}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("files", nargs="*", help=".whd files to store in the card's root")
    parser.add_argument("--ser", required=True, help="Presto USB serial number")
    parser.add_argument("--delete", action="append", default=[], help="remove this .whd from the card")
    args = parser.parse_args()

    # Restart the application, which waits briefly for upload commands. Go
    # through BOOTSEL: the game feeds its fault-trace watchdog every frame,
    # which cancels picotool's watchdog reboot straight into the application.
    enter_bootsel(PICOTOOL, args.ser)
    picotool(PICOTOOL, "reboot", "--ser", args.ser, check=True)
    with serial.Serial(find_port(args.ser, 20), 115200, timeout=0.2, write_timeout=60) as port:
        wait_for(port, ["BENCH sd ready"], 20)
        ok = True
        for name in args.delete:
            port.write(f"DEL {name}\n".encode())
            ok &= wait_for(port, ["BENCH sd deleted", "BENCH sd delete failed"], 10).startswith("BENCH sd deleted")
        for path in args.files:
            data = open(path, "rb").read()
            name = os.path.basename(path)
            port.write(f"PUT {name} {len(data)} {fnv_words(data):08x}\n".encode())
            start = time.time()
            port.write(data)
            result = wait_for(port, ["BENCH sd stored", "BENCH sd put failed"], 60 + len(data) / 100000)
            print(f"{name}: {len(data) / (time.time() - start) / 1e6:.2f} MB/s")
            ok &= result.startswith("BENCH sd stored") and result.endswith("ok")
        port.write(b"GO\n")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
