#!/usr/bin/env bash
# Builds NOMAD's US map card image from fresh data. Run it again after an interruption: finished steps are skipped.
#   card-tools/build_us_card.sh download [YYMMDD]     get the four road extracts and check them
#   card-tools/build_us_card.sh roads                 compile them into one road network (needs about 9 GB of free memory)
#   card-tools/build_us_card.sh map [YYYYMMDD]        cut the lower 48 out of Protomaps' world map (about 20 GB to download)
#   card-tools/build_us_card.sh houses [YYYY]         get the house numbers of the lower 48 (about 11 GB to download) and compile them
#   card-tools/build_us_card.sh pack                  join all three into dist/nomad-us-map.img and check every byte
#   card-tools/build_us_card.sh test                  the proofs on the finished image (about half an hour)
#   card-tools/build_us_card.sh dist                  checksum, contents list and license, next to the image
#   card-tools/build_us_card.sh progress              how far a run in another terminal is. Ctrl+C closes only this view
#   card-tools/build_us_card.sh all                   everything above, one after another
# Files being worked on live in work/, which git ignores.
# Linux only. Needs: g++, zlib headers, Python 3, curl, systemd, and the pmtiles tool in work/pmtiles/ (github.com/protomaps/go-pmtiles).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OSM="$HERE/work/osm"
US="$HERE/work/us"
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

# Runs a heavy job at low priority with a memory limit, so the computer stays usable.
gently() {
  systemd-run --user --scope -q -p MemoryHigh=7500M -p MemoryMax=8500M -p MemorySwapMax=4G nice -n 15 ionice -c3 "$@"
}

roads() {
  local files=() region
  DATE="$(cat "$OSM/date" 2>/dev/null)" || die "run the download step first"
  for region in "${REGIONS[@]}"; do
    [[ -f "$OSM/us-$region-$DATE.osm.pbf.ok" ]] || die "us-$region is not downloaded and checked yet"
    files+=("$OSM/us-$region-$DATE.osm.pbf")
  done
  mkdir -p "$US" "$HERE/work/test"
  local tool="$HERE/work/test/nomadc-us"
  g++ -O2 -std=c++17 -o "$tool" "$HERE/card-tools/nomadc.cpp" -lz || die "nomadc does not compile"
  local key
  key="$(cat "$HERE"/card-tools/{nomadc.cpp,big.h,pbf.h} "$HERE/firmware/core/roads_format.h" "${files[@]/%/.md5}" | sha256sum)"
  if [[ -f "$US/roads.nmr" && "$(cat "$US/roads.key" 2>/dev/null)" == "$key" ]]; then
    echo "roads.nmr: already made"
    return 0
  fi
  chattr +C "$US" 2>/dev/null || true  # on btrfs, stops the temporary files from being copied on every change
  local free
  free="$(df --output=avail -BG "$US" | tail -n 1 | tr -dc 0-9)"
  (( free >= 60 )) || die "only $free GB free on this disk, and the roads step needs 60"
  gently "$tool" "$US/roads.new" "Lower 48 and DC" "${files[@]}" 2>&1 | tee "$US/roads.log" \
    || die "the road network was not finished. If the last line says Killed, memory ran out"
  mv "$US/roads.new" "$US/roads.nmr"
  echo "$key" > "$US/roads.key"
}

# Zooms 0 to 6 of the whole world, and 7 to 15 of the lower 48. Protomaps keeps a daily build for about a week.
# The cutting tool cannot continue a broken download. range_cache.py keeps what has arrived in work/us/map/parts, so a second try goes on.
map_piece() {
  local name="$1" from="$2" to="$3"
  shift 3
  if [[ -f "$MAP/$name.pmtiles" ]]; then
    echo "$name: already downloaded"
    return 0
  fi
  local try
  for try in 1 2 3 4 5; do
    rm -f "$MAP/$name.part"
    if "$PMTILES" extract -q "$SOURCE" "$MAP/$name.part" --minzoom="$from" --maxzoom="$to" "$@" \
        && "$PMTILES" verify "$MAP/$name.part" > /dev/null 2>&1; then
      mv "$MAP/$name.part" "$MAP/$name.pmtiles"
      echo "$name: downloaded"
      return 0
    fi
    echo "$name: try $try failed" >&2
    sleep 30
  done
  return 1
}

