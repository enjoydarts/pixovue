"""Compare local D1001 build artifacts. Supply the baseline directory first."""

import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import struct
import sys


APP = "pixovue_d1001.bin"
PARTITIONS = "partition_table/partition-table.bin"
SLOT_SIZE = 0x7B0000
WDT_FLAGS = (
    "BOOTLOADER_WDT_ENABLE", "ESP_INT_WDT", "ESP_INT_WDT_CHECK_CPU1",
    "ESP_TASK_WDT_EN", "ESP_TASK_WDT_INIT", "ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0",
    "ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1",
)
WDT_LIMITS = {"BOOTLOADER_WDT_TIME_MS": 9000, "ESP_INT_WDT_TIMEOUT_MS": 300, "ESP_TASK_WDT_TIMEOUT_S": 5}
USB_CONSOLE = ("ESP_CONSOLE_USB_SERIAL_JTAG", "ESP_CONSOLE_USB_SERIAL_JTAG_ENABLED", "USJ_ENABLE_USB_SERIAL_JTAG")
HOSTED = {
    "ESP_HOSTED_SDIO_HOST_INTERFACE": "y", "ESP_HOSTED_SDIO_BUS_WIDTH": "4",
    "ESP_HOSTED_SDIO_PIN_CLK": "11", "ESP_HOSTED_SDIO_PIN_CMD": "6",
    "ESP_HOSTED_SDIO_PIN_D0": "7", "ESP_HOSTED_SDIO_PIN_D1": "8",
    "ESP_HOSTED_SDIO_PIN_D2": "9", "ESP_HOSTED_SDIO_PIN_D3": "10",
    "ESP_HOSTED_SDIO_GPIO_RESET_SLAVE": "13",
}
PPP_FLAGS = ("LWIP_PPP_SUPPORT", "LWIP_PPP_ENABLE_IPV4", "LWIP_PPP_PAP_SUPPORT", "LWIP_PPP_CHAP_SUPPORT")
NETIF_DNS = "LWIP_DNS_SETSERVER_WITH_NETIF"
PARTITION_ENTRY = struct.Struct("<HBBII16sI")


@dataclass
class Build:
    path: Path
    version: str
    idf: str
    cellular: bool
    app_size: int
    slot_size: int
    config: dict[str, str]


def read_sdkconfig(path):
    config = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("CONFIG_"):
            key, _, value = line[7:].partition("=")
            config[key] = value.strip('"')
        elif line.startswith("# CONFIG_") and line.endswith(" is not set"):
            config[line[9:-11]] = "n"
    return config


def read_slots(path):
    data = path.read_bytes()
    if not data or len(data) % PARTITION_ENTRY.size:
        raise ValueError("invalid partition-table length")
    slots = {}
    for magic, kind, subtype, address, size, label, _ in PARTITION_ENTRY.iter_unpack(data):
        if magic in (0xEBEB, 0xFFFF):
            break
        if magic != 0x50AA:
            raise ValueError("invalid partition-table entry")
        name = label.split(b"\0", 1)[0]
        if name in (b"ota_0", b"ota_1"):
            if name in slots:
                raise ValueError("duplicate OTA partition")
            slots[name] = (kind, subtype, address, size)
    if slots != {b"ota_0": (0, 0x10, 0x10000, SLOT_SIZE), b"ota_1": (0, 0x11, 0x800000, SLOT_SIZE)}:
        raise ValueError("OTA slots differ from the D1001 ab-v1 layout")
    return min(slot[3] for slot in slots.values())


def read_build(path):
    manifest = json.loads((path / "manifest.json").read_text(encoding="utf-8"))
    app_size = manifest["artifacts"][APP]["bytes"]
    if type(app_size) is not int or app_size <= 0:
        raise ValueError("invalid manifest application size")
    if (path / APP).stat().st_size != app_size:
        raise ValueError("manifest application size differs from the binary")
    if manifest["ota_layout"] != "ab-v1":
        raise ValueError("expected the D1001 ab-v1 OTA layout")
    version = manifest["firmware_version"]
    idf = manifest["idf"]
    cellular = manifest.get("cellular", False)
    if not isinstance(version, str) or not isinstance(idf, str) or type(cellular) is not bool:
        raise ValueError("invalid manifest version or cellular field")
    return Build(path, version, idf, cellular, app_size, read_slots(path / PARTITIONS),
                 read_sdkconfig(path / "sdkconfig"))


