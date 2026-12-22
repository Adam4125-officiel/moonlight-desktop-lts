#pragma once

// Ed25519 public keys that releases are checked against: 64 lowercase hex characters each, as printed by
// "scripts/lts/sign-release.sh pubkey".
//
// Only the owner creates these keys. Never generate them here, in CI or in an AI session, never use a test key, and
// never reuse the keys of another project. While the primary key is empty, updates are disabled.

// Private half: secret of the protected "release" environment on GitHub.
inline constexpr char UPDATE_PUBKEY_PRIMARY[] = "";

// Private half: kept offline by the owner, used only if the primary key is lost or stolen.
inline constexpr char UPDATE_PUBKEY_RECOVERY[] = "";
