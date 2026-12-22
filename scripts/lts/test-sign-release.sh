#!/usr/bin/env bash
# Tests sign-release.sh with throwaway keys that live in a temporary directory. Never uses the real keys.
set -euo pipefail
export LC_ALL=C

sign="$(cd "$(dirname "$0")" && pwd)/sign-release.sh"
umask 077
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

count=0
failures=0
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }

accept() {
  count=$((count + 1))
  "$sign" "$@" > output 2>&1 < "${stdin:-/dev/null}" || fail "rejected: $* ($(cat output))"
}

# The expected message is required, so that a script that fails for another reason does not pass.
reject() {
  local message=$1; shift
  count=$((count + 1))
  if "$sign" "$@" > output 2>&1 < /dev/null; then
    fail "accepted: $*"
  elif ! grep -qF -- "$message" output; then
    fail "wrong error for $*: $(cat output)"
  fi
}

for name in primary recovery other; do
  openssl genpkey -algorithm ed25519 -out $name.pem 2>/dev/null
done
openssl genpkey -algorithm ed448 -out ed448.pem 2>/dev/null
primary=$("$sign" pubkey --key primary.pem)
# Git Bash can't read a key from stdin
stdin_key=-
! command -v cygpath > /dev/null || stdin_key=recovery.pem
recovery=$("$sign" pubkey --key $stdin_key < recovery.pem)
other=$("$sign" pubkey --key other.pem)
head -c 300000 /dev/urandom > setup.exe
cp setup.exe tampered.exe
printf x >> tampered.exe

# Signing
accept sign --key primary.pem --installer setup.exe --version 1.2.3-rc.4 --expect-pubkey "$primary" --out rc.sig
stdin=recovery.pem accept sign --key $stdin_key --installer setup.exe --version 1.2.3 --out stable.sig
[[ $(wc -c < rc.sig) -eq 129 ]] || fail "the signature file is not 129 bytes"
reject 'key file not found' sign --key missing.pem --installer setup.exe --version 1.2.3 --out no.sig
reject 'not the expected one' sign --key primary.pem --installer setup.exe --version 1.2.3 --expect-pubkey "$other" --out no.sig
reject 'not the expected one' sign --key primary.pem --installer setup.exe --version 1.2.3 --expect-pubkey '' --out no.sig
reject 'not an Ed25519 key' sign --key ed448.pem --installer setup.exe --version 1.2.3 --out no.sig
reject 'cannot read the private key' sign --key setup.exe --installer setup.exe --version 1.2.3 --out no.sig
command -v cygpath > /dev/null || reject 'cannot read the private key' sign --key - --installer setup.exe --version 1.2.3 --out no.sig
[[ ! -e no.sig ]] || fail "a refused signature left a file"

# The private key must not show up in the output, not even when tracing
for args in "pubkey --key primary.pem" "sign --key primary.pem --installer setup.exe --version 1.2.3 --out trace.sig"; do
  count=$((count + 1))
  bash -x "$sign" $args > output 2>&1 || fail "$args"
  if grep -qF -- "$(sed -n 2p primary.pem)" output; then fail "the private key was printed: $args"; fi
done

# Verifying
accept verify --pubkey "$primary" --installer setup.exe --version 1.2.3-rc.4 --sig rc.sig
accept verify --pubkey "$primary" --pubkey "$recovery" --installer setup.exe --version 1.2.3 --sig stable.sig
reject 'invalid signature' verify --pubkey "$primary" --installer tampered.exe --version 1.2.3-rc.4 --sig rc.sig
reject 'invalid signature' verify --pubkey "$primary" --installer setup.exe --version 1.2.3-rc.5 --sig rc.sig
reject 'invalid signature' verify --pubkey "$primary" --installer setup.exe --version 1.2.3 --sig rc.sig
reject 'invalid signature' verify --pubkey "$other" --installer setup.exe --version 1.2.3-rc.4 --sig rc.sig
reject '64 lowercase hex' verify --pubkey '' --installer setup.exe --version 1.2.3-rc.4 --sig rc.sig
reject '64 lowercase hex' verify --pubkey "${primary^^}" --installer setup.exe --version 1.2.3-rc.4 --sig rc.sig

# Several signatures. Versions that trust either key accept the file.
cp rc.sig two.sig
accept sign --append --key recovery.pem --installer setup.exe --version 1.2.3-rc.4 --out two.sig
[[ $(wc -l < two.sig) -eq 2 && "$(head -n 1 two.sig)" == "$(cat rc.sig)" ]] || fail "--append changed the first signature"
accept verify --pubkey "$primary" --installer setup.exe --version 1.2.3-rc.4 --sig two.sig
accept verify --pubkey "$recovery" --installer setup.exe --version 1.2.3-rc.4 --sig two.sig
accept verify --pubkey "$other" --pubkey "$recovery" --installer setup.exe --version 1.2.3-rc.4 --sig two.sig
reject 'invalid signature' verify --pubkey "$other" --installer setup.exe --version 1.2.3-rc.4 --sig two.sig
reject 'invalid signature' verify --pubkey "$recovery" --installer tampered.exe --version 1.2.3-rc.4 --sig two.sig
cp two.sig same.sig
reject 'by this key already' sign --append --key recovery.pem --installer setup.exe --version 1.2.3-rc.4 --out same.sig
reject 'not the expected one' sign --append --key other.pem --installer setup.exe --version 1.2.3-rc.4 --expect-pubkey "$primary" --out same.sig
cmp -s two.sig same.sig || fail "a refused signature changed the file"
reject 'signature file not found' sign --append --key primary.pem --installer setup.exe --version 1.2.3 --out no.sig
cat two.sig two.sig > four.sig
accept verify --pubkey "$recovery" --installer setup.exe --version 1.2.3-rc.4 --sig four.sig
reject '4 signatures already' sign --append --key other.pem --installer setup.exe --version 1.2.3-rc.4 --out four.sig
echo x >> same.sig
reject 'malformed signature file' sign --append --key other.pem --installer setup.exe --version 1.2.3-rc.4 --out same.sig
# Without --append, the file is written anew
accept sign --key primary.pem --installer setup.exe --version 1.2.3-rc.4 --out four.sig
cmp -s rc.sig four.sig || fail "an old file was not replaced"

