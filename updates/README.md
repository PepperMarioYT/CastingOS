# Update catalog

See [UPDATE-PROTOCOL.md](../UPDATE-PROTOCOL.md). The release operator
commits the Ed25519 **public** key as release.pub, then publishes
catalog.txt and catalog.txt.sig together after adding each verified
release's update ZIP to GitHub Releases. Never commit the private
signing key. Devices verify both the signed catalog and each package
using the pinned public key; without a key online updating is disabled.
