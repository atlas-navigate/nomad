"""NOMAD's radio settings against a pretend radio that speaks through Meshtastic's official Python library and saves the way firmware 2.7.26 does."""
import base64, random, struct, subprocess, sys
from meshtastic.protobuf import admin_pb2, apponly_pb2, channel_pb2, config_pb2, mesh_pb2, module_config_pb2, portnums_pb2

ME = 0x0A0B0C0D
KEY = bytes(range(32))
PRIVATE = b'\xAA' * 32
IDLE, READING, SENDING, RESTARTING, SAVED, DIFFERENT, FAILED = range(7)
bad = 0


def ok(good, what):
    global bad
    print('ok   ' if good else 'FAIL ', what)
    bad += not good


class Radio:
    """Settings live in memory until commit, are then written to flash, and the radio restarts 5 seconds later."""
    READS = {'get_owner_request', 'get_config_request', 'get_module_config_request', 'get_channel_request'}
    WRITES = {'set_owner', 'set_config', 'set_module_config', 'set_channel', 'begin_edit_settings', 'commit_edit_settings'}

    def __init__(self, version='2.7.26.54e0d8d'):
        self.version = version
        self.config = config_pb2.Config
        self.flash = {}
        for f in config_pb2.Config.DESCRIPTOR.fields:
            if f.name not in ('sessionkey', 'device_ui'):
                self.flash['c.' + f.name] = getattr(config_pb2.Config(), f.name).__class__()
        for f in module_config_pb2.ModuleConfig.DESCRIPTOR.fields:
            self.flash['m.' + f.name] = getattr(module_config_pb2.ModuleConfig(), f.name).__class__()
        lora = self.flash['c.lora']
        lora.use_preset, lora.region, lora.hop_limit, lora.tx_enabled, lora.tx_power = True, 1, 3, True, 22
        self.flash['c.position'].gps_mode = 2
        self.flash['c.position'].position_broadcast_secs = 900
        self.flash['c.display'].screen_on_secs = 10
        self.flash['c.power'].adc_multiplier_override = 1.5
        s = self.flash['c.security']
        s.private_key, s.public_key, s.serial_enabled = PRIVATE, b'\xBB' * 32, True
        s = self.flash['m.serial']
        s.enabled, s.mode, s.baud, s.rxd, s.txd = True, 2, 11, 44, 43
        m = self.flash['m.mqtt']
        m.address, m.password = 'mqtt.example', 'mqtt-secret'
        for i in range(8):
            self.flash[f'ch{i}'] = channel_pb2.Channel(index=i)
        c = self.flash['ch0']
        c.role, c.settings.psk, c.settings.module_settings.position_precision = 1, b'\x01', 13
        self.flash['owner'] = mesh_pb2.User(id='!0a0b0c0d', long_name='Nomad radio', short_name='NMD')
        self.on, self.open, self.reboot_at, self.now = True, False, None, 0
        self.deaf, self.ignore, self.refuse, self.never_back = False, False, False, False
        self.seen, self.problems, self.out = [], [], []
        self.extra_checks = []
        self.start()

    def start(self):
        self.ram = {k: type(v).FromString(v.SerializeToString()) for k, v in self.flash.items()}
        self.open = False
        self.buf = b''

    def send(self, **k):
        m = mesh_pb2.FromRadio(**k)
        b = m.SerializeToString()
        self.out.append(b'\x94\xc3' + struct.pack('>H', len(b)) + b)

    def packet(self, port, payload, req):
        p = mesh_pb2.MeshPacket(id=random.getrandbits(31), to=ME)
        setattr(p, 'from', ME)
        p.decoded.portnum, p.decoded.payload, p.decoded.request_id = port, payload, req
        self.send(packet=p)

    def tick(self, now):
        self.now = now
        if self.reboot_at is not None and now >= self.reboot_at:
            self.reboot_at = None
            if self.never_back:
                self.on = False
                return
            self.start()
            self.send(rebooted=True)

    def receive(self, data):
        if not self.on or self.deaf:
            return
        self.buf += data
        while len(self.buf) >= 4:
            n = struct.unpack('>H', self.buf[2:4])[0]
            if len(self.buf) < 4 + n:
                return
            t = mesh_pb2.ToRadio.FromString(self.buf[4:4 + n])
            self.buf = self.buf[4 + n:]
            if t.want_config_id:
                self.dump(t.want_config_id)
            elif t.HasField('packet') and t.packet.decoded.portnum == portnums_pb2.ADMIN_APP:
                self.admin(t.packet)

    def dump(self, nonce):
        self.send(my_info=mesh_pb2.MyNodeInfo(my_node_num=ME))
        n = mesh_pb2.NodeInfo(num=ME)
        n.user.CopyFrom(self.ram['owner'])
        self.send(node_info=n)
        self.send(metadata=mesh_pb2.DeviceMetadata(firmware_version=self.version))
        for i in range(8):
            self.send(channel=self.ram[f'ch{i}'])
        for k, v in self.ram.items():
            if k[:2] == 'c.':
                self.send(config=config_pb2.Config(**{k[2:]: v}))
            elif k[:2] == 'm.':
                self.send(moduleConfig=module_config_pb2.ModuleConfig(**{k[2:]: v}))
        self.send(config_complete_id=nonce)

    def admin(self, p):
        a = admin_pb2.AdminMessage.FromString(p.decoded.payload)
        kind = a.WhichOneof('payload_variant')
        self.seen.append((kind, p.decoded.payload))
        if p.to != ME or getattr(p, 'from') or len(p.decoded.payload) > 233:
            self.problems.append('sent to another radio, or too long')
        if kind in self.READS:
            r = admin_pb2.AdminMessage()
            if kind == 'get_owner_request':
                r.get_owner_response.CopyFrom(self.ram['owner'])
            elif kind == 'get_channel_request':
                r.get_channel_response.CopyFrom(self.ram[f'ch{a.get_channel_request - 1}'])
            else:
                config = kind == 'get_config_request'
                holder = config_pb2.Config if config else module_config_pb2.ModuleConfig
                name = holder.DESCRIPTOR.fields_by_number[getattr(a, kind) + 1].name
                m = holder(**{name: self.ram[('c.' if config else 'm.') + name]})
                (r.get_config_response if config else r.get_module_config_response).CopyFrom(m)
            self.packet(portnums_pb2.ADMIN_APP, r.SerializeToString(), p.id)
            return
        if kind not in self.WRITES:
            self.problems.append(f'sent {kind}')
            return
        if kind == 'begin_edit_settings':
            self.open = True
        elif kind == 'commit_edit_settings':
            self.open = False
            if not self.ignore:
                self.flash = {k: type(v).FromString(v.SerializeToString()) for k, v in self.ram.items()}
                for v in self.flash.values():
                    v.DiscardUnknownFields()             # the real radio drops what it doesn't know
            self.reboot_at = self.now + 5000
        else:
            if not self.open:
                self.problems.append('a setting outside begin and commit')
            if kind == 'set_owner':
                k, v = 'owner', a.set_owner
            elif kind == 'set_channel':
                k, v = f'ch{a.set_channel.index}', a.set_channel
            elif kind == 'set_config':
                k = 'c.' + a.set_config.WhichOneof('payload_variant')
                v = getattr(a.set_config, k[2:])
            else:
                k = 'm.' + a.set_module_config.WhichOneof('payload_variant')
                v = getattr(a.set_module_config, k[2:])
            for f in self.extra_checks:
                f(k, self.ram[k], v)
            if self.refuse:
                self.packet(portnums_pb2.ROUTING_APP, mesh_pb2.Routing(error_reason=mesh_pb2.Routing.BAD_REQUEST).SerializeToString(), p.id)
            elif not self.ignore:
                self.ram[k] = type(v).FromString(v.SerializeToString())