cut_map() {
  PMTILES="${PMTILES:-$HERE/work/pmtiles/pmtiles}"
  MAP="$US/map"
  [[ -x "$PMTILES" ]] || die "put the pmtiles tool from github.com/protomaps/go-pmtiles in work/pmtiles/"
  mkdir -p "$MAP"
  if [[ -n "${1:-}" ]]; then
    echo "$1" > "$MAP/date"
  fi
  if [[ ! -f "$MAP/date" ]]; then
    date -u -d yesterday +%Y%m%d > "$MAP/date"
  fi
  local day
  day="$(cat "$MAP/date")"
  [[ "$day" =~ ^[0-9]{8}$ ]] || die "bad date: $day"
  if [[ "$(cat "$US/map.date" 2>/dev/null)" == "$day" && -f "$US/map.pmtiles" ]]; then
    echo "map.pmtiles: already made"
    return 0
  fi
  # Pieces from another day must never be joined with these.
  if [[ -f "$MAP/pieces.date" && "$(cat "$MAP/pieces.date")" != "$day" ]]; then
    die "work/us/map holds pieces from $(cat "$MAP/pieces.date"). Move them away first"
  fi
  echo "$day" > "$MAP/pieces.date"
  local port="${CACHE_PORT:-8765}"
  python3 "$HERE/card-tools/range_cache.py" https://build.protomaps.com "$MAP/parts" "$port" &
  CACHE_PID=$!
  trap 'kill $CACHE_PID 2>/dev/null || true' EXIT
  sleep 1
  kill -0 $CACHE_PID 2>/dev/null || die "the download helper did not start. Is port $port in use? Set CACHE_PORT to another number"
  SOURCE="http://127.0.0.1:$port/$day.pmtiles"
  local lower48="--region=$HERE/card-tools/lower48.geojson"
  local failed=0
  map_piece world 0 6 & local a=$!
  map_piece us-15 15 15 "$lower48" & local b=$!
  map_piece us-07-13 7 13 "$lower48" || failed=1
  map_piece us-14 14 14 "$lower48" || failed=1
  wait $a || failed=1
  wait $b || failed=1
  [[ $failed == 0 ]] || die "part of the map did not download. Run this again to continue. A build older than a week is gone"
  kill $CACHE_PID 2>/dev/null
  "$PMTILES" merge -q "$MAP"/{world,us-07-13,us-14,us-15}.pmtiles "$US/map.part" || die "the pieces could not be joined"
  "$PMTILES" verify "$US/map.part" || die "the joined map is damaged"
  mv "$US/map.part" "$US/map.pmtiles"
  echo "$day" > "$US/map.date"
  rm -rf "$MAP/parts"                   # only now: the finished map has been checked
}

# House numbers. The National Address Database (US Department of Transportation) has a point for each address, but not every county is in it.
# The Census Bureau's address ranges say which numbers each block has, everywhere. Both are public domain.
HOUSES="$US/houses"
NAD_URL="https://data.transportation.gov/download/fc2s-wawr/application/x-zip-compressed"
NOT_LOWER48="02|15|60|66|69|72|78"         # Alaska, Hawaii and the territories

fetch_county() {
  local file="$1" folder="$2" year="$3" from
  # Now and then the server has an error page in place of a county. Last year's file is nearly the same.
  for from in "$year" $((year - 1)); do
    # A connection can die without a word, and curl would wait for it forever: 20 seconds of silence is enough.
    curl -fsS --connect-timeout 15 --speed-limit 1000 --speed-time 20 --retry 8 --retry-delay 5 --retry-all-errors -o "$folder/$file.part" \
      "https://www2.census.gov/geo/tiger/TIGER$from/ADDRFEAT/${file/tl_$year/tl_$from}" || continue
    if unzip -tqq "$folder/$file.part" > /dev/null 2>&1; then
      [[ "$from" == "$year" ]] || echo "$file: not there, so the one from $from is used"
      mv "$folder/$file.part" "$folder/$file"
      return 0
    fi
  done
  echo "$file: no good file, neither from $year nor from $((year - 1))" >&2
  return 1
}
export -f fetch_county

