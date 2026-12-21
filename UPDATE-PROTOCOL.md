# Casting OS signed sequential updates (Beta 1 development)

## Device behavior

New installations create a 768 MiB FAT32 boot partition with A/B system
slots and a separate ext4 settings/media/update journal partition.
An installed device checks the repository every six hours while idle
in the launcher or Standby, or when you open Launcher → Settings → System
updates (U). Failed background checks retry after 15 minutes when idle.
Live sessions cannot install updates. Automatic installation is enabled
by default in builds containing the auto-update feature; press A on
System updates to toggle it. The preference persists across restarts.
Manual installation is still available and requires confirmation.

Automatic installation waits for a successful boot confirmation, a freshly
verified update plan, an idle Standby screen for at least 60 seconds without
keyboard activity, a network address, and (on battery-equipped machines)
external power. KVMCast remains available during the 30-second visible
warning; pressing any key or starting a connection cancels the countdown
and postpones another attempt for 30 minutes. Active casting, media sharing,
local media playback, Miracast mode, setup, debug and other foreground
apps block unattended installation. Once the warning expires, the receiver
is stopped and the existing signed updater takes over. The device may
restart multiple times. The confirmed list is frozen, then each consecutive
release is installed and trial-booted before the next is attempted. The system keeps media,
settings and Wi-Fi configuration in the separate state partition.

GRUB consumes the trial before booting the new image. If it cannot boot,
restart the machine to return to the last confirmed image. The next
normal boot reports the rollback and stops the chain. An installation hold
is persisted before writing; failure, interruption or rollback stops
unattended retries even after another reboot. A successful manually
confirmed update chain clears the hold. A healthy UI
confirms the slot; this is not a full hardware/performance health test
and does not include an automatic watchdog for hangs. This design does
not protect against storage hardware failure or every possible power
loss during filesystem metadata changes. Back up data.

Alpha installations have the old layout and cannot be upgraded using
this updater. Beta 1 needs a fresh installation (back up first).
Current update granularity is the boot payload (kernel, compressed
initramfs, release identity, optional metadata), not individual files
inside the initramfs. A changed initramfs is replaced as one file.
The firmware/bootloader is not automatically updated by this format.
Updates are limited to 240 MiB target payloads and 64 catalog edges.

## Release identity and trust

Assign each distributed build a unique consecutive integer regardless of
its display label: 1 = 0.7-beta1, 2 = next release, etc. Never rebuild or
replace a published numbered payload; exact previous bytes are required.
Use a new release number for corrections. GitHub release tags are
`v<release-label>`. Devices use a pinned OpenSSH Ed25519 public key and
verify both the catalog and each manifest under namespace
`casting-os-update`. Catalog entries additionally identify the exact ZIP
length and SHA-256. Every retained, changed, added and removed file has
a base/target hash as applicable. Fixed member names, sizes, operations
and consecutive identities are validated before copying the inactive
slot. The updater does not execute commands from update files.

Only a public key is committed as `updates/release.pub`. Generate a
dedicated key on your trusted development computer, for example:

```sh
ssh-keygen -t ed25519 -f ~/casting-os-release -C casting-os-release
```

Use a passphrase-protected key with the local signing commands or a
dedicated unencrypted key for unattended GitHub Actions signing. For
the latter, protect the local private file, keep an offline backup,
and configure an environment called `release` restricted to main with
required review if available. Put the private key in that environment's
secret `CASTING_OS_SIGNING_KEY` through GitHub Settings. Never put the
private key in source, an issue, chat, or an uploaded artifact.
Protect main and restrict workflow changes; anyone able to modify the
trusted signing workflow could potentially use or expose the key.
Missing verification keys disable online updates. A signed older
catalog cannot downgrade an installed sequence but can delay awareness
of newer releases; this version does not provide a freshness service
or automatic key rotation.

## Build and staged release

