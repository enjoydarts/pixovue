"""Prepare and build the pinned reTerminal D1001 firmware projects."""
import argparse
import json
import os
import hashlib
import sys
from importlib.metadata import PackageNotFoundError, version
import subprocess
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "firmware/d1001.lock.json").read_text())
BSP = ROOT / ".board/d1001"
VERSION_FILE = ROOT / "VERSION"
SEMVER = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$")


def validate_version(value):
    return bool(SEMVER.fullmatch(value))


def firmware_version():
    value = VERSION_FILE.read_text().strip()
    if not validate_version(value):
        raise RuntimeError(f"Invalid SemVer in {VERSION_FILE.relative_to(ROOT)}")
    return value


def embedded_app_version(image_info):
    match = re.search(r"(?im)^\s*App version:\s*(\S+)\s*$", image_info)
    return match.group(1).rstrip("\0") if match else None


def verify_embedded_app_version(image_info, expected):
    actual = embedded_app_version(image_info)
    if actual != expected:
        raise RuntimeError(f"Embedded app version mismatch: expected {expected}, found {actual or 'missing'}")
    return actual


def run(command, **kwargs):
    print("+", " ".join(map(str, command)), flush=True)
    subprocess.run(command, check=True, **kwargs)


def check_idf():
    revision = os.environ.get("D1001_REV", "v1")
    if revision != "v1":
        raise RuntimeError("Only the D1001 V1.0 profile is implemented; V2.0 requires a separate IDF profile")
    idf = os.environ.get("IDF_PATH")
    if not idf:
        raise RuntimeError("ESP-IDF is required. Install the locked 5.4.2 release and export IDF_PATH.")
    result = subprocess.check_output(["idf.py", "--version"], text=True)
    if not result.strip().endswith("v" + LOCK["idf"]):
        raise RuntimeError(f"Expected ESP-IDF 5.4.2, found {result.strip()}")
    try:
        manager = version("idf-component-manager")
    except PackageNotFoundError:
        manager = "missing"
    if manager != LOCK["idf_component_manager"]:
        raise RuntimeError(f"Expected idf-component-manager {LOCK['idf_component_manager']}, found {manager}")
    return idf


def setup():
    check_idf()
    bsp = Path(os.environ.get("PIXOVUE_D1001_BSP", BSP)).resolve()
    if not bsp.exists() or (bsp.is_dir() and not any(bsp.iterdir())):
        if os.environ.get("PIXOVUE_D1001_BSP"):
            raise RuntimeError("PIXOVUE_D1001_BSP must point to the pinned Git checkout")
        bsp.parent.mkdir(parents=True, exist_ok=True)
        run(["git", "clone", "--no-checkout", LOCK["repository"], str(bsp)])
        run(["git", "-C", str(bsp), "checkout", "--detach", LOCK["commit"]])
    commit = subprocess.check_output(["git", "-c", f"safe.directory={bsp}", "-C", str(bsp), "rev-parse", "HEAD"], text=True).strip()
    if commit != LOCK["commit"]:
        raise RuntimeError(f"D1001 BSP commit mismatch: expected {LOCK['commit']}, found {commit}")
    if subprocess.check_output(["git", "-c", f"safe.directory={bsp}", "-C", str(bsp), "status", "--porcelain"], text=True).strip():
        raise RuntimeError(f"D1001 BSP checkout has local changes: {bsp}")
    print("D1001 BSP:", bsp, commit)
    return bsp


def relocated_lock(project, output, bsp):
    """Preserve the pinned dependency graph while relocating local BSP paths."""
    template = (project / "dependencies.lock").read_text()
    lock = output / "dependencies.lock"
    relocated = template.replace("/project/.board/d1001/components/", f"{bsp.as_posix()}/components/")
    if not lock.exists() or lock.read_text() != relocated:
        lock.write_text(relocated)
    return lock


