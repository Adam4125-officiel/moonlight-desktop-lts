# Roadmap

Keep this accurate enough for a cold restart.

| Step | Goal | Status |
|---|---|---|
| 1 | Repos, rules, docs | done (2026-12-22) |
| 2 | Own identity, green Windows build, installs next to official Moonlight | done (2026-12-22, PR #1) |
| 3 | Signed updater, then `v1.0.0-rc.1` (**first milestone**) | done: `v1.0.0-rc.1` published 2026-12-22, signature verified independently. Owner test passed 2026-12-22 |
| 4 | Apollo features, one at a time: capability detection; virtual display + scale factor; server commands; OTP pairing; clipboard sync (off by default) | merged for `v1.0.0-rc.2` (2026-12-22), never run against a real host |
| 5 | Scheduled check for upstream tags, advisories and `moonlight-qt-deps` releases that opens an issue | done (2026-12-22, PR #3) |
| 6 | User wiki: install, updating, pairing, features and permissions, troubleshooting | online; the Apollo pages follow with `v1.0.0-rc.2` |

**Done when** `v1.0.0` stable is published: installs beside official Moonlight, streams from Apollo LTS and stock
Sunshine, has the step 4 features, updated itself from one RC to the next, rejected a badly signed update, and the owner
confirmed it works.

## Current state

- Base: moonlight-qt `14fddddf` (2026-12-21). Protocol library: ours, `a43288b2`, which is upstream's `97dd7dd7` (what that base
  pins) plus `LiSendExecServerCmd()`.
- Upstream's CI workflows are manual-only here.

## Frozen since the first public build (`v1.0.0-rc.1`)

Never change these: organization name, registry key, AppData path, both `UpgradeCode`s, install folder,
product and firewall rule names, version mapping, release asset names, signature message prefix, `.sig` format (1 to 4 lines), public keys, repository and account name (the updater refuses
GitHub's rename redirects), log file prefix `MoonlightLTS-`,
install folder record (`FEATURE-updater.md`).

## Next

**`v1.0.0-rc.2`: the step 4 features, and the first update from inside the app.** Everything is merged, and CI updates the
published rc.1 to it. Left: tag, the owner approves, publish the wiki pages for the Apollo features, owner test (`TESTING.md`).

**`v1.0.0-rc.3`: approved by the owner on 2026-12-22, in progress.**

| Branch | What |
|---|---|
| `feat/stream-menu` (PR #19, CI green, in review) | One menu for every in-stream function: Ctrl+Alt+Shift+O, or Select+L1+R1+Y on a controller. Monitor switching shows the system's screen names if the host has the API below, else numbers |
| `feat/metered-bitrate` (PR #18, CI green, in review) | Lower bitrate, a quarter by default: never, on metered connections, or always (slow network) |
| `feat/display-list` (apollo-lts PR #27, reviewed) | Host API to list monitors by name and switch to one. See the order below |

Order agreed with the owner on 2026-12-22, so that host and client never change at the same time:

1. The owner tests `v1.0.0-rc.2` and says it works.
2. Then merge apollo-lts PR #27 and publish it as a release candidate (`rc` channel only). Its stable release needs a separate OK.
3. Then `v1.0.0-rc.3`.

Undecided: settings profiles.

**Before stable `v1.0.0`:** a badly signed test release is refused (`TESTING.md` U4, needs the owner's OK).

## Needs the owner

- Real streaming tests on Windows.
