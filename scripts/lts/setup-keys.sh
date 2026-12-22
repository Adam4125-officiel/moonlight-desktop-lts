#!/usr/bin/env bash
# Creates the keys that sign updates of Moonlight Desktop LTS. Only for the owner, on their own PC, in Git Bash (or any
# bash) with OpenSSL 3. Works without the rest of the repository.
#
#   bash setup-keys.sh [FOLDER] [--only primary|recovery]
#
# FOLDER gets the private keys, which nobody else may ever see, and public-keys.txt, which is made to be sent and is
# read by "release.sh import-keys". --only replaces one key later on, see docs/lts/FEATURE-updater.md.
#
# public-keys.txt also holds a proof for each key: a signature over the text in write_proof_message(), which shows that
# the private key exists and works. The text differs from that of an update in its first line, so neither signature can
# pass as the other. release.sh has the same text.
set +x -euo pipefail
export LC_ALL=C

die() { echo "setup-keys: $*" >&2; exit 1; }

folder=''
roles=(primary recovery)
while [[ $# -gt 0 ]]; do
  case "$1" in
    --only)
      [[ "${2:-}" == primary || "${2:-}" == recovery ]] || die "--only needs 'primary' or 'recovery'"
      roles=("$2")
      shift 2
      ;;
    -*) die "unknown argument: $1" ;;
    *)
      [[ -z "$folder" ]] || die "give only one folder, in quotes if it has spaces"
      folder=$1
      shift
      ;;
  esac
done

[[ "$(openssl version 2>/dev/null)" =~ ^OpenSSL\ [3-9]\. ]] \
  || die "OpenSSL 3 or newer is needed. Install the current Git for Windows and use Git Bash."

if [[ -z "$folder" ]]; then
  default="$HOME/moonlight-desktop-lts-keys"
  read -r -p "Folder for the keys [$default]: " folder || die "no folder given"
  folder=${folder:-$default}
fi
# C:\keys -> /c/keys
if command -v cygpath > /dev/null; then
  folder=$(cygpath -u -- "$folder")
fi

# Private keys must not end up in a commit or in the cloud. Checked before anything is created.
check_place() {
  local place=$1
  shopt -s nocasematch
  if [[ "$place" =~ (onedrive|dropbox|google\ ?drive|icloud) ]]; then
    die "$place looks like a folder that is copied to the cloud. Choose another one."
  fi
  shopt -u nocasematch
  while true; do
    if [[ -e "$place/.git" || ( -f "$place/HEAD" && -d "$place/objects" && -d "$place/refs" ) ]]; then
      die "$folder is inside the git repository $place. Choose another folder."
    fi
    [[ "$place" != "$(dirname "$place")" ]] || break
    place=$(dirname "$place")
  done
}
existing=$folder
rest=''
while [[ ! -d "$existing" ]]; do
  [[ ! -e "$existing" && ! -L "$existing" ]] || die "$existing is not a folder"
  rest="/$(basename "$existing")$rest"
  existing=$(dirname "$existing")
done
folder="$(cd "$existing" && pwd -P)$rest"
check_place "$folder"

umask 077
mkdir -p "$folder"
files=(public-keys.txt)
for role in "${roles[@]}"; do files+=("$role-private.pem"); done
for file in "${files[@]}"; do
  [[ ! -e "$folder/$file" && ! -L "$folder/$file" ]] \
    || die "$folder/$file exists already. Nothing was changed. Choose an empty folder."
done

# Complete or not at all
work=$(mktemp -d "$folder/.new-XXXXXXXX")
trap 'rm -rf "$work"' EXIT

to_hex() { od -An -v -tx1 | tr -d ' \n'; }

write_proof_message() {
  printf 'moonlight-desktop-lts-update-key-proof-v1\nrole=%s\npubkey=%s\n' "$1" "$2"
}

echo "moonlight-desktop-lts-public-keys-v1" > "$work/public-keys.txt"
keys=()
for role in "${roles[@]}"; do
  private="$work/$role-private.pem"
  openssl genpkey -algorithm ed25519 -out "$private" 2> /dev/null || die "could not create the $role key"

  # The DER form of an Ed25519 public key is a fixed 12-byte header and the 32 key bytes
  openssl pkey -in "$private" -pubout -outform DER -out "$work/public.der" 2> /dev/null \
    || die "could not read the $role key"
  der=$(to_hex < "$work/public.der")
  [[ "$der" =~ ^302a300506032b6570032100([0-9a-f]{64})$ ]] || die "unexpected format of the $role key"
  key=${BASH_REMATCH[1]}
  keys+=("$key")

  write_proof_message "$role" "$key" > "$work/message"
  openssl pkeyutl -sign -inkey "$private" -rawin -in "$work/message" -out "$work/proof" 2> /dev/null \
    || die "could not sign with the $role key"
  openssl pkeyutl -verify -pubin -keyform DER -inkey "$work/public.der" -rawin -in "$work/message" \
    -sigfile "$work/proof" > /dev/null 2>&1 || die "the $role key does not work"
  printf '%s=%s\n%s-proof=%s\n' "$role" "$key" "$role" "$(to_hex < "$work/proof")" >> "$work/public-keys.txt"
done
[[ ${#keys[@]} -eq 1 || "${keys[0]}" != "${keys[1]}" ]] || die "both keys are the same"

for file in "${files[@]}"; do
  mv -n "$work/$file" "$folder/$file"
  [[ ! -e "$work/$file" ]] || die "could not create $folder/$file"
done

shown=$folder
if command -v cygpath > /dev/null; then
  shown=$(cygpath -w -- "$folder")
fi
echo
echo "Done. The files are in $shown"
echo
echo "  public-keys.txt       Nothing in it is secret. This is the only file to send."
for role in "${roles[@]}"; do
  printf '  %-21s SECRET. Never send it or paste it into a chat.\n' "$role-private.pem"
done
echo
echo "Next steps:"
step=1
echo "$step. Send public-keys.txt."
for role in "${roles[@]}"; do
  step=$((step + 1))
  if [[ "$role" == primary ]]; then
    echo "$step. On GitHub, open the repository, then Settings > Environments > release. Set the environment secret"
    echo "   UPDATE_SIGNING_KEY to the whole text of primary-private.pem (open it with Notepad)."
  else
    echo "$step. Copy recovery-private.pem to two USB sticks and keep them in different places. It is only needed if the"
    echo "   primary key is lost, stolen or replaced. Never put it on GitHub."
  fi
done
echo "$((step + 1)). When the first release signed with the new keys is out, delete the secret files from this PC and empty"
echo "   the recycle bin."
