#include <cmath>
#include <unistd.h>
#include "../firmware/core/mesh_client.h"
using namespace nomad;
int main() { MeshClient m; uint32_t r = 1000; m.rnd = [&] { return ++r; }; m.write = [](const uint8_t *d, size_t n) { if (write(1, d, n) < 0) _exit(3); }; bool replied = false;
  m.onMessage = [&](const MeshMsg &x) { if (x.state == MeshMsg::IN && !replied) { replied = true; } }; m.connect(); uint8_t b; bool sent = false;
  while (read(0, &b, 1) == 1) { m.feed(&b, 1, 5); if (replied && !sent) { sent = true; m.sendText("On my way", m.msgs[0].from, 0, 6); m.sharePosition(38.9, -77.4, -12, 1766300200); m.sendPrivate(std::string("NM1\0x", 5), m.msgs[0].from); } }
  auto *n = m.node(0x11223344); bool ok = m.synced && m.me == 0x0A0B0C0D && n && n->longName == "Bob's Truck" && n->battery == 81 && n->hops == 2 && fabs(n->lon + 77.38) < 1e-6 && m.msgs.size() == 2 && m.msgs[1].state == MeshMsg::DELIVERED && m.channelName[0] == "LongFast"; printf("node %s, %zu messages, reply %s\n", n ? n->longName.c_str() : "-", m.msgs.size(), m.msgs.back().state == MeshMsg::DELIVERED ? "delivered" : "?"); return !ok; }
