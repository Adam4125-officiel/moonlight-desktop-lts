#!/usr/bin/env bash
# Tests setup-keys.sh and "release.sh import-keys" with throwaway keys in a temporary directory. Also runs in Git Bash.
set -euo pipefail
export LC_ALL=C

scripts="$(cd "$(dirname "$0")" && pwd)"
work=$(cd "$(mktemp -d)" && pwd -P)
trap 'rm -rf "$work"' EXIT
cd "$work"

count=0
failures=0
fail() { echo "FAIL: $*"; failures=$((failures + 1)); }

accept() {
  count=$((count + 1))
  bash "$scripts/$1" "${@:2}" > output 2>&1 < "${stdin:-/dev/null}" || fail "rejected: $* ($(cat output))"
}

reject() {
  local message=$1; shift
  count=$((count + 1))
  if bash "$scripts/$1" "${@:2}" > output 2>&1 < /dev/null; then
    fail "accepted: $*"
  elif ! grep -qF -- "$message" output; then
    fail "wrong error for $*: $(cat output)"
  fi
}

names() { (cd "$1" && find . -mindepth 1 | sort | tr '\n' ' '); }

# Creating keys
accept setup-keys.sh "$work/my keys"
cp output screen
[[ "$(names 'my keys')" == './primary-private.pem ./public-keys.txt ./recovery-private.pem ' ]] || fail "files: $(names 'my keys')"
grep -qF 'UPDATE_SIGNING_KEY' screen || fail "the next steps are missing"
for role in primary recovery; do
  [[ "$(bash "$scripts/sign-release.sh" pubkey --key "my keys/$role-private.pem")" \
    == "$(sed -n "s/^$role=//p" 'my keys/public-keys.txt')" ]] || fail "wrong $role public key"
done

# Neither the screen nor the public file has anything of the private keys, in any encoding
private_parts() {
  local pem
  for pem in "$1"/*.pem; do
    sed -n 2p "$pem"
    openssl pkey -in "$pem" -outform DER | tail -c 32 | od -An -v -tx1 | tr -d ' \n'
    echo
  done
}
private_parts 'my keys' > private
[[ $(grep -c . private) -eq 4 ]] || fail "could not read the private keys"
bash -x "$scripts/setup-keys.sh" "$work/traced" > traced.txt 2>&1 || fail "tracing"
private_parts traced >> private
for file in screen 'my keys/public-keys.txt' traced.txt traced/public-keys.txt; do
  if grep -qiFf private "$file"; then fail "$file has a private key"; fi
  if grep -q PRIVATE "$file"; then fail "$file has a private key"; fi
done

# Never overwrites, not even one of the files
cp -r 'my keys' before
reject 'exists already' setup-keys.sh "$work/my keys"
diff -r before 'my keys' || fail "a refused run changed something"
mkdir partly
echo mine > partly/recovery-private.pem
reject 'exists already' setup-keys.sh partly
[[ "$(names partly)" == './recovery-private.pem ' && "$(cat partly/recovery-private.pem)" == mine ]] || fail "changed: partly"

# Places
mkdir -p repository/.git worktree bare/objects bare/refs
echo 'gitdir: elsewhere' > worktree/.git
: > bare/HEAD
for place in repository repository/new/folder worktree/keys bare/keys; do
  reject 'is inside the git repository' setup-keys.sh "$place"
done
[[ ! -e repository/new && ! -e worktree/keys && ! -e bare/keys ]] || fail "a refused run created a folder"
reject 'inside the git repository' setup-keys.sh "$scripts/keys-test"
reject 'copied to the cloud' setup-keys.sh "$work/OneDrive - Test/keys"
reject 'is not a folder' setup-keys.sh private
reject 'only one folder' setup-keys.sh my keys
reject 'unknown argument' setup-keys.sh --force
echo "$work/asked" > answer
stdin=answer accept setup-keys.sh
[[ -f asked/public-keys.txt ]] || fail "the typed folder was not used"

# Importing
export LTS_TEST_PUBKEYS="$work/updatepubkeys.h"
export LTS_TEST_PROOFS="$work/proofs"
reset_target() {
  rm -rf proofs
  sed -E 's/(UPDATE_PUBKEY_[A-Z]+\[\] = )"[^"]*"/\1""/' "$scripts/../../app/lts/updater/updatepubkeys.h" > updatepubkeys.h
}
reset_target
cp updatepubkeys.h empty.h
public="$work/public.txt"
cp 'my keys/public-keys.txt' "$public"
accept release.sh import-keys "$public"
accept release.sh check-keys
for role in primary recovery; do
  accept release.sh key $role
  [[ "$(cat output)" == "$(sed -n "s/^$role=//p" "$public")" ]] || fail "wrong $role key imported"
done
[[ $(diff empty.h updatepubkeys.h | grep -c '^>') -eq 2 ]] || fail "more than the two keys changed"
accept release.sh import-keys "$public"
reject 'there is another primary key already' release.sh import-keys traced/public-keys.txt

# As it arrives from Windows or a chat
reset_target
sed 's/$/\r/' "$public" > sent.txt
printf '\r\n' >> sent.txt
accept release.sh import-keys sent.txt
reset_target
printf '%s' "$(cat "$public")" > sent.txt
accept release.sh import-keys sent.txt

# Nothing is written unless all of it is fine
reset_target
primary=$(sed -n 's/^primary=//p' "$public")
other=$(sed -n 's/^primary=//p' traced/public-keys.txt)
bad_file() {
  reject "$1" release.sh import-keys bad.txt
  cmp -s empty.h updatepubkeys.h && [[ ! -e proofs ]] || { fail "a refused import changed something: $1"; reset_target; }
}
: > bad.txt; bad_file 'not made by setup-keys.sh'
sed 1d "$public" > bad.txt; bad_file 'not made by setup-keys.sh'
sed "s/$primary/$other/" "$public" > bad.txt; bad_file 'the proof of the primary key is not valid'
sed 's/^primary/x/; s/^recovery/primary/; s/^x/recovery/' "$public" > bad.txt; bad_file 'proof of the primary key is not valid'
sed "s/$primary/$(printf '%064d' 0)/" "$public" > bad.txt; bad_file 'malformed or unsafe'
sed "s/$primary/${primary^^}Z/" "$public" > bad.txt; bad_file 'malformed or unsafe'
sed '/^recovery-proof/d' "$public" > bad.txt; bad_file 'the proof of the recovery key is malformed'
sed '/^recovery/d' "$public" > bad.txt; bad_file 'must hold both keys'
{ cat "$public"; echo 'extra=1'; } > bad.txt; bad_file 'unexpected line'
{ cat "$public"; echo "primary=$other"; } > bad.txt; bad_file 'unexpected line'
{ cat "$public"; cat 'my keys/primary-private.pem'; } > bad.txt; bad_file 'holds a private key'

# Replacing one key of a published version, then both
{ sed -n '1p; /^primary/p' "$public"; } > bad.txt
reset_target
reject 'the primary public key is missing' release.sh import-keys "$public" --rotate
accept release.sh import-keys "$public"
recovery=$(sed -n 's/^recovery=//p' "$public")
reject 'the primary key was used before' release.sh import-keys bad.txt --rotate
reject 'unknown argument' release.sh import-keys "$public" --force
accept setup-keys.sh rotated --only primary
[[ "$(names rotated)" == './primary-private.pem ./public-keys.txt ' ]] || fail "files: $(names rotated)"
if grep -q recovery output rotated/public-keys.txt; then fail "--only primary mentions the recovery key"; fi
new=$(sed -n 's/^primary=//p' rotated/public-keys.txt)
reject 'must hold both keys' release.sh import-keys rotated/public-keys.txt
accept release.sh import-keys rotated/public-keys.txt --rotate
accept release.sh check-keys
accept release.sh key primary; [[ "$(cat output)" == "$new" ]] || fail "the primary key was not replaced"
accept release.sh key recovery; [[ "$(cat output)" == "$recovery" ]] || fail "the recovery key changed"
[[ "$(cat proofs/replaced.txt)" == "$primary $recovery" ]] || fail "the old keys were not remembered"
reject 'was used before' release.sh import-keys rotated/public-keys.txt --rotate
reject 'was used before' release.sh import-keys "$public" --rotate
accept release.sh import-keys traced/public-keys.txt --rotate
[[ "$(cat proofs/replaced.txt)" == "$primary $recovery"$'\n'"$new $recovery" ]] || fail "the old keys were not remembered"
accept setup-keys.sh spare --only recovery
[[ "$(names spare)" == './public-keys.txt ./recovery-private.pem ' ]] || fail "files: $(names spare)"
reject "--only needs 'primary' or 'recovery'" setup-keys.sh spare2 --only both
echo x >> proofs/replaced.txt
reject 'replaced.txt is malformed' release.sh check-keys

if [[ $failures -gt 0 ]]; then
  echo "$failures of $count checks failed"
  exit 1
fi
echo "All $count checks passed"
