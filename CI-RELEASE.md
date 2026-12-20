# Beta 1 draft staging with GitHub Actions

The workflow **Build and stage Casting OS Beta 1 (draft only)** builds
sequence 1 from the exact main-branch commit using an isolated official
Debian 13 container. The release environment must contain the owner's
dedicated CASTING_OS_SIGNING_KEY secret matching updates/release.pub.

It runs when the workflow file changes on main, or by manual dispatch.
No pull request, fork, or other branch can run the staging job. It uses
the existing release environment and the same concurrency group as the
manual signing workflow.

The matching 7.3.4+deb13-amd64 kernel and header versions are required:
the build stops rather than silently substituting a different kernel.
Other Debian packages are obtained from signed stable/backports indexes
and their real versions and hashes are recorded. This is a new build,
not necessarily byte-identical to the previous privately tested ISO.

The workflow runs make test-updates and a disposable-disk BIOS/UEFI VM
install and first-boot test on the exact rebuilt ISO. Neither the
signing key nor a GitHub token is passed into the build container.
Nothing is uploaded as a public Actions artifact; the container receives
a separate build checkout, not the pristine signing checkout. After it
exits, signing and draft-only attachment steps run on the host runner.

The draft includes the ISO, canonical boot payload ZIP, BUILD-INPUTS.txt,
BUILD-TESTS.txt, SHA256SUMS and its signature, and the signed empty initial
catalog. The workflow downloads the uploaded assets again, compares their
bytes and verifies the catalog and checksums against the pinned key.

A draft with an unexpected target, published status, or conflicting
existing asset is refused. The workflow does not delete or overwrite
existing assets, publish releases, commit catalog files, or bypass
environment protection. If the package versions become unavailable or a
test fails, inspect the run rather than overriding the failure.

Do not publish the candidate until real-hardware and licensing/source
distribution checks are complete. Only then may the exact reviewed draft
be published and its signed catalog activated in updates/ on main. If
this CI candidate is chosen for publication, its exact boot archive
(not the previous private build) is the base for sequence 2.