class Phone:
    def __init__(self, radio):
        self.p = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.radio, self.now, self.fields = radio, 0, []
        self.off_after = None                            # cut the power after this many settings arrived
        self.cmd('power 1')
        self.run(500)

    def cmd(self, line):
        self.p.stdin.write(line + '\n')
        self.p.stdin.flush()
        while True:
            r = self.p.stdout.readline().strip('\n')
            if r.startswith('tx '):
                self.radio.receive(bytes.fromhex(r[3:]))
            elif r.startswith('f '):
                self.fields.append(r.split()[1:])
            else:
                head, self.say, self.why = r[2:].split('|', 2)
                self.step, self.live, self.overdue, self.refused, self.diffs, self.power_bad, self.locked, self.mesh, self.changed = map(int, head.split())
                return self.say

    def run(self, ms, until=None):
        end = self.now + ms
        while self.now < end:
            self.now += 50
            self.radio.tick(self.now)
            out, self.radio.out = self.radio.out, []
            if out:
                self.cmd('rx ' + b''.join(out).hex())
            self.cmd(f'tick {self.now}')
            if self.off_after is not None and sum(k.startswith('set_') for k, _ in self.radio.seen) >= self.off_after:
                self.off_after = None
                self.switch(False)
            if until and until(self):
                return True
        return False

    def switch(self, on):
        self.radio.on = on
        self.radio.out = []
        if on:
            self.radio.start()
        self.cmd(f'power {int(on)}')

    def save(self, ms=30000):
        self.cmd('save')
        self.run(ms, lambda s: s.step >= SAVED)
        return self.step

    def close(self):
        self.p.stdin.close()
        self.p.wait()


