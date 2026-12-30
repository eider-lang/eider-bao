"""Gives a Mach-O executable another UUID: uuid.py program 32-hex-digits"""
import struct
import sys

path, wanted = sys.argv[1], bytes.fromhex(sys.argv[2])
with open(path, "r+b") as file:
    magic, _, _, _, count, _, _, _ = struct.unpack("<8I", file.read(32))
    if magic != 0xFEEDFACF:
        sys.exit(f"{path} is not a 64-bit Mach-O file")
    for _ in range(count):
        at = file.tell()
        kind, size = struct.unpack("<2I", file.read(8))
        if kind == 0x1B:  # LC_UUID
            file.write(wanted)
            break
        file.seek(at + size)
    else:
        sys.exit(f"{path} has no UUID")
