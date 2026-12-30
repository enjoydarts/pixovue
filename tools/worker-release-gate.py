#!/usr/bin/env python3
"""Prepare or promote a reviewed code-only Pixovue Worker release."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import time
from urllib.parse import urlsplit
from uuid import UUID

ROOT = Path(__file__).resolve().parents[1]
SERVER = ROOT / "server"
WORKER = "pixovue-ambient-api"
CLI = SERVER / "node_modules/.bin/cf"


def fail(reason):
    raise SystemExit(reason)


def version_id(value):
    try:
        return str(UUID(value)) == value
    except (ValueError, TypeError, AttributeError):
        return False


def cf(*arguments, environment=None, parse=True):
    result = subprocess.run(
        [str(CLI), *arguments, "--quiet"], cwd=SERVER, env=environment,
        capture_output=True, text=True, check=False, timeout=600,
    )
    if result.returncode:
        # The command output may contain vars from the protected config.
        fail("Cloudflare command failed: " + " ".join(arguments[:3]))
    if not parse:
        return None
    try:
        return json.loads(result.stdout)
    except json.JSONDecodeError:
        fail("Cloudflare returned an invalid response")


def read_deployment(expected):
    data = cf("workers", "deployments", "list", "--worker", WORKER)
    records = data.get("deployments", [])
    if not records:
        fail("Worker must have an existing deployment")
    current = max(records, key=lambda item: item.get("created_on", ""))
    if current.get("versions") != [{"version_id": expected, "percentage": 100}]:
        fail("Expected one active Worker version at 100%; re-review the current deployment")
    return current["id"]


def get_version(identifier):
    result = cf("workers", "versions", "get", identifier, "--worker", WORKER)
    if result.get("id") != identifier:
        fail("Worker version did not match the reviewed version")
    return result


def assert_parity(before, proposed):
    def bindings(version):
        value = version.get("bindings")
        if not isinstance(value, list) or not value:
            fail("Cloudflare did not return the binding inventory")
        return sorted(value, key=lambda item: item["name"])
    if bindings(before) != bindings(proposed):
        fail("Binding inventory changed. Review binding and schema changes separately")
    for key in ("compatibility_date", "compatibility_flags", "usage_model", "env"):
        if before.get(key) != proposed.get(key):
            fail(f"Worker settings changed ({key}); a code-only promotion cannot proceed")


def build_environment():
    source_config = (SERVER / "cloudflare.config.ts").read_text()
    approved_names = set(re.findall(r"process\.env\.([A-Z][A-Z0-9_]*)", source_config))
    try:
        values = json.loads(os.environ["PIXOVUE_REVIEWED_WORKER_CONFIG"])
    except (KeyError, json.JSONDecodeError):
        fail("Configure the environment's reviewed Worker settings JSON first")
    if not isinstance(values, dict) or not all(k in approved_names and isinstance(v, str) for k, v in values.items()):
        fail("Worker settings must contain only recognized string configuration values")
    if not version_id(values.get("PIXOVUE_D1_ID")) or not values.get("PIXOVUE_PROVIDERS"):
        fail("A reviewed environment database and provider list are required")
    return {key: value for key, value in os.environ.items() if key not in approved_names} | values


def candidate_by_tag(tag):
    for _ in range(6):
        response = cf("workers", "versions", "list", "--worker", WORKER, "--per-page", "20")
        items = response if isinstance(response, list) else response.get("items", [])
        matches = [item["id"] for item in items if
                   item.get("annotations", {}).get("workers/tag") == tag and version_id(item.get("id"))]
        if len(matches) == 1:
            return matches[0]
        if len(matches) > 1:
            fail("Candidate tag is ambiguous")
        time.sleep(5)
    fail("Cloudflare did not return the candidate version ID")


def smoke():
    target = os.environ.get("PIXOVUE_WORKER_HEALTH_URL", "")
    parsed = urlsplit(target)
    if parsed.scheme != "https" or not parsed.hostname or parsed.path != "/healthz" or parsed.username or parsed.query or parsed.fragment:
        fail("Configure the reviewed HTTPS healthz URL for this environment")
    result = subprocess.run(["curl", "--silent", "--show-error", "--fail", "--max-time", "15", target],
                            capture_output=True, text=True, check=False, timeout=17)
    if result.returncode or json.loads(result.stdout).get("status") != "ok":
        fail("Worker health check failed. Inspect the deployment before attempting another promotion")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phase", choices=("prepare", "promote"))
    parser.add_argument("--active", required=True)
    parser.add_argument("--candidate")
    parser.add_argument("--commit", required=True)
    parser.add_argument("--run-id", required=True)
    args = parser.parse_args()
    if not version_id(args.active) or not re.fullmatch("[0-9a-f]{40}", args.commit) or not args.run_id.isdecimal():
        fail("Specify the reviewed version, full commit SHA and numeric run ID")
    tag = f"pixovue-{args.commit}-{args.run_id}"
    active_deployment = read_deployment(args.active)
    current = get_version(args.active)
    if args.phase == "prepare":
        command = ("workers", "versions", "create", "--mode", "live", "--worker", WORKER, "--tag", tag)
        environment = build_environment()
        cf(*command, "--dry-run", environment=environment, parse=False)
        cf(*command, environment=environment, parse=False)
        candidate = candidate_by_tag(tag)
    else:
        candidate = args.candidate
        if not version_id(candidate) or candidate == args.active:
            fail("Specify the prepared Worker version ID")
    proposed = get_version(candidate)
    if proposed.get("annotations", {}).get("workers/tag") != tag:
        fail("Candidate does not belong to the reviewed commit and prepare run")
    assert_parity(current, proposed)
    record = {"commit": args.commit, "activeVersion": args.active, "activeDeployment": active_deployment,
              "candidateVersion": candidate, "previewRunId": args.run_id}
    if args.phase == "promote":
        smoke()
        versions = json.dumps([{"version_id": candidate, "percentage": 100}])
        operation = ("workers", "deployments", "create", "--worker", WORKER, "--strategy", "percentage",
                     "--versions", versions)
        cf(*operation, "--dry-run", parse=False)
        if read_deployment(args.active) != active_deployment:
            fail("Deployment changed since review; stopping")
        record["newDeployment"] = cf(*operation)["id"]
        read_deployment(candidate)
        smoke()
    print(json.dumps(record, sort_keys=True))


if __name__ == "__main__":
    main()