def build(project, target, fixture=False, rgb565=False):
    release_version = firmware_version()
    bsp = setup()
    project = ROOT / project
    output = ROOT / "build" / target
    output.mkdir(parents=True, exist_ok=True)
    lock = relocated_lock(project, output, bsp)
    defaults = [project / "sdkconfig.defaults"]
    if rgb565:
        defaults.append(project / "sdkconfig.rgb565")
    defaults_hash = hashlib.sha256(b"\0".join(p.read_bytes() for p in defaults)).hexdigest()
    marker = output / "sdkconfig.defaults.sha256"
    config = output / "sdkconfig"
    if not marker.exists() or marker.read_text().strip() != defaults_hash:
        config.unlink(missing_ok=True)
        marker.write_text(defaults_hash + "\n")
    env = dict(os.environ, PIXOVUE_D1001_BSP=str(bsp), IDF_TARGET=LOCK["target"])
    command = ["idf.py", "-C", str(project), "-B", str(output),
               "-D", f"PIXOVUE_DEPENDENCIES_LOCK={lock}",
               "-D", f"SDKCONFIG={config}", "-D", "SDKCONFIG_DEFAULTS=" + ";".join(map(str,defaults)), "-D", f"PIXOVUE_FIXTURE={'ON' if fixture else 'OFF'}", "build"]
    with (output / "build.log").open("w") as log:
        print("+", " ".join(command), flush=True)
        process = subprocess.Popen(command, env=env, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, text=True)
        for line in process.stdout:
            print(line, end="", flush=True)
            log.write(line)
            log.flush()
        if process.wait():
            raise subprocess.CalledProcessError(process.returncode, command)
    artifacts = {}
    for path in sorted(output.rglob("*.bin")):
        if path.is_file() and "CMakeFiles" not in path.parts:
            artifacts[str(path.relative_to(output))] = {
                "bytes": path.stat().st_size,
                "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
            }
    app_binary = output / "pixovue_d1001.bin"
    if not app_binary.is_file():
        raise RuntimeError("Build did not produce pixovue_d1001.bin")
    image_info = subprocess.check_output(
        [sys.executable, "-m", "esptool", "--chip", "esp32p4", "image_info", "--version", "2", str(app_binary)],
        text=True,
    )
    verify_embedded_app_version(image_info, release_version)
    source_files = [VERSION_FILE, ROOT / "firmware/d1001.lock.json", ROOT / "tools/d1001.py"]
    for directory in ("firmware/pixovue", "firmware/shared", "firmware/platform/d1001", "firmware/D1001/main"):
        source_files.extend(p for p in (ROOT / directory).glob("*") if p.is_file() and not p.name.endswith(".local.hpp"))
    source_files.extend(project / name for name in ("CMakeLists.txt", "sdkconfig.defaults", "sdkconfig.rgb565", "partitions.csv", "dependencies.lock"))
    source_identity = hashlib.sha256()
    for path in sorted(source_files):
        source_identity.update(str(path.relative_to(ROOT)).encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
    flash_args = output / "flasher_args.json"
    manifest = {"firmware_version": release_version, "flash_layout": json.loads(flash_args.read_text()) if flash_args.exists() else None, "target": target, "fixture": fixture, "color_bits": 16 if rgb565 else 24, "revision": LOCK["board_revision"], "idf": LOCK["idf"],
                "bsp_commit": LOCK["commit"], "source_commit": subprocess.check_output(
                    ["git", "-c", f"safe.directory={ROOT}", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
                "source_dirty": bool(subprocess.check_output(
                    ["git", "--no-optional-locks", "-c", f"safe.directory={ROOT}", "status", "--porcelain", "--",
                     "VERSION", "firmware", "tools/d1001.py"], cwd=ROOT, text=True).strip()),
                "source_sha256": source_identity.hexdigest(), "artifacts": artifacts}
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")


def in_docker():
    """Use the same official ESP-IDF image as CI without exposing other project files."""
    for relative in (".board/d1001", ".board/d1001-ccache", "build"):
        (ROOT / relative).mkdir(parents=True, exist_ok=True)
    mounts = [
        ("firmware", "firmware", ""),
        ("VERSION", "VERSION", ":ro"),
        ("tools/d1001.py", "tools/d1001.py", ":ro"),
        (".board/d1001", ".board/d1001", ""),
        (".board/d1001-ccache", ".board/d1001-ccache", ""),
        ("build", "build", ""),
        (".git", ".git", ":ro"),
    ]
    command = ["docker", "run", "--rm", "-w", "/project", "-e",
               f"D1001_REV={os.environ.get('D1001_REV', 'v1')}",
               "-e", "CCACHE_DIR=/project/.board/d1001-ccache"]
    for host, container, mode in mounts:
        command.extend(["-v", f"{ROOT / host}:/project/{container}{mode}"])
    command.extend([LOCK["docker_image"], "bash", "-c",
                    'python -m pip install "idf-component-manager==$1" && shift && python tools/d1001.py "$@"',
                    "pixovue-d1001", LOCK["idf_component_manager"], *sys.argv[1:]])
    run(command)



def main():
    parser = argparse.ArgumentParser(description=__doc__)
    actions = parser.add_mutually_exclusive_group(required=True)
    actions.add_argument("--setup", action="store_true")
    actions.add_argument("--product", action="store_true")
    actions.add_argument("--fixture", action="store_true")
    parser.add_argument("--rgb565", action="store_true", help="Build the RGB565 fallback display profile")
    args = parser.parse_args()
    if os.environ.get("PIXOVUE_D1001_DOCKER") == "1" and not os.environ.get("IDF_PATH"):
        in_docker()
        return
    if args.setup:
        setup()
    else:
        project = ROOT / LOCK["product"]
        if not project.is_dir():
            raise RuntimeError("Pixovue D1001 project is missing")
        target = "PixovueD1001Fixture" if args.fixture else "PixovueD1001"
        if args.rgb565:
            target += "Rgb565"
        build(LOCK["product"], target, args.fixture, args.rgb565)


if __name__ == "__main__":
    main()
