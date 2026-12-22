#!/usr/bin/env python3
"""Writes firmware/core/radio_fields.h: every setting of a Meshtastic radio, taken from Meshtastic's official protobuf files.

  python3 make_radio_fields.py folder-with-protobufs 2.7.26 > ../firmware/core/radio_fields.h

Needs grpcio-tools. The folder is a checkout of github.com/meshtastic/protobufs at the commit that firmware version uses.
Only names, numbers and size limits are taken."""
import re
import sys
import tempfile
from pathlib import Path

from google.protobuf import descriptor_pb2
from grpc_tools import protoc

F = descriptor_pb2.FieldDescriptorProto
TYPES = {F.TYPE_BOOL: 'FT_BOOL', F.TYPE_UINT32: 'FT_UINT', F.TYPE_UINT64: 'FT_UINT', F.TYPE_INT32: 'FT_INT', F.TYPE_ENUM: 'FT_ENUM',
         F.TYPE_FLOAT: 'FT_FLOAT', F.TYPE_FIXED32: 'FT_FIXED', F.TYPE_STRING: 'FT_TEXT', F.TYPE_BYTES: 'FT_BYTES'}
SKIP = {'sessionkey', 'device_ui'}                       # no settings, and the settings of a screen NOMAD's radio doesn't have
WORDS = {'gpio': 'GPIO', 'gps': 'GPS', 'mqtt': 'MQTT', 'lora': 'LoRa', 'tx': 'TX', 'rx': 'RX', 'rxd': 'RXD', 'txd': 'TXD', 'id': 'ID', 'psk': 'key', 'secs': 'seconds',
         'ms': 'milliseconds', 'wifi': 'Wi-Fi', 'ble': 'Bluetooth', 'led': 'LED', 'adc': 'ADC', 'api': 'API', 'ntp': 'NTP', 'i2s': 'I2S', 'pwm': 'PWM', 'oled': 'OLED',
         'usb': 'USB', 'ip': 'IP', 'dns': 'DNS', 'tls': 'TLS', 'json': 'JSON', 'tak': 'TAK', 'lna': 'LNA', 'fem': 'FEM', 'ptt': 'PTT', 'ina': 'INA', 'sds': 'SDS', 'ls': 'LS',
         'sx126x': 'SX126x', 'pa': 'PA', 'hal': 'HAL', 'nodeinfo': 'node info', 'tzdef': 'time zone rule', 'displaymode': 'display mode', 'ssid': 'name', 'eth': 'Ethernet', 'ipv4': 'IPv4', 'ipv6': 'IPv6', 'ok': 'OK', 'bluetooth': 'Bluetooth',
         'num': 'number', 'statusmessage': 'status message', 'vibra': 'vibration', 'en': 'enable', 'min': 'minimum', 'max': 'maximum'}


def label(name):
    out = ' '.join(WORDS.get(w, w) for w in name.split('_'))
    return out[0].upper() + out[1:]


def limits(folder):
    """max_size of texts, and int_size of numbers, from the .options files the radio itself is built with."""
    found = {}
    for path in sorted((folder / 'meshtastic').glob('*.options')):
        for line in path.read_text().splitlines():
            m = re.match(r'\*?([\w.]+)\s+(\w+):(\d+)', line.split('#')[0].strip())
            if m:
                found[(m[1], m[2])] = int(m[3])
    return found