1. Build using the existing README instructions and pass
   `--release-sequence 1 --release-name 0.7-beta1 --update-public-key updates/release.pub`.
   For each following version increment the sequence and change the label.
   Include the matched experimental driver if this is part of the release.
2. Run `make test-updates`, BIOS/UEFI installation and realistic hardware
   upgrade tests. Resolve license/source-distribution obligations before
   distributing an ISO or boot payload. The production public verification key is pinned in source.
   The matching private key is managed separately by the owner. No signed
   catalog or public release has been activated yet.
3. From **the exact build output used in the ISO**, archive the boot files:
   `python3 scripts/release_sign.py pack build CastingOS-boot-payload.zip`.
   Record SHA-256 of the ISO and archive. Create the correct **draft**
   prerelease in GitHub Releases and attach the ISO and this boot archive.
4. Run Actions → Sign a Casting OS release manually from main with inputs
   `tag` and `previous_tag`. Leave the previous tag empty only for the
   initial release. For later versions, its exact boot archive must
   remain available on the previous release; the previous signed catalog
   must be committed to main. The workflow signs the new edge and the
   extended catalog and attaches them to the draft. It never publishes
   a release and never commits the catalog. GitHub Actions successfully signed and verified the Beta 1 draft using
   the production secret; no catalog has been publicly activated.
5. Review the assets, check the published key fingerprint and verify on
   a disposable installed VM. Publish the prerelease only after review.
   Copy the matching signed `catalog.txt` and `catalog.txt.sig` from that
   release to `updates/` in main in a single commit **after** the release
   asset is available. This activates the catalog for installed devices.
   Never overwrite an already released update ZIP.

The workflow uses the exact previous and next boot archives from
GitHub Releases rather than rebuilding an older version. To sign locally
instead, unzip the boot archives with a trusted tool into dedicated
directories of fixed filenames (or use `release_sign.py sign` with
`--key`, `--pub`, `--new`, `--tag`, `--out`, and for later versions
`--old`, `--previous-tag`, `--catalog updates/catalog.txt`).

## Update ZIP

`manifest.txt`, `manifest.txt.sig` and only changed members under
`files/`. Manifest lines are `CASTING-UPDATE 1`, `from <seq> <label>`,
`to <seq> <label>`, then `<operation> <filename> <old-sha-or-dash>
<new-sha-or-dash> <target-byte-count>`. Operations: keep, add, replace,
delete. Required target: vmlinuz, initramfs.cpio.gz, release. Optional:
metadata.txt. Catalog rows: `<from-seq> <to-seq> <from-label> <to-label>
<asset-basename> <size> <sha256>`, preceded by `CASTING-CATALOG 1`.


## Catalog-bound release warnings (Beta 9 and later)

The old seven-field signed catalog grammar is unchanged. Every release starting
at Beta 9 must publish `warnings.txt` and `warnings.txt.sig` alongside its
catalog. The first line is `CASTING-WARNINGS 1`, the second is `catalog <sha256>`
of the exact catalog bytes, then zero or more strictly ascending
`target-sequence|message` rows. Each sequence must occur in the catalog; one
plain printable ASCII message of at most 110 characters per target is allowed.

Maintain `updates/warnings-source.txt` in source (keep earlier rows for devices
catching up across multiple versions). `scripts/make_warnings.py` creates the asset;
the release job signs it in the existing casting-os-update namespace and verifies it.
No warning row means automatic installation may proceed normally. A Beta 9+
receiver fetches warnings from the latest planned release's fixed HTTPS assets,
verifies signature and catalog binding, and fails closed if unavailable. A
warning for any planned edge requires every warning to be displayed before
the normal confirmation; automatic installation and unreviewed starts are
rejected in the update helper itself. A/B resume freezes the signed warnings
and approval along with the catalog. Older clients cannot see this feature;
an older already-approved chain stops after confirming Beta 9 if more versions
remain, then checks again using the new review mechanism.