# There is no checksum to compare with. The size is checked here, and the zip's own checksum when it is unpacked.
fetch_addresses() {
  if [[ -f "$HOUSES/nad.zip" ]]; then
    return 0
  fi
  # A new connection goes on where the last one stopped. curl's own --retry would throw away what it had.
  local try
  for try in {1..200}; do
    curl -fsSL --connect-timeout 15 --speed-limit 100000 --speed-time 20 -C - -o "$HOUSES/nad.part" "$NAD_URL" && break
    unzip -Zt "$HOUSES/nad.part" > /dev/null 2>&1 && break
    sleep 3
  done
  unzip -Zt "$HOUSES/nad.part" > /dev/null 2>&1 || die "the address database is not complete"
  mv "$HOUSES/nad.part" "$HOUSES/nad.zip"
}

fetch_houses() {
  mkdir -p "$HOUSES/census"
  if [[ -n "${1:-}" ]]; then
    echo "$1" > "$HOUSES/year"
  fi
  if [[ ! -f "$HOUSES/year" ]]; then
    date -u -d '3 months ago' +%Y > "$HOUSES/year"  # a new year's files come out in autumn
  fi
  local year url
  year="$(cat "$HOUSES/year")"
  [[ "$year" =~ ^20[0-9]{2}$ ]] || die "bad year: $year"
  url="https://www2.census.gov/geo/tiger/TIGER$year/ADDRFEAT"
  if [[ ! -f "$HOUSES/counties.$year" ]]; then
    curl -fsS --retry 5 "$url/" | grep -oE "tl_${year}_[0-9]{5}_addrfeat\.zip" | sort -u | grep -vE "^tl_${year}_($NOT_LOWER48)" > "$HOUSES/counties.part" || die "no list of counties for $year"
    (( $(wc -l < "$HOUSES/counties.part") > 3000 )) || die "the list of counties for $year is too short"
    mv "$HOUSES/counties.part" "$HOUSES/counties.$year"
  fi
  # Two servers, so both at once. Four counties at a time, to be fair to a free server.
  fetch_addresses & local addresses=$!
  local failed=0
  comm -23 "$HOUSES/counties.$year" <(cd "$HOUSES/census" && ls | sort) | xargs -r -P 4 -I{} bash -c 'fetch_county "$@"' _ {} "$HOUSES/census" "$year" || failed=1
  wait $addresses || failed=1
  [[ $failed == 0 ]] || die "a download failed. Run this again to continue it"
  echo "$(wc -l < "$HOUSES/counties.$year") counties and the address database: downloaded"
}

houses() {
  mkdir -p "$HOUSES/census"
  if [[ -n "${1:-}" ]]; then
    echo "$1" > "$HOUSES/year"
  fi
  if [[ ! -f "$HOUSES/year" ]]; then
    date -u -d '3 months ago' +%Y > "$HOUSES/year"  # a new year's files come out in autumn
  fi
  local year url
  year="$(cat "$HOUSES/year")"
  [[ "$year" =~ ^20[0-9]{2}$ ]] || die "bad year: $year"
  url="https://www2.census.gov/geo/tiger/TIGER$year/ADDRFEAT"
  if [[ ! -f "$HOUSES/counties.$year" ]]; then
    curl -fsS --retry 5 "$url/" | grep -oE "tl_${year}_[0-9]{5}_addrfeat\.zip" | sort -u | grep -vE "^tl_${year}_($NOT_LOWER48)" > "$HOUSES/counties.part" || die "no list of counties for $year"
    (( $(wc -l < "$HOUSES/counties.part") > 3000 )) || die "the list of counties for $year is too short"
    mv "$HOUSES/counties.part" "$HOUSES/counties.$year"
  fi
  # Four at a time, to be fair to a free server.
  comm -23 "$HOUSES/counties.$year" <(cd "$HOUSES/census" && ls | sort) | xargs -r -P 4 -I{} bash -c 'fetch_county "$@"' _ {} "$HOUSES/census" "$url" || die "some counties did not download. Run this again to continue"
  echo "$(wc -l < "$HOUSES/counties.$year") counties: downloaded and checked"
  if [[ ! -f "$HOUSES/nad.zip" ]]; then
    curl -fsSL --retry 20 --retry-delay 10 --retry-all-errors -C - -o "$HOUSES/nad.part" "$NAD_URL" || true
    unzip -tqq "$HOUSES/nad.part" > /dev/null || die "the address database is not complete. Run this again to continue. If that does not help, delete work/us/houses/nad.part"
    mv "$HOUSES/nad.part" "$HOUSES/nad.zip"
  fi
  echo "address database: downloaded and checked"
}