def value_of(m, parent, name):
    if parent:
        m = getattr(m, {8: 'ipv4_config', 11: 'map_report_settings', 2: 'settings'}[parent])
    return getattr(m, name)


def fresh(**k):
    r = Radio(**k)
    return r, Phone(r)


# ---- every field that can be edited, one save for each section
r, n = fresh()
n.cmd('fields')
FIELDS = [dict(slot=f[0], name=f[1], type=int(f[2]), limit=int(f[3]), many=f[4] == '1', parent=int(f[5]), lock=f[6] == '1', choices=list(map(int, f[7:]))) for f in n.fields]
LOCKED = [f for f in FIELDS if f['lock']]
BOOL, UINT, INT, ENUM, FLOAT, FIXED, TEXT, BYTES, OTHER = range(9)


def guard(k, before, after):
    """Runs on every setting the pretend radio is ever given."""
    for f in LOCKED:
        if f['slot'] == k and value_of(before, f['parent'], f['name']) != value_of(after, f['parent'], f['name']):
            r.problems.append(f'changed the locked setting {k}.{f["name"]}')
    if k == 'c.lora' and not 1 <= after.tx_power <= 22:
        r.problems.append(f'sent transmit power {after.tx_power}')


def pick(f, m):
    now = value_of(m, f['parent'], f['name'])
    if f['type'] == BOOL:
        return int(not now), not now
    if f['type'] == ENUM:
        c = random.choice([c for c in f['choices'] if c != now])
        return c, c
    if f['type'] == FLOAT:
        v = random.choice([.25, 2.5, 3.75])
        return v, v
    if f['type'] == TEXT:
        t = ''.join(random.choice('abcXYZ 0189') for _ in range(min(f['limit'], 12))).strip() or 'x'
        t = t[:f['limit']]
        return t.encode().hex(), t
    if f['name'] == 'hop_limit':
        return 5, 5
    if f['name'] == 'tx_power':
        return 17, 17
    v = random.randrange(1, 100)
    return v, v