def check_build(build, baseline):
    cfg = build.config
    expected = {**HOSTED, **dict.fromkeys(WDT_FLAGS + USB_CONSOLE, "y"), "IDF_TARGET": "esp32p4"}
    expected["LWIP_PPP_SUPPORT"] = expected[NETIF_DNS] = "y" if build.cellular else "n"
    if build.cellular:
        expected.update(dict.fromkeys(PPP_FLAGS, "y"))
        expected["LWIP_PPP_ENABLE_IPV6"] = "n"
    for key, value in expected.items():
        if cfg.get(key) != value:
            yield f"CONFIG_{key} must be {value}"
    if build.idf != "5.4.2":
        yield "manifest must use ESP-IDF 5.4.2"
    if build.app_size > build.slot_size:
        yield "application exceeds OTA slot"
    for key, maximum in WDT_LIMITS.items():
        before = baseline.config.get(key, "")
        if before.isdecimal() and int(before) > 0:
            maximum = min(int(before), maximum)
        value = cfg.get(key, "")
        if not value.isdecimal() or not 0 < int(value) <= maximum:
            yield f"CONFIG_{key} must be in 1–{maximum} (baseline watchdog limit)"
    for key in ("ESP_TASK_WDT_PANIC", "BOOTLOADER_WDT_DISABLE_IN_USER_CODE"):
        if cfg.get(key) not in ("y", "n") or (baseline.config.get(key) == "y" and cfg.get(key) != "y"):
            yield f"CONFIG_{key} is missing or weakened relative to baseline"


def print_table(builds):
    print("| Build (baseline first) | Firmware / IDF | App B (delta) | Slot B / free B | WDT boot / int / task | Console | PPP | DNS |")
    print("|---|---|---:|---:|---|---|---|---|")
    for build in builds:
        config = build.config
        def get(key):
            return config.get(key, "?")

        flags = ("BOOTLOADER_WDT_ENABLE", "ESP_INT_WDT", "ESP_TASK_WDT_EN")
        durations = [f"{get(flag)} {get(key)}{unit}" for flag, key, unit in zip(flags, WDT_LIMITS, ("ms", "ms", "s"))]
        wdt = " / ".join(durations) + f" (panic {get('ESP_TASK_WDT_PANIC')})"
        console = "USB Serial/JTAG" if all(get(key) == "y" for key in USB_CONSOLE) else "other/incomplete"
        ppp = "IPv4 PAP/CHAP" if all(get(key) == "y" for key in PPP_FLAGS) else get("LWIP_PPP_SUPPORT")
        dns = ("per netif" if get(NETIF_DNS) == "y" else "global" if get(NETIF_DNS) == "n" else "?")
        dns += f" ({get('LWIP_DNS_MAX_SERVERS')} servers)"
        delta = build.app_size - builds[0].app_size
        label = str(build.path).replace("|", r"\|")
        print(f"| {label} | {build.version} / {build.idf} | {build.app_size:,} ({delta:+,}) | "
              f"{build.slot_size:,} / {build.slot_size - build.app_size:,} | {wdt} | {console} | {ppp} | {dns} |")
    print()
    print("Heap, largest DMA block, and task stack high-water marks require an on-device H01 run.")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("builds", type=Path, nargs="+")
    args = parser.parse_args(argv)
    builds = []
    for path in args.builds:
        try:
            builds.append(read_build(path))
        except (OSError, ValueError, KeyError, TypeError, AttributeError) as error:
            print(f"{path}: {error}", file=sys.stderr)
            return 1
    print_table(builds)
    errors = [(build.path, error) for build in builds for error in check_build(build, builds[0])]
    for path, error in errors:
        print(f"{path}: {error}", file=sys.stderr)
    if errors:
        return 1
    print("Verified WDT flags and limits, hosted SDIO pins, USB Serial/JTAG, and PPP/DNS configuration.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
