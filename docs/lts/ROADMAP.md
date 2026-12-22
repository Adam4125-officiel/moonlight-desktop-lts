# Roadmap

Keep this accurate enough for a cold restart.

| Step | Goal | Status |
|---|---|---|
| 1 | Repos, rules, docs | done (2026-12-22) |
| 2 | Own identity, green Windows build, installs next to official Moonlight | done (2026-12-22, PR #1). App never launched by a human yet |
| 3 | Signed updater, then `v1.0.0-rc.1` (**first milestone: stop and report**) | core in progress on `feat/updater-core`; design and split in `FEATURE-updater.md` |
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
| `feat/updater` | Updater integration and release pipeline, on top of the finished `feat/updater-core` | before rc.1, after review |
| `fix/box-art-folder` | Safe folder names for cached box art | before rc.1 |
| `feat/apollo-capabilities` (PR #5, draft) | Step 4: detection, virtual display + scale factor. Reviewed, CI green | after rc.1 |
| `feat/server-commands` (PR #11, draft) | Step 4: in-stream command list. Built on PR #5, switches the protocol library to ours. Reviewed | after PR #5 |
| `feat/otp-pairing` (PR #4, draft) | Step 4: OTP pairing. Review findings fixed, CI green. Look at the fix commits once more before merging | after PR #5 |
| `feat/clipboard-sync` | Step 4: clipboard core, new files only | after rc.1 |

Merged in the protocol library, not used here yet: `LiSendExecServerCmd()` (`a43288b2`).

Not started: updater integration and its review, clipboard integration
(`FEATURE-clipboard.md`), wiki, running the unit tests in `tests/lts/` in CI.

## Frozen at the first public build (`v1.0.0-rc.1`)

Check each one before tagging: organization name, registry key, AppData path, both `UpgradeCode`s, install folder,
product and firewall rule names, version mapping, release asset names, signature message prefix, public keys, log file prefix `MoonlightLTS-`,
install folder record (`FEATURE-updater.md`).

## Blocks `v1.0.0-rc.1`

- Updater integration, then an independent review of the whole updater and pipeline.
- Safe folder names for cached box art.
- The owner's signing setup (below).

While that waits: step 5, then step 4 on branches that stay out of `master` until rc.1 is tagged.

## Needs the owner

- Before `v1.0.0-rc.1`: signing key pairs (primary and recovery), `release` environment, first wiki page.
- Real streaming tests on Windows.
