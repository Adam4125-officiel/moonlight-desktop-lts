# Signed updater

Status: implemented and reviewed (PR #12). CI starts the real app and updates it while it runs. Still unproven: the sign and
publish jobs, a real administrator prompt, and an update started from inside the app.

## Behavior

- One check per app start, and one per week while the app stays open (never during a stream; one day after a failed check), over HTTPS, to the GitHub releases API of this repo. Failures are logged and otherwise silent.
- A newer version shows upstream's update button in the toolbar. Nothing is downloaded or installed until the user
  clicks it and confirms. Nothing pops up by itself, so a stream is never interrupted.
- After confirmation: download with progress and cancel, verify, Windows asks for administrator rights, Moonlight closes,
  the installer shows its progress. The user opens Moonlight again afterwards.
- Any failure (offline, bad signature, cancelled, administrator prompt declined) leaves the current install alone,
  keeps the app open and says what happened.
- **Channel follows the installed version:** a stable install is offered stable versions only; an RC install is offered
  newer RCs and stable versions. There is no setting.
- Self-install only when the running exe is inside the install folder recorded by the installer. Everything else
  (portable, copied folders, builds without embedded keys) only opens the release page.
- An update keeps a custom install folder. The installer records it in `HKLM\Software\Moonlight Desktop LTS`,
  value `InstallFolder` (`REG_SZ`, 64-bit view, trailing `\`), and reads it back. Compare canonical paths,
  case-insensitively, on folder boundaries.

## Trust

- Ed25519 over these exact ASCII bytes, each line ending in `\n`:

  ```
  moonlight-desktop-lts-update-sig-v1
  sha256=<64 lowercase hex, SHA-256 of the installer>
  version=<X.Y.Z or X.Y.Z-rc.N>
  channel=<stable|rc>
  ```

- The signature file has 1 to 4 lines, each 128 lowercase hex characters and `\n`. One valid signature by a trusted key is
  enough. Same scheme as apollo-lts, but other keys and another
  prefix, so a file signed for one project never passes in the other.
- The app computes the hash itself, takes the version from the strictly parsed tag, and derives the channel from the
  version. GitHub's pre-release flag, file names, release text and `SHA256SUMS.txt` are not trusted.
- Two embedded public keys: primary (CI, `release` environment, owner approval) and recovery (offline, owner only).
  Either is accepted. An empty, malformed or weak key is never accepted. Both keys come with a proof that the owner
  holds the private half (`scripts/lts/keys/`); builds fail if a proof is wrong, and tag builds fail while a key is missing.

## Rules for the implementation

- Strict tags only: `vX.Y.Z` or `vX.Y.Z-rc.N`, no leading zeros, N from 1 to 98, bounded number size. Highest eligible
  version wins, whatever order the API returns. Never offer the same or a lower version. Skip drafts.
- A release needs exactly one installer and one signature with the expected names, under this repo's
  `releases/download/` URL. HTTPS only, including redirects:
  first request to `api.github.com` or `github.com`, redirects only to GitHub's own hosts. Size caps: API reply 4 MB, signature 1 KB, installer 300 MB.
  Stalled transfers time out.
- Download into a new randomly named directory under the user's temp folder, not the app data folder: the MSI deletes that
  one when the old version is removed.
- **Verify what runs:** open the finished file with a handle that denies writing and deleting, hash through that handle,
  check the signature, and keep the handle open until the installer has started. Reject reparse points.
- Start the installer by absolute path with `ShellExecuteEx` and the `runas` verb, arguments `/passive /norestart`.
  Starting it elevated also makes the installer unpack into a folder other programs of the user can't write to.
- Quit only after the installer process has started. Refuse to install while a stream is active, checked again right before
  starting, or while another instance of our exe is running (it could be streaming).
- Release text is never rendered as HTML. Links only go to this repo's release page.

## Limits

- Doesn't protect against a takeover of the owner's GitHub account, or malware already running as administrator.
- No Authenticode signature: Windows shows "unknown publisher" in the administrator prompt.
- Networks that need a proxy can't update: Moonlight disables proxies.
- The recovery key only works while a valid primary key is embedded.
- Smart App Control may block the unsigned installer.
- No automatic rollback. The installer refuses downgrades (exit code 1638), so going back means uninstalling first.

## Release assets (frozen at `v1.0.0-rc.1`)

`MoonlightDesktopLTS-Setup-<version>.exe`, the same name plus `.sig`, `MoonlightDesktopLTS-Portable-x64-<version>.zip`,
`MoonlightDesktopLTS-Portable-arm64-<version>.zip`, `SHA256SUMS.txt`.

## Pipeline

Tag → build, coexistence and upgrade tests (no secrets) → `sign` (environment `release`, waits for the owner; refuses unless the
key matches the embedded primary key; executes nothing from the artifact) → `publish` (verifies the signature again; `-rc.N`
becomes a pre-release).

## Work split

1. Core, new files only: versions, release selection, signature, download client, signing script, unit tests.
2. Integration, after the identity PR is merged: build files, toolbar hook, verify-and-launch on Windows, install folder
   record, release pipeline, unit tests on the Windows runner against the shipped OpenSSL.
3. Review by an agent that wrote none of it.
4. Upgrade test in CI, from a throwaway `1.0.0-rc.2` branch: install rc.1 into a custom folder, plant settings, update with
   `/passive /norestart`; same folder, new file version, one uninstall entry, settings kept, official Moonlight
   unchanged, and rc.1 over rc.2 refused. **Passed 2026-12-22** (`scripts/lts/test-upgrade.ps1`). The app data folder
   (caches only) doesn't survive an update.

## Keys

**First setup.** The owner runs `scripts/lts/setup-keys.sh` on their own PC and sends only `public-keys.txt`. Then
`scripts/lts/release.sh import-keys public-keys.txt`, and commit `updatepubkeys.h` and `scripts/lts/keys/`.

**Replacing the primary key** (lost, stolen or retired):

1. Owner: `setup-keys.sh NEWFOLDER --only primary`, then replace the secret `UPDATE_SIGNING_KEY`.
2. `release.sh import-keys FILE --rotate`, commit, release. `publish` leaves the release as a draft, because older versions
   trust only the old keys.
3. Owner, for this **and every later release**, on the draft's installer and `.sig`:
   `sign-release.sh sign --append --key recovery-private.pem --installer X.exe --version V --out X.exe.sig`
4. `gh release upload vV X.exe.sig --clobber`, download all assets to DIR, run `release.sh check-files DIR V --signed` and
   `release.sh check-old-versions DIR V`, then `gh release edit vV --draft=false`.

If both keys are lost, everyone has to install one version by hand.
