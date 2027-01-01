# Update and rollback

Linux versions come from `linux/VERSION` and use `linux-vX.Y.Z`. The Linux
publication workflow downloads the package from the successful run for that
exact tag, verifies that the commit is reachable from main, and publishes with
`--latest=false`. D1001 continues to use its own firmware archive, OTA index
and root version.

Pixovue Linux uses Cosign 3 with a Sigstore bundle in the detached `.json.sig`
file. Use [Cosign 3](https://docs.sigstore.dev/cosign/signing/signing_with_blobs/) for verification.
The [public key](keys/linux-release.pub) is a reference copy. Confirm its
DER SubjectPublicKeyInfo SHA-256 fingerprint against an independent record
from the release operator before trusting the key. For a key rotation,
confirm the replacement through the same channel before updating the pin.
Keep the old key for verification of the previous release only.

```sh
openssl pkey -pubin -in linux-release.pub -outform DER | sha256sum
```

Before applying an authorized release, verify the manifest with a trusted
Linux release key obtained through an operator-approved channel. Compare every
artifact's checksum and package metadata with the signed manifest. A digest
copied alongside an unsigned package only checks transfer integrity. Check the
version, architecture, database schema and source revision before replacing
an installed package.

```sh
python3 linux/packaging/scripts/verify-release.py \
  --public-key /path/to/trusted-linux-release.pub \
  --manifest pixovue-linux-0.1.2-manifest.json \
  --signature pixovue-linux-0.1.2-manifest.json.sig \
  --package pixovue-linux_0.1.2_amd64.deb --expected-version 0.1.2
```

The verifier checks the signed SHA-256 and size, target version, validity
window and actual Debian metadata. Pass the installed version explicitly
for an update. The release window is 180 days from signing. Request a
reviewed rollback by adding `--installed-version VERSION --reviewed-rollback`.
Provision Cosign on the administrator path and a trusted, root-owned public key
at /etc/pixovue/linux-release.pub. Keep the current and new release in two
directories, each with the .deb, signed manifest and detached .sig.
Use the following command to check the update on an enrolled installation.

```sh
sudo pixovue-update --version 0.1.2 --release /srv/pixovue/0.1.2 --previous /srv/pixovue/0.1.1
```

Append --apply only during an approved interruption. The script verifies
both releases and their schema versions, checks disk space, takes a lock,
runs dpkg in dry-run mode and checks local service health. An active alert,
a reception gap, pending delivery, a failing ledger, maintenance markers
or repeated service restarts block the change. Leave the physical session
active for the supervised update.

A root-only backup under /var/lib/pixovue-update contains consistent SQLite
copies and the service configuration. The script stops the user target and
Core, installs the package, reloads both managers and checks the running
version, IPC, display, audio and database. It restores the previous signed
package on failure. Both binaries must accept the same state and ledger
schemas. The rollback retains the newest notification ledger to avoid
replaying old events. A failed version is blocked until an operator has
reviewed it.

After a power interruption inspect /var/lib/pixovue-update/status, dpkg
--audit and both sets of journal entries. Keep the physical operator
informed that delivery may be unavailable. Finish package configuration
or explicitly reinstall the verified previous package under supervision.
Back up current state first. Never silently restore an older ledger or
replace a database of an unknown version. A broken package manager or
incompatible schema requires manual recovery.

## Independent publication

Verify Linux CI and the device acceptance record on the intended commit.
The release workflow requires a matching existing Linux tag and successful tag
run. A protected linux-release environment supplies the approval, release
key and identity. The workflow signs the manifest after Syft generates the
SBOM and verifies the signed artifact. The unsigned development inventory
only lists direct test-system dependencies. It cannot authorize an update.

Firmware and Linux publication share the pixovue-firmware-release concurrency
group. After concurrent runs, inspect each tag for a cancelled pending job or
a missing release, then rerun the missing publication after review. Never
overwrite a published tag. The job downloads the latest D1001 OTA manifest
before and after Linux publication and compares both bytes and tag. If they
differ, stop publication work and have the authorized firmware operator
review the intended latest release. Manual edits in GitHub can bypass CI.

The Worker dispatch is independent. Its protected prepare step can upload a
candidate without moving traffic. Promotion checks the exact main SHA,
prepared version, active version and binding inventory. The Worker path only
promotes compatible code changes. A schema or binding change requires its own
staging, backup and approval process.