random.seed(int(sys.argv[2]) if len(sys.argv) > 2 else 4)
r.extra_checks.append(guard)
good = True
sections = [s for s in dict.fromkeys(f['slot'] for f in FIELDS) if s[:2] in ('c.', 'm.')]
edited = 0
for s in sections:
    can = [f for f in FIELDS if f['slot'] == s and not f['lock'] and not f['many'] and f['type'] not in (BYTES, OTHER)]
    want = {}
    for f in can:
        given, v = pick(f, r.flash[s])
        if n.cmd(f'set {s} {f["name"]} {given}'):
            good = False
            print('      refused', s, f['name'], n.say)
        want[f['name'], f['parent']] = v
        edited += 1
    if not can:
        continue
    if n.save() != SAVED:
        good = False
        print('      ', s, 'ended in step', n.step, n.why, n.diffs)
    for (name, parent), v in want.items():
        if value_of(r.flash[s], parent, name) != v:
            good = False
            print('      ', s, name, 'is', value_of(r.flash[s], parent, name), 'not', v)
ok(good and not r.problems, f'{edited} settings in {len(sections)} sections changed, saved and read back')
ok(r.flash['c.security'].private_key == PRIVATE, "the radio's private key came through every save unharmed")

# ---- names and channels
r, n = fresh()
r.extra_checks.append(guard)
n.cmd('set owner short_name ' + b'ABCD'.hex())
n.cmd('set owner long_name ' + 'Zoë'.encode().hex())
ok(n.save() == SAVED and r.flash['owner'].short_name == 'ABCD' and r.flash['owner'].long_name == 'Zoë' and r.flash['owner'].id == '!0a0b0c0d', 'long and short name')
n.cmd(f'add 1 Hikers {KEY.hex()}')
n.cmd('precision 1 32')
ok(n.save() == SAVED and r.flash['ch1'].role == 2 and r.flash['ch1'].settings.psk == KEY and r.flash['ch1'].settings.name == 'Hikers' and r.flash['ch1'].settings.module_settings.position_precision == 32, 'add a channel')
n.cmd('mute 1 1')
n.cmd('precision 0 0')
ok(n.save() == SAVED and r.flash['ch1'].settings.module_settings.is_muted and r.flash['ch1'].settings.module_settings.position_precision == 32 and r.flash['ch0'].settings.module_settings.position_precision == 0
   and r.flash['ch0'].settings.psk == b'\x01', 'mute one channel, stop sharing position on another')
link = n.cmd('link 1')
c = apponly_pb2.ChannelSet.FromString(base64.urlsafe_b64decode(link.split('#')[1] + '==='))
ok(link.startswith('https://meshtastic.org/e/?add=true#') and len(c.settings) == 1 and c.settings[0].psk == KEY and c.settings[0].name == 'Hikers' and c.lora_config.region == 1 and not c.lora_config.tx_power, 'the QR link opens with the official library')
n.cmd('remove 1')
ok(n.save() == SAVED and r.flash['ch1'].role == 0 and not r.flash['ch1'].settings.psk, 'remove a channel, key and all')
ok('first channel' in n.cmd('remove 0'), "the first channel can't be removed")
n.cmd('set c.lora region 3')
ok(n.mesh == 1, 'a new region is flagged as something every radio must match')
n.cmd('cancel')
n.cmd('set c.display screen_on_secs 30')
ok(n.mesh == 0, 'a harmless change is not')
before = len(r.seen)
n.cmd('cancel')
n.run(3000)
ok(len(r.seen) == before and not n.changed, 'Cancel sends nothing')

# ---- fields NOMAD doesn't know
UNKNOWN = b'\xb0\x3e\x2a' + b'\xba\x3e\x03abc'          # fields 998 and 999
r, n = fresh()
got = []
r.extra_checks.append(lambda k, a, b: got.append((k, UNKNOWN in b.SerializeToString())))
for k in ('c.lora', 'm.mqtt'):
    r.ram[k] = type(r.ram[k]).FromString(UNKNOWN + r.ram[k].SerializeToString())
r.ram['ch0'].settings.CopyFrom(channel_pb2.ChannelSettings.FromString(r.ram['ch0'].settings.SerializeToString() + UNKNOWN))
n.cmd('set c.lora hop_limit 6')
n.cmd('set m.mqtt map_reporting_enabled 1')
n.cmd('set m.mqtt publish_interval_secs 7200')
n.cmd('set ch0 name ' + b'Main'.hex())
ok(n.save() == SAVED and got == [('c.lora', True), ('ch0', True), ('m.mqtt', True)] or sorted(got) == [('c.lora', True), ('ch0', True), ('m.mqtt', True)], "unknown fields go back exactly as they came")

