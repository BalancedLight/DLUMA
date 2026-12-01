"""Inspect named cues in explicit CSB copies for DLUMA's stock sensor music route."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import struct
import sys
from typing import BinaryIO, Sequence

# The supported inventory flavor is the one DLUMA validates in
# dluma_native_companion_validate_csb_inventory, not every stock CSB variant.
HEADER_BYTES = 76
ROW_BYTES = 88
FSB_BYTES = 60
MAX_BANK_BYTES = 512 * 1024 * 1024
MAX_BANKS = 16
MAX_CUES = 64
CSB_CUE = re.compile(rb"[A-Za-z0-9][A-Za-z0-9._-]{0,62}")
SENSOR_CUE = re.compile(r"[A-Za-z0-9._-]{1,127}")


class CueCheckError(ValueError):
    pass


@dataclass(frozen=True)
class Cue:
    name: str
    samples: int
    duration_ms: int


@dataclass(frozen=True)
class Bank:
    path: Path
    sha256: str
    size: int
    cues: tuple[Cue, ...]


def _read_at(stream: BinaryIO, offset: int, length: int) -> bytes:
    stream.seek(offset)
    data = stream.read(length)
    if len(data) != length:
        raise CueCheckError("truncated bank inventory")
    return data


def _inventory(stream: BinaryIO, total: int) -> tuple[Cue, ...]:
    header = _read_at(stream, 0, HEADER_BYTES)
    header_size, count, flavor = struct.unpack_from("<III", header, 64)
    if (header_size != HEADER_BYTES or flavor != 0x08000008 or
            not 1 <= count <= MAX_CUES or HEADER_BYTES + count * ROW_BYTES > total):
        raise CueCheckError("unsupported CSB inventory shape (requires 1..64 FSB5 cues)")
    table_end = HEADER_BYTES + count * ROW_BYTES
    table = _read_at(stream, HEADER_BYTES, table_end - HEADER_BYTES)
    cues: list[Cue] = []
    names: set[bytes] = set()
    regions: list[tuple[int, int]] = []
    for index in range(count):
        begin = index * ROW_BYTES
        row = table[begin:begin + ROW_BYTES]
        name, delimiter, padding = row[:64].partition(b"\0")
        if not delimiter or not CSB_CUE.fullmatch(name) or any(padding):
            raise CueCheckError(f"invalid cue name/padding in bank row {index + 1}")
        identity = name.lower()
        if identity in names:
            raise CueCheckError(f"duplicate cue in bank row {index + 1}")
        names.add(identity)
        offset, length, _, samples, duration_ms = struct.unpack_from("<5I", row, 64)
        end = offset + length
        if offset < table_end or length < FSB_BYTES or end > total or not samples or not duration_ms:
            raise CueCheckError(f"invalid cue bounds or duration in bank row {index + 1}")
        if any(not (end <= left or right <= offset) for left, right in regions):
            raise CueCheckError(f"overlapping cue payloads in bank row {index + 1}")
        regions.append((offset, end))
        payload = _read_at(stream, offset, FSB_BYTES)
        magic, version, streams, sample_headers, name_table, sample_data = struct.unpack_from(
            "<4s5I", payload)
        if (magic != b"FSB5" or version > 1 or streams != 1 or sample_headers < 8 or
                FSB_BYTES + sample_headers + name_table + sample_data != length):
            raise CueCheckError(f"invalid single-cue FSB5 header in bank row {index + 1}")
        cues.append(Cue(name.decode("ascii"), samples, duration_ms))
    return tuple(cues)


def _read_bank(path: Path) -> Bank:
    try:
        # Require a regular file before opening; device/pipe paths can block.
        before = path.stat()
        if not stat.S_ISREG(before.st_mode) or not HEADER_BYTES <= before.st_size <= MAX_BANK_BYTES:
            raise CueCheckError("not a bounded regular CSB file")
        with path.open("rb") as stream:
            def identity(value: os.stat_result) -> tuple[int, int, int, int, int]:
                return (value.st_dev, value.st_ino, value.st_size, value.st_mtime_ns, value.st_ctime_ns)

            path_identity = identity(before)
            pinned = identity(os.fstat(stream.fileno()))
            # Windows path and handle stat calls can use different ctime clocks.
            # Match file, size and mtime here and compare each ctime to its own sample.
            if pinned[:-1] != path_identity[:-1]:
                raise CueCheckError("bank file changed before reading")
            cues = _inventory(stream, before.st_size)
            stream.seek(0)
            digest = hashlib.sha256()
            remaining = before.st_size
            while remaining:
                chunk = stream.read(min(remaining, 1024 * 1024))
                if not chunk:
                    raise CueCheckError("bank file changed while hashing")
                digest.update(chunk)
                remaining -= len(chunk)
            if pinned != identity(os.fstat(stream.fileno())) or path_identity != identity(path.stat()):
                raise CueCheckError("bank file changed during the check")
        return Bank(path, digest.hexdigest(), before.st_size, cues)
    except (OSError, CueCheckError) as exc:
        raise CueCheckError(f"bank {path.name} not verifiable: {exc}") from exc


def _check_cue(requested: str, banks: Sequence[Bank]) -> dict:
    probes = [requested]
    if len(requested) > 4 and requested[-4:].lower() == ".ogg":
        probes.append(requested[:-4])
    for index, probe in enumerate(probes):
        candidates = [
            {"bank": str(bank.path), "bank_sha256": bank.sha256, "cue": cue.name,
             "samples": cue.samples, "duration_ms": cue.duration_ms}
            for bank in banks for cue in bank.cues if cue.name.lower() == probe.lower()
        ]
        if candidates:
            status = ("ambiguous_in_supplied_banks" if len(candidates) > 1 else
                      "case_mismatch" if candidates[0]["cue"] != probe else "unique_file_candidate")
            return {"requested": requested, "probes": probes, "status": status,
                    "lookup": "without_ogg" if index else "authored", "candidates": candidates}
    return {"requested": requested, "probes": probes, "status": "absent_in_supplied_banks",
            "lookup": None, "candidates": []}


def inspect_sensor_cues(bank_paths: Sequence[Path], requests: Sequence[str]) -> dict:
    if not 1 <= len(bank_paths) <= MAX_BANKS or not 1 <= len(requests) <= MAX_CUES:
        raise CueCheckError("provide 1..16 bank copies and 1..64 authored cue names")
    if any(not isinstance(name, str) or not SENSOR_CUE.fullmatch(name) for name in requests):
        raise CueCheckError("cue name must be the SCR cue, not a filepath (1..127 ASCII name bytes)")
    paths = [path.resolve(strict=True) for path in bank_paths]
    if len(set(paths)) != len(paths):
        raise CueCheckError("repeated bank path; supply each bank once")
    banks = tuple(_read_bank(path) for path in paths)
    return {
        "route": {"id": "sensor-music", "bus": "music", "submission": "PlayWave2D",
                  "available_in_player": None},
        "banks": [{"path": str(bank.path), "sha256": bank.sha256, "bytes": bank.size,
                   "cue_count": len(bank.cues)} for bank in banks],
        "cues": [_check_cue(name, banks) for name in requests],
    }


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bank", type=Path, action="append", required=True, help="explicit CSB to inspect")
    parser.add_argument("--cue", action="append", required=True, help="exact music preset cue name")
    parser.add_argument("--route", default="sensor-music", help="sensor-music (only supported check)")
    args = parser.parse_args(argv)
    if args.route != "sensor-music":
        parser.error("only sensor-music is inspected: this route has a fixed music bus, not a positional/SFX route")
    try:
        result = inspect_sensor_cues(args.bank, args.cue)
    except (OSError, CueCheckError) as exc:
        print(f"DLUMA cue check: {exc}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2))
    return 0 if all(row["status"] == "unique_file_candidate" for row in result["cues"]) else 1


if __name__ == "__main__":
    raise SystemExit(main())
