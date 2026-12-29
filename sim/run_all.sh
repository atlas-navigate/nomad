#!/usr/bin/env bash
# Builds and runs every test on a PC (Linux). Independent tests run at the same time.
#   sim/run_all.sh region.osm.pbf [patched-atlas-control-folder]
# ATLAS's page on NOMAD (test_view) also needs podman, bubblewrap, libjpeg, and VIEW_BROWSER: the chrome-headless-shell that
# "playwright install chromium-headless-shell" downloads. Without them that one test is skipped, and says so.
# Needs g++, zlib, OpenSSL headers, and Python with: osmium shapely mercantile mapbox_vector_tile pmtiles meshtastic takproto
# HOUSES: the Census file with the house numbers of that region. Without it the test card has none, as cards from before 2027.
# PYTHON and ATLAS_PYTHON choose the Python programs. ATLAS_PYTHON needs ATLAS's own requirements, plus pynacl and cryptography.
# Results stay in work/test (NOMAD_TEST_DIR), and the screen pictures in work/test/shots.
set -uo pipefail

[[ -f "${1:-}" ]] || { sed -n '3,8p' "$0"; exit 2; }
OSM="$(realpath "$1")"
ATLAS="${2:+$(realpath "$2")}"
cd "$(dirname "$0")"
ROOT="$(realpath ..)"
B="${NOMAD_TEST_DIR:-$ROOT/work/test}"
[[ -z "${PYTHON:-}" && -x "$ROOT/.venv/bin/python" ]] && PYTHON="$ROOT/.venv/bin/python"
[[ -z "${ATLAS_PYTHON:-}" && -x "$ROOT/work/atlas-venv/bin/python" ]] && ATLAS_PYTHON="$ROOT/work/atlas-venv/bin/python"
PYTHON="${PYTHON:-python3}"
ATLAS_PYTHON="${ATLAS_PYTHON:-$PYTHON}"
JOBS="${JOBS:-$(nproc)}"
mkdir -p "$B/shots" "$B/log"
rm -f "$B"/log/*

VIEW=""
VIEW_BROWSER="${VIEW_BROWSER:-$(ls -d ~/.cache/ms-playwright/chromium_headless_shell-1259/*/chrome-headless-shell 2>/dev/null)}"
if [[ -n "$ATLAS" && -x "$VIEW_BROWSER" ]] && command -v podman > /dev/null && command -v bwrap > /dev/null; then
  VIEW=1
  podman image exists nomad-nginx-test || printf 'FROM docker.io/library/ubuntu:24.04\nRUN apt-get update -qq && apt-get install -y -qq --no-install-recommends nginx\n' | podman build -q -t nomad-nginx-test - || exit 1
else
  echo "skip  test_view: it needs ATLAS, podman, bubblewrap and VIEW_BROWSER"
fi

# The network test of ATAK needs the phone's TLS library, mbedTLS 3.6, built from https://github.com/Mbed-TLS/mbedtls/releases:
#   cmake -B build -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DCMAKE_INSTALL_PREFIX=.../work/mbedtls/out && cmake --build build --target install
MBEDTLS="${MBEDTLS:-$ROOT/work/mbedtls/out}"
TAK=""
if [[ -f "$MBEDTLS/include/mbedtls/ssl.h" ]] && unshare -rn true 2> /dev/null; then
  TAK=1
else
  echo "skip  test_tak_net: it needs mbedTLS 3.6 (MBEDTLS=folder) and unshare"
fi

# ---- build. A program is built again only when some source is newer than it.
build() {
  local out="$B/$1"
  shift
  if [[ -x "$out" && -z "$(find ../firmware/core ../card-tools . -newer "$out" \( -name '*.cpp' -o -name '*.h' -o -name '*.c' \) -print -quit)" ]]; then
    return 0
  fi
  g++ -O2 -std=c++17 -Wall -Wno-format-truncation -Wno-misleading-indentation "$@" -o "$out.new" && mv "$out.new" "$out"
}
export -f build
export B
{
  echo "nomadc ../card-tools/nomadc.cpp -lz"
  echo "housec ../card-tools/housec.cpp -lz -pthread"
  echo "mesh_echo mesh_echo.cpp"
  echo "link_host link_host.cpp -lcrypto"
  echo "radio_host radio_host.cpp"
  echo "update_host update_host.cpp -lcrypto"
  [[ -n "$TAK" ]] && echo "tak_host tak_host.cpp -I$MBEDTLS/include -L$MBEDTLS/lib64 -L$MBEDTLS/lib -lmbedtls -lmbedx509 -lmbedcrypto"
  [[ -n "$VIEW" ]] && echo "view_host view_host.cpp -lssl -lcrypto -ljpeg"
  echo "sim sim.cpp -lz"
  echo "us_card us_card.cpp -lz"                            # run by card-tools/build_us_card.sh, on the full card
  echo "route_pairs route_pairs.cpp"                       # for compare_routes.py
  for t in test_*.cpp; do
    libs=""
    [[ $t == test_seal.cpp || $t == test_update.cpp || $t == test_lock.cpp ]] && libs="-lcrypto"
    [[ $t == test_card.cpp || $t == test_games.cpp || $t == test_play.cpp ]] && libs="-pthread"
    [[ $t == test_houses.cpp ]] && libs="-lz -pthread"
    echo "${t%.cpp} $t $libs"
  done
} | xargs -P "$JOBS" -I{} bash -c 'build {}' 2> "$B/log/build.txt" || { cat "$B/log/build.txt"; echo "BUILD FAILED"; exit 1; }

