# Roadmap

Keep this accurate enough for a cold restart.

| Step | Goal | Status |
|---|---|---|
| 1 | Repos, rules, docs | done (2026-12-22) |
| 2 | Own identity, green Windows build, installs next to official Moonlight | done (2026-12-22, PR #1). App never launched by a human yet |
| 3 | Signed updater, then `v1.0.0-rc.1` (**first milestone: stop and report**) | core in progress on `feat/updater-core`; design and split in `FEATURE-updater.md` |
| 4 | Apollo features, one at a time: capability detection; virtual display + scale factor; server commands; OTP pairing; clipboard sync (off by default) | |
| 5 | Scheduled check for upstream tags, advisories and `moonlight-qt-deps` releases that opens an issue | |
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
| `feat/updater-core` | Updater step 1: versions, signature, download, signing script | before rc.1, after review |
| `feat/installer-upgrade` | Custom folder kept on update, release file names, upgrade test | before rc.1 |
| `ci/upstream-watch` | Step 5 | any time |
| `feat/apollo-capabilities` | Step 4: detection, virtual display + scale factor | after rc.1 |
| `feat/otp-pairing` | Step 4: OTP pairing | after rc.1, after review |
| `feat/server-command` (protocol library repo) | Step 4: server command message | after review; then switch the submodule |

Not started: updater integration and its review, server command UI, clipboard sync, wiki.

## Frozen at the first public build (`v1.0.0-rc.1`)

Check each one before tagging: organization name, registry key, AppData path, both `UpgradeCode`s, install folder,
product and firewall rule names, version mapping, release asset names, signature message prefix, public keys, log file prefix `MoonlightLTS-`.

## Blocks `v1.0.0-rc.1`

- Updates keep a custom install folder.
- The upgrade test in `FEATURE-updater.md` passes.
- The owner's signing setup (below).

While that waits: step 5, then step 4 on branches that stay out of `master` until rc.1 is tagged.

## Needs the owner

- Before `v1.0.0-rc.1`: signing key pairs (primary and recovery), `release` environment, first wiki page.
- Real streaming tests on Windows.
