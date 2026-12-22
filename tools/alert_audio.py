#!/usr/bin/env python3
"""Convert a local WAV into a Pixovue private alert-audio partition image."""

import argparse
import pathlib
import os
import struct
import subprocess
import sys
import zlib

MAGIC = b"PVWAV16\0"
VERSION = 1
SAMPLE_RATE = 16_000
PARTITION_SIZE = 0x100000
HEADER = struct.Struct("<8sIII")
MAX_PCM_BYTES = PARTITION_SIZE - HEADER.size


def convert(source: pathlib.Path, output: pathlib.Path) -> int:
    if not source.is_file():
        raise ValueError("input WAV does not exist")
    # Decode one extra sample to detect an oversized input without silently truncating it.
    limit_seconds = (MAX_PCM_BYTES // 2 + 1) / SAMPLE_RATE
    command = ["ffmpeg", "-v", "error", "-i", str(source), "-t", str(limit_seconds), "-f", "s16le", "-acodec", "pcm_s16le", "-ac", "1", "-ar", str(SAMPLE_RATE), "pipe:1"]
    process = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    payload, _ = process.communicate()
    if process.returncode:
        raise ValueError("ffmpeg could not decode the WAV") from None
    if not payload or len(payload) % 2:
        raise ValueError("converted audio is empty or malformed")
    samples = len(payload) // 2
    if len(payload) > MAX_PCM_BYTES:
        raise ValueError("converted audio exceeds the alert_audio partition")
    header = HEADER.pack(MAGIC, VERSION, samples, zlib.crc32(payload) & 0xFFFFFFFF)
    image = header + payload
    output.parent.mkdir(parents=True, exist_ok=True)
    descriptor = os.open(output, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(descriptor, "wb") as file:
        file.write(image)
        file.write(b"\xff" * (PARTITION_SIZE - len(image)))
    output.chmod(0o600)
    return samples


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    args = parser.parse_args()
    try:
        samples = convert(args.input, args.output)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        print(f"error: {error}", file=sys.stderr)
        return 1
    print(f"Created {args.output} with {samples / SAMPLE_RATE:.2f} seconds of mono PCM audio")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
