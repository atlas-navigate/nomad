# Patch for Atlas Control

    cd atlas-control
    git checkout -b nomad-link
    git apply /path/to/atlas-nomad-link.patch
    python3 -m pytest tests/test_nomad_link.py

Then regenerate `requirements.lock`: the patch adds PyNaCl. Without PyNaCl the Wi-Fi handoff still works and only the answers over LoRa are off.
Let a NOMAD follow ATLAS (as the primary user): `PUT /api/nomad/<client id>/share` with `{"share_wifi": true}`. The Settings page has no switch for it yet.
