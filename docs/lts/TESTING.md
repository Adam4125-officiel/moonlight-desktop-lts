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

## 1.0.0-rc.2

First update from inside rc.1, then the features with an Apollo LTS host. Give this device the permissions Launch Apps, Server
Command, Clipboard Set and Clipboard Read on the host.

| # | Do | Expect |
|---|---|---|
| U1 | Open the installed rc.1 | The update button appears. |
| U2 | Click it, then **Update**, and answer **No** to the administrator prompt | A message, and rc.1 keeps working. |
| U3 | **Update** again, answer **Yes** | The app closes, the installer runs. Open the app: `1.0.0-rc.2`, pairings and settings kept. |
| V1 | Settings > Apollo Host Settings: turn on the virtual display, start Desktop | The stream shows a new display with the stream's resolution. After quitting the app, the host's screens are as before. |
| V2 | Scale factor 150%, start Desktop again | Everything is smaller and sharper. Set it back to 100%. |
| S1 | In a stream: Ctrl+Alt+Shift+R, then a number | The list appears, the command runs on the host, and no digit is typed there. |
| C1 | Turn on clipboard sync, copy text here, click into the stream, paste | The text arrives. |
| C2 | Copy text on the host, click outside the stream, paste here | The text arrives. |
| C3 | Copy a password from the password manager, click into the stream, paste on the host | Not the password. |
| O1 | Remove this device on the host, then right-click the PC > Pair with one-time PIN (Apollo) | Paired. A wrong PIN gives a clear message. |

## Before stable

| # | Do | Expect |
|---|---|---|
| U4 | A badly signed test release (prepared separately, with the owner's OK) | "damaged or not genuine", nothing is installed. |
