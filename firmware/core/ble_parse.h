// What a Bluetooth advertisement says: name, maker, kind of device, and a drone's Remote ID. It only reads what was heard.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include "company_ids.h"
namespace nomad {
inline const char *companyName(int id) {
  const uint16_t *end = COMPANY_ID + COMPANY_COUNT, *p = std::lower_bound(COMPANY_ID, end, id);
  if (id < 0 || p == end || *p != id) {
    return "";
  }
  const char *n = COMPANY_NAMES;
  for (int i = int(p - COMPANY_ID); i > 0; i--) {
    n += strlen(n) + 1;
  }
  return n;
}
struct Advert {
  std::string name, type;                               // type: what kind of device, "" when it doesn't say
  int company = -1;
  bool tracker = false;                                 // made to find things, such as keys or bags
  const uint8_t *drone = nullptr;                       // a 25-byte Remote ID message
};
inline Advert parseAdvert(const uint8_t *d, size_t n) {
  Advert a;
  auto kind = [&](const char *t, bool tracker = false) {                                // a tracker's label wins over everything else
    if (a.type.empty() || (tracker && !a.tracker)) {
      a.type = t;
      a.tracker = tracker;
    }
  };
  auto service = [&](uint16_t u) {
    switch (u) {
      case 0xFD5A: kind("Samsung SmartTag", true); break;
      case 0xFEED:
      case 0xFEEC:
      case 0xFD84: kind("Tile tracker", true); break;
      case 0xFE33: kind("Chipolo tracker", true); break;
      case 0xFCB2: kind("Item tracker", true); break;   // the shared standard of Apple and Google against unwanted tracking
      case 0x180D: kind("Heart rate sensor"); break;
      case 0x1812: kind("Keyboard, mouse or remote"); break;
      case 0x1816:
      case 0x1818: kind("Bicycle sensor"); break;
      case 0x1809: kind("Thermometer"); break;
      case 0x1810: kind("Blood pressure monitor"); break;
      case 0xFE2C: kind("Earphones or accessory"); break;                               // Google Fast Pair
      case 0xFE9F: kind("Google device"); break;
      case 0xFFFA: kind("Drone"); break;
    }
  };
  for (size_t i = 0; i + 1 < n;) {
    size_t len = d[i];
    if (!len || i + 1 + len > n) {
      break;                                            // the end, or cut off
    }
    uint8_t what = d[i + 1];
    const uint8_t *v = d + i + 2;
    size_t k = len - 1;
    i += 1 + len;
    if (what == 0x08 || what == 0x09) {
      if (what == 0x09 || a.name.empty()) {
        a.name.clear();
        for (size_t j = 0; j < k; j++) {
          if (v[j] >= 32 && v[j] < 127) {               // the screen's letters
            a.name += char(v[j]);
          }
        }
      }
    } else if (what == 0x02 || what == 0x03) {
      for (size_t j = 0; j + 1 < k; j += 2) {
        service(v[j] | v[j + 1] << 8);
      }
    } else if (what == 0x06 || what == 0x07) {
      static const uint8_t MESHTASTIC[16] = {0xFD, 0xEA, 0x73, 0xE2, 0xCA, 0x5D, 0xA8, 0x9F, 0x1F, 0x46, 0xA8, 0x15, 0x18, 0xB2, 0xA1, 0x6B};
      for (size_t j = 0; j + 15 < k; j += 16) {
        if (!memcmp(v + j, MESHTASTIC, 16)) {
          kind("Meshtastic radio");
        }
      }
    } else if (what == 0x16 && k >= 2) {
      uint16_t u = v[0] | v[1] << 8;
      if (u == 0xFFFA && k >= 2 + 2 + 25 && v[2] == 0x0D) {
        a.drone = v + 4;
      }
      if (u == 0xFEAA && k >= 3) {
        bool finder = v[2] == 0x40 || v[2] == 0x41;
        kind(finder ? "Google Find Hub tracker" : "Beacon", finder);
      }
      service(u);
    } else if (what == 0x19 && k >= 2) {
      switch ((v[0] | v[1] << 8) >> 6) {
        case 1: kind("Phone"); break;
        case 2: kind("Computer"); break;
        case 3: kind("Watch"); break;
        case 5: kind("Screen"); break;
        case 6: kind("Remote control"); break;
        case 7: kind("Glasses"); break;
        case 8: kind("Tag"); break;
        case 12: kind("Thermometer"); break;
        case 13: kind("Heart rate sensor"); break;
        case 15: kind("Keyboard, mouse or remote"); break;
        case 18: kind("Bicycle sensor"); break;
        case 21: kind("Sensor"); break;
        case 33: kind("Speaker"); break;
        case 37: kind("Earphones"); break;
        case 41: kind("Hearing aid"); break;
      }
    } else if (what == 0xFF && k >= 2) {
      a.company = v[0] | v[1] << 8;
      if (a.company == 0x004C && k >= 4) {              // Apple says in the next byte what it is
        switch (v[2]) {
          case 0x12:
            if (v[3] == 0x19) {
              kind("Apple Find My tracker", true);
            } else {
              kind("Apple device");
            }
            break;
          case 0x02: kind("Beacon"); break;
          case 0x07: kind("Earphones"); break;
          case 0x06: kind("Smart home device"); break;
          default: kind("Apple device");
        }
      } else if (a.company == 0x0006 && k >= 3 && v[2] == 0x01) {
        kind("Windows device");
      }
    }
  }
  return a;
}
}  // namespace nomad
