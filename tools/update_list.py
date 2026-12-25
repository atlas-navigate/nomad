"""The signed list that a NOMAD reads to find an update (firmware/core/update.h reads it).
   python3 update_list.py VERSION NOTES_FILE FOLDER > nomad-update.json
   FOLDER holds update-nomad.bin and update-nomad_old_chip.bin."""
import hashlib, json, os, re, sys

version, notes_file, folder = sys.argv[1:4]
if not re.fullmatch(r'\d{1,4}\.\d{1,4}\.\d{1,4}', version):
    sys.exit('The version needs three numbers, such as 1.2.0')
with open(notes_file, encoding='utf-8') as f:
    notes = f.read().strip()
if not notes or len(notes) > 1500 or not re.fullmatch(r'[\n -~]*', notes):
    sys.exit('The notes need 1 to 1500 plain characters: NOMAD has no letters for the others')
out = {'format': 1, 'version': version, 'notes': notes}
for build in ('nomad', 'nomad_old_chip'):
    with open(os.path.join(folder, f'update-{build}.bin'), 'rb') as f:
        d = f.read()
    if d[:1] != b'\xe9' or d[12:14] != b'\x12\x00' or not 500_000 <= len(d) <= 0x640000:
        sys.exit(f'{build}: not a program for the ESP32-P4, or the wrong size')
    if f'NOMAD {version} for {build}\0'.encode() not in d:
        sys.exit(f'{build}: the program itself does not say "NOMAD {version} for {build}"')
    out[f'{build}_size'], out[f'{build}_sha256'] = len(d), hashlib.sha256(d).hexdigest()
print(json.dumps(out, indent=1))
