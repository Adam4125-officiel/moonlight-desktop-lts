# Clipboard sync (Apollo hosts)

Status: connected to the app in PR #14 (draft), reviewed. Off by default. Never run on Windows or against a real host.

- **Transport:** `GET`/`POST /actions/clipboard?type=text`, HTTPS, text only, only while this client is streaming. Never control
  message `0x3001`. A rejected certificate gets HTTP 200 with an XML error, so the status alone proves nothing.
- **Triggers:** send when the stream gains focus and the local clipboard changed; fetch when it loses focus, and apply only
  if the host's changed. No polling.
- **Privacy:** contents are never logged or stored. Text that password managers mark as private is skipped. Fetched text stays
  out of the Windows clipboard history.

## Known limits

- Copying on the host and then quitting without leaving the window first isn't synced.
- The first focus of a stream compares with the host first and sends only different text, which replaces the host's. Without the
  read permission nothing is compared.
- If the host's first reply is empty (it also is for images, files or a busy clipboard) or too long, text copied before the
  stream isn't sent. Copy it again to send it.
- Text up to 1 MiB; replies are cut off at 2 MiB while downloading.
- A refused direction stays off for the rest of the stream. A 404 stops both.
- A program that blocks the Windows clipboard can stall the stream for a moment.
