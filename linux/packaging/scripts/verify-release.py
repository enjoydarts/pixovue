#!/usr/bin/env python3
"""Verify a release package before changing the system. Run as an ordinary user."""

import argparse
from datetime import datetime, timezone
from hashlib import file_digest
import json
from pathlib import Path
import re
import subprocess


def require(condition, message):
    if not condition:
        raise ValueError(message)


def version(value):
    require(isinstance(value, str) and re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)", value),
            "invalid Linux version")
    return tuple(map(int, value.split(".")))


def verify_manifest(manifest, package, expected, installed, rollback, now):
    release = manifest.get("version")
    requested = version(expected)
    require(version(release) == requested and manifest.get("tag") == "linux-v" + release,
            "manifest does not match the requested Linux tag")
    require(manifest.get("product") == "linux" and manifest.get("arch") == "amd64",
            "manifest describes a different product or architecture")
    if installed is not None:
        require(version(release) >= version(installed) or rollback, "unapproved downgrade")
    expires = datetime.fromisoformat(manifest["validUntil"])
    created = datetime.fromisoformat(manifest["createdAt"])
    require(created.tzinfo is not None and expires.tzinfo is not None and created <= now < expires,
            "release signature has an invalid validity period")
    expected_name = f"pixovue-linux_{release}_amd64.deb"
    require(package.name == expected_name, "package name does not match the signed release")
    artifacts = [asset for asset in manifest["assets"] if asset["name"] == expected_name]
    require(len(artifacts) == 1, "package entry missing or duplicated in signed manifest")
    asset = artifacts[0]
    with package.open("rb") as data:
        digest = file_digest(data, "sha256").hexdigest()
    require(asset["size"] == package.stat().st_size and asset["sha256"] == digest, "package bytes changed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--public-key", required=True, type=Path)
    parser.add_argument("--manifest", required=True, type=Path)
    parser.add_argument("--signature", required=True, type=Path)
    parser.add_argument("--package", required=True, type=Path)
    parser.add_argument("--expected-version", required=True)
    parser.add_argument("--installed-version")
    parser.add_argument("--reviewed-rollback", action="store_true")
    options = parser.parse_args()
    try:
        require(options.manifest.stat().st_size <= 1_048_576, "manifest exceeds the size limit")
        subprocess.run(["cosign", "verify-blob", "--key", options.public_key,
                        "--signature", options.signature, options.manifest], check=True)
        manifest = json.loads(options.manifest.read_text())
        installed = options.installed_version
        if installed is None:
            result = subprocess.run(["dpkg-query", "--show", "--showformat=${Status}\t${Version}", "pixovue-linux"],
                                    text=True, capture_output=True, check=False)
            package_status, _, current = result.stdout.partition("\t")
            if result.returncode == 0 and package_status == "install ok installed":
                installed = current
        verify_manifest(manifest, options.package, options.expected_version, installed,
                        options.reviewed_rollback, datetime.now(timezone.utc))
        architecture = subprocess.check_output(["dpkg", "--print-architecture"], text=True).strip()
        require(architecture == "amd64", "this device is not amd64")
        actual = [subprocess.check_output(["dpkg-deb", "--field", options.package, field], text=True).strip()
                  for field in ("Package", "Version", "Architecture")]
        require(actual == ["pixovue-linux", options.expected_version, "amd64"],
                "Debian metadata does not match the signed manifest")
    except (OSError, ValueError, KeyError, TypeError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"Release rejected: {error}") from None
    print(f"Verified Pixovue Linux {options.expected_version} package")


if __name__ == "__main__":
    main()
