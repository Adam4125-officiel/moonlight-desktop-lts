#!/usr/bin/env bash
# Tests release.sh with made-up packages and throwaway keys in a temporary directory.
set -euo pipefail
export LC_ALL=C

scripts="$(cd "$(dirname "$0")" && pwd)"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

count=0
failures=0
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }

accept() {
  count=$((count + 1))
  "$scripts/release.sh" "$@" > output 2>&1 || fail "rejected: $* ($(cat output))"
}

reject() {
  local message=$1; shift
  count=$((count + 1))
  if "$scripts/release.sh" "$@" > output 2>&1; then
    fail "accepted: $*"
  elif ! grep -qF -- "$message" output; then
    fail "wrong error for $*: $(cat output)"
  fi
}

# Keys. Importing them is tested by test-setup-keys.sh.
export LTS_TEST_PUBKEYS="$work/updatepubkeys.h"
export LTS_TEST_PROOFS="$work/keys"
mkdir keys
write_proof() {
  local role=$1 pem=$2 text=$3
  printf '%b' "$text" > proof.txt
  openssl pkeyutl -sign -inkey "$pem" -rawin -in proof.txt | od -An -v -tx1 | tr -d ' \n' > "keys/$role.proof"
  echo >> "keys/$role.proof"
}
proof_text() { echo "moonlight-desktop-lts-update-key-proof-v1\nrole=$1\npubkey=$2\n"; }
write_keys() {
  sed -e "s/\(UPDATE_PUBKEY_PRIMARY\[\] = \)\"[^\"]*\"/\1\"$1\"/" -e "s/\(UPDATE_PUBKEY_RECOVERY\[\] = \)\"[^\"]*\"/\1\"$2\"/" \
    "$scripts/../../app/lts/updater/updatepubkeys.h" > updatepubkeys.h
}
openssl genpkey -algorithm ed25519 -out primary.pem 2>/dev/null
openssl genpkey -algorithm ed25519 -out other.pem 2>/dev/null
primary=$("$scripts/sign-release.sh" pubkey --key primary.pem)
other=$("$scripts/sign-release.sh" pubkey --key other.pem)

write_keys '' ''
accept check-keys --allow-none
reject 'the primary public key is missing' check-keys
reject 'unknown argument' check-keys --allow
write_keys "$primary" ''; reject 'the recovery public key is missing' check-keys --allow-none
write_keys '' "$other"; reject 'the primary public key is missing' check-keys --allow-none

write_keys "$primary" "$other"
reject 'the proof of the primary key is missing' check-keys
write_proof primary primary.pem "$(proof_text primary "$primary")"
reject 'the proof of the recovery key is missing' check-keys --allow-none
write_proof recovery other.pem "$(proof_text recovery "$other")"
accept check-keys
accept check-keys --allow-none
cp -r keys good-keys

