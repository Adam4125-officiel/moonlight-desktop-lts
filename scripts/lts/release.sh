#!/usr/bin/env bash
# The steps of the release jobs in .github/workflows/lts-windows.yml, so that they can be tested: see test-release.sh.
#
#   release.sh key primary|recovery               prints the public key in updatepubkeys.h
#   release.sh check-keys                         fails unless both public keys are set and different
#   release.sh check-files DIR VERSION            fails unless DIR holds exactly the packages and matching checksums
#   release.sh check-files DIR VERSION --signed   the same with a valid signature of the installer
#   release.sh notes VERSION BASE                 prints the release text. BASE is the upstream commit.
#
# Nothing here runs or unpacks a package.
set -euo pipefail
export LC_ALL=C

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
pubkeys="${LTS_TEST_PUBKEYS:-$root/app/lts/updater/updatepubkeys.h}"
changelog="$root/docs/lts/CHANGELOG.md"

# Throwaway key of the test vector in test-sign-release.sh
vector_key=2fb3b7780a8468cf41f4da19142ac19d379d22a96300aa49d2a8c1406173a226

die() { echo "release: $*" >&2; exit 1; }

key() {
  local name line pattern
  case "$1" in
    primary) name=UPDATE_PUBKEY_PRIMARY ;;
    recovery) name=UPDATE_PUBKEY_RECOVERY ;;
    *) die "unknown key: $1" ;;
  esac
  line=$(grep -E "^inline constexpr char $name\[\]" "$pubkeys" || true)
  pattern="^inline constexpr char $name\[\] = \"([0-9a-f]{64})\";$"
  [[ "${line%$'\r'}" =~ $pattern ]] || die "the $1 public key is missing or malformed"
  [[ "${BASH_REMATCH[1]}" != "$vector_key" ]] || die "the $1 public key is the one of the test vector"
  echo "${BASH_REMATCH[1]}"
}

check_keys() {
  local primary recovery
  primary=$(key primary)
  recovery=$(key recovery)
  [[ "$primary" != "$recovery" ]] || die "both public keys are the same"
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

notes() {
  local version=$1 base=$2 changes
  [[ "$base" =~ ^[0-9a-f]{40}$ ]] || die "the upstream base must be a full commit hash"

  echo "Moonlight Desktop LTS $version, an unofficial Windows build of Moonlight."
  echo
  if [[ "$version" == *-rc.* ]]; then
    echo "> [!WARNING]"
    echo "> This is a release candidate. It passed the automatic checks, but nobody has tested it by hand yet."
    echo
  fi

  # The section "## <version>" of the changelog, if there is one
  changes=$(awk -v heading="## $version" '/^## / { found = ($0 == heading); next } found' "$changelog")
  if [[ -n "${changes//[[:space:]]/}" ]]; then
    echo "### Changes"
    echo "$changes"
    echo
  fi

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
  check-keys/0) check_keys ;;
  check-files/2 | check-files/3) check_files "$@" ;;
  notes/2) notes "$@" ;;
  *) sed -n '4,8p' "$0" >&2; exit 2 ;;
esac
