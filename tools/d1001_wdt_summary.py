#!/usr/bin/env python3
"""Summarize retained D1001 monitor CSVs as offline diagnostic evidence."""

from __future__ import annotations

import argparse
from collections import Counter
import csv
from datetime import datetime, timedelta
import json
import math
from pathlib import Path
import sys


CSV_HEADER = ["utc", "elapsed_s", "kind", "values_json"]
DEFAULT_MAX_GAP_SECONDS = 30.0
CLOCK_TOLERANCE_SECONDS = 1.0
ENDPOINT_FIELDS = {
    "WDTSTATUS": "uptime_ms idle0 idle1 frames sampler metrics order",
    "RESETSTATUS": "uptime_ms scene_id internal_free min_internal_free internal_largest min_internal_largest",
    "LCDSTATUS": "submits completed timeout stale result",
    "MEMORY": "alloc_hook alloc_fail alloc_bytes alloc_caps",
    "EEW": "accepted duplicate stale invalid cancel conflict active tombstones overflow receive_ms",
    "TSUNAMI": "active held expected decoded unknown omitted tombstones conflict recovery_failed gap",
    "SEISMIC": "clock subscribed generation attempt eew_gap",
    "CRASHQUEUE": "pending errors oldest_seq",
    "RESETHISTORY": "count",
}
RESET_FIELDS = {
    "ROM": "reset savedpc mepc mcause ra cpu",
    "RESET": "index sequence code prior_scene",
}
MEMORY_MIN_FIELDS = (
    "internal_free internal_largest internal_min_free dma_free dma_min dma_largest "
    "psram_free psram_largest psram_min sampler_stack"
)


def _rotations(path: Path) -> list[tuple[int, Path]]:
    # The monitor keeps up to 20 backups, with larger suffixes older.
    candidates = [(index, path.with_name(f"{path.name}.{index}")) for index in range(20, 0, -1)]
    files = [(index, item) for index, item in [*candidates, (0, path)] if item.is_file()]
    if not files:
        raise FileNotFoundError
    return files


def _record(row):
    utc, elapsed, kind, payload = row
    utc = datetime.fromisoformat(utc)
    elapsed = float(elapsed)
    if utc.utcoffset() != timedelta(0) or not math.isfinite(elapsed) or elapsed < 0:
        raise ValueError
    values = json.loads(payload)
    if not isinstance(values, dict):
        raise ValueError
    return utc, elapsed, kind, values


def _records(files):
    previous_index = files[0][0] + 1
    for index, path in files:
        if previous_index - index > 1:
            yield None, "missing_rotation"
        previous_index = index
        with path.open(encoding="utf-8", errors="replace", newline="") as stream:
            reader = csv.reader(stream, strict=True)
            try:
                if next(reader, None) != CSV_HEADER:
                    yield None, "invalid_header"
                    continue
                for row in reader:
                    try:
                        yield _record(row), None
                    except (ValueError, RecursionError):
                        yield None, "invalid_row"
            except csv.Error:
                yield None, "invalid_csv"


def _numbers(values, fields):
    return {field: values[field] for field in fields.split()
            if type(values.get(field)) is int and 0 <= values[field] <= 9_000_000_000_000_000}


def _baseline_records(records):
    # The RESETSTATUS command emits its uptime before the newest history entry.
    # Read index 0 before committing coverage for that poll.
    pending = None
    for record, issue in records:
        if pending is not None:
            if record is not None and record[2] == "RESETHISTORY":
                yield record, issue
                continue
            if record is not None and record[2] == "RESET" and _numbers(record[3], "index").get("index") == 0:
                yield record, issue
                yield pending, None
                pending = None
                continue
            yield pending, None
            pending = None
        if record is not None and record[2] == "RESETSTATUS":
            pending = record
        else:
            yield record, issue
    if pending is not None:
        yield pending, None


def _interval(previous, current, boundary, covered_end, max_gap_seconds):
    prev_utc, prev_elapsed, prev_status = previous
    utc, elapsed, status = current
    utc_delta = (utc - prev_utc).total_seconds()
    deltas = (utc_delta, elapsed - prev_elapsed, (status["uptime_ms"] - prev_status["uptime_ms"]) / 1000)
    if boundary:
        return boundary, 0.0
    if deltas[2] <= 0:
        return "uptime_nonincreasing", 0.0
    if min(deltas) <= 0:
        return "host_clock_nonincreasing", 0.0
    if max(deltas) > max_gap_seconds:
        return "long_gap", 0.0
    if max(deltas) - min(deltas) > CLOCK_TOLERANCE_SECONDS:
        return "clock_disagreement", 0.0
    if covered_end is not None and prev_utc < covered_end:
        return "utc_overlap", 0.0
    return "covered", min(deltas)