# ---- the small test card. It depends only on the extract and the card tools, so it is kept between runs.
HOUSES="${HOUSES:-$ROOT/work/us/houses/census/tl_2026_11001_addrfeat.zip}"      # Washington, D.C.
[[ -f "$HOUSES" ]] || HOUSES=""
CARD_KEY="$(cat "$OSM" ${HOUSES:+"$HOUSES"} ../card-tools/{nomadc.cpp,housec.cpp,big.h,pbf.h,demo_tiles.py,nomad_card.py} ../firmware/core/{roads_format,houses,place_query}.h | sha256sum)"
if [[ "$(cat "$B/card.key" 2>/dev/null)" != "$CARD_KEY" ]]; then
  "$B/nomadc" "$B/r.nmr" test "$OSM" & roads=$!
  "$PYTHON" ../card-tools/demo_tiles.py "$OSM" "$B/m.pmtiles" & map=$!
  wait $roads && wait $map || { echo "CARD FAILED"; exit 1; }
  if [[ -n "$HOUSES" ]]; then
    "$B/housec" "$B/h.nmh" test "$HOUSES" || { echo "CARD FAILED"; exit 1; }
  fi
  "$PYTHON" ../card-tools/nomad_card.py --roads "$B/r.nmr" --map "$B/m.pmtiles" ${HOUSES:+--houses "$B/h.nmh"} --out "$B/nomad.img" || exit 1
  echo "$CARD_KEY" > "$B/card.key"
fi

# ---- run. Each test writes its own log, and leaves a .fail file when it fails.
run() {
  local name="$1" began=$SECONDS
  shift
  if "$@" > "$B/log/$name.txt" 2>&1; then
    echo "pass  $name ($((SECONDS - began)) s)"
  else
    touch "$B/log/$name.fail"
    echo "FAIL  $name ($((SECONDS - began)) s)"
  fi
}
throttle() {
  while (( $(jobs -rp | wc -l) >= JOBS )); do
    wait -n || true
  done
}
for t in test_*.cpp; do
  name="${t%.cpp}"
  case "$name" in
    test_router) args=("$B/r.nmr" 2000) ;;
    test_guide) args=("$B/r.nmr" ${GUIDE_TRIP:-38.9101 -77.0444 38.8899 -76.9905} 4) ;;
    test_card) args=(routes "$B/nomad.img" 40 10) ;;
    *) args=() ;;
  esac
  throttle
  run "$name" "$B/$name" "${args[@]}" &
done
throttle
run test_guide_side "$B/test_guide" "$B/r.nmr" ${GUIDE_TRIP:-38.9101 -77.0444 38.8899 -76.9905} 1 13 &
throttle
run test_mesh "$PYTHON" test_mesh.py "$B/mesh_echo" &
throttle
run test_radio "$PYTHON" test_radio.py "$B/radio_host" &
throttle
run test_update_e2e "$PYTHON" test_update.py "$B/update_host" &
if [[ -n "$TAK" ]]; then
  throttle
  run test_tak_net "$PYTHON" test_tak.py "$B/tak_host" &
fi
if [[ -n "$HOUSES" ]]; then
  throttle
  run test_addresses "$B/us_card" addresses "$B/nomad.img" 5 "$OSM" &
fi
throttle
run sim "$B/sim" "$B/nomad.img" "$B/shots" &
if [[ -n "$ATLAS" ]]; then
  throttle
  ATLAS_REPO="$ATLAS" run test_link "$ATLAS_PYTHON" "$PWD/test_link.py" "$B/link_host" &
fi
wait
# By itself, because it measures time.
if [[ -n "$VIEW" ]]; then
  ATLAS_REPO="$ATLAS" VIEW_BROWSER="$VIEW_BROWSER" run test_view "$ATLAS_PYTHON" "$PWD/test_view.py" "$B/view_host" "$B/shots" "$B/m.pmtiles"
fi

failed=("$B"/log/*.fail)
if [[ -e "${failed[0]}" ]]; then
  for f in "${failed[@]}"; do
    echo "==== $(basename "$f" .fail)"
    tail -n 30 "${f%.fail}.txt"
  done
  echo "TESTS FAILED: ${#failed[@]}"
  exit 1
fi
echo "ALL TESTS PASSED"
