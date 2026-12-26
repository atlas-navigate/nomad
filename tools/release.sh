#!/usr/bin/env bash
# Makes a new version of NOMAD and publishes it on GitHub. Every NOMAD with Wi-Fi then offers it.
#
#   tools/release.sh key                     once: makes the key that signs updates, and asks you for a passphrase
#   tools/release.sh try NOTES.txt           builds, checks and signs in dist/release-<version>, and uploads nothing
#   tools/release.sh publish NOTES.txt       the same, then uploads a draft, checks it, and asks before it becomes public
#
# Before a release: raise NOMAD_VERSION in firmware/core/update.h, and commit. NOTES.txt says in a few plain lines what is new.
# Needs PlatformIO, OpenSSL and a small map extract for the tests (OSM, below). "publish" also needs gh, logged in to GitHub.
#   NOMAD_KEY    the private key               ~/nomad-keys/release.pem
#   OSM          the extract for the tests     work/small/district-of-columbia-*.osm.pbf: two tests drive through Washington
#   ATLAS        a folder of Atlas Control, for the tests that need it (optional)
set -euo pipefail
cd "$(dirname "$0")/.."
REPO="${NOMAD_REPO:-atlas-navigate/nomad}"
KEY="${NOMAD_KEY:-$HOME/nomad-keys/release.pem}"
HEADER="${NOMAD_KEY_HEADER:-firmware/core/release_key.h}"
PATH="$PATH:$PWD/.venv/bin"
die() { echo "release: $*" >&2; exit 1; }

public_in_header() { sed -n '/-----BEGIN/,/-----END/{s/.*\(-----BEGIN\)/\1/;s/\(END PUBLIC KEY-----\).*/\1/;p}' "$HEADER"; }

make_key() {
  [[ ! -e "$KEY" ]] || die "$KEY exists already. NOMADs only accept updates signed with the key they were built with, so keep it."
  mkdir -p "$(dirname "$KEY")"
  chmod 700 "$(dirname "$KEY")"
  echo "Choose a passphrase. Without it, or without this file, you can never publish an update again: keep a copy of both."
  (umask 077 && openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -aes-256-cbc -out "$KEY.new")
  echo "The same passphrase once more, to read the public half:"
  local public
  public="$(openssl pkey -in "$KEY.new" -pubout)" || { rm -f "$KEY.new"; die "no key was made"; }
  mv "$KEY.new" "$KEY"
  {
    echo '// The public half of the key that signs NOMAD'"'"'s updates. Made by "tools/release.sh key". The private half never comes near this folder.'
    echo '#pragma once'
    echo 'namespace nomad {'
    echo "constexpr const char *RELEASE_KEY = R\"($public"
    echo ')";'
    echo '}'
  } > "$HEADER"
  echo "Private key: $KEY"
  echo "Public half: $HEADER. Commit it, then build NOMAD again."
}

check_files() {                                           # a release, checked as a NOMAD does it
  (cd "$1" && openssl dgst -sha256 -verify <(printf '%s\n' "$PUBLIC") -signature nomad-update.json.sig nomad-update.json) || die "the signature is wrong"
  python3 - "$1" <<'PY' || die "the files do not match the list"
import hashlib, json, sys
folder = sys.argv[1]
j = json.load(open(folder + '/nomad-update.json'))
for b in ('nomad', 'nomad_old_chip'):
    d = open(f'{folder}/update-{b}.bin', 'rb').read()
    assert (len(d), hashlib.sha256(d).hexdigest()) == (j[b + '_size'], j[b + '_sha256']), b
PY
}