def summarize(path: Path, max_gap_seconds=DEFAULT_MAX_GAP_SECONDS, target_hours=72.0, *, baseline=False) -> dict:
    files = _rotations(path)
    source = "RESETSTATUS" if baseline else "WDTSTATUS"
    records = _baseline_records(_records(files)) if baseline else _records(files)
    counts, issues, intervals, frames, tsunami_coverage = (Counter() for _ in range(5))
    endpoints, memory_minima, task_stack_minima = {}, {}, {}
    reset_records = []
    reset_sequences = set()
    latest_reset_sequence = None
    first_utc = last_utc = covered_end = previous = boundary = None
    covered = flat = longest_flat = 0.0

    for record, issue in records:
        if issue:
            issues[issue] += 1
            boundary = "missing_observation"
            continue

        utc, elapsed, kind, values = record
        counts["rows"] += 1
        first_utc = min(first_utc, utc) if first_utc is not None else utc
        last_utc = max(last_utc, utc) if last_utc is not None else utc

        if kind in ENDPOINT_FIELDS:
            observed = _numbers(values, ENDPOINT_FIELDS[kind])
            for field, value in observed.items():
                entry = endpoints.setdefault(kind, {}).setdefault(field, {"first": value, "samples": 0})
                entry["last"] = value
                entry["samples"] += 1

        if kind == "MEMORY":
            for field, value in _numbers(values, MEMORY_MIN_FIELDS).items():
                memory_minima[field] = min(value, memory_minima.get(field, value))
        if kind == "TASK":
            task = _numbers(values, "id valid stack_free")
            if task.get("valid") == 1 and "id" in task and "stack_free" in task:
                task_id, value = task["id"], task["stack_free"]
                task_stack_minima[task_id] = min(value, task_stack_minima.get(task_id, value))
        if kind == "TSUNAMI":
            coverage = values.get("coverage")
            tsunami_coverage[coverage if coverage in ("complete", "partial", "unknown") else "missing"] += 1
        if kind in RESET_FIELDS:
            event = _numbers(values, RESET_FIELDS[kind])
            if event:
                sequence = event.get("sequence")
                if sequence not in reset_sequences:
                    reset_records.append({"utc": utc.isoformat(), "kind": kind, **event})
                    if sequence is not None:
                        reset_sequences.add(sequence)
                if kind == "ROM" or ("index" not in event and sequence is None):
                    boundary = "reset_record"
                if baseline and event.get("index") == 0 and sequence is not None:
                    if latest_reset_sequence is not None and latest_reset_sequence != sequence:
                        boundary = "reset_sequence_changed"
                    latest_reset_sequence = sequence

        if kind != source:
            continue
        status = observed
        counts[source.lower()] += 1
        if not baseline and "frames" not in status:
            counts["wdtstatus_missing_frames"] += 1
        if "uptime_ms" not in status:
            counts[f"{source.lower()}_missing_uptime"] += 1
            boundary = "missing_observation"
            continue
        current = utc, elapsed, status
        frame_state = None
        duration = 0.0
        if previous is not None:
            reason, duration = _interval(previous, current, boundary, covered_end, max_gap_seconds)
            intervals[reason] += 1
            if duration:
                covered += duration
                covered_end = utc
                if not baseline:
                    first_frames, last_frames = previous[2].get("frames"), status.get("frames")
                    if first_frames is None or last_frames is None:
                        frame_state = "missing"
                    elif last_frames == first_frames:
                        frame_state = "unchanged"
                    elif last_frames < first_frames:
                        frame_state = "decreased"
                    else:
                        frame_state = "advanced"
                    frames[frame_state] += 1
        flat = flat + duration if frame_state == "unchanged" else 0.0
        longest_flat = max(longest_flat, flat)
        previous = current
        boundary = None

    span = (last_utc - first_utc).total_seconds() if first_utc is not None else 0.0
    return {
        "files": len(files), "counts": dict(counts), "input_issues": dict(issues),
        "coverage": {
            "source": source,
            "first_utc": first_utc.isoformat() if first_utc is not None else None,
            "last_utc": last_utc.isoformat() if last_utc is not None else None,
            "observed_span_s": round(span, 3), "covered_s": round(covered, 3),
            "uncovered_in_span_s": round(max(0.0, span - covered), 3),
            "target_s": round(target_hours * 3600, 3),
            "uncovered_to_target_s": round(max(0.0, target_hours * 3600 - covered), 3),
            "max_gap_s": max_gap_seconds, "clock_tolerance_s": CLOCK_TOLERANCE_SECONDS,
            "intervals": dict(intervals),
        },
        "frames": None if baseline else {"intervals": dict(frames), "longest_unchanged_s": round(longest_flat, 3)},
        "endpoints": endpoints, "memory_minima_bytes": memory_minima,
        "task_stack_minima_bytes": task_stack_minima, "reset_records": reset_records,
        "tsunami_coverage_counts": dict(tsunami_coverage),
    }


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv", type=Path, help="monitor CSV base path (includes numbered rotations)")
    parser.add_argument("--baseline", action="store_true", help="use legacy RESETSTATUS uptime for coverage")
    parser.add_argument("--max-gap-seconds", type=float, default=DEFAULT_MAX_GAP_SECONDS)
    parser.add_argument("--target-hours", type=float, default=72.0)
    args = parser.parse_args(argv)
    if not math.isfinite(args.max_gap_seconds) or args.max_gap_seconds <= 0:
        parser.error("--max-gap-seconds must be positive and finite")
    if not 0 < args.target_hours <= 720:
        parser.error("--target-hours must be greater than 0 and at most 720")
    try:
        result = summarize(args.csv, args.max_gap_seconds, args.target_hours, baseline=args.baseline)
    except OSError as error:
        print(f"summary error: {type(error).__name__}", file=sys.stderr)
        return 2
    print(json.dumps(result, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
