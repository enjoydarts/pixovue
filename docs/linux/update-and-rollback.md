# Update and rollback

Linux versions come from `linux/VERSION` and use `linux-vX.Y.Z`. The Linux
publication workflow downloads the package from the successful run for that
exact tag, verifies that the commit is reachable from main, and publishes with
`--latest=false`. D1001 continues to use its own firmware archive, OTA index
and root version.

Before applying an authorized release, verify the manifest with a trusted
Linux release key obtained through an operator-approved channel. Compare every
artifact's checksum and package metadata with the signed manifest. A digest
copied alongside an unsigned package only checks transfer integrity. Check the
version, architecture, database schema and source revision before replacing
an installed package.

```sh
python3 linux/packaging/scripts/verify-release.py \
  --public-key /path/to/trusted-linux-release.pub \
  --manifest pixovue-linux-0.1.0-manifest.json \
  --signature pixovue-linux-0.1.0-manifest.json.sig \
  --package pixovue-linux_0.1.0_amd64.deb --expected-version 0.1.0
```

The verifier checks the signed SHA-256 and size, target version, validity
window and actual Debian metadata. Pass the installed version explicitly
for an update. The release window is 180 days from signing. Request a
reviewed rollback by adding `--installed-version VERSION --reviewed-rollback`.
Before updating a configured service,
check for active alerts. Create the maintenance marker and arrange a service
window. Back up configuration and SQLite using SQLite's backup command or
stop Core and take a consistent copy of the database and associated WAL.
Keep credentials out of the release archive and store backups securely.

Install the verified package, start Core and the user target, confirm their
health, then remove the marker. For a rollback, use the previously verified
package with the explicitly selected version. Stop and preserve the newer
database if the older package cannot open its schema. Use the matching
pre-update backup when recovery actually requires restoration. Preserve the
notification ledger data and treat uncertain delivery as uncertain.

The Worker dispatch is independent. Its protected prepare step can upload a
candidate without moving traffic. Promotion checks the exact main SHA,
prepared version, active version and binding inventory. The Worker path only
promotes compatible code changes. A schema or binding change requires its own
staging, backup and approval process.
