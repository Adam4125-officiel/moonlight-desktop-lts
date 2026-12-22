#!/usr/bin/env bash
# Signs and verifies the installer of a release for the updater. Design: docs/lts/FEATURE-updater.md
#
# Signed message (exact bytes, each line ends with \n):
#   moonlight-desktop-lts-update-sig-v1
#   sha256=<64 lowercase hex, SHA-256 of the installer>
#   version=<X.Y.Z or X.Y.Z-rc.N>
#   channel=<stable|rc>
# Signature file: 1 to 4 lines, each a signature of 128 lowercase hex characters and \n. The app accepts the file if one
# of them is by a key that it trusts. --append adds a line to an existing file. That is needed after a key was replaced,
# so that versions with the old keys can still update.
#
# Usage:
#   sign-release.sh sign    --key <private.pem|-> --installer FILE --version V --out FILE.sig [--append] [--expect-pubkey HEX]
#   sign-release.sh verify  --pubkey HEX [--pubkey HEX]... --installer FILE --version V --sig FILE.sig
#   sign-release.sh pubkey  --key <private.pem|->
#   sign-release.sh message --installer FILE --version V
#
# --key - reads the PEM private key from stdin, except in Git Bash. The key is never printed or written anywhere.
# --expect-pubkey refuses to sign with any other key. The release pipeline must pass the embedded primary key.
# Needs OpenSSL 3 or newer, and nothing else from the repository.
set +x -euo pipefail
export LC_ALL=C

die() { echo "sign-release: $*" >&2; exit 1; }

usage() { sed -n '13,17p' "$0" >&2; exit 2; }

[[ $# -gt 0 ]] || usage
cmd=$1; shift
key='' installer='' version='' out='' sig='' expect='' expect_given=0 append=0
pubkeys=()
while [[ $# -gt 0 ]]; do
  if [[ "$1" == --append ]]; then
    append=1
    shift
    continue
  fi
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

# A key from stdin stays in a shell variable and reaches openssl through a pipe. The openssl of Git for Windows doesn't
# know /dev/stdin, so there it must be a file, which openssl reads by itself.
load_key() {
  [[ -n "$key" ]] || die "--key is required"
  if [[ "$key" == - ]]; then
    ! command -v cygpath > /dev/null || die "--key - does not work in Git Bash, use a file"
    key_pem=$(cat)
  else
    [[ -f "$key" ]] || die "key file not found"
  fi
  # The DER form of an Ed25519 public key is a fixed 12-byte header and the 32 key bytes.
  local der
  der=$(with_key pkey -pubout -outform DER -in 2>/dev/null | to_hex) || die "cannot read the private key"
  [[ "$der" =~ ^302a300506032b6570032100([0-9a-f]{64})$ ]] || die "not an Ed25519 key"
  pub=${BASH_REMATCH[1]}
}

# Runs openssl with the key file as its last argument
with_key() {
  if [[ "$key" == - ]]; then
    printf '%s\n' "$key_pem" | openssl "$@" /dev/stdin
  else
    openssl "$@" "$key"
  fi
}

# Reads the lines of a signature file into $signatures
read_signatures() {
  [[ -f "$1" ]] || die "signature file not found: '$1'"
  mapfile -t -n 5 signatures < <(tr '\0' 'x' < "$1")
  [[ ${#signatures[@]} -ge 1 && ${#signatures[@]} -le 4 ]] || die "malformed signature file"
  local line
  for line in "${signatures[@]}"; do
    [[ "$line" =~ ^[0-9a-f]{128}$ ]] || die "malformed signature file"
  done
  # Also finds a missing \n at the end
  printf '%s\n' "${signatures[@]}" | cmp -s - "$1" || die "malformed signature file"
}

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
    signatures=()
    if [[ $append -eq 1 ]]; then
      read_signatures "$out"
      [[ ${#signatures[@]} -lt 4 ]] || die "the signature file has 4 signatures already"
    fi
    write_message
    load_key
    [[ $expect_given -eq 0 || "$expect" == "$pub" ]] || die "the signing key is not the expected one"
    with_key pkeyutl -sign -rawin -in "$tmp/message" -out "$tmp/sig.bin" -inkey 2>/dev/null || die "signing failed"
    verify_with "$pub" || die "the new signature does not verify"
    sig_hex=$(to_hex < "$tmp/sig.bin")
    # The same key and message always give the same signature
    [[ " ${signatures[*]} " != *" $sig_hex "* ]] || die "the file has a signature by this key already"
    printf '%s\n' "${signatures[@]}" "$sig_hex" > "$tmp/sig.hex"
    cat "$tmp/sig.hex" > "$out"
    echo "sign-release: signed $version ($channel) with key $pub" >&2
    ;;
  verify)
    [[ ${#pubkeys[@]} -gt 0 ]] || die "--pubkey is required"
    write_message
    read_signatures "$sig"
    # Like in the app, one valid signature by one of the keys is enough
    for sig_hex in "${signatures[@]}"; do
      from_hex "$sig_hex" > "$tmp/sig.bin"
      for candidate in "${pubkeys[@]}"; do
        if verify_with "$candidate"; then
          echo "sign-release: valid signature for $version ($channel) by key $candidate" >&2
          exit 0
        fi
      done
    done
    die "invalid signature for $version ($channel)"
    ;;
  *)
    usage
    ;;
esac
