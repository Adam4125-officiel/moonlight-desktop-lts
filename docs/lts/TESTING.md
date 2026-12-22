# Manual tests

For the owner, on Windows. Each release picks a list that takes under 10 minutes. CI already covers installing next to
official Moonlight, starting the app, updating it with the installer, refusing downgrades and uninstalling.

## 1.0.0-rc.1

Have another way into the host PC before you start.

| # | Do | Expect |
|---|---|---|
| 1 | Install `MoonlightDesktopLTS-Setup-1.0.0-rc.1.exe` | "Unknown publisher" warning, then it installs. Official Moonlight still opens and still has its PCs. |
| 2 | Open Moonlight Desktop LTS | Window title "Moonlight Desktop LTS", no update button, the version in Settings is `1.0.0-rc.1`. |
| 3 | Pair with the Apollo LTS host and stream the desktop for 2 minutes | Picture, sound, mouse and keyboard work. The stream window is named "... - Moonlight Desktop LTS". |
| 4 | Start a game with a controller | Controller and rumble work, picture quality is like official Moonlight's. |
| 5 | Quit the stream with Ctrl+Alt+Shift+Q, then resume | The session comes back. |
| 6 | If available: stream from a stock Sunshine host | Works like official Moonlight. |

## Updating (with 1.0.0-rc.2)

| # | Do | Expect |
|---|---|---|
| U1 | With rc.1 installed and rc.2 published, open the app | The update button appears. |
| U2 | Click it, then **Update** | Download, administrator prompt, the app closes, the installer runs. Open the app: `1.0.0-rc.2`, pairings and settings kept. |
| U3 | Start again from rc.1, click **Update**, answer **No** to the administrator prompt | A message, and rc.1 keeps working. |
| U4 | A badly signed test release (prepared separately, with the owner's OK) | "damaged or not genuine", nothing is installed. |
