#!/usr/bin/env python3
"""Losslessly extract the original editable SOAR stream from SAULV1.0.

Uses Python's standard-library raw LZMA1 decoder, not a replay engine.
This utility does not support historical LH (@OAR) or raw Packed SA.
"""
import argparse
import lzma
from pathlib import Path
import struct
import sys
import zlib

LIMIT = 32 * 1024 * 1024


def unpack_saul(data: bytes) -> bytes:
    if not 21 <= len(data) <= LIMIT or data[:8] != b"SAULV1.0":
        raise ValueError("Not a supported SAULV1.0 container or invalid size")
    size, checksum = struct.unpack_from(">II", data, 8)
    if not 8 <= size <= LIMIT:
        raise ValueError("Invalid declared SOAR size")
    decoder = lzma.LZMADecompressor(
        format=lzma.FORMAT_RAW,
        filters=[{"id": lzma.FILTER_LZMA1, "dict_size": 65536,
                  "lc": 3, "lp": 0, "pb": 2}],
    )
    # One extra byte detects streams expanding beyond the declared length.
    raw = decoder.decompress(data[16:], max_length=size + 1)
    if len(raw) != size or not decoder.eof or decoder.unused_data:
        raise ValueError("Invalid expanded length, missing EOS or trailing bytes")
    if not raw.startswith(b"SOARV1.0"):
        raise ValueError("Expanded data is not SOARV1.0")
    if zlib.adler32(raw) != checksum:
        raise ValueError("Adler-32 checksum mismatch")
    return raw


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        # Bounded read: never accept a container larger than the format limit.
        with args.input.open("rb") as source:
            data = source.read(LIMIT + 1)
        raw = unpack_saul(data)
        # Exclusive creation protects the input and existing output files.
        with args.output.open("xb") as destination:
            destination.write(raw)
        print(f"{args.input}: {len(data)} bytes -> {args.output}: {len(raw)} bytes")
        print(f"SOARV1.0; Adler-32 {zlib.adler32(raw):08X}; verified")
        return 0
    except (OSError, ValueError, lzma.LZMAError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
