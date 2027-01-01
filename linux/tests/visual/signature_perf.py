#!/usr/bin/env python3
"""Offline native A/B sample. Only start two UI executables, never Core or Alert."""
import argparse
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def sample(pid):
    fields = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
    return ((int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK"),
            int(Path(f"/proc/{pid}/statm").read_text().split()[1]) * os.sysconf("SC_PAGE_SIZE"))


def measure(binary, scene, path, duration, work):
    env = {"HOME": work, "XDG_RUNTIME_DIR": work, "PATH": "/usr/bin:/bin", "LANG": "C.UTF-8",
           "QT_QPA_PLATFORM": "offscreen", "QT_SCALE_FACTOR": "1.6666666667", "QT_QUICK_BACKEND": "software"}
    cmd = [binary, "--windowed", "--fixture", path, "--scene", scene, "--theme", "dark",
           "--size", "1536x960"]
    with subprocess.Popen(cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE) as proc:
        try:
            time.sleep(2.5)
            if proc.poll() is not None:
                raise RuntimeError(f"UI exited, code {proc.returncode}")
            cpu0, rss = sample(proc.pid)
            start = time.monotonic()
            samples = [rss]
            while time.monotonic() - start < duration:
                time.sleep(0.25)
                cpu, rss = sample(proc.pid)
                samples.append(rss)
            elapsed = time.monotonic() - start
            assert proc.poll() is None
        finally:
            proc.terminate()
            try:
                _, errors = proc.communicate(timeout=4)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
                raise
    if errors:
        raise RuntimeError(f"{scene}: {errors[:320]!r}")
    return {"cpu_percent_one_core": round((cpu-cpu0)/elapsed*100, 3),
            "rss_mib": round(statistics.median(samples)/1048576, 2),
            "rss_max_mib": round(max(samples)/1048576, 2), "seconds": round(elapsed, 1)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("folder", type=Path)
    parser.add_argument("--seconds", type=float, default=8)
    args = parser.parse_args()
    root = args.folder.resolve()
    for index, scene in enumerate(("clock", "weather", "earth", "gallery", "space-weather", "settings-1")):
        result = {"scene": scene}
        data = (root / (scene + ".json")).read_text().replace("/src/linux/tests/visual/", str(root) + "/")
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "case.json"
            path.write_text(data)
            for side in (("before", "after") if index % 2 == 0 else ("after", "before")):
                result[side] = measure(root / side, scene, path, args.seconds, tmp)
        result["rss_change_percent"] = round(100*(result["after"]["rss_mib"]/result["before"]["rss_mib"]-1), 2)
        result["cpu_change_points"] = round(result["after"]["cpu_percent_one_core"]-result["before"]["cpu_percent_one_core"], 3)
        print(json.dumps(result), flush=True)


if __name__ == "__main__":
    main()
