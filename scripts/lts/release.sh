#!/usr/bin/env bash
# The steps of the release jobs in .github/workflows/lts-windows.yml, so that they can be tested: see test-release.sh.
#
#   release.sh key primary|recovery               prints the public key in updatepubkeys.h
#   release.sh check-keys [--allow-none]          fails unless both public keys are set, safe, different and proven.
#                                                 --allow-none accepts that neither key is set yet.
#   release.sh import-keys FILE [--rotate]        takes over the public-keys.txt of setup-keys.sh. --rotate replaces one
#                                                 or both keys of published versions, and remembers the old ones.
#   release.sh check-files DIR VERSION            fails unless DIR holds exactly the packages and matching checksums
#   release.sh check-files DIR VERSION --signed   the same with a valid signature of the installer
#   release.sh check-old-versions DIR VERSION     fails unless versions with replaced keys accept the signature file too
#   release.sh check-changelog VERSION            fails unless the changelog says what changed in VERSION
#   release.sh check-tag TAG COMMIT               fails unless TAG in our repository still points to COMMIT
#   release.sh notes VERSION BASE                 prints the release text. BASE is the upstream commit.
#
# Nothing here runs or unpacks a package. Needs OpenSSL 3 for the keys.
#
# scripts/lts/keys holds a proof per key, made by setup-keys.sh, that the owner has the private key. Without it, a typing
# mistake or a wrong file would only show up when updates fail for everyone.
#
# replaced.txt in the same folder has the key pairs that older published versions trust, one "<primary> <recovery>" per
# line. Those versions update straight to the newest one, so every release needs a signature that they accept.
set -euo pipefail
export LC_ALL=C

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
pubkeys="${LTS_TEST_PUBKEYS:-$root/app/lts/updater/updatepubkeys.h}"
changelog="${LTS_TEST_CHANGELOG:-$root/docs/lts/CHANGELOG.md}"
proofs="${LTS_TEST_PROOFS:-$root/scripts/lts/keys}"
repository="${LTS_TEST_REPOSITORY:-https://github.com/Adam4125-officiel/moonlight-desktop-lts.git}"

# Throwaway key of the test vector in test-sign-release.sh
vector_key=2fb3b7780a8468cf41f4da19142ac19d379d22a96300aa49d2a8c1406173a226

die() { echo "release: $*" >&2; exit 1; }

# The same rules as parseUpdatePublicKey() in app/lts/updater/updatesignature.cpp: 64 lowercase hex characters, no
# point of small order, and y below 2^255 - 19. The top bit is the sign of x and doesn't count.
usable_key() {
  local key=$1 small
  [[ "$key" =~ ^[0-9a-f]{64}$ ]] || return 1
  key="${key:0:62}$(printf '%x' $((0x${key:62:1} & 7)))${key:63:1}"
  for small in 0000000000000000000000000000000000000000000000000000000000000000 \
    0100000000000000000000000000000000000000000000000000000000000000 \
    26e8958fc2b227b045c3f489f2ef98f0d5dfac05d3c63339b13802886d53fc05 \
    c7176a703d4dd84fba3c0b760d10670f2a2053fa2c39ccc64ec7fd7792ac037a \
    ecffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f; do
    [[ "$key" != "$small" ]] || return 1
  done
  [[ ! "$key" =~ ^(e[d-f]|f[0-9a-f])f{60}7f$ ]]
}

# Any key that is about to be used or stored goes through here
require_key() {
  usable_key "$2" || die "the $1 public key is malformed or unsafe"
  [[ "$2" != "$vector_key" ]] || die "the $1 public key is the one of the test vector"
}

# The signed text is the same as in setup-keys.sh. Its first line differs from the one of an update.
check_proof() {
  local role=$1 key=$2 proof=$3 valid=0 temporary
  [[ "$proof" =~ ^[0-9a-f]{128}$ ]] || die "the proof of the $role key is malformed"
  [[ "$(openssl version)" =~ ^OpenSSL\ [3-9]\. ]] || die "OpenSSL 3 or newer is required"
  temporary=$(mktemp -d)
  printf 'moonlight-desktop-lts-update-key-proof-v1\nrole=%s\npubkey=%s\n' "$role" "$key" > "$temporary/message"
  from_hex "302a300506032b6570032100$key" > "$temporary/key.der"
  from_hex "$proof" > "$temporary/proof"
  openssl pkeyutl -verify -pubin -keyform DER -inkey "$temporary/key.der" -rawin -in "$temporary/message" \
    -sigfile "$temporary/proof" > /dev/null 2>&1 && valid=1
  rm -rf "$temporary"
  [[ $valid -eq 1 ]] || die "the proof of the $role key is not valid"
}

from_hex() { printf '%b' "$(sed 's/../\\x&/g' <<< "$1")"; }

