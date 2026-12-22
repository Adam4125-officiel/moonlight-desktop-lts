#pragma once

// Ed25519 public keys that releases are checked against: 64 lowercase hex characters each. The owner creates them with
// scripts/lts/setup-keys.sh, and "scripts/lts/release.sh import-keys" puts them here, with a proof in scripts/lts/keys.
//
// Only the owner creates these keys. Never generate them here, in CI or in an AI session, never use a test key, and
// never reuse the keys of another project. While the primary key is empty, updates are disabled.

// Private half: secret of the protected "release" environment on GitHub.
inline constexpr char UPDATE_PUBKEY_PRIMARY[] = "a6dc270f6723cc9619e25e0585c012b8e8f0756c03b3190c550e362b76821aa5";

// Private half: kept offline by the owner, used only if the primary key is lost or stolen.
inline constexpr char UPDATE_PUBKEY_RECOVERY[] = "c52799d21fdac9cbc308dd16fe17aba83c4669edc8b770659b839884b572059b";