# ---- things that go wrong
r, n = fresh()
n.off_after = 1
n.cmd('set c.display screen_on_secs 33')
n.cmd('set c.lora hop_limit 6')
n.cmd('set m.telemetry device_update_interval 1234')
n.cmd('save')
n.run(4000)
ok(n.step == RESTARTING and not n.live, 'power lost in the middle of a save')
n.switch(True)
n.run(20000, lambda s: s.step >= SAVED)
ok(n.step == DIFFERENT and n.diffs == 3 and r.flash['c.display'].screen_on_secs == 10, 'when it is back, NOMAD sees nothing was saved')
n.cmd('set c.display screen_on_secs 33')
ok(n.save() == SAVED, 'and can save again')

r, n = fresh()
n.cmd('set c.display screen_on_secs 33')
n.cmd('save')
n.switch(False)
ok(n.step == FAILED and 'Nothing was changed' in n.why, 'power lost before anything was sent')

r, n = fresh()
r.ignore = True
n.cmd('set c.display screen_on_secs 33')
n.save()
ok(n.step == DIFFERENT and n.diffs == 1, 'a radio that ignores a change is noticed')

r, n = fresh()
r.refuse = True
n.cmd('set m.telemetry device_update_interval 1234')
n.save()
ok(n.step == DIFFERENT and n.refused, 'a refused value is noticed')

r, n = fresh()
r.deaf = True
n.cmd('set c.display screen_on_secs 33')
n.save()
ok(n.step == FAILED and "didn't answer" in n.why, 'a silent radio')

r, n = fresh()
n.cmd('set c.display screen_on_secs 33')
n.cmd('save')
r.never_back = True
n.run(50000)
early = n.overdue
n.run(15000)
ok(not early and n.overdue and n.step == RESTARTING, 'not back within 60 seconds is said')
r.never_back = False
n.switch(False)
n.switch(True)
n.run(10000, lambda s: s.step >= SAVED)
ok(n.step == SAVED and not n.overdue, 'and a late return is still checked')

# The radio changed a value by itself: offer the old ones.
r, n = fresh()
old = r.flash['c.device'].node_info_broadcast_secs
r.extra_checks.append(lambda k, a, b: k == 'c.device' and b.node_info_broadcast_secs == 60 and setattr(b, 'node_info_broadcast_secs', 3600))
n.cmd('set c.device node_info_broadcast_secs 60')
n.save()
ok(n.step == DIFFERENT and n.diffs == 1, 'a value the radio corrected is shown, not called saved')
n.cmd('old')
ok(n.save() == SAVED and r.flash['c.device'].node_info_broadcast_secs == old, 'going back to the old values')

# ---- transmit power
for power in (0, 27):
    r, n = fresh()
    r.extra_checks.append(guard)
    r.flash['c.lora'].tx_power = power
    n.switch(False)
    n.switch(True)
    n.run(1000)
    ok(n.power_bad == 1, f'transmit power {power} is flagged')
    n.cmd('set c.lora hop_limit 6')
    n.save()
    ok(n.step == FAILED and 'Transmit power' in n.why and not any(k == 'set_config' for k, _ in r.seen), '  no other LoRa setting can be saved with it')
    n.cmd('set c.lora tx_power 22')
    ok(n.save() == SAVED and r.flash['c.lora'].tx_power == 22 and r.flash['c.lora'].hop_limit == 6 and not n.power_bad, '  Set to 22 fixes it')
    n.cmd('old')
    n.save()
    ok(r.flash['c.lora'].tx_power == 22 and not r.problems, '  the old value never goes back')

