#!/bin/sh
# Builds and runs every test on a PC (Linux). Needs g++, zlib, OpenSSL headers, python3 with: osmium shapely mercantile mapbox_vector_tile pmtiles meshtastic
#   ./run_all.sh region.osm.pbf [patched-atlas-control-folder]
set -e; cd "$(dirname "$0")"; B=${TMPDIR:-/tmp}/nomad-test; mkdir -p "$B/shots"; F="-O2 -std=c++17 -Wno-format-truncation"
g++ $F ../card-tools/nomadc.cpp -lz -o "$B/nomadc"; g++ $F test_router.cpp -o "$B/test_router"; g++ $F test_guide.cpp -o "$B/test_guide"; g++ $F mesh_echo.cpp -o "$B/mesh_echo"; g++ $F test_compass.cpp -o "$B/test_compass"; g++ $F test_radio_line.cpp -o "$B/test_radio_line"; g++ $F test_seal.cpp -lcrypto -o "$B/test_seal"; g++ $F link_host.cpp -lcrypto -o "$B/link_host"; g++ $F sim.cpp -lz -o "$B/sim"
"$B/nomadc" "$B/r.nmr" test "$1"; python3 ../card-tools/demo_tiles.py "$1" "$B/m.pmtiles"; python3 ../card-tools/nomad_card.py --roads "$B/r.nmr" --map "$B/m.pmtiles" --out "$B/nomad.img"
"$B/test_radio_line"; "$B/test_seal"; "$B/test_compass"; "$B/test_router" "$B/r.nmr" 1000; python3 test_mesh.py "$B/mesh_echo"; "$B/sim" "$B/nomad.img" "$B/shots"
[ -z "$2" ] || ATLAS_REPO="$2" python3 test_link.py "$B/link_host"
