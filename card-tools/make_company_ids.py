#!/usr/bin/env python3
"""Makes firmware/core/company_ids.h: who made a Bluetooth device, from the company number it sends.

  python3 make_company_ids.py company_ids.json LICENSE > ../firmware/core/company_ids.h

Source: github.com/NordicSemiconductor/bluetooth-numbers-database, v1/company_ids.json (BSD 3-Clause)."""
import json, re, sys, unicodedata

LEGAL = re.compile(r'[ ,]+(inc|incorporated|ltd|limited|llc|l\.l\.c|corp|corporation|co|company|gmbh|ag|ab|as|a/s|oy|b\.?v|s\.?a|s\.?r\.?l|s\.?p\.?a|plc|pty|pvt|kg|& co)\.?$', re.I)
rows = []
for x in json.load(open(sys.argv[1], encoding='utf-8')):
    n = unicodedata.normalize('NFKD', x['name']).encode('ascii', 'ignore').decode()
    n = re.sub(r'\(formerly.*?\)', '', re.sub(r'\s+', ' ', n), flags=re.I).strip()
    while (short := LEGAL.sub('', n).strip(' ,')) and short != n:
        n = short
    if n and 0 <= x['code'] < 0xFFFF:                    # 0xFFFF is for tests
        rows.append((x['code'], n[:40].strip()))
rows.sort()
assert len({c for c, _ in rows}) == len(rows)
print('// Made by card-tools/make_company_ids.py from NordicSemiconductor/bluetooth-numbers-database. Do not edit.')
for line in open(sys.argv[2], encoding='utf-8'):
    print(('// ' + line.strip()).rstrip())
print('#pragma once\n#include <cstdint>\nnamespace nomad {\nconstexpr int COMPANY_COUNT = %d;' % len(rows))
print('constexpr uint16_t COMPANY_ID[] = {')
for i in range(0, len(rows), 20):
    print('    ' + ', '.join(str(c) for c, _ in rows[i:i + 20]) + ',')
print('};\n// One name after the other, in the same order.\nconstexpr char COMPANY_NAMES[] =')
for _, n in rows:
    print('    "%s\\0"' % n.replace('\\', '').replace('"', '\\"').replace('?', '\\?'))
print('    ;\n}  // namespace nomad')