# A message with the prefix of apollo-lts, signed with the same key
"$sign" message --installer setup.exe --version 1.2.3-rc.4 | sed '1s/.*/apollo-lts-update-sig-v1/' > foreign.txt
openssl pkeyutl -sign -inkey primary.pem -rawin -in foreign.txt | od -An -v -tx1 | tr -d ' \n' > foreign.sig
echo >> foreign.sig
reject 'invalid signature' verify --pubkey "$primary" --installer setup.exe --version 1.2.3-rc.4 --sig foreign.sig

# Only 1 to 4 lines of 128 lowercase hex characters and one \n
hex=$(cat rc.sig)
for content in '' "$hex" "$hex\r\n" "$hex\n\n" "$hex " "${hex}a" " $hex\n" "${hex:1}\n" "${hex}00\n" "${hex^^}\n" "${hex:0:64}\0${hex:64}\n" "g${hex:1}\n" \
  "$hex\n$hex\n$hex\n$hex\n$hex\n" "$hex\n$hex" "$hex\n\n$hex\n" "\n$hex\n" "$hex\n${hex:1}\n" "$hex\nx\n" "$hex $hex\n" \
  "$hex\r\n$hex\r\n" "$hex\n\0"; do
  printf "$content" > bad.sig
  reject 'malformed signature file' verify --pubkey "$primary" --installer setup.exe --version 1.2.3-rc.4 --sig bad.sig
done

# Versions, same cases as tests/lts/updater/tst_updatecore.cpp
for version in 0.0.0 1.0.0-rc.1 1.0.0-rc.98 1.0.0 255.255.654 255.255.655-rc.35 10.20.30-rc.40; do
  accept message --installer setup.exe --version "$version"
done
for version in '' 1 1.0 1.0.0.0 v1.0.0 ' 1.0.0' '1.0.0 ' $'1.0.0\n' $'1.0.0\nchannel=rc' 1.0.0-rc 1.0.0-rc. 1.0.0-rc1 1.0.0-RC.1 \
  1.0.0-beta.1 1.0.0-rc.0 1.0.0-rc.99 1.0.0-rc.100 1.0.0-rc.01 1.0.0-rc.1.1 1.0.0+1 01.0.0 1.00.0 1.0.01 -1.0.0 +1.0.0 \
  256.0.0 1.256.0 1.0.655 1.0.655-rc.36 1.0.656-rc.1 1.0.0-rc.a 1.0.: 1.0./ 99999999999.0.0 1.0.18446744073709551617; do
  reject 'unsupported version' message --installer setup.exe --version "$version"
done

# Fixed vector, also checked by tests/lts/updater/tst_updatecore.cpp. Its private key was destroyed.
printf 'moonlight-desktop-lts updater test vector\n' > vector.exe
vector_key=2fb3b7780a8468cf41f4da19142ac19d379d22a96300aa49d2a8c1406173a226
echo 78e11a764103c6af8ec68c17d0e524dc92d8a3d3d0ab72fae7c67ea429b860418ee2e6ba355c80dfff71e35b8949809dfaf9cc7321002cb6dd4d18a2327f7d05 > vector-rc.sig
echo 0ad7f7379c2125bb47ebcecca78c2f71b7bd7a358cde6008c801cf6666dd3c9ea53958f56a1fdec911548cdcebaa2eca7d6e2917626728b8141d6e8b2b3dd80d > vector-stable.sig
printf '%s\n' moonlight-desktop-lts-update-sig-v1 \
  sha256=eb1497cd96d3264a5ac4f1a2df66e51093641a98d851466abeec46a8580fd8a0 version=1.2.3-rc.4 channel=rc > expected.txt
accept message --installer vector.exe --version 1.2.3-rc.4
cmp -s expected.txt output || fail "the signed message changed"
accept verify --pubkey $vector_key --installer vector.exe --version 1.2.3-rc.4 --sig vector-rc.sig
accept verify --pubkey $vector_key --installer vector.exe --version 1.2.3 --sig vector-stable.sig
reject 'invalid signature' verify --pubkey $vector_key --installer vector.exe --version 1.2.3 --sig vector-rc.sig

if [[ $failures -gt 0 ]]; then
  echo "$failures of $count checks failed"
  exit 1
fi
echo "All $count checks passed"