# ---- Restore NOMAD's radio settings
r, n = fresh()
r.flash['c.position'].gps_mode, r.flash['c.bluetooth'].enabled, r.flash['c.lora'].tx_power, r.flash['c.lora'].region = 1, True, 30, 3
r.flash['ch0'].settings.name = 'Mine'
n.switch(False)
n.switch(True)
n.run(1000)
n.cmd('restore 0')
s = n.save()
ok(s == SAVED and r.flash['c.position'].gps_mode == 2 and not r.flash['c.bluetooth'].enabled and r.flash['c.lora'].tx_power == 22 and r.flash['c.lora'].region == 3 and r.flash['ch0'].settings.name == 'Mine'
   and r.flash['c.security'].private_key == PRIVATE, "Restore puts NOMAD's values back, keeps names and keys, and leaves the region")
n.cmd('restore 1')
ok(n.save() == SAVED and r.flash['c.lora'].region == 1, 'and sets the region when asked')

# ---- other radios
for v, want in (('2.7.20.6658ec2', 0), ('2.7.19.bb3d6d5', 1), ('2.8.0.47db0e3', 1), ('2.6.11.60ec05e', 1), ('', 1)):
    r, n = fresh(version=v)
    ok(n.locked == want, f'firmware {v or "unknown"}: Advanced is {"read-only" if want else "open"}')
r, n = fresh()
r.flash['c.security'].is_managed = True
n.switch(False)
n.switch(True)
n.run(1000)
ok('managed' in n.cmd('set c.display screen_on_secs 33'), 'a managed radio is left alone')

# ---- last known settings
r, n = fresh()
n.cmd(f'add 1 Hikers {KEY.hex()}')
n.save()
last = bytes.fromhex(n.cmd('last'))
ok(KEY not in last and PRIVATE not in last and b'mqtt-secret' not in last and b'Hikers' in last, 'the kept copy has no keys and no passwords')
q = Phone.__new__(Phone)
q.p = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
q.radio, q.fields = r, []
q.cmd('load ' + last.hex())
ok(q.cmd('get c.lora hop_limit').split()[0] == '3' and 'mesh switch' in q.cmd('set c.lora hop_limit 5'), 'it can be read with the mesh switch off, not changed')
q.cmd('load ' + last[:40].hex())
q.close()

# ---- trying hard to send something dangerous
r, n = fresh()
r.extra_checks.append(guard)
saves = 0
for i in range(400):
    f = random.choice(LOCKED if random.random() < .5 else FIELDS)
    if random.random() < .2:
        f = next(x for x in FIELDS if x['name'] == 'tx_power')
    v = random.choice([0, 1, 2, 5, 23, 30, 127, 255, 999999, -1])
    if f['type'] in (TEXT, BYTES, OTHER):
        v = bytes(random.getrandbits(8) for _ in range(random.choice([0, 1, 5, 16, 32, 80]))).hex()
    n.cmd(f'set {f["slot"]} {f["name"]} {v}')
    if random.random() < .1:
        n.cmd(random.choice(['old', 'restore 0', 'restore 1', 'cancel', 'remove 3']))
    if random.random() < .08:
        r.ram['c.lora'].tx_power = random.choice([0, 22, 30, 25])       # someone else changes the radio behind NOMAD's back
    if random.random() < .15:
        saves += 1
        if n.save() not in (SAVED, DIFFERENT, FAILED) and n.changed:
            r.problems.append('never finished')
    if random.random() < .03:
        n.switch(False)
        n.switch(True)
        n.run(1000)
ok(not r.problems and saves > 30, f'400 random edits and {saves} saves: no locked setting changed, no power above 22')
for p in r.problems[:5]:
    print('      ', p)

# ---- sharing the position with one friend: every message as Meshtastic's own library reads it
FRIEND, NOW = 0x22222222, 1800000000
r, n = fresh()
key = bytes(range(100, 132))
r.send(node_info=mesh_pb2.NodeInfo(num=FRIEND, user=mesh_pb2.User(id='!22222222', long_name='Sam', short_name='SAM', public_key=key)))
n.run(200)
sent = []
receive = r.receive