houses() {
  fetch_houses "${1:-}"
  local tool="$HERE/work/test/housec-us" year key release
  year="$(cat "$HOUSES/year")"
  mkdir -p "$HERE/work/test"
  g++ -O2 -std=c++17 -o "$tool" "$HERE/card-tools/housec.cpp" -lz -pthread || die "housec does not compile"
  release="$(unzip -Z1 "$HOUSES/nad.zip" | grep -oE 'NAD_r[0-9]+' | head -n 1)" || die "the address database has no text file in it"
  key="$({ cat "$HERE"/card-tools/{housec.cpp,big.h} "$HERE"/firmware/core/{houses,place_query}.h "$HOUSES/counties.$year"; stat -c %s "$HOUSES/nad.zip"; } | sha256sum)"
  if [[ -f "$US/houses.nmh" && "$(cat "$US/houses.key" 2>/dev/null)" == "$key" ]]; then
    echo "houses.nmh: already made"
    return 0
  fi
  # unzip also compares the checksum, and pipefail stops here when it is wrong.
  unzip -p "$HOUSES/nad.zip" "TXT/$release.txt" | gently "$tool" "$US/houses.new" "$release, TIGER $year" - "$HOUSES"/census/tl_"$year"_*_addrfeat.zip 2>&1 | tee "$US/houses.log" \
    || die "the house numbers were not finished. If it says that a zip is damaged, delete that one and run this again"
  mv "$US/houses.new" "$US/houses.nmh"
  echo "$key" > "$US/houses.key"
}

IMAGE="$HERE/dist/nomad-us-map.img"

pack() {
  [[ -f "$US/roads.nmr" ]] || die "run the roads step first"
  [[ -f "$US/map.pmtiles" && -f "$US/map.date" ]] || die "run the map step first"
  mkdir -p "$HERE/dist"
  local key
  [[ -f "$US/houses.nmh" ]] || die "run the houses step first"
  key="$(cat "$US/roads.key" "$US/map.date" "$US/houses.key" "$HERE/card-tools/nomad_card.py" | sha256sum)"
  if [[ -f "$IMAGE" && "$(cat "$US/image.key" 2>/dev/null)" == "$key" ]]; then
    echo "nomad-us-map.img: already made"
    return 0
  fi
  gently python3 "$HERE/card-tools/nomad_card.py" --roads "$US/roads.nmr" --map "$US/map.pmtiles" --houses "$US/houses.nmh" --out "$IMAGE.part" || die "the image could not be made"
  mv "$IMAGE.part" "$IMAGE"
  echo "$key" > "$US/image.key"
}

# proof <name> <program and arguments>: skipped when it has already passed for this image and this program.
proof() {
  local name="$1" key
  shift
  key="$(cat "$US/image.key" "$1" | sha256sum) ${*:2}"
  if [[ "$(cat "$US/proof-$name.key" 2>/dev/null)" == "$key" ]]; then
    echo "$name: already passed"
    return 0
  fi
  gently "$@" > "$US/proof-$name.txt" 2>&1 || die "$name failed. See work/us/proof-$name.txt"
  echo "$key" > "$US/proof-$name.key"
  echo "$name: passed"
}