# Proofs that don't prove this key in this role
bad_proof() { reject "the proof of the primary key is $1" check-keys; cp good-keys/* keys; }
write_proof primary other.pem "$(proof_text primary "$primary")"; bad_proof 'not valid'
write_proof primary primary.pem "$(proof_text recovery "$primary")"; bad_proof 'not valid'
write_proof primary primary.pem "$(proof_text primary "$other")"; bad_proof 'not valid'
write_proof primary primary.pem "$(proof_text primary "$primary")x"; bad_proof 'not valid'
write_proof primary primary.pem "moonlight-desktop-lts-update-sig-v1\nrole=primary\npubkey=$primary\n"; bad_proof 'not valid'
: > keys/primary.proof; bad_proof malformed
echo "$(cat good-keys/primary.proof)0" > keys/primary.proof; bad_proof malformed
write_keys "$other" "$primary"; reject 'the proof of the primary key is not valid' check-keys
write_keys "$primary" "$other"

# Exactly the keys that the app rejects, from its own test
mapfile -t unsafe < <(sed -n '/::rejectsSmallOrderKeys()/,/^    };/p' "$scripts/../../tests/lts/updater/tst_updatecore.cpp" \
  | grep -oE '[0-9a-f]{64}')
[[ ${#unsafe[@]} -eq 14 ]] || fail "found ${#unsafe[@]} unsafe keys in tst_updatecore.cpp instead of 14"
for key in "${unsafe[@]}"; do
  write_keys "$key" "$other"; reject 'the primary public key is malformed or unsafe' check-keys
  write_keys "$primary" "$key"; reject 'the recovery public key is malformed or unsafe' check-keys --allow-none
done
f58=$(printf 'f%.0s' {1..58})
for key in "ebff${f58}7f" "ebff${f58}ff" "02$(printf '%062d' 0)" "ed${f58}fe7f" "edfe${f58}7f"; do
  write_keys "$key" "$other"; accept key primary
done
write_keys "$primary" "$other"

accept key primary
[[ "$(cat output)" == "$primary" ]] || fail "wrong primary key"
accept key recovery
[[ "$(cat output)" == "$other" ]] || fail "wrong recovery key"
write_keys '' "$other"; reject 'the primary public key is missing' check-keys
write_keys "$primary" ''; reject 'the recovery public key is missing' check-keys
write_keys "${primary^^}x" "$other"; reject 'the primary public key is missing or malformed' check-keys
write_keys "${primary:1}" "$other"; reject 'the primary public key is missing or malformed' check-keys
write_keys "$primary" "$primary"; reject 'both public keys are the same' check-keys
write_keys 2fb3b7780a8468cf41f4da19142ac19d379d22a96300aa49d2a8c1406173a226 "$other"; reject 'test vector' check-keys
: > updatepubkeys.h; reject 'the primary public key is missing' check-keys
write_keys "$primary" "$other"

# Files
version=1.0.0-rc.1
setup="MoonlightDesktopLTS-Setup-$version.exe"
packages=("$setup" "MoonlightDesktopLTS-Portable-x64-$version.zip" "MoonlightDesktopLTS-Portable-arm64-$version.zip")
make_release() {
  rm -rf release
  mkdir release
  local file
  for file in "${packages[@]}"; do echo "$file" > "release/$file"; done
  (cd release && sha256sum "${packages[@]}" > SHA256SUMS.txt)
}

make_release
accept check-files release $version
reject 'missing or empty' check-files release 1.0.0
reject 'missing or empty' check-files release $version --signed
echo x > release/extra.txt; reject 'unexpected files' check-files release $version
make_release; mkdir release/folder; reject 'unexpected files' check-files release $version
make_release; rm "release/${packages[1]}"; reject 'missing or empty' check-files release $version
make_release; : > "release/${packages[1]}"; reject 'missing or empty' check-files release $version
make_release; mv "release/$setup" real.exe; ln -s ../real.exe "release/$setup"; reject 'missing or empty' check-files release $version
make_release; echo x >> "release/$setup"; reject 'checksum does not match' check-files release $version
make_release; sed -i 1d release/SHA256SUMS.txt; reject 'lists other files' check-files release $version
make_release; head -n 1 release/SHA256SUMS.txt >> release/SHA256SUMS.txt; reject 'lists other files' check-files release $version
make_release; echo "$(printf '%064d' 0)  ../x" >> release/SHA256SUMS.txt; reject 'is malformed' check-files release $version

# Signature
make_release
"$scripts/sign-release.sh" sign --key primary.pem --installer "release/$setup" --version $version --out "release/$setup.sig" 2>/dev/null
accept check-files release $version --signed
reject 'unexpected files' check-files release $version
"$scripts/sign-release.sh" sign --key other.pem --installer "release/$setup" --version $version --out "release/$setup.sig" 2>/dev/null
reject 'the signature is not valid' check-files release $version --signed
write_keys '' "$other"; reject 'the primary public key is missing' check-files release $version --signed

# Rotation: 1.0.0 has the old primary key, 1.1.0 a new one. 1.2.0 must suit both.
openssl genpkey -algorithm ed25519 -out new.pem 2>/dev/null
new=$("$scripts/sign-release.sh" pubkey --key new.pem)
write_keys "$primary" "$other"
make_release
sign_with() { "$scripts/sign-release.sh" sign --key "$1" --installer "release/$setup" --version $version --out "release/$setup.sig" "${@:2}" 2>/dev/null; }
sign_with primary.pem
accept check-old-versions release $version
write_keys "$new" "$other"
echo "$primary $other" > keys/replaced.txt
sign_with new.pem
accept check-files release $version --signed
reject 'versions with replaced keys would reject this update' check-old-versions release $version
sign_with other.pem --append
accept check-files release $version --signed
accept check-old-versions release $version
for pair in "$primary $other" "$new $other"; do
  read -r trusted_primary trusted_recovery <<< "$pair"
  "$scripts/sign-release.sh" verify --pubkey "$trusted_primary" --pubkey "$trusted_recovery" --installer "release/$setup" \
    --version $version --sig "release/$setup.sig" 2>/dev/null || fail "a version that trusts $pair is stranded"
done
# A second rotation, now of the recovery key: all older pairs count, not only the last one
openssl genpkey -algorithm ed25519 -out new2.pem 2>/dev/null
new2=$("$scripts/sign-release.sh" pubkey --key new2.pem)
write_keys "$new" "$new2"
echo "$new $other" >> keys/replaced.txt
sign_with new.pem
reject 'would reject this update' check-old-versions release $version
sign_with other.pem --append
accept check-old-versions release $version
echo "$new" >> keys/replaced.txt
reject 'replaced.txt is malformed' check-old-versions release $version
rm keys/replaced.txt

# Changelog
export LTS_TEST_CHANGELOG="$work/changelog.md"
printf '%s\n' '# Changelog' '' '## Unreleased' '' '- future' '' '## 1.0.0' '' '- stable change' '' '## 1.0.0-rc.2' '' \
  "## $version" '' '- **First:** RC change' > changelog.md
accept check-changelog $version
accept check-changelog 1.0.0
reject "no section '## 1.0.0-rc.2', or it is empty" check-changelog 1.0.0-rc.2
reject "no section '## 1.0.0-rc'" check-changelog 1.0.0-rc
reject "no section '## 1.0.1'" check-changelog 1.0.1
reject "no section '## '" check-changelog ''

# Tag
export LTS_TEST_REPOSITORY="$work/repository"
git init --quiet repository
in_repository() { git -C repository -c user.name=test -c user.email=test@example.invalid "$@"; }
in_repository commit --quiet --allow-empty -m built
built=$(in_repository rev-parse HEAD)
in_repository tag v1.0.0-rc.1
in_repository tag -a -m annotated v1.0.0
# Must not be mistaken for refs/tags/v1.0.1
in_repository update-ref refs/tags/x/refs/tags/v1.0.1 "$built"
accept check-tag v1.0.0-rc.1 "$built"
accept check-tag v1.0.0 "$built"
in_repository commit --quiet --allow-empty -m later
later=$(in_repository rev-parse HEAD)
in_repository tag --force v1.0.0-rc.1 > /dev/null
in_repository tag --force -a -m moved v1.0.0 > /dev/null
reject "points to $later" check-tag v1.0.0-rc.1 "$built"
reject "points to $later" check-tag v1.0.0 "$built"
reject 'no longer exists' check-tag v1.0.1 "$built"
reject 'full commit hash' check-tag v1.0.0 "${built:0:8}"
reject 'full commit hash' check-tag v1.0.0 ''
LTS_TEST_REPOSITORY="$work/missing" reject 'could not read the tag' check-tag v1.0.0 "$built"

# Text
base=0123456789abcdef0123456789abcdef01234567
reject 'no section' notes 1.0.1 $base
accept notes $version $base
grep -qF -- '- **First:** RC change' output || fail "the changes are missing"
if grep -qE 'stable change|future' output; then fail "changes of other versions are listed"; fi
grep -qF "moonlight-qt/commit/$base" output && grep -qF 'Authenticode' output && grep -qF 'release candidate' output \
  || fail "the text of an RC is incomplete"
accept notes 1.0.0 $base
if grep -qF 'release candidate' output; then fail "a stable version is called a release candidate"; fi
reject 'full commit hash' notes $version 0123456

reject 'release.sh key' unknown
reject 'release.sh key'

if [[ $failures -gt 0 ]]; then
  echo "$failures of $count checks failed"
  exit 1
fi
echo "All $count checks passed"