key() {
  local name line pattern value
  case "$1" in
    primary) name=UPDATE_PUBKEY_PRIMARY ;;
    recovery) name=UPDATE_PUBKEY_RECOVERY ;;
    *) die "unknown key: $1" ;;
  esac
  line=$(grep -E "^inline constexpr char $name\[\]" "$pubkeys" || true)
  pattern="^inline constexpr char $name\[\] = \"([0-9a-f]{64})\";$"
  [[ "${line%$'\r'}" =~ $pattern ]] || die "the $1 public key is missing or malformed"
  value=${BASH_REMATCH[1]}
  require_key "$1" "$value"
  echo "$value"
}

# Whether the key is still the empty placeholder
no_key() { grep -qE "^inline constexpr char UPDATE_PUBKEY_$1\[\] = \"\";"$'\r?$' "$pubkeys"; }

check_keys() {
  local primary recovery role proof
  [[ -z "${1:-}" || "$1" == --allow-none ]] || die "unknown argument: $1"
  if [[ -n "${1:-}" ]] && no_key PRIMARY && no_key RECOVERY; then
    echo "release: there are no public keys yet, so updates are disabled"
    return
  fi

  primary=$(key primary)
  recovery=$(key recovery)
  [[ "$primary" != "$recovery" ]] || die "both public keys are the same"
  check_replaced
  for role in primary recovery; do
    [[ -f "$proofs/$role.proof" ]] || die "the proof of the $role key is missing"
    proof=$(tr -d '\r' < "$proofs/$role.proof")
    check_proof "$role" "${!role}" "$proof"
  done
}

check_replaced() {
  local pattern='^[0-9a-f]{64} [0-9a-f]{64}$'
  [[ -f "$proofs/replaced.txt" ]] || return 0
  if tr -d '\r' < "$proofs/replaced.txt" | grep -qvE "$pattern"; then die "replaced.txt is malformed"; fi
}

check_old_versions() {
  local dir=$1 version=$2 installer="MoonlightDesktopLTS-Setup-$2.exe" primary recovery failed=0
  check_replaced
  [[ -f "$proofs/replaced.txt" ]] || return 0
  while read -r primary recovery; do
    "$root/scripts/lts/sign-release.sh" verify --pubkey "$primary" --pubkey "$recovery" --installer "$dir/$installer" \
      --version "$version" --sig "$dir/$installer.sig" < /dev/null || failed=1
  done < <(tr -d '\r' < "$proofs/replaced.txt")
  [[ $failed -eq 0 ]] || die "versions with replaced keys would reject this update. Append a signature by a key that they \
trust: sign-release.sh sign --append"
}

