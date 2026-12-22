// NOMAD road file. Little endian. Every section starts on a 4 KiB boundary.
// Shared by the PC compiler (card-tools/nomadc.cpp) and the phone.
#pragma once
#include <cstdint>
namespace nomad {
constexpr uint32_t ROADS_MAGIC = 0x31524D4E;  // "NMR1"
constexpr uint32_t PAGE = 4096;
constexpr uint32_t NONE = 0xFFFFFFFFu;
constexpr uint32_t ORIG = 0x80000000u;        // Arc::via holds a road id, not a node
constexpr int CELLS_PER_DEG = 100;            // snap grid: 0.01 degree cells

struct Section { uint64_t off; uint64_t count; };
struct Header {
  uint32_t magic, version;
  uint32_t nodes, roads;
  int32_t lat0, lon0; uint32_t rows, cols;    // snap grid origin, in cells
  Section index;    // NodeRec  [nodes + 1]
  Section arcs;     // Arc
  Section road;     // Road     [roads]
  Section geom;     // int32 lat,lon (1e-6 deg), then int16 pairs
  Section names;    // zero-terminated UTF-8, names[0] is ""
  Section grid;     // uint32   [rows * cols + 1], start of each cell in cellRoads
  Section cellRoads;// uint32 road ids
  Section places;   // PlaceRec sorted by key
  Section placeText;// zero-terminated "key\0label\0" pairs
  char built[32]; char region[32];
};
struct NodeRec { uint32_t first; uint16_t up, down; };           // arcs[first .. +up) then [.. +down)
struct Arc { uint32_t node, ms, via; };                          // other end, travel time, middle node or ORIG|road
struct Road {                                                    // one direction of one street segment
  uint32_t tail, head;                                           // node ids
  uint32_t geom;                                                 // byte offset / 4 in geom
  uint32_t name;                                                 // byte offset in names
  uint32_t ms;
  uint32_t len_dm : 24, cls : 4, pts4 : 4;                       // class, spare
  uint16_t npts; uint8_t flags; uint8_t exits;                   // exits = drivable choices at the head
};
enum RoadFlag : uint8_t { F_REV = 1, F_ROUND = 2, F_LINK = 4, F_TOLL = 8, F_ONEWAY = 16, F_ISLAND = 32, F_EXIT = 64 };
enum RoadClass : uint8_t { MOTORWAY, TRUNK, PRIMARY, SECONDARY, TERTIARY, RESIDENTIAL, SERVICE, UNPAVED };
struct PlaceRec { uint32_t text; int32_t lat, lon; uint8_t kind, rank; uint16_t pad; };
enum PlaceKind : uint8_t { P_CITY, P_STREET, P_POI, P_NATURE };
static_assert(sizeof(NodeRec) == 8 && sizeof(Arc) == 12 && sizeof(Road) == 28 && sizeof(PlaceRec) == 16, "packing");
}  // namespace nomad
