// The public half of the key that signs NOMAD's updates. Made by "tools/release.sh key". The private half never comes near this folder.
#pragma once
namespace nomad {
constexpr const char *RELEASE_KEY = "";                 // empty: this build can't update itself
}
