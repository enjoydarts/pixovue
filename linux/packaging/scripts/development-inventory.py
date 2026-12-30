#!/usr/bin/env python3
"""Inventory direct dependencies on a disposable Ubuntu package-test system."""
from datetime import datetime, timezone
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import sys


def write(file, doc):
    file.write_text(json.dumps(doc, indent=2, sort_keys=True) + "\n")


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def asset(path):
    return {"name": path.name, "size": path.stat().st_size, "sha256": sha256(path.read_bytes()).hexdigest()}


def main(package, commit):
    if not re.fullmatch("[a-f0-9]{40}", commit):
        raise ValueError("source commit required")
    version = output("dpkg-deb", "-f", package, "Version")
    if package.name != f"pixovue-linux_{version}_amd64.deb" or output("dpkg-deb", "-f", package, "Architecture") != "amd64":
        raise ValueError("unexpected development package")
    filename = f"pixovue-linux-{version}"
    directory = package.parent
    sbom = directory / f"{filename}-sbom.spdx.json"
    manifest = directory / f"{filename}-manifest.json"
    stamp = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    root = "SPDXRef-PixovueLinux"
    common = {"downloadLocation": "NOASSERTION", "filesAnalyzed": False,
              "copyrightText": "NOASSERTION", "licenseConcluded": "NOASSERTION",
              "licenseDeclared": "NOASSERTION"}
    packages = [common | {"name": "pixovue-linux", "SPDXID": root, "versionInfo": version,
                          "checksums": [{"algorithm": "SHA256", "checksumValue": asset(package)["sha256"]}]}]
    relations = []
    for number, spec in enumerate(output("dpkg-deb", "-f", package, "Depends").split(",")):
        name = spec.split()[0]
        actual = output("dpkg-query", "-W", "-f=" + chr(36) + "{Version}", name)
        key = f"SPDXRef-runtime-{number}"
        packages.append(common | {"name": name, "SPDXID": key, "versionInfo": actual})
        relations.append({"spdxElementId": root, "relationshipType": "DEPENDS_ON", "relatedSpdxElement": key})
    write(sbom, {"spdxVersion": "SPDX-2.3", "dataLicense": "CC0-1.0", "SPDXID": "SPDXRef-DOCUMENT",
                 "name": filename + " direct runtime dependencies", "documentDescribes": [root],
                 "documentNamespace": "https://github.com/enjoydarts/pixovue/spdx/" + commit + "/" + asset(package)["sha256"],
                 "creationInfo": {"created": stamp, "creators": ["Tool: pixovue-development-inventory"]},
                 "packages": packages, "relationships": relations})
    write(manifest, {"product": "linux", "arch": "amd64", "version": version, "commit": commit,
                     "channel": "development", "signature": {"scheme": "unsigned-development"},
                     "schemas": {"ipc": 1, "state": 1, "ledger": 1}, "createdAt": stamp,
                     "assets": [asset(package), asset(sbom)]})
    (directory / "SHA256SUMS.txt").write_text("".join(
        asset(p)["sha256"] + "  " + p.name + "\n" for p in (package, sbom, manifest)))


if __name__ == "__main__":
    main(Path(sys.argv[1]), sys.argv[2])
