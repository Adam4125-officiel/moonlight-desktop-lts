# Decisions

Newest last. To change one, add an entry that supersedes it.

| # | Date | Decision | Why |
|---|---|---|---|
| 1 | 2026-12-22 | Standalone public repos with full upstream history, not GitHub forks. | Upstream merges need the ancestry; PRs can't target upstream by accident. |
| 2 | 2026-12-22 | Base is upstream `master` `14fddddf`, not tag `v6.2.0`. Move to release tags once one contains the same fixes. | The tag's protocol library is 99 commits behind, including validation, overflow and race fixes. |
| 3 | 2026-12-22 | Merge upstream wholesale (unlike apollo-lts). | The fork stays close to upstream, so merges are cheap and bring every fix. |
| 4 | 2026-12-22 | Hand-port the server command onto upstream's current protocol library; don't reuse `artemis-lts-common-c` or its commits. | That library is 143 commits behind and its commits conflict with upstream's rewritten packet tables. |
| 5 | 2026-12-22 | Upstream tags are kept in `refs/upstream-tags/*`. | Upstream already has `v1.0.0` to `v1.5.0`, which collide with our version line. |
| 6 | 2026-12-22 | Upstream workflows stay in place, triggers reduced to manual. Our CI is a separate file. | Deleting them would conflict on every upstream change; we only build Windows. |
| 7 | 2026-12-22 | Our README is `.github/README.md`. | GitHub shows it first, and upstream's root `README.md` merges cleanly. |
| 8 | 2026-12-22 | The host's emergency hotkey stays host-side; no client equivalent. | Owner decision. |
| 9 | 2026-12-22 | Not based on Selene or other Artemis desktop forks. | Owner decision. |
| 10 | 2026-12-22 | Upstream's update check is compiled out on Windows rather than redirected. CI checks the exe. | A runtime switch could be undone by an upstream merge without anyone noticing. |
| 11 | 2026-12-22 | Logs and crash dumps are named `MoonlightLTS-*`. | Both apps log to the temp folder, and each prunes `Moonlight-*.log`. |
| 12 | 2026-12-22 | The in-stream server command list opens with Ctrl+Alt+Shift+R. | The first choice, A, is on the key of the quit combo for AZERTY users. |
| 13 | 2026-12-22 | The app checks for updates at every start and weekly while it stays open. | Owner decision. |
| 14 | 2026-12-22 | One in-stream menu for all functions, with one keyboard and one controller combination. Existing shortcuts stay. | Owner request: nobody wants to memorize shortcuts. |
| 15 | 2026-12-22 | Ported from Artemis: lower bitrate, on metered connections or always (for slow networks, which Windows can't detect). Not ported: touch controls, on-screen gamepads, 3D modes. | Owner request; the others are for phones and tablets. |
| 16 | 2026-12-22 | The menu lists monitors by the names Windows gives them, through a new apollo-lts API. Without it, it falls back to numbers and the host's existing Ctrl+Alt+Shift+F1..F13 shortcut. | Owner request; the fallback works with every current host. |
| 17 | 2026-12-22 | When switching monitors, the mouse moves to the middle of the new screen. A client setting turns it off. | Owner request after real use: the cursor stayed on the old screen, out of sight. |
| 18 | 2026-12-22 | After an update Moonlight starts again by itself, without administrator rights. | Owner request after the first update from inside the app. |
| 19 | 2026-12-22 | Ctrl+Alt+Shift+X also frees the mouse when it leaves full screen. Ctrl+Alt+Shift+Z stays. | Owner request: the mouse stayed captured in the window, and nobody guesses Z. |
