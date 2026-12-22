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