def main():
    folder, version = Path(sys.argv[1]), sys.argv[2]
    with tempfile.TemporaryDirectory() as tmp:
        out = f'{tmp}/d.pb'
        include = str(Path(protoc.__file__).parent / '_proto')
        names = ['meshtastic/config.proto', 'meshtastic/module_config.proto']
        if protoc.main(['', f'-I{folder}', f'-I{include}', '--include_imports', f'--descriptor_set_out={out}', *names]):
            sys.exit('protoc failed')
        files = descriptor_pb2.FileDescriptorSet.FromString(Path(out).read_bytes())
    messages, enums = {}, {}

    def walk(prefix, m):
        messages[prefix + m.name] = m
        for e in m.enum_type:
            enums[f'{prefix}{m.name}.{e.name}'] = e
        for n in m.nested_type:
            walk(f'{prefix}{m.name}.', n)
    for f in files.file:
        for m in f.message_type:
            walk(f'.{f.package}.', m)
        for e in f.enum_type:
            enums[f'.{f.package}.{e.name}'] = e
    size = limits(folder)
    enum_out, fields, sections, used = [], [], [], {}

    def add_fields(section, m, parent, prefix):
        for f in m.field:
            if f.options.deprecated:
                continue
            many = f.label == F.LABEL_REPEATED
            if f.type == F.TYPE_MESSAGE:
                if many or parent:
                    fields.append((section, parent, f.number, 'FT_OTHER', many, 0, 'nullptr', 0, f.name, prefix + label(f.name)))
                else:
                    add_fields(section, messages[f.type_name], f.number, label(f.name) + ': ')
                continue
            if f.type not in TYPES:
                sys.exit(f'{m.name}.{f.name}: a type this script does not know')
            table, n = 'nullptr', 0
            if f.type == F.TYPE_ENUM:
                e = enums[f.type_name]
                if f.type_name not in used:
                    used[f.type_name] = f'E{len(used)}'
                    dead = {v.name for v in e.value if v.options.deprecated}
                    rows = ', '.join(f'{{"{v.name}", {v.number}, {str(v.name in dead).lower()}}}' for v in e.value)
                    enum_out.append(f'constexpr RadioEnum {used[f.type_name]}[] = {{{rows}}};  // {f.type_name[12:]}')
                table, n = used[f.type_name], len(e.value)
            top = size.get((f'{m.name}.{f.name}', 'max_size')) or size.get((f.name, 'max_size')) or 0
            if f.type == F.TYPE_STRING:
                top = max(0, top - 1)                    # the radio needs room for the closing zero
                if not top:
                    sys.exit(f'{m.name}.{f.name}: no size limit found')
            elif f.type != F.TYPE_BYTES:
                top = size.get((f'{m.name}.{f.name}', 'int_size'), 32)
            fields.append((section, parent, f.number, TYPES[f.type], many, top, table, n, f.name, prefix + label(f.name)))

    for kind, holder in (('RS_CONFIG', 'Config'), ('RS_MODULE', 'ModuleConfig')):
        for f in messages[f'.meshtastic.{holder}'].field:
            if f.name in SKIP:
                continue
            m = messages[f.type_name]
            sections.append((kind, f.number, f.name, label(f.name)))
            add_fields(len(sections) - 1, m, 0, '')
    print(f'// Made by card-tools/make_radio_fields.py from Meshtastic {version}\'s official protobuf files. Do not edit by hand.')
    print('#pragma once\n#include <cstdint>\nnamespace nomad {')
    print(f'constexpr const char *RADIO_FIELDS_VERSION = "{version}";')
    print('enum RadioType : uint8_t { FT_BOOL, FT_UINT, FT_INT, FT_ENUM, FT_FLOAT, FT_FIXED, FT_TEXT, FT_BYTES, FT_OTHER };')
    print('enum RadioKind : uint8_t { RS_CONFIG, RS_MODULE };')
    print('struct RadioEnum {\n  const char *name;\n  int value;\n  bool old;                                             // Meshtastic no longer wants it used\n};')
    print('struct RadioField {\n  uint8_t section;                                      // place in RADIO_SECTIONS\n  uint8_t parent;                                       // field number of the message it sits in, or 0'
          '\n  uint8_t num;\n  RadioType type;\n  bool many;                                            // a list\n  uint8_t limit;                                        // longest text or key in bytes; for numbers, bits'
          '\n  const RadioEnum *choices;\n  uint8_t choiceCount;\n  const char *name;                                     // as in the protobuf file\n  const char *label;\n};')
    print('struct RadioSection {\n  RadioKind kind;\n  uint8_t num;                                          // field number in Config or ModuleConfig\n  const char *name;\n  const char *label;\n};')
    print('\n'.join(enum_out))
    print('constexpr RadioSection RADIO_SECTIONS[] = {')
    for s in sections:
        print(f'    {{{s[0]}, {s[1]}, "{s[2]}", "{s[3]}"}},')
    print('};\nconstexpr RadioField RADIO_FIELDS[] = {')
    for s, parent, num, typ, many, top, table, n, name, text in fields:
        print(f'    {{{s}, {parent}, {num}, {typ}, {str(many).lower()}, {top}, {table}, {n}, "{name}", "{text}"}},')
    print('};\nconstexpr int RADIO_SECTION_COUNT = sizeof(RADIO_SECTIONS) / sizeof(RADIO_SECTIONS[0]);')
    print('constexpr int RADIO_FIELD_COUNT = sizeof(RADIO_FIELDS) / sizeof(RADIO_FIELDS[0]);\n}  // namespace nomad')


main()
