# Changelog

User-visible changes, newest first.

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
