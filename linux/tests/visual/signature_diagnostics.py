#!/usr/bin/env python3
"""Run repeatable fixture-only Qt DPR and frame/text diagnostics at 1x/1.5x/2x."""
import argparse
import json
import os
import re
from pathlib import Path
import statistics
import subprocess
import time


def process_sample(pid: int) -> tuple[float, int] | None:
    """Return cumulative CPU seconds and resident bytes from Linux procfs."""
    try:
        fields = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
        user_ticks, system_ticks = int(fields[11]), int(fields[12])
        resident_pages = int(Path(f"/proc/{pid}/statm").read_text().split()[1])
        return ((user_ticks + system_ticks) / os.sysconf("SC_CLK_TCK"),
                resident_pages * os.sysconf("SC_PAGE_SIZE"))
    except (FileNotFoundError, IndexError, ValueError, OSError):
        return None


def run(binary: Path, fixture: Path, output: Path, scale: str, size: str, scene: str, theme: str,
        clock_serif: bool, timeout: float) -> dict:
    output.parent.mkdir(parents=True, exist_ok=True)
    env = os.environ.copy()
    env.update({
        "QT_SCALE_FACTOR": scale,
        "QT_QPA_PLATFORM": env.get("QT_QPA_PLATFORM", "offscreen"),
        "QT_QUICK_BACKEND": env.get("QT_QUICK_BACKEND", "software"),
        "QT_ENABLE_HIGHDPI_SCALING": "1",
    })
    command = [str(binary), "--fixture", str(fixture), "--scene", scene, "--theme", theme,
               "--size", size, "--diagnostics", str(output)]
    if clock_serif:
        command.append("--clock-serif")
    start = time.monotonic()
    proc = subprocess.Popen(command, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    previous = None
    cpu_samples = []
    high_water_rss = None
    timed_out = False
    while proc.poll() is None:
        now = time.monotonic()
        if now - start > timeout:
            timed_out = True
            proc.terminate()
            try:
                proc.wait(timeout=2)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=2)
            break
        sample = process_sample(proc.pid)
        if sample:
            cpu_seconds, rss = sample
            high_water_rss = max(high_water_rss or 0, rss)
            if previous:
                previous_cpu, previous_time = previous
                interval = now - previous_time
                if interval > 0:
                    cpu_samples.append(100.0 * (cpu_seconds - previous_cpu) / interval)
            previous = (cpu_seconds, now)
        time.sleep(0.1)
    stderr = proc.stderr.read() if proc.stderr else ""
    if timed_out:
        raise RuntimeError(f"diagnostic timed out after {timeout:g}s; stderr: {stderr.strip()}")
    if proc.returncode != 0 or not output.exists():
        raise RuntimeError(f"diagnostic failed ({proc.returncode}); stderr: {stderr.strip()}")
    report = json.loads(output.read_text())
    report.update({
        "requestedScaleFactor": float(scale), "elapsedSeconds": round(time.monotonic() - start, 3),
        "cpuPercentMeanSamplePerCore": round(statistics.mean(cpu_samples), 2) if cpu_samples else None,
        "rssHighWaterBytes": high_water_rss, "stderr": stderr.strip(),
        "clockSerifPreview": clock_serif,
    })
    return report


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("fixture", type=Path)
    parser.add_argument("output_dir", type=Path)
    parser.add_argument("--size", default="1280x800", help="logical window size")
    parser.add_argument("--scene", default="clock")
    parser.add_argument("--theme", default="dark", choices=("dark", "light", "auto"))
    parser.add_argument("--clock-serif", action="store_true", help="enable the fixture-only serif clock preview")
    parser.add_argument("--timeout", type=float, default=20.0, help="seconds allowed per run")
    parser.add_argument("--scales", nargs="+", default=("1", "1.5", "1.6666666269", "2"))
    args = parser.parse_args()
    if not args.binary.is_file() or not args.fixture.is_file():
        parser.error("binary and synthetic fixture must both exist")
    reports = []
    for scale in args.scales:
        output = args.output_dir / f"{args.scene}-{args.theme}-{scale}x.json"
        reports.append(run(args.binary, args.fixture, output, scale, args.size, args.scene, args.theme,
                           args.clock_serif, args.timeout))
    summary = {"schema": "pixovue.signature-benchmark.v1", "runs": reports}
    args.output_dir.mkdir(parents=True, exist_ok=True)
    (args.output_dir / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n")
    for report in reports:
        clock_texts = [item for item in report["textItems"]
                       if re.fullmatch(r"\d{2}:\d{2}", item.get("text", ""))
                       and isinstance(item.get("paintedWidth"), (int, float)) and item["paintedWidth"] >= 100]
        clock_widths = [item.get("paintedWidth") for item in clock_texts
                        if isinstance(item.get("paintedWidth"), (int, float))]
        logical = ",".join(f"{width:.2f}" for width in sorted(clock_widths)) or "n/a"
        physical = ",".join(f"{width * report['windowDevicePixelRatio']:.2f}"
                            for width in sorted(clock_widths)) or "n/a"
        clock_summary = f"{len(clock_widths)} width(s) logical={logical}px physical={physical}px"
        print(f"{report['requestedScaleFactor']:>3g}x requested / {report['windowDevicePixelRatio']:g} window DPR / "
              f"{report['screenDevicePixelRatio']:g} screen DPR; text={len(report['textItems'])}, "
              f"clock={clock_summary}; frame p95={report['frameIntervalP95Ms']:.2f} ms, "
              f"CPU/core={report['cpuPercentMeanSamplePerCore']}, RSS high-water={report['rssHighWaterBytes']}")
        if report.get("stderr"):
            print(f"stderr ({report['requestedScaleFactor']:g}x): {report['stderr']}", file=sys.stderr)
    print(f"Wrote {args.output_dir / 'summary.json'}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
