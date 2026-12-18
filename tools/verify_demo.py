"""Check embedded game data and the RP2350 UF2 flash payload."""
from pathlib import Path
import struct
import sys


def check_data(data, magic):
    if len(data) < 36 or data[:4] != magic:
        raise ValueError(f"Expected {magic.decode()} game data")
    lumps, directory, size = struct.unpack_from("<III", data, 4)
    if size != len(data) or directory != 36 or not 0 < lumps < (size - directory) // 4:
        raise ValueError("Invalid game-data size or lump directory")


def verify(binary, uf2, data):
    if data and binary.count(data) != 1:
        raise ValueError("Linked binary must contain one complete copy of the game data")
    pages = (len(binary) + 255) // 256
    if len(uf2) != 512 * (pages + 1):
        raise ValueError("Unexpected UF2 block count")
    for index in range(pages + 1):
        start = index * 512
        block = uf2[start:start + 512]
        magic, magic2, flags, address, size, seq, count, family = struct.unpack_from("<8I", block)
        if (magic, magic2, size, block[-4:]) != (0x0A324655, 0x9E5D5157, 256, b"0\x6f\xb1\x0a"):
            raise ValueError(f"Invalid UF2 header or trailer in block {index}")
        if index == 0:
            if (family, flags, address) != (0xe48bff57, 0xa000, 0x10ffff00):
                raise ValueError("Unexpected RP2350 errata block")
            continue
        offset = (index - 1) * 256
        expected = binary[offset:offset + 256]
        if (family, flags, address, seq, count) != (
            0xe48bff59, 0x2000, 0x10000000 + offset, index - 1, pages
        ) or block[32:32 + len(expected)] != expected:
            raise ValueError(f"UF2 flash payload differs at block {index}")
    print(f"Verified {pages} flash pages and {len(data)} embedded game-data bytes")


if __name__ == "__main__":
    if sys.argv[1] == "--check-whd":
        check_data(Path(sys.argv[2]).read_bytes(), b"IWHD")
    else:
        binary, uf2, data = (Path(name).read_bytes() for name in sys.argv[1:])
        # SD builds may have no built-in game.
        if data:
            check_data(data, b"IWHD" if data.startswith(b"IWHD") else b"IWHX")
        verify(binary, uf2, data)