def listen(data):
    b = data
    while len(b) >= 4:
        k = struct.unpack('>H', b[2:4])[0]
        t = mesh_pb2.ToRadio.FromString(b[4:4 + k])
        if t.HasField('packet') and t.packet.decoded.portnum == 257:
            sent.append(t.packet)
        b = b[4 + k:]
    receive(data)


r.receive = listen


def answer(packet, error=0, sender=FRIEND):
    m = mesh_pb2.MeshPacket(id=random.getrandbits(31), to=ME)
    setattr(m, 'from', sender)
    m.decoded.portnum, m.decoded.payload, m.decoded.request_id = 5, mesh_pb2.Routing(error_reason=error).SerializeToString(), packet.id
    r.send(packet=m)


ok('key yet' in n.cmd(f'friend {0x33333333} 4294967295') and not n.cmd(f'friend {FRIEND} {NOW + 3600}'), 'a friend needs a known key')
n.cmd(f'gps {NOW} 38.897700 -77.036500')
p = sent[-1] if sent else mesh_pb2.MeshPacket()
ok(len(sent) == 1 and p.to == FRIEND and p.pki_encrypted and p.public_key == key and p.want_ack and p.channel == 0, 'one message, marked to be locked with the friend\'s key')


def fields(b):
    """a message without a definition file: {number: value}"""
    out, i = {}, 0
    while i < len(b):
        tag, i = b[i], i + 1
        if tag & 7 == 0:
            v = s = 0
            while True:
                v |= (b[i] & 127) << s
                s += 7
                i += 1
                if b[i - 1] < 128:
                    break
        elif tag & 7 == 5:
            v, i = struct.unpack('<I', b[i:i + 4])[0], i + 4
        else:
            v, i = b[i + 1:i + 1 + b[i]], i + 1 + b[i]
        out[tag >> 3] = v
    return out


m = fields(p.decoded.payload)
at = mesh_pb2.Position.FromString(m.get(2, b''))
ok(m[1] == 1 and abs(at.latitude_i - 388977000) < 2 and abs(at.longitude_i + 770365000) < 2 and at.time == NOW and m[3] == NOW + 3600, 'it holds a Meshtastic position and when it ends')
answer(p, sender=ME)
n.run(200)
mine = n.cmd('pins')
answer(p)
n.run(200)
ok(f'friend {FRIEND} 0 0 0' in mine and f'friend {FRIEND} 0 1 0' in n.cmd('pins'), 'my own radio\'s answer doesn\'t count as arrived, the friend\'s does')
answer(p, error=mesh_pb2.Routing.Error.Value('PKI_FAILED'), sender=ME)
n.run(200)
ok(f'friend {FRIEND} 34' in n.cmd('pins') and mesh_pb2.Routing.Error.Value('PKI_UNKNOWN_PUBKEY') == 35 and mesh_pb2.Routing.Error.Value('PKI_SEND_FAIL_PUBLIC_KEY') == 39, 'the reasons for a refusal have the numbers NOMAD knows')

# the same message, coming in
for locked, bridge in ((False, False), (True, True), (True, False)):
    q = mesh_pb2.MeshPacket(id=random.getrandbits(31), to=ME, pki_encrypted=locked, via_mqtt=bridge, public_key=key if locked else b'')
    setattr(q, 'from', FRIEND)
    q.decoded.portnum, q.decoded.payload = 257, p.decoded.payload
    r.send(packet=q)
    n.run(200)
    ok(n.cmd('pins').startswith(f'{FRIEND} 38.897700 -77.036500 {NOW + 3600}') == (locked and not bridge), f'coming in {"locked" if locked else "open"}{", from an internet bridge" if bridge else ""}: {"accepted" if locked and not bridge else "refused"}')
n.cmd(f'nofriend {FRIEND}')
n.cmd(f'gps {NOW + 60} 38.897700 -77.036500')
ok(fields(sent[-1].decoded.payload) == {1: 2, 4: NOW + 60} and sent[-1].pki_encrypted, 'stopping holds no position')
ok(max(len(x.decoded.payload) for x in sent) < 60, 'the messages are short')
sys.exit(bad != 0)
