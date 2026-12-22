# Clipboard sync (Apollo hosts)

Status: core written on `feat/clipboard-sync` (tests pass on Linux), not connected to the app. Off by default.

- **Transport:** `GET`/`POST /actions/clipboard?type=text`, HTTPS, text only, only while this client is streaming. Never control
  message `0x3001`. A rejected certificate gets HTTP 200 with an XML error, so the status alone proves nothing.
- **Triggers:** send when the stream gains focus and the local clipboard changed; fetch when it loses focus, and apply only
  if the host's changed. No polling.
- **Privacy:** contents are never logged or stored. Text that password managers mark as private is skipped. Fetched text stays
  out of the Windows clipboard history.

## Connecting it (`app/streaming/session.cpp`)

Needs the permissions from `feat/apollo-capabilities`: clipboard read or set, plus view, each known to be allowed.

- `exec()`, before the SDL loop: create `ClipboardSync`. Focus events call `focusGained()` / `focusLost()`.
- `wake` pushes an SDL user event without payload, whose handler calls `processReplies()` (Qt's loop is suspended while
  streaming).
- `dispatchDeferredCleanup()` destroys it first.
- Each transport call builds its own `NvHTTP` from copied address, port and certificate.

## Known limits

- Copying on the host and then quitting without leaving the window first isn't synced.
- The first focus of a stream can replace the host's clipboard.
- A reply is downloaded completely before the 1 MiB cap applies.
- The Windows clipboard part has only been compiled with MinGW, never run.
