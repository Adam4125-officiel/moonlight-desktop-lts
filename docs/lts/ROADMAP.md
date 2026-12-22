# Roadmap

Keep this accurate enough for a cold restart.

| Step | Goal | Status |
|---|---|---|
| 1 | Repos, rules, docs | done (2026-12-22) |
| 2 | Own identity, green Windows build, installs next to official Moonlight | done (2026-12-22, PR #1). App never launched by a human yet |
| 3 | Signed updater, then `v1.0.0-rc.1` (**first milestone**) | done: `v1.0.0-rc.1` published 2026-12-22, signature verified independently. Owner test passed 2026-12-22 |
| 4 | Apollo features, one at a time: capability detection; virtual display + scale factor; server commands; OTP pairing; clipboard sync (off by default) | |
| 5 | Scheduled check for upstream tags, advisories and `moonlight-qt-deps` releases that opens an issue | done (2026-12-22, PR #3) |
| 6 | User wiki: install, updating, pairing, features and permissions, troubleshooting | |

**Done when** `v1.0.0` stable is published: installs beside official Moonlight, streams from Apollo LTS and stock
Sunshine, has the step 4 features, updated itself from one RC to the next, rejected a badly signed update, and the owner
confirmed it works.

## Current state

- Base: moonlight-qt `14fddddf` (2026-12-21); protocol library `97dd7dd7` (what that commit pins).
- `.gitmodules` still points to upstream's protocol library. Switch the URL and pointer together when our first change
  to `moonlight-desktop-lts-common-c` lands (step 4, server commands).
- Upstream's CI workflows are manual-only here.

## Branches in progress (2026-12-22)

| Branch | What | Merge |
|---|---|---|
| `feat/apollo-capabilities` (PR #5, draft) | Step 4: detection, virtual display + scale factor. Reviewed, CI green | after rc.1 |
| `feat/server-commands` (PR #11, draft) | Step 4: in-stream command list. Built on PR #5, switches the protocol library to ours. Reviewed | after PR #5 |
| `feat/otp-pairing` (PR #4, draft) | Step 4: OTP pairing. Reviewed twice, CI green | after PR #5 |
| `feat/clipboard-sync` (PR #14, draft) | Step 4: clipboard sync, on top of PR #11. CI green, not reviewed yet | after PR #11, after review |

The wiki is online (without the step 4 features). Not started: running all unit test suites in `tests/lts/` in CI (`run-unit-tests.bat` runs the updater's).

## Frozen since the first public build (`v1.0.0-rc.1`)

Never change these: organization name, registry key, AppData path, both `UpgradeCode`s, install folder,
product and firewall rule names, version mapping, release asset names, signature message prefix, `.sig` format (1 to 4 lines), public keys, repository and account name (the updater refuses
GitHub's rename redirects), log file prefix `MoonlightLTS-`,
install folder record (`FEATURE-updater.md`).

## Next

**`v1.0.0-rc.2`: the step 4 features, and the first update from inside the app.**

1. Clipboard sync: independent review (running), fixes.
2. Merge PR #5, #11, #4, #14 in this order, each with green CI. All are up to date with master as of 2026-12-22.
3. `ci/all-unit-tests`: every suite in `tests/lts/` runs on Windows.
4. `version.txt`, changelog, `test-upgrade.ps1` with the published rc.1 as the old version, wiki pages for the Apollo features.
5. Tag; the owner approves, then runs `TESTING.md` U1 to U3 and the feature tests.

**`v1.0.0-rc.3`: approved by the owner on 2026-12-22, in progress.**

| Branch | What |
|---|---|
| `feat/stream-menu` | One menu for every in-stream function: Ctrl+Alt+Shift+O, or Select+L1+R1+Y on a controller. Monitor switching shows the system's screen names if the host has the API below, else numbers |
| `feat/metered-bitrate` | Lower bitrate, a quarter by default: never, on metered connections, or always (slow network) |
| `feat/display-list` (apollo-lts repo) | Host API to list monitors by name and switch to one. Pull request only: no apollo-lts release without the owner |

Monitor names need an apollo-lts release with that API, which the owner decides on. Undecided: settings profiles.

**Before stable `v1.0.0`:** a badly signed test release is refused (`TESTING.md` U4, needs the owner's OK).

## Needs the owner

- Real streaming tests on Windows.
