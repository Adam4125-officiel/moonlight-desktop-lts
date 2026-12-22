# Roadmap

Keep this accurate enough for a cold restart.

| Step | Goal | Status |
|---|---|---|
| 1 | Repos, rules, docs | done (2026-12-22) |
| 2 | Own identity, green Windows build, installs next to official Moonlight | done (2026-12-22, PR #1) |
| 3 | Signed updater, then `v1.0.0-rc.1` (**first milestone**) | done: `v1.0.0-rc.1` published 2026-12-22, signature verified independently. Owner test passed 2026-12-22 |
| 4 | Apollo features, one at a time: capability detection; virtual display + scale factor; server commands; OTP pairing; clipboard sync (off by default) | published in `v1.0.0-rc.2` (2026-12-22). Owner test passed, except server commands and the password check (not tried) |
| 5 | Scheduled check for upstream tags, advisories and `moonlight-qt-deps` releases that opens an issue | done (2026-12-22, PR #3) |
| 6 | User wiki: install, updating, pairing, features and permissions, troubleshooting | online, with the Apollo features |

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

**`v1.0.0-rc.3`** (owner requests of 2026-12-22):

| Branch | What |
|---|---|
| merged (PR #19) | Stream menu, monitor switching with names, the mouse follows, lower bitrate |
| `feat/update-comfort` | Moonlight starts again by itself after an update; a "Check for updates" button in Settings |
| `feat/free-mouse` | Leaving full screen with Ctrl+Alt+Shift+X frees the mouse; "Free the mouse" on the menu's first page |
| wiki | One page with every shortcut while streaming, and the menu |

1. apollo-lts: PR #27 (monitor names) plus links to this client in its web page, then a release candidate on its `rc` channel. The
   owner agreed; its stable release needs a separate OK.
2. Then tag `v1.0.0-rc.3`. Test again: server commands, a password from a password manager.

Undecided: settings profiles.

**Before stable `v1.0.0`:** a badly signed test release is refused (`TESTING.md` U4, needs the owner's OK).

## Needs the owner

- Real streaming tests on Windows.
