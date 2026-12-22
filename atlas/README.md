# Patch for Atlas Control

`atlas-nomad-link.patch` holds everything Atlas needs for NOMAD, on top of commit `ce94387` of its `main` branch. The same work is the branch `nomad-link` in `~/project/atlas-control-nomad`. Nothing has been pushed, and nothing has been installed on a Jetson.

    cd atlas-control
    git checkout -b nomad-link ce94387
    git apply /path/to/atlas-nomad-link.patch
    python3 -m pytest tests/test_nomad_link.py tests/test_nomad_view.py

It adds:

- **The link:** pairing, Wi-Fi handoff and answers over LoRa (`nomad_link.py`).
- **Atlas's screen on NOMAD** (`nomad_view.py`): a service of its own that runs one headless browser while a NOMAD shows Atlas. The start of the file describes its messages and its safety rules.
- **An installer stage** (`tools/install/stages/35-nomad-view.sh`): downloads one fixed ARM64 browser build and checks it. After that it works offline.

Chromium's own sandbox is off, because Ubuntu 24.04 does not allow it for this kind of account. The service is confined by systemd instead: its own temporary account, no access to Atlas's files, no network but this Atlas, and a memory limit.

`requirements.lock` has the two new packages, PyNaCl and Playwright, with their checksums.

Let a NOMAD follow Atlas (as the primary user): `PUT /api/nomad/<client id>/share` with `{"share_wifi": true}`. The Settings page has no switch for it yet.
