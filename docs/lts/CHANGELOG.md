# Changelog

User-visible changes, newest first.

## 1.0.0

The first stable version. It has everything from the release candidates below. New since 1.0.0-rc.3:

- **New look for the stream menu:** a clean dark panel in Moonlight's colors that is easy to read over any game. Accented
  letters and other scripts in monitor and command names now show too.

## 1.0.0-rc.3

- **Stream menu:** press Ctrl+Alt+Shift+O while streaming, or Select+L1+R1+Y on a controller. It has every function in one
  place, so you don't have to remember shortcuts. The existing shortcuts still work. While the menu is open, the host gets
  no keys and no controller input. The screen shown while a stream starts mentions the shortcut.
- **Getting the mouse back:** in game mouse mode, leaving full screen with Ctrl+Alt+Shift+X or from the menu now also
  frees the mouse and keyboard; click in the stream to capture them again. In remote desktop mouse mode the pointer can
  already leave the window, so the mouse keeps working in the stream and only a pointer lock is released. Going to full
  screen captures the mouse. "Free the mouse" (or "Capture the mouse") is near the top of the menu, with its shortcut
  Ctrl+Alt+Shift+Z.
- **No stuck mouse buttons:** a button still held when the mouse is freed is now released on the host.
- **Leaving from the menu:** "Disconnect and close Moonlight" keeps the game running. Quitting the game is a separate entry
  that asks first. If your settings quit the game after streaming, the menu says "Disconnect and quit game".
  Ctrl+Alt+Shift+E still quits the game and Moonlight, as in official Moonlight.
- **Switch monitors:** choose the host's monitor in the menu. You see the monitors' names if the host has a newer version of
  Apollo LTS that supports it. Other Sunshine and Apollo hosts show Monitor 1 to 4.
- **The mouse follows** to the new monitor when you switch. You can turn this off in the settings: "Move the mouse to the new
  screen when switching monitors".
- **Lower bitrate (off by default):** use less data on metered connections, or always on a slow network. It is a quarter of
  your video bitrate unless you choose another value. In the settings, below the video bitrate.
- **Moonlight starts again after an update** by itself. This works for updates that you start from this version or a later
  one: after the update to this version, open Moonlight by hand once more.
- **"Check for updates" button** in the settings, below the version. It says whether you are up to date, whether there is a
  new version, or that the check failed. It also works in portable copies.

## 1.0.0-rc.2

- **Virtual display (Apollo hosts):** the host creates a display that fits your stream. Settings > Apollo Host Settings. Used
  when an app starts, not when you resume one.
- **Resolution scale factor (Apollo hosts):** the host uses a higher or lower resolution than the stream, from 50% to 200%.
- **One-time PIN pairing (Apollo hosts):** right-click an unpaired PC and choose "Pair with one-time PIN (Apollo)". Use a long,
  random passphrase.
- **Server commands (Apollo hosts):** press Ctrl+Alt+Shift+R while streaming, then 1 to 9 to send a command. Esc closes the
  list. The device needs the server command permission on the host.
- **Clipboard sync (Apollo hosts, off by default):** copy text between your PC and the host while streaming. The device needs
  clipboard permission on the host. Copied passwords are sent too, unless your password manager marks them as private.

## 1.0.0-rc.1

- **Own identity:** installs as "Moonlight Desktop LTS" next to official Moonlight, with its own folder, settings and
  pairings.
- **Updates from inside the app:** the app looks for a new version at every start and weekly while it is open. It installs
  one only after you agree and its signature is verified. It never offers official Moonlight.
- **Custom install folder** is kept when updating.
- **Window titles** say "Moonlight Desktop LTS".
- **Text from hosts** (computer names, app names, errors) is always shown as plain text.
- **Box art cache:** safe folder names, and only bitmap images are accepted.
- **Help** opens this project's wiki.
- **Own version line,** starting at `1.0.0-rc.1`. Base: moonlight-qt `14fddddf`.