prove() {
  [[ -f "$IMAGE" ]] || die "run the pack step first"
  local bin="$HERE/work/test"
  mkdir -p "$bin" "$US/pictures"
  g++ -O2 -std=c++17 -pthread -o "$bin/test_card_us" "$HERE/sim/test_card.cpp" || die "test_card does not compile"
  g++ -O2 -std=c++17 -o "$bin/us_card_us" "$HERE/sim/us_card.cpp" -lz || die "us_card does not compile"
  # These read the card a little at a time, so they run together. The routes need most of the memory, so they come last.
  local jobs=() job failed=0
  proof long "$bin/test_card_us" long "$IMAGE" & jobs+=($!)
  proof states "$bin/us_card_us" states "$IMAGE" & jobs+=($!)
  proof map "$bin/us_card_us" map "$IMAGE" "$US/pictures" & jobs+=($!)
  proof search "$bin/us_card_us" search "$IMAGE" & jobs+=($!)
  proof addresses "$bin/us_card_us" addresses "$IMAGE" 200 "$OSM"/us-*-"$(cat "$OSM/date")".osm.pbf & jobs+=($!)
  for job in "${jobs[@]}"; do
    wait "$job" || failed=1
  done
  [[ $failed == 0 ]] || die "a check failed"
  echo "Now 2,000 routes against an exact search of the whole country. Look at the pictures in work/us/pictures meanwhile"
  proof routes "$bin/test_card_us" routes "$IMAGE" 200 10 "${THREADS:-2}"
}

contents() {
  local name
  for name in long states map search addresses routes; do
    [[ -f "$US/proof-$name.key" ]] || die "run the test step first: $name has not passed"
  done
  cp "$HERE/card-tools/LICENSE_MAP_DATA.txt" "$HERE/dist/LICENSE_MAP_DATA.txt"
  (cd "$HERE/dist" && sha256sum nomad-us-map.img > SHA256SUMS)
  python3 - "$IMAGE" "$US" "$(cat "$OSM/date")" "$(cat "$US/map.date")" > "$HERE/dist/MAP_CONTENTS.md" <<'EOF' || die "the contents list could not be written"
import os, struct, sys
image, us, roads_day, map_day = sys.argv[1:]
size = os.path.getsize(image)
with open(image, 'rb') as f:
    f.seek(1 << 20)
    d = f.read(4096)
    files = [struct.unpack_from('<16sQQ', d, 16 + 32 * i) for i in range(struct.unpack_from('<I', d, 12)[0])]
    f.seek((1 << 20) + files[0][1])
    h = f.read(4096)
    f.seek((1 << 20) + files[2][1])
    houses = struct.unpack_from('<8x16x16x32s', f.read(4096))[0].split(b'\0')[0].decode()
nodes, roads = struct.unpack_from('<II', h, 8)
places = struct.unpack_from('<Q', h, 32 + 16 * 7 + 8)[0]
day = lambda s: f'20{s[-6:-4]}-{s[-4:-2]}-{s[-2:]}'
last = lambda name: open(f'{us}/proof-{name}.txt').read().strip().splitlines()[-2:]
print(f"""# NOMAD US map card

Lower 48 states and Washington, D.C. Not included: Alaska, Hawaii and the territories.
Roads and search stop at the US border. The drawn map shows a strip of Canada and Mexico as well.

| | |
|---|---|
| Image | `nomad-us-map.img`, {size:,} bytes ({size / 1e9:.1f} GB) |
| Smallest card | {'32 GB' if size < 31e9 else '64 GB'}, marked A1 or A2 |
| Junctions | {nodes:,} |
| Road pieces, each direction | {roads:,} |
| Places and streets in the search | {places:,} |

| Part | Size | Source | Data from |
|---|---|---|---|
| Roads and search | {files[0][2] / 1e9:.2f} GB | OpenStreetMap, from Geofabrik: US Northeast, Midwest, South, West | {day(roads_day)} |
| Drawn map, world to zoom 6 and lower 48 to zoom 15 | {files[1][2] / 1e9:.2f} GB | Protomaps daily basemap, from OpenStreetMap | {day(map_day)} |
| House numbers | {files[2][2] / 1e9:.2f} GB | National Address Database (US Department of Transportation), and TIGER/Line address ranges (US Census Bureau) | {houses} |

## Tested on a PC, through NOMAD's own card code

{chr(10).join('- ' + l.strip() for l in last('routes'))}
{chr(10).join('- ' + l[6:].strip() for l in open(f'{us}/proof-long.txt') if l.startswith('ok'))}
- A city, the nearest Main Street and a route in each of the 48 states and D.C.
{chr(10).join('- Addresses from OpenStreetMap: ' + l.strip() for l in open(f'{us}/proof-addresses.txt') if ' addresses: ' in l or 'of those with' in l)}
- {open(f'{us}/proof-map.txt').read().split('      ')[-1].splitlines()[0]}; none missing

`SHA256SUMS` has the checksum. `docs/MAP_CARD.md` says how to write the card.""")
EOF
  echo "dist/ is ready"
}

