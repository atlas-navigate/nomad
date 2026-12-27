#!/usr/bin/env python3
"""Puts NOMAD's road file and ATLAS's basemap on a microSD card (or into an image to flash with balenaEtcher).

  python3 nomad_card.py --roads conus.nmr --map /atlas_data/atlas-control/static/tiles/map.pmtiles --out nomad.img
  sudo python3 nomad_card.py --roads conus.nmr --map map.pmtiles --out /dev/sdX --yes      (ERASES that card)

The card becomes one raw read-only partition (type 0xDA). A computer will say it needs formatting: don't."""
import argparse, os, struct, sys
START, PAGE = 1 << 20, 4096
def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--roads', required=True); p.add_argument('--map', required=True); p.add_argument('--houses'); p.add_argument('--out', required=True); p.add_argument('--yes', action='store_true'); a = p.parse_args()
    files = [('roads', a.roads, b'NMR1'), ('map', a.map, b'PMTiles')] + ([('houses', a.houses, b'NMH1')] if a.houses else [])
    off, ent = PAGE, []
    for name, path, magic in files:
        with open(path, 'rb') as f:
            if f.read(len(magic)) != magic: sys.exit(f'{path} is not a NOMAD {name} file')
        n = os.path.getsize(path); ent.append((name, path, off, n)); off += (n + PAGE - 1) // PAGE * PAGE
    total = START + off; dev = a.out.startswith('/dev/') or a.out.startswith('\\\\.\\')
    print(f'{total/1e9:.2f} GB needed: ' + ', '.join(f'{e[0]} {e[3]/1e9:.2f} GB' for e in ent)); print('Fits a 32 GB card' if total < 31.0e9 else 'Needs a 64 GB card' if total < 62e9 else 'Too large')
    if dev:
        if not a.yes: sys.exit(f'{a.out} would be erased. Check it is the card (lsblk), then add --yes')
        if any(l.split()[0].startswith(a.out) for l in open('/proc/mounts')): sys.exit(f'{a.out} is mounted. Unmount it first')
        with open(a.out, 'rb') as f: f.seek(0, 2); size = f.tell()
        if size < total: sys.exit(f'Card is only {size/1e9:.1f} GB')
        if size > 600e9: sys.exit(f'{a.out} is {size/1e9:.0f} GB. That does not look like a microSD card')
    mbr = bytearray(512); sec = (total - START + 511) // 512
    mbr[446:462] = struct.pack('<B3sB3sII', 0, b'\xfe\xff\xff', 0xDA, b'\xfe\xff\xff', START // 512, min(sec, 0xFFFFFFFF)); mbr[510:512] = b'\x55\xaa'
    d = struct.pack('<8sII', b'NOMADSD1', 1, len(ent)) + b''.join(struct.pack('<16sQQ', n.encode(), o, s) for n, _, o, s in ent)
    with open(a.out, 'r+b' if dev else 'wb') as w:
        w.write(mbr); w.seek(START); w.write(d.ljust(PAGE, b'\0')); done = 0
        for name, path, o, n in ent:
            w.seek(START + o)
            with open(path, 'rb') as f:
                while (b := f.read(8 << 20)): w.write(b); done += len(b); print(f'\r{done/total*100:5.1f}%', end='', flush=True)
        if not dev: w.truncate(total)
        w.flush(); os.fsync(w.fileno())
    print('\nchecking...')
    with open(a.out, 'rb') as r:
        for name, path, o, n in ent:
            with open(path, 'rb') as f:
                r.seek(START + o); left = n
                while left:                                              # every byte, not just a few places
                    k = min(left, 8 << 20); left -= k
                    if f.read(k) != r.read(k): sys.exit(f'{name} did not verify. Try another card')
    print('Card is ready')
main()