import_keys() {
  local file=$1 rotate=${2:-} name value role old_primary old_recovery
  [[ -z "$rotate" || "$rotate" == --rotate ]] || die "unknown argument: $rotate"
  local -A new=()
  [[ -f "$file" ]] || die "file not found: $file"
  if grep -q PRIVATE "$file"; then
    die "$file holds a private key, which was therefore shown to others. Create new keys."
  fi

  # The file may have passed through a chat or Windows, so \r and empty lines are fine. Anything else is not.
  exec 3< <(tr -d '\r' < "$file" | grep -v '^[[:space:]]*$')
  read -r value <&3 || true
  [[ "$value" == moonlight-desktop-lts-public-keys-v1 ]] || die "$file was not made by setup-keys.sh"
  while IFS='=' read -r name value <&3 || [[ -n "$name" ]]; do
    [[ "$name" =~ ^(primary|recovery)(-proof)?$ && -z "${new[$name]:-}" ]] || die "unexpected line in $file: $name"
    new[$name]=$value
  done
  exec 3<&-

  # Everything is checked before anything is written
  local roles=()
  for role in primary recovery; do
    [[ -n "${new[$role]:-}${new[$role-proof]:-}" ]] || continue
    require_key "$role" "${new[$role]:-}"
    check_proof "$role" "${new[$role]}" "${new[$role-proof]:-}"
    roles+=("$role")
  done
  if [[ -n "$rotate" ]]; then
    [[ ${#roles[@]} -gt 0 ]] || die "$file has no keys"
    check_keys
    old_primary=$(key primary)
    old_recovery=$(key recovery)
    for role in "${roles[@]}"; do
      if [[ "$old_primary $old_recovery $(cat "$proofs/replaced.txt" 2> /dev/null)" == *"${new[$role]}"* ]]; then
        die "the $role key was used before"
      fi
    done
  else
    [[ ${#roles[@]} -eq 2 ]] || die "$file must hold both keys"
    for role in "${roles[@]}"; do
      no_key "${role^^}" || [[ "$(key "$role")" == "${new[$role]}" ]] \
        || die "there is another $role key already. If a published version has it, use --rotate."
    done
  fi
  [[ "${new[primary]:-}" != "${new[recovery]:-}" ]] || die "both public keys are the same"

  mkdir -p "$proofs"
  [[ -z "$rotate" ]] || echo "$old_primary $old_recovery" >> "$proofs/replaced.txt"
  for role in "${roles[@]}"; do
    sed -i -E "s/^(inline constexpr char UPDATE_PUBKEY_${role^^}\[\] = )\"[0-9a-f]*\";/\1\"${new[$role]}\";/" "$pubkeys"
    echo "${new[$role-proof]}" > "$proofs/$role.proof"
  done
  check_keys
  for role in "${roles[@]}"; do echo "release: the $role key is now $(key "$role")"; done
}

check_files() {
  local dir=$1 version=$2 signed=${3:-}
  local installer="MoonlightDesktopLTS-Setup-$version.exe"
  local packages=("MoonlightDesktopLTS-Portable-arm64-$version.zip" "MoonlightDesktopLTS-Portable-x64-$version.zip"
                  "$installer")
  local expected=("${packages[@]}" SHA256SUMS.txt)
  [[ -z "$signed" || "$signed" == --signed ]] || die "unknown argument: $signed"
  [[ -z "$signed" ]] || expected+=("$installer.sig")

  local file
  for file in "${expected[@]}"; do
    [[ -f "$dir/$file" && ! -L "$dir/$file" && -s "$dir/$file" ]] || die "missing or empty: $file"
  done
  [[ $(find "$dir" -mindepth 1 -printf x | wc -c) -eq ${#expected[@]} ]] || die "unexpected files in $dir"

  # "<hash>  <name>" for each package and nothing else
  local listed
  grep -qvE '^[0-9a-f]{64}  [A-Za-z0-9.-]+$' "$dir/SHA256SUMS.txt" && die "SHA256SUMS.txt is malformed"
  listed=$(cut -c67- "$dir/SHA256SUMS.txt" | sort)
  [[ "$listed" == "$(printf '%s\n' "${packages[@]}" | sort)" ]] || die "SHA256SUMS.txt lists other files"
  (cd "$dir" && sha256sum --check --strict --quiet SHA256SUMS.txt) || die "a checksum does not match"

  if [[ -n "$signed" ]]; then
    local primary
    primary=$(key primary)
    "$root/scripts/lts/sign-release.sh" verify --pubkey "$primary" --installer "$dir/$installer" \
      --version "$version" --sig "$dir/$installer.sig" || die "the signature is not valid"
  fi
}

# Prints the section "## <version>" of the changelog
changes() {
  local text
  text=$(awk -v heading="## $1" '{ sub(/\r$/, "") } /^## / { found = ($0 == heading); next } found' "$changelog")
  [[ -n "${text//[[:space:]]/}" ]] || die "CHANGELOG.md has no section '## $1', or it is empty"
  echo "$text"
}

# Asks the server, because a tag can be moved while the build runs or waits for its approval
check_tag() {
  local tag=$1 commit=$2 refs found
  [[ "$commit" =~ ^[0-9a-f]{40}$ ]] || die "the commit must be a full commit hash"
  refs=$(timeout 60 git ls-remote "$repository" "refs/tags/$tag" "refs/tags/$tag^{}") || die "could not read the tag $tag"

  # An annotated tag has a second line, ending in ^{}, with the commit
  found=$(awk -v ref="refs/tags/$tag" '$2 == ref { commit = $1 } $2 == ref "^{}" { peeled = $1 }
    END { print peeled ? peeled : commit }' <<< "$refs")
  [[ -n "$found" ]] || die "the tag $tag no longer exists"
  [[ "$found" == "$commit" ]] || die "the tag $tag points to $found, but $commit was built"
}

notes() {
  local version=$1 base=$2 changes
  [[ "$base" =~ ^[0-9a-f]{40}$ ]] || die "the upstream base must be a full commit hash"
  changes=$(changes "$version")

  echo "Moonlight Desktop LTS $version, an unofficial Windows build of Moonlight."
  echo
  if [[ "$version" == *-rc.* ]]; then
    echo "> [!WARNING]"
    echo "> This is a release candidate. It passed the automatic checks, but nobody has tested it by hand yet."
    echo
  fi

  echo "### Changes"
  echo "$changes"
  echo

  # One line per paragraph: GitHub shows line breaks in release texts
  cat <<END
### Download

- **Installer:** \`MoonlightDesktopLTS-Setup-$version.exe\`, for x64 and ARM64. It installs next to official Moonlight.
- **Portable:** \`MoonlightDesktopLTS-Portable-x64-$version.zip\` or \`MoonlightDesktopLTS-Portable-arm64-$version.zip\`.
- **"Unknown publisher":** Windows shows this because the builds have no Authenticode signature. The \`.sig\` file is for the updater in the app, which only installs updates with a valid signature. \`SHA256SUMS.txt\` has the checksums.

### Base

Moonlight Qt commit [\`${base:0:8}\`](https://github.com/moonlight-stream/moonlight-qt/commit/$base).
END
}

command=${1:-}
[[ $# -gt 0 ]] && shift
case "$command/$#" in
  key/1) key "$1" ;;
  check-keys/0 | check-keys/1) check_keys "$@" ;;
  import-keys/1 | import-keys/2) import_keys "$@" ;;
  check-files/2 | check-files/3) check_files "$@" ;;
  check-old-versions/2) check_old_versions "$@" ;;
  check-changelog/1) changes "$1" > /dev/null ;;
  check-tag/2) check_tag "$@" ;;
  notes/2) notes "$@" ;;
  *) sed -n '4,14p' "$0" >&2; exit 2 ;;
esac