make_release() {
  local notes="$1" osm="${OSM:-}"
  [[ -f "$notes" ]] || die "say what is new in a text file: tools/release.sh $MODE NOTES.txt"
  notes="$(realpath "$notes")"
  VERSION="$(sed -n 's/^#define NOMAD_VERSION "\(.*\)"$/\1/p' firmware/core/update.h)"
  DIR="$PWD/dist/release-$VERSION"
  PUBLIC="$(public_in_header)"
  [[ -n "$PUBLIC" ]] || die "there is no release key yet: tools/release.sh key"
  [[ -f "$KEY" ]] || die "the private key is not at $KEY"
  if [[ -z "${NOMAD_PROGRAMS:-}" ]]; then                 # set only by sim/test_update.py, which brings its own programs
    [[ -z "$(git status --porcelain)" ]] || die "commit your changes first, so that this version can be found again"
    [[ -n "$osm" ]] || osm="$(ls work/small/district-of-columbia-*.osm.pbf 2>/dev/null | tail -1)" || true
    [[ -f "$osm" ]] || die "the tests need the map extract of Washington, D.C.: OSM=district-of-columbia.osm.pbf"
    echo "== tests"
    sim/run_all.sh "$osm" ${ATLAS:+"$ATLAS"}
    echo "== building both chip versions"
    (cd firmware && pio run -s -e nomad -e nomad_old_chip)
    NOMAD_PROGRAMS="$PWD/firmware/.pio/build"
  else
    DIR="${NOMAD_OUT:?}"
  fi
  rm -rf "$DIR"
  mkdir -p "$DIR"
  cp "$NOMAD_PROGRAMS/nomad/firmware.bin" "$DIR/update-nomad.bin"
  cp "$NOMAD_PROGRAMS/nomad_old_chip/firmware.bin" "$DIR/update-nomad_old_chip.bin"
  cp "$NOMAD_PROGRAMS/nomad/firmware.factory.bin" "$DIR/nomad_waveshare_p4_43.bin"
  cp "$NOMAD_PROGRAMS/nomad_old_chip/firmware.factory.bin" "$DIR/nomad_waveshare_p4_43_old_chip.bin"
  python3 tools/update_list.py "$VERSION" "$notes" "$DIR" > "$DIR/nomad-update.json"
  echo "== signing (it asks for your passphrase)"
  openssl dgst -sha256 -sign "$KEY" -out "$DIR/nomad-update.json.sig" "$DIR/nomad-update.json"
  check_files "$DIR"
  NOTES="$notes"
  echo "== version $VERSION is ready in $DIR"
}

publish() {
  local tag="v$VERSION" newest check ans
  command -v gh > /dev/null || die "publishing needs gh, the GitHub command line program"
  ! gh release view "$tag" --repo "$REPO" > /dev/null 2>&1 || die "$tag exists already on GitHub. Raise NOMAD_VERSION, or remove that draft"
  newest="$(gh release list --repo "$REPO" --exclude-drafts --exclude-pre-releases --limit 100 --json tagName --jq '.[].tagName' | sed 's/^v//' | sort -V | tail -1)"
  [[ -z "$newest" || "$(printf '%s\n%s\n' "$newest" "$VERSION" | sort -V | tail -1)" == "$VERSION" ]] || die "version $newest is newer than $VERSION, so no NOMAD would take it"
  git fetch -q origin
  [[ -n "$(git branch -r --contains HEAD)" ]] || die "push this commit first: the release points at it"
  echo "== uploading a draft that nobody else can see"
  gh release create "$tag" --repo "$REPO" --draft --target "$(git rev-parse HEAD)" --title "NOMAD $VERSION" --notes-file "$NOTES" "$DIR"/*
  echo "== downloading it again and checking it"
  check="$(mktemp -d)"
  trap "rm -rf '$check'" EXIT
  gh release download "$tag" --repo "$REPO" --dir "$check"
  check_files "$check"
  diff -r "$DIR" "$check" || die "what is on GitHub differs from $DIR"
  read -rp "Publish $tag? Every NOMAD with Wi-Fi will offer it. [y/N] " ans
  [[ "$ans" =~ ^[Yy]$ ]] || { echo "It stays a draft. Remove it with: gh release delete $tag --repo $REPO"; exit 0; }
  gh release edit "$tag" --repo "$REPO" --draft=false --latest
  echo "== published $tag"
}

MODE="${1:-}"
case "$MODE" in
  key) make_key ;;
  try) make_release "${2:-}" ;;
  publish)
    make_release "${2:-}"                                 # not "make_release && publish": bash would go on after a failed test
    publish
    ;;
  *) sed -n '2,13p' "$0"; exit 2 ;;
esac
