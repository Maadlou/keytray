# Releasing Keytray

A `v*` tag builds the app on GitHub and publishes a disk image and a ZIP for Macs with Apple silicon, and their checksums. Trial builds also make a ZIP for 64-bit Windows.

1. Set `version` in [package.blood](../package.blood), and the same version in `serve_mcp` in [src/agent.blood](../src/agent.blood).
2. Add a `## X.Y.Z` section at the top of [CHANGELOG.md](../CHANGELOG.md). It becomes the release notes.
3. Commit, push to `main` and wait for the check to pass.
4. Tag that commit and push the tag:

   ```sh
   git tag v0.2.0
   git push origin v0.2.0
   ```

The [release workflow](../.github/workflows/release.yml) stops if the tag isn't on `main`, or if the version or changelog doesn't match it.

## Try a build first

Run the workflow by hand from the Actions tab, or with `gh workflow run release.yml`. It keeps the files with the run for 14 days and publishes nothing.

On a Mac, `scripts/bundle.sh && scripts/package.sh` makes the same files in `build/release`. It needs Python 3.11 or later, which is newer than the one that comes with Apple's tools. On Windows, run `pwsh -File scripts/win/bundle.ps1 -Package` in an x64 Native Tools prompt.

[scripts/disk-image.py](../scripts/disk-image.py) lays out the window of the disk image. Its picture, `assets/dmg/background.tiff`, has a cut-out for each icon, so the places in the script belong to it. After you change either, open the finished disk image in Finder. An empty window means Finder didn't find the picture.

Releases are Mac only for now. Before the first Windows release, try the extracted ZIP on a Windows PC with a Creator Micro V1. Start with `KEYTRAY_PAD=read` and check that Keytray reads the right keys and saves a backup. Quit Keytray, clear that variable and reopen the app. Change one key, put it on the pad and check the result after reconnecting it. Restore the backup and check the keys and dials again. Then let the `windows` job in the release workflow run for tags, and have `publish` wait for it and download its files.

## Signing

Mac builds are ad hoc signed and not notarized, so people have to allow the app in System Settings, Privacy & Security, the first time they open it. Fixing that takes a paid Apple Developer account and a Developer ID certificate.

The Windows program is unsigned, so SmartScreen may warn about it.
