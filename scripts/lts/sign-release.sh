#!/usr/bin/env bash
# Signs and verifies the installer of a release for the updater. Design: docs/lts/FEATURE-updater.md
#
# Signed message (exact bytes, each line ends with \n):
#   moonlight-desktop-lts-update-sig-v1
#   sha256=<64 lowercase hex, SHA-256 of the installer>
#   version=<X.Y.Z or X.Y.Z-rc.N>
#   channel=<stable|rc>
# Signature file: 128 lowercase hex characters and \n.
#
# Usage:
#   sign-release.sh sign    --key <private.pem|-> --installer FILE --version V --out FILE.sig [--expect-pubkey HEX]
#   sign-release.sh verify  --pubkey HEX [--pubkey HEX]... --installer FILE --version V --sig FILE.sig
#   sign-release.sh pubkey  --key <private.pem|->
#   sign-release.sh message --installer FILE --version V
#
# --key - reads the PEM private key from stdin. The key is never printed or written anywhere.
# --expect-pubkey refuses to sign with any other key. The release pipeline must pass the embedded primary key.
# Needs OpenSSL 3 or newer.
set +x -euo pipefail
export LC_ALL=C

die() { echo "sign-release: $*" >&2; exit 1; }

usage() { sed -n '11,15p' "$0" >&2; exit 2; }

[[ $# -gt 0 ]] || usage
cmd=$1; shift
key='' installer='' version='' out='' sig='' expect='' expect_given=0
pubkeys=()
while [[ $# -gt 0 ]]; do
  [[ $# -ge 2 ]] || die "missing value for $1"
  case "$1" in
    --key) key=$2 ;;
    --installer) installer=$2 ;;
    --version) version=$2 ;;
    --out) out=$2 ;;
    --sig) sig=$2 ;;
    --pubkey) pubkeys+=("$2") ;;
    --expect-pubkey) expect=$2; expect_given=1 ;;
    *) die "unknown argument: $1" ;;
  esac
  shift 2
done

[[ "$(openssl version)" =~ ^OpenSSL\ [3-9]\. ]] || die "OpenSSL 3 or newer is required"

umask 077
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

to_hex() { od -An -v -tx1 | tr -d ' \n'; }

from_hex() { printf '%b' "$(sed 's/../\\x&/g' <<< "$1")"; }

# Same rules as app/lts/updater/updateversion.cpp and msi-version.ps1. Sets $channel.
check_version() {
  local number='(0|[1-9][0-9]{0,4})' rc=99
  [[ "$version" =~ ^$number\.$number\.$number(-rc\.([1-9][0-9]?))?$ ]] || die "unsupported version: '$version'"
  channel=stable
  if [[ -n "${BASH_REMATCH[4]}" ]]; then
    channel=rc
    rc=${BASH_REMATCH[5]}
    (( rc <= 98 )) || die "unsupported version: '$version'"
  fi
  (( BASH_REMATCH[1] <= 255 && BASH_REMATCH[2] <= 255 && BASH_REMATCH[3] * 100 + rc <= 65535 )) \
    || die "unsupported version: '$version'"
}

write_message() {
  check_version
  [[ -f "$installer" ]] || die "installer not found: '$installer'"
  local sha
  sha=$(openssl dgst -sha256 -r < "$installer")
  sha=${sha:0:64}
  [[ "$sha" =~ ^[0-9a-f]{64}$ ]] || die "could not hash the installer"
  printf 'moonlight-desktop-lts-update-sig-v1\nsha256=%s\nversion=%s\nchannel=%s\n' "$sha" "$version" "$channel" \
    > "$tmp/message"
}

# The key stays in a shell variable and reaches openssl through a pipe.
load_key() {
  [[ -n "$key" ]] || die "--key is required"
  if [[ "$key" == - ]]; then
    key_pem=$(cat)
  else
    [[ -f "$key" ]] || die "key file not found"
    key_pem=$(cat -- "$key")
  fi
  # The DER form of an Ed25519 public key is a fixed 12-byte header and the 32 key bytes.
  local der
  der=$(with_key pkey -pubout -outform DER 2>/dev/null | to_hex) || die "cannot read the private key"
  [[ "$der" =~ ^302a300506032b6570032100([0-9a-f]{64})$ ]] || die "not an Ed25519 key"
  pub=${BASH_REMATCH[1]}
}

with_key() { printf '%s\n' "$key_pem" | openssl "$@" -in /dev/stdin; }

verify_with() {
  [[ "$1" =~ ^[0-9a-f]{64}$ ]] || die "a public key is 64 lowercase hex characters"
  from_hex "302a300506032b6570032100$1" > "$tmp/pub.der"
  openssl pkeyutl -verify -pubin -keyform DER -inkey "$tmp/pub.der" -rawin -in "$tmp/message" \
    -sigfile "$tmp/sig.bin" > /dev/null 2>&1
}

case "$cmd" in
  pubkey)
    load_key
    echo "$pub"
    ;;
  message)
    write_message
    cat "$tmp/message"
    ;;
  sign)
    [[ -n "$out" ]] || die "--out is required"
    write_message
    load_key
    [[ $expect_given -eq 0 || "$expect" == "$pub" ]] || die "the signing key is not the expected one"
    printf '%s\n' "$key_pem" \
      | openssl pkeyutl -sign -inkey /dev/stdin -rawin -in "$tmp/message" -out "$tmp/sig.bin" 2>/dev/null \
      || die "signing failed"
    verify_with "$pub" || die "the new signature does not verify"
    to_hex < "$tmp/sig.bin" > "$tmp/sig.hex"
    echo >> "$tmp/sig.hex"
    cat "$tmp/sig.hex" > "$out"
    echo "sign-release: signed $version ($channel) with key $pub" >&2
    ;;
  verify)
    [[ ${#pubkeys[@]} -gt 0 ]] || die "--pubkey is required"
    [[ -f "$sig" ]] || die "signature file not found: '$sig'"
    write_message
    sig_hex=$(head -c 128 -- "$sig" | tr -d '\0')
    [[ "$sig_hex" =~ ^[0-9a-f]{128}$ ]] && printf '%s\n' "$sig_hex" | cmp -s - "$sig" \
      || die "malformed signature file"
    from_hex "$sig_hex" > "$tmp/sig.bin"
    for candidate in "${pubkeys[@]}"; do
      if verify_with "$candidate"; then
        echo "sign-release: valid signature for $version ($channel) by key $candidate" >&2
        exit 0
      fi
    done
    die "invalid signature for $version ($channel)"
    ;;
  *)
    usage
    ;;
esac
