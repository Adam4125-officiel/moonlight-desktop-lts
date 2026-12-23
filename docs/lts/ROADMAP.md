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

**`v1.0.0` stable is published** (2026-12-23), signature verified. It is `v1.0.0-rc.3`, tested by the owner, plus the new look of the
stream menu, which was reviewed and checked in pictures drawn on Windows, but not in a real stream or on an HDR screen.

**Not tried by hand yet**
- The new menu look, also with HDR. Server commands. A password from a password manager.
- Updating from rc.3 or later (Moonlight starts again by itself).
- A badly signed test release (`TESTING.md` U4). CI covers the signature check.

**Small things for `v1.0.1`** (from the review of the menu's drawing code)
- `d3d11va.cpp`: with HDR, convert the menu's picture before the old one is removed (it can blink for one frame), and set the HDR
  flag only if `SetColorSpace1` succeeded.
- The menu is cut off in windows smaller than about 172x234 pixels.

**Undecided:** settings profiles ("Home", "On the road").

## Needs the owner

- Real streaming tests on Windows.
