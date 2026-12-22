#!/usr/bin/env bash
# Builds NOMAD's US map card image from fresh data. Run it again after an interruption: finished steps are skipped.
#   card-tools/build_us_card.sh download [YYMMDD]     get the four road extracts and check them
# Files being worked on live in work/osm, which git ignores.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OSM="$HERE/work/osm"
BASE="https://download.geofabrik.de/north-america"
REGIONS=(northeast midwest west south)

die() {
  echo "STOPPED: $*" >&2
  exit 1
}

fetch_region() {
  local file="us-$1-$DATE.osm.pbf"
  local url="$BASE/us-$1/$file"
  if [[ -f "$OSM/$file.ok" ]]; then
    echo "$file: already checked"
    return 0
  fi
  curl -fsSL --retry 5 -o "$OSM/$file.md5" "$url.md5" || die "no checksum for $file. Geofabrik may have removed that date"
  # -C - continues a partial file. A finished one makes curl fail, so the checksum below is what decides.
  curl -fsSL --retry 20 --retry-delay 10 --retry-all-errors -C - -o "$OSM/$file" "$url" || true
  (cd "$OSM" && md5sum --status -c "$file.md5") || die "$file does not match its checksum. Delete it and run this again"
  touch "$OSM/$file.ok"
  echo "$file: downloaded and checked"
}

download() {
  mkdir -p "$OSM"
  # All four regions must be from one day, so the date is fixed at the first run.
  if [[ -n "${1:-}" ]]; then
    echo "$1" > "$OSM/date"
  fi
  if [[ ! -f "$OSM/date" ]]; then
    date -u -d yesterday +%y%m%d > "$OSM/date"
  fi
  DATE="$(cat "$OSM/date")"
  [[ "$DATE" =~ ^[0-9]{6}$ ]] || die "bad date: $DATE"
  # Two at a time, to be fair to a free server.
  local failed=0
  fetch_region "${REGIONS[0]}" & local a=$!
  (fetch_region "${REGIONS[1]}" && fetch_region "${REGIONS[2]}") & local b=$!
  wait $a || failed=1
  fetch_region "${REGIONS[3]}" || failed=1
  wait $b || failed=1
  [[ $failed == 0 ]] || die "a download failed. Run this again to continue it"
}

case "${1:-}" in
  download) download "${2:-}" ;;
  *) sed -n '2,4p' "${BASH_SOURCE[0]}"; exit 2 ;;
esac
