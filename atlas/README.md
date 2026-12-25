# NOMAD support in Atlas Control

Everything Atlas needs for NOMAD is in [release 0.1.4](https://github.com/atlas-navigate/atlas-control/releases/tag/v0.1.4), published on 22 December 2026. **It has not run on a real Atlas yet.**

1. **Update:** on the Atlas, open Settings, Software Update, tap Check, then Install. An Atlas older than 0.1.2 may refuse it, because the release key came with 0.1.2.
2. **Add the browser**, once, with Internet: `sudo ./install.sh --from-github v0.1.4 --only 35`, run on that Atlas from an up-to-date copy of the Atlas repository. The update does not bring it. Without it NOMAD still connects, but can't show Atlas's screen. A new install does this by itself.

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

Let a NOMAD follow Atlas: the primary user opens Settings, Connected devices, and turns on **Follow Atlas to new Wi-Fi networks** under that NOMAD. This switch is newer than release 0.1.4. It is in the patch, and comes to an Atlas with the next release. Until then: `PUT /api/nomad/<client id>/share` with `{"share_wifi": true}`.
