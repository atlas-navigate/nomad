# NOMAD support in Atlas Control

Everything Atlas needs for NOMAD is in the `main` branch of [Atlas Control](https://github.com/atlas-navigate/atlas-control) since 22 December 2026. **It is not in a release yet** (the newest is 0.1.3), and has not been installed on a Jetson.

An Atlas gets it in two steps:

1. **A signed release** newer than 0.1.3, made as in Atlas's `docs/RELEASES.md`. The owner installs it under Settings, Software Update.
2. **The browser**, once, with Internet: `sudo ./install.sh --from-github --only 35`, run from an up-to-date copy of the Atlas repository on that Atlas. An update does not bring it. Without it NOMAD still connects, but can't show Atlas's screen. A new install does this by itself.

`atlas-nomad-link.patch` is the same work as a patch, for an Atlas at commit `ce94387`:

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
