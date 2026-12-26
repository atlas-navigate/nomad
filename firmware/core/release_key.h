// The public half of the key that signs NOMAD's updates. Made by "tools/release.sh key". The private half never comes near this folder.
#pragma once
namespace nomad {
constexpr const char *RELEASE_KEY = R"(-----BEGIN PUBLIC KEY-----
MFkwEwYHKoZIzj0CAQYIKoZIzj0DAQcDQgAEI1PBXdUQA00kvasc6pnIrlc8ULKL
nUKuFg21rm+4s6+pKhiCIRm6t8QOnUvO369PpDow7ln/0MPJchZknsiW9A==
-----END PUBLIC KEY-----
)";
}
