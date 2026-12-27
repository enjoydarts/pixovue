"""Prepare and build the pinned reTerminal D1001 firmware projects."""
import argparse
import json
import os
import hashlib
import sys
from importlib.metadata import PackageNotFoundError, version
import subprocess
import re
import csv
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "firmware/d1001.lock.json").read_text())
BSP = ROOT / ".board/d1001"
VERSION_FILE = ROOT / "VERSION"
SEMVER = re.compile(r"^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$")
OTA_SLOT_SIZE = 0x7B0000
COREDUMP_SIZE = 0x40000
BOOTLOADER_MAX_SIZE = 0x6000  # 0x2000 to the partition table at 0x8000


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


def validate_ota_layout(csv_path):
    rows = {}
    with Path(csv_path).open(newline="") as handle:
        for row in csv.reader(handle):
            if not row or row[0].strip().startswith("#"):
                continue
            if len(row) < 5:
                raise RuntimeError("Invalid partition table row")
            name, kind, subtype = (row[index].strip() for index in range(3))
            try:
                offset, size = int(row[3].strip(), 0), int(row[4].strip(), 0)
            except ValueError as error:
                raise RuntimeError("Partition offsets and sizes must be explicit integers") from error
            rows[name] = (kind, subtype, offset, size)
    expected = {
        "nvs": ("data", "nvs", 0x9000, 0x6000),
        "phy_init": ("data", "phy", 0xF000, 0x1000),
        "ota_0": ("app", "ota_0", 0x10000, OTA_SLOT_SIZE),
        "ota_1": ("app", "ota_1", 0x800000, OTA_SLOT_SIZE),
        "coredump": ("data", "coredump", 0xFB0000, COREDUMP_SIZE),
        "otadata": ("data", "ota", 0xFF0000, 0x2000),
        "alert_audio": ("data", "0x40", 0x7C0000, 0x40000),
    }
    if any(rows.get(name) != value for name, value in expected.items()):
        raise RuntimeError("D1001 OTA partition layout does not match ab-v1 or changes NVS/PHY")
    spans = sorted((offset, offset + size, name) for name, (_, _, offset, size) in rows.items())
    if spans[-1][1] > 0x2000000 or any(left[1] > right[0] for left, right in zip(spans, spans[1:])):
        raise RuntimeError("D1001 partition layout overlaps or exceeds 32 MiB flash")
    return {"ota_0": OTA_SLOT_SIZE, "ota_1": OTA_SLOT_SIZE, "otadata": 0x2000,
            "alert_audio": 0x40000, "coredump": COREDUMP_SIZE}


def build_ota_release_manifest(release_version, profiles):
    if not validate_version(release_version) or set(profiles) != {"rgb888", "rgb565"}:
        raise RuntimeError("OTA release requires a stable version and exactly RGB888/RGB565 profiles")
    result = {"schemaVersion": 1, "board": "d1001-v1", "layout": "ab-v1", "version": release_version, "profiles": {}}
    source_commit = None
    for name, expected_bits, expected_target, asset_name in (
        ("rgb888", 24, "PixovueD1001", f"pixovue-d1001-v1-{release_version}.bin"),
        ("rgb565", 16, "PixovueD1001Rgb565", f"pixovue-d1001-v1-rgb565-{release_version}.bin"),
    ):
        data = profiles[name]
        manifest = json.loads(Path(data["manifest"]).read_text())
        app = Path(data["app"])
        artifact = manifest.get("artifacts", {}).get(app.name, {})
        expected_hash, expected_size = artifact.get("sha256"), artifact.get("bytes")
        actual_hash = hashlib.sha256(app.read_bytes()).hexdigest()
        current_commit = manifest.get("source_commit")
        if manifest.get("cellular") or manifest.get("dial_profile_reviewed") or manifest.get("profile_fingerprint") \
                or manifest.get("diagnostic_upload", "off") != "off" or manifest.get("firmware_version") != release_version or manifest.get("revision") != LOCK["board_revision"] \
                or manifest.get("ota_layout") != "ab-v1" or manifest.get("fixture") is not False \
                or manifest.get("target") != expected_target or manifest.get("color_bits") != expected_bits \
                or not isinstance(expected_size, int) or expected_size <= 0 or expected_size != app.stat().st_size \
                or expected_hash != actual_hash or app.stat().st_size > OTA_SLOT_SIZE \
                or manifest.get("source_dirty") is not False or not isinstance(current_commit, str) \
                or not re.fullmatch(r"[0-9a-f]{40}", current_commit):
            raise RuntimeError(f"Invalid or mismatched {name} OTA artifact")
        if source_commit is None:
            source_commit = current_commit
        elif current_commit != source_commit:
            raise RuntimeError("OTA profiles were built from different source commits")
        result["profiles"][name] = {
            "url": f"https://github.com/enjoydarts/pixovue/releases/download/v{release_version}/{asset_name}",
            "size": app.stat().st_size,
            "sha256": actual_hash,
        }
    return result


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


