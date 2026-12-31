# Releasing Keytray

A `v*` tag builds the app on GitHub and publishes a disk image, a ZIP and their checksums. The builds are for Apple silicon.

1. Set `version` in [package.blood](../package.blood).
2. Add a `## X.Y.Z` section at the top of [CHANGELOG.md](../CHANGELOG.md). It becomes the release notes.
3. Commit, push to `main` and wait for the check to pass.
4. Tag that commit and push the tag:

   ```sh
   git tag v0.1.0
   git push origin v0.1.0
   ```

The [release workflow](../.github/workflows/release.yml) stops if the tag isn't on `main`, or if the version or changelog doesn't match it.

## Try a build first

Run the workflow by hand from the Actions tab, or with `gh workflow run release.yml`. It keeps the files with the run for 14 days and publishes nothing.

On a Mac, `scripts/bundle.sh && scripts/package.sh` makes the same files in `build/release`.

## Signing

Release builds are ad hoc signed and not notarized, so people have to allow the app in System Settings, Privacy & Security, the first time they open it. Fixing that takes a paid Apple Developer account and a Developer ID certificate.