size_of() { stat -c %s "$1" 2>/dev/null || echo 0; }
progress() {
  set +e                                            # files come and go while this looks at them
  local pid read all part name ready
  while true; do
    clear 2>/dev/null || true
    echo "NOMAD map card, $(date +%T)"
    echo
    echo "1. Counties:         $(ls "$HOUSES"/census/*.zip 2>/dev/null | wc -l) of $(cat "$HOUSES"/counties.* 2>/dev/null | wc -l)"
    if [[ -f "$HOUSES/nad.zip" ]]; then
      echo "2. Address database: downloaded"
    else
      echo "2. Address database: $(( $(size_of "$HOUSES/nad.part") / 1000000 )) MB so far"
    fi
    if pid="$(pgrep -fo "unzip -p $HOUSES/nad.zip")"; then
      read="$(awk '/^rchar/{print $2}' "/proc/$pid/io" 2>/dev/null || echo 0)"
      echo "3. House numbers:    $(( ${read:-0} * 100 / $(size_of "$HOUSES/nad.zip") ))% read"
    elif pgrep -f "housec-us $US/houses.new" > /dev/null; then
      echo "3. House numbers:    sorting and writing"
    else
      echo "3. House numbers:    $([[ -f "$US/houses.nmh" ]] && echo "ready, $(( $(size_of "$US/houses.nmh") / 1000000 )) MB" || echo "not started")"
    fi
    all=$(( $(size_of "$US/roads.nmr") + $(size_of "$US/map.pmtiles") + $(size_of "$US/houses.nmh") ))
    part="$(size_of "$IMAGE.part")"
    ready=""                                          # an image from before these house numbers does not count, and neither do its checks
    if (( part )); then
      echo "4. Card image:       $(( part * 100 / all ))% written$( (( part >= all )) && echo ", now comparing every byte")"
    elif [[ -f "$US/houses.nmh" && "$IMAGE" -nt "$US/houses.nmh" ]]; then
      echo "4. Card image:       ready, $(size_of "$IMAGE") bytes"
      ready=1
    else
      echo "4. Card image:       not started"
    fi
    echo "5. Checks:"
    for name in long states map search addresses routes; do
      if [[ -z "$ready" ]]; then
        echo "     $name: waiting"
      elif pgrep -f "_us $name $IMAGE" > /dev/null; then
        echo "     $name: running"
      elif [[ "$US/proof-$name.key" -nt "$IMAGE" ]]; then
        echo "     $name: passed"
      elif [[ "$US/proof-$name.txt" -nt "$IMAGE" ]]; then
        echo "     $name: FAILED, see work/us/proof-$name.txt"
      else
        echo "     $name: waiting"
      fi
    done
    sleep 2
  done
}

case "${1:-}" in
  progress) progress ;;
  download) download "${2:-}" ;;
  roads) roads ;;
  map) cut_map "${2:-}" ;;
  houses) houses "${2:-}" ;;
  pack) pack ;;
  test) prove ;;
  dist) contents ;;
  all) download "${2:-}" && roads && (cut_map "${3:-}") && houses && pack && prove && contents ;;
  *) sed -n '2,12p' "${BASH_SOURCE[0]}"; exit 2 ;;
esac; exit  # on the same line, so that changing this file during a long run does no harm
