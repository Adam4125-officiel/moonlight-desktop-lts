# Build and release

Builds run on GitHub Actions (Windows). `scripts/build-arch.bat` builds one architecture;
`scripts/generate-bundle.bat` needs both x64 and arm64.

## Version mapping

`app/version.txt` holds the full version (`1.0.0-rc.1`). Windows Installer only compares three numbers, so the MSI gets
`MAJOR.MINOR.(PATCH*100 + N)`, where `N` is the RC number and stable is `99`:

| Version | MSI |
|---|---|
| `1.0.0-rc.1` | `1.0.1` |
| `1.0.0` | `1.0.99` |
| `1.0.1-rc.1` | `1.0.101` |
| `1.0.1` | `1.0.199` |

RC numbers therefore stop at 98. The updater compares the real versions, never the MSI number.

`scripts/lts/msi-version.ps1` implements this for `app/app.pro`; any other format fails the build.

## CI

`.github/workflows/lts-windows.yml` runs on PRs, on `master` and on `v*` tags:

- `build`: version mapping tests, x64 and ARM64 packages, installer, and a check that upstream's update URL isn't in the
  exe. A tag must equal `v` + `version.txt`. Leave `CI_VERSION` unset: it changes file names and disables portable mode.
- `coexistence`: installs official Moonlight, then ours, uninstalls ours, and compares everything that belongs to the
  official install (`scripts/lts/test-coexistence.ps1`). It also starts the app and requires a window, a finished update check
  and no QML errors. x64 only.
- `upgrade`: updates the newest published release with a lower version to the installer of the same run
  (`scripts/lts/test-upgrade.ps1`): custom folder and settings kept, going back refused. `select-upgrade-release.ps1`
  chooses the release, and its signature is verified before it runs. Nothing is tested if the version is already
  published or nothing is older; on tags it always tests, and `sign` needs it. x64 only.
- On tags: `sign` (environment `release`, waits for the owner) and `publish`.

`setup-deps.ps1` pins the SHA-256 of the prebuilt dependencies. A new `$Tag` needs new hashes.

`scripts/lts/collect-release.ps1` copies the packages to `build/release` under their release names and writes
`SHA256SUMS.txt`.