def cellular_profile(fixture=False):
    cellular = os.environ.get("PIXOVUE_CELLULAR", "0")
    approval = os.environ.get("PIXOVUE_EC21J_DIAL_APPROVED", "0")
    if cellular not in ("0", "1") or approval not in ("0", "1"):
        raise RuntimeError("Cellular build switches must be 0 or 1")
    trial = os.environ.get("PIXOVUE_EC21J_TEST_ONLY", "0")
    if trial not in ("0", "1") or (trial == "1" and approval != "1"):
        raise RuntimeError("A manual LTE trial requires a reviewed cellular build")
    fingerprint = os.environ.get("PIXOVUE_EC21J_PROFILE_FINGERPRINT", "")
    if (approval=="1" and (not re.fullmatch(r"[0-9A-Fa-f]{16}", fingerprint) or int(fingerprint,16)==0)) or (approval!="1" and fingerprint):
        raise RuntimeError("A reviewed profile requires its exact 16-digit nonzero hexadecimal fingerprint")
    if approval == "1" and (fixture or cellular != "1"):
        raise RuntimeError("Only a cellular product can include a reviewed dial profile")
    enabled = cellular == "1" and not fixture
    return enabled, approval, fingerprint


def setup_boot_sequence(enabled, approval, trial):
    value = os.environ.get("PIXOVUE_EC21J_SETUP_BOOT", "0")
    if not re.fullmatch(r"[0-9]+", value):
        raise RuntimeError("PIXOVUE_EC21J_SETUP_BOOT must be a decimal boot sequence from 0 to 2147483647")
    digits = value.lstrip("0") or "0"
    if len(digits) > 10 or int(digits) > 2147483647:
        raise RuntimeError("PIXOVUE_EC21J_SETUP_BOOT must be a decimal boot sequence from 0 to 2147483647")
    sequence = int(digits)
    if sequence and (not enabled or approval != "1" or trial != "0"):
        raise RuntimeError("EC21-J setup requires a reviewed non-trial cellular build")
    return sequence


