#!/usr/bin/env python3
"""Convert a raw binary image into a UF2 file for the STKEY UF2 bootloader.

    python bin2uf2.py --base 0x08008000 app.bin app.uf2

Each 512-byte UF2 block carries 256 bytes of the image, with the family ID
flag set to STM32G4 (0x4C71240A), which the bootloader requires.
See https://github.com/microsoft/uf2 for the format.
"""

import argparse
import struct
import sys

UF2_MAGIC_START0 = 0x0A324655  # "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID = 0x00002000

FAMILY_STM32G4 = 0x4C71240A
PAYLOAD_SIZE = 256
DATA_AREA_SIZE = 476


def convert(image: bytes, base: int, family: int) -> bytes:
    if base % PAYLOAD_SIZE:
        raise ValueError(f"base address 0x{base:08X} is not {PAYLOAD_SIZE}-byte aligned")

    # Pad the last block with 0xFF (erased Flash).
    if len(image) % PAYLOAD_SIZE:
        image += b"\xff" * (PAYLOAD_SIZE - len(image) % PAYLOAD_SIZE)

    num_blocks = len(image) // PAYLOAD_SIZE
    out = bytearray()
    for block_no in range(num_blocks):
        payload = image[block_no * PAYLOAD_SIZE:(block_no + 1) * PAYLOAD_SIZE]
        header = struct.pack(
            "<8I",
            UF2_MAGIC_START0,
            UF2_MAGIC_START1,
            UF2_FLAG_FAMILY_ID,
            base + block_no * PAYLOAD_SIZE,
            PAYLOAD_SIZE,
            block_no,
            num_blocks,
            family,
        )
        data = payload + b"\x00" * (DATA_AREA_SIZE - PAYLOAD_SIZE)
        out += header + data + struct.pack("<I", UF2_MAGIC_END)
    return bytes(out)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--base", type=lambda s: int(s, 0), required=True, help="address of the first byte of the image")
    parser.add_argument("--family", type=lambda s: int(s, 0), default=FAMILY_STM32G4, help="UF2 family ID (default: STM32G4)")
    parser.add_argument("input", help="raw binary (objcopy -O binary)")
    parser.add_argument("output", help="UF2 file to write")
    args = parser.parse_args()

    with open(args.input, "rb") as f:
        image = f.read()
    if not image:
        print(f"{args.input} is empty", file=sys.stderr)
        return 1

    uf2 = convert(image, args.base, args.family)
    with open(args.output, "wb") as f:
        f.write(uf2)

    print(f"{args.output}: {len(uf2) // 512} blocks, 0x{args.base:08X} - 0x{args.base + len(image) - 1:08X}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