def build(project, target, fixture=False, rgb565=False):
    release_version = firmware_version()
    project = ROOT / project
    partition_layout = validate_ota_layout(project / "partitions.csv")
    enabled, approval, fingerprint = cellular_profile(fixture)
    trial = os.environ.get("PIXOVUE_EC21J_TEST_ONLY", "0")
    setup_boot = setup_boot_sequence(enabled, approval, trial)
    bsp = setup()
    if enabled:
        target += "Cellular" + ("Reviewed" if approval == "1" else "")
    if trial == "1":
        target += "Trial"
    output = ROOT / "build" / target
    output.mkdir(parents=True, exist_ok=True)
    lock = relocated_lock(project, output, bsp)
    defaults = [project / "sdkconfig.defaults"]
    if enabled:
        defaults.append(project / "sdkconfig.cellular")
    if rgb565:
        defaults.append(project / "sdkconfig.rgb565")
    defaults_hash = hashlib.sha256(b"\0".join(p.read_bytes() for p in defaults)).hexdigest()
    marker = output / "sdkconfig.defaults.sha256"
    config = output / "sdkconfig"
    if not marker.exists() or marker.read_text().strip() != defaults_hash:
        config.unlink(missing_ok=True)
        marker.write_text(defaults_hash + "\n")
    env = dict(os.environ, PIXOVUE_D1001_BSP=str(bsp), IDF_TARGET=LOCK["target"])
    git_sha = subprocess.check_output(["git", "-c", f"safe.directory={ROOT}", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    upload = os.environ.get("PIXOVUE_DIAGNOSTIC_UPLOAD", "off")
    if upload not in ("off", "fixture", "live") or (upload != "off" and (upload == "fixture") != fixture):
        raise RuntimeError("Diagnostic upload requires an explicit matching build profile")
    command = ["idf.py", "-C", str(project), "-B", str(output),
               "-D", f"PIXOVUE_GIT_SHA={git_sha}", "-D", f"PIXOVUE_DIAGNOSTIC_UPLOAD={upload}",
               "-D", f"PIXOVUE_EC21J_TEST_ONLY={trial}", "-D", f"PIXOVUE_EC21J_SETUP_BOOT={setup_boot}",
               "-D", f"PIXOVUE_EC21J_PROFILE_FINGERPRINT={fingerprint}",
               "-D", f"PIXOVUE_CELLULAR={int(enabled)}", "-D", f"PIXOVUE_EC21J_DIAL_APPROVED={approval}",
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
    if enabled:
        lines = set(config.read_text().splitlines())
        for line in (project / "sdkconfig.cellular").read_text().splitlines():
            name, value = line.split("=")
            if (f"# {name} is not set" if value == "n" else line) not in lines:
                raise RuntimeError(f"Unexpected effective sdkconfig for {name}")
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
    if app_binary.stat().st_size > partition_layout["ota_0"]:
        raise RuntimeError("Firmware binary exceeds the 0x7B0000 ota_0 partition")
    bootloader_binary = output / "bootloader" / "bootloader.bin"
    if not bootloader_binary.is_file() or bootloader_binary.stat().st_size > BOOTLOADER_MAX_SIZE:
        raise RuntimeError("Bootloader exceeds the 0x6000 partition-table boundary")
    image_info = subprocess.check_output(
        [sys.executable, "-m", "esptool", "--chip", "esp32p4", "image_info", "--version", "2", str(app_binary)],
        text=True,
    )
    verify_embedded_app_version(image_info, release_version)
    source_files = [VERSION_FILE, ROOT / "firmware/d1001.lock.json", ROOT / "tools/d1001.py"]
    for directory in ("firmware/pixovue", "firmware/shared", "firmware/platform/d1001", "firmware/D1001/main"):
        source_files.extend(p for p in (ROOT / directory).glob("*") if p.is_file() and not p.name.endswith(".local.hpp"))
    source_files.extend(project / name for name in ("CMakeLists.txt", "sdkconfig.defaults", "sdkconfig.rgb565", "sdkconfig.cellular", "partitions.csv", "dependencies.lock"))
    source_identity = hashlib.sha256()
    for path in sorted(source_files):
        source_identity.update(str(path.relative_to(ROOT)).encode() + b"\0" + hashlib.sha256(path.read_bytes()).digest())
    flash_args = output / "flasher_args.json"
    manifest = {"cellular": enabled, "manual_trial": trial == "1", "setup_boot": setup_boot,
                "dial_profile_reviewed": approval == "1", "profile_fingerprint": fingerprint,
                "diagnostic_upload": upload, "firmware_version": release_version, "ota_layout": "ab-v1", "flash_layout": json.loads(flash_args.read_text()) if flash_args.exists() else None, "target": target, "fixture": fixture, "color_bits": 16 if rgb565 else 24, "revision": LOCK["board_revision"], "idf": LOCK["idf"],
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
        (".gitignore", ".gitignore", ":ro"),
        ("tools/d1001.py", "tools/d1001.py", ":ro"),
        (".board/d1001", ".board/d1001", ""),
        (".board/d1001-ccache", ".board/d1001-ccache", ""),
        ("build", "build", ""),
        (".git", ".git", ":ro"),
    ]
    command = ["docker", "run", "--rm", "-w", "/project", "-e",
               f"D1001_REV={os.environ.get('D1001_REV', 'v1')}",
               "-e", "CCACHE_DIR=/project/.board/d1001-ccache", "-e", "PIXOVUE_DIAGNOSTIC_UPLOAD",
               "-e", "PIXOVUE_CELLULAR", "-e", "PIXOVUE_EC21J_DIAL_APPROVED", "-e", "PIXOVUE_EC21J_PROFILE_FINGERPRINT",
               "-e", "PIXOVUE_EC21J_TEST_ONLY", "-e", "PIXOVUE_EC21J_SETUP_BOOT"]
    for host, container, mode in mounts:
        command.extend(["-v", f"{ROOT / host}:/project/{container}{mode}"])
    # A linked worktree's .git file points to an absolute path. Keep both
    # the common object store and its per-worktree index read-only.
    if (ROOT / ".git").is_file():
        common = subprocess.check_output(
            ["git", "rev-parse", "--path-format=absolute", "--git-common-dir"], cwd=ROOT, text=True
        ).strip()
        command.extend(["-v", f"{common}:{common}:ro"])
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
