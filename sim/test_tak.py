"""ATAK on a PC: two NOMADs (tak_host, with the phone's own network code and TLS library), an ATAK phone and a TAK Server, each on its own
   pretend computer. They share a network that exists only inside this test (Linux namespaces), so nothing reaches the real one.
   The ATAK phone speaks through takproto, somebody else's program for ATAK's messages.   python3 test_tak.py ./tak_host
   With "ots" behind it: two NOMADs on OpenTAKServer, a complete TAK Server, in podman. The first time that downloads about 1 GB."""
import base64, hashlib, json, os, queue, re, shutil, socket, ssl, struct, subprocess, sys, tempfile, threading, time
import xml.etree.ElementTree as ET

if len(sys.argv) < 3:
    os.execvp('unshare', ['unshare', '-rn', sys.executable, os.path.abspath(__file__), os.path.abspath(sys.argv[1]), 'inside'])
import takproto
from takproto.functions import xml2message

HOST = sys.argv[1]
USER, PASS = 'ann', 'a-Throwaway:pass'
box = tempfile.mkdtemp(prefix='nomad-tak-')
bad, everything = [], []


def ok(good, what):
    print(('ok    ' if good else 'FAIL  ') + what, flush=True)
    if not good:
        bad.append(what)


def run(*cmd, **kw):
    return subprocess.run(cmd, check=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, **kw).stdout


def until(f, sec=8):
    end = time.monotonic() + sec
    while time.monotonic() < end:
        r = f()
        if r:
            return r
        time.sleep(.02)
    return None


# ---- the pretend network: 10.9.0.1 is this process, the others get a namespace each
class Computer:
    def __init__(self, n):
        self.ip = f'10.9.0.{n}'
        self.keeper = subprocess.Popen(['unshare', '-n', 'sleep', '600'])
        self.ns = f'/proc/{self.keeper.pid}/ns/net'
        until(lambda: os.path.exists(self.ns) and os.readlink(self.ns) != os.readlink('/proc/self/ns/net'))
        run('ip', 'link', 'add', f'v{n}', 'type', 'veth', 'peer', 'name', 'wlan0', 'netns', str(self.keeper.pid))
        run('ip', 'link', 'set', f'v{n}', 'master', 'br0', 'up')
        for c in (['link', 'set', 'lo', 'up'], ['addr', 'add', self.ip + '/24', 'dev', 'wlan0'], ['link', 'set', 'wlan0', 'up'], ['route', 'add', 'default', 'dev', 'wlan0']):
            run('nsenter', '--net=' + self.ns, 'ip', *c)

    def inside(self, f):
        out = []

        def go():
            with open(self.ns) as n:
                os.setns(n.fileno(), os.CLONE_NEWNET)   # for this thread only
            out.append(f())
        t = threading.Thread(target=go)
        t.start()
        t.join()
        return out[0]


def network():
    run('ip', 'link', 'set', 'lo', 'up')
    run('ip', 'link', 'add', 'br0', 'type', 'bridge', 'mcast_snooping', '0')
    run('ip', 'addr', 'add', '10.9.0.1/24', 'dev', 'br0')
    run('ip', 'link', 'set', 'br0', 'up')


class Nomad:
    def __init__(self, name, at=None, ip='10.9.0.1', roots='-'):
        where = ['nsenter', '--net=' + at.ns] if at else []
        self.p = subprocess.Popen(where + [HOST, name, at.ip if at else ip, roots], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        self.news, self.people, self.msgs, self.refused = {}, {}, [], []
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        for line in self.p.stdout:
            everything.append(line)
            j = json.loads(line)
            what = j.pop('on')
            if what == 'news':
                self.news = j
            elif what == 'people':
                self.people = j
            elif what == 'msg':
                self.msgs.append(j)
            else:
                self.refused.append(j['why'])

    def do(self, line):
        self.p.stdin.write(line + '\n')
        self.p.stdin.flush()

    def got(self, sec=8, **want):
        return until(lambda: any(all(m[k] == v for k, v in want.items()) for m in list(self.msgs)), sec)

    def server(self, state, sec=12):
        return until(lambda: self.news.get('server') == state, sec)

    def sign(self, state, sec=12):
        return until(lambda: self.news.get('sign') == state, sec)

    def signin(self, host, password=PASS):
        self.do(f'signin {host} {USER} {password}')
        time.sleep(.1)


OFF, NO_WIFI, CONNECTING, ONLINE, TROUBLE = range(5)
NONE, WORKING, ASK, DONE, FAILED = range(5)


# ---- a TAK Server: certificates by basic auth on 8446, events between its clients on 8089
class Authority:
    def __init__(self, name):
        self.key, self.pem = f'{box}/{name}.key', f'{box}/{name}.pem'
        run('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', self.key, '-out', self.pem, '-subj', '/CN=' + name, '-days', '2')

    def sign(self, csr, use, alt=''):
        ext = tempfile.mktemp(dir=box)
        with open(ext, 'w') as f:
            f.write(f'extendedKeyUsage={use}\n' + (f'subjectAltName={alt}\n' if alt else ''))
        return run('openssl', 'x509', '-req', '-CA', self.pem, '-CAkey', self.key, '-set_serial', str(time.monotonic_ns()), '-extfile', ext, '-days', '2', input=csr)

    def server(self, name, alt=''):
        key, pem = f'{box}/{name}.key', f'{box}/{name}.pem'
        csr = run('openssl', 'req', '-newkey', 'rsa:2048', '-nodes', '-keyout', key, '-subj', '/CN=' + name)
        with open(pem, 'wb') as f:
            f.write(self.sign(csr, 'serverAuth', alt))
        return pem, key


class TakServer:
    def __init__(self, authority, web, stream, ip='10.9.0.1'):
        self.authority, self.asked, self.passwords, self.names, self.clients, self.heard, self.burst = authority, [], [], [], [], [], b''
        self.up = True
        self.ports = [self.listen(8446, web, None, ip, self.enroll), self.listen(8089, stream, authority.pem, ip, self.relay)]

    def listen(self, port, cert, ca, ip, serve):
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain(*cert)
        if ca:
            c.load_verify_locations(ca)
            c.verify_mode = ssl.CERT_REQUIRED
        s = socket.create_server((ip, port))

        def loop():
            while True:
                try:
                    raw, _ = s.accept()
                except OSError:
                    return
                threading.Thread(target=self.one, args=(c, raw, serve), daemon=True).start()
        threading.Thread(target=loop, daemon=True).start()
        return s

    def one(self, c, raw, serve):
        try:
            raw.settimeout(5)
            serve(c.wrap_socket(raw, server_side=True))
        except (OSError, ValueError):
            pass
        finally:
            raw.close()

    def enroll(self, s):
        f = s.makefile('rwb')
        method, path, _ = f.readline().decode().split()
        head = {}
        while (line := f.readline().decode().strip()):
            k, v = line.split(':', 1)
            head[k.lower()] = v.strip()
        body = f.read(int(head.get('content-length', 0)))
        self.asked.append((method, path, head, body))
        login = base64.b64decode(head.get('authorization', 'Basic ').split(' ')[1]).decode()
        self.passwords.append(login)
        if login != f'{USER}:{PASS}':
            f.write(b'HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n')
        elif path == '/Marti/api/tls/config':
            x = b'<ns2:certificateConfig xmlns="http://bbn.com/marti/xml/config" xmlns:ns2="com.bbn.marti.config"><nameEntries><nameEntry name="O" value="Test, Unit"/><nameEntry name="OU" value="TAK"/></nameEntries></ns2:certificateConfig>'
            f.write(b'HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n' + b''.join(b'%x\r\n%s\r\n' % (len(x[i:i + 90]), x[i:i + 90]) for i in range(0, len(x), 90)) + b'0\r\n\r\n')
        else:
            csr = b'-----BEGIN CERTIFICATE REQUEST-----\n' + body.strip() + b'\n-----END CERTIFICATE REQUEST-----\n'
            self.names.append(run('openssl', 'req', '-noout', '-verify', '-subject', '-nameopt', 'RFC2253', input=csr).decode().strip())
            bare = lambda p: ''.join(p.decode().split('-----')[2].split())
            with open(self.authority.pem, 'rb') as a:
                j = json.dumps({'signedCert': bare(self.authority.sign(csr, 'clientAuth')), 'ca0': bare(a.read())}).encode()
            f.write(b'HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: %d\r\n\r\n' % len(j) + j)
        f.flush()

    def relay(self, s):
        me = {'s': s, 'q': queue.Queue(), 'name': None, 'uid': None}
        self.clients.append(me)
        s.settimeout(.02)
        s.sendall(b'<?xml version="1.0" encoding="UTF-8"?>\n<event version="2.0" uid="protouid" type="t-x-takp-v" time="2026-12-25T00:00:00Z" start="2026-12-25T00:00:00Z" stale="2026-12-25T00:01:00Z" how="m-g"><point lat="0.0" lon="0.0" hae="0.0" ce="999999" le="999999"/><detail><TakControl><TakProtocolSupport version="1"/></TakControl></detail></event>\n')
        buf = b''
        try:
            s.settimeout(5)
            s.sendall(self.burst)
            s.settimeout(.02)
            while self.up:
                try:
                    d = s.recv(65536)
                    if not d:
                        break
                    buf += d
                except TimeoutError:
                    pass
                while b'</event>' in buf:
                    e, buf = buf.split(b'</event>', 1)
                    self.event(me, e + b'</event>')
                while not me['q'].empty():
                    s.sendall(me['q'].get())
        finally:
            self.clients.remove(me)
            for c in self.clients:
                c['q'].put(f'<event version="2.0" uid="gone" type="t-x-d-d" start="2026-12-25T00:00:00Z" stale="2026-12-25T00:01:00Z" how="h-g"><point lat="0" lon="0" hae="0" ce="0" le="0"/><detail><link uid="{me["uid"]}" type="a-f-G" relation="p-p"/></detail></event>'.encode())
            s.close()

    def event(self, me, raw):
        self.heard.append(raw)
        x = ET.fromstring(raw.strip())
        if x.get('type') == 't-x-c-t':
            return
        if x.get('type').startswith('a-'):
            me['name'], me['uid'] = x.find('detail/contact').get('callsign'), x.get('uid')
            me['last'] = raw
            for c in self.clients:
                if c is not me and 'last' in c:
                    me['q'].put(c['last'])
        dest = [d.get('callsign') for d in x.findall('detail/marti/dest')]
        for c in self.clients:
            if c is not me and (not dest or c['name'] in dest):
                c['q'].put(raw)

    def stop(self):
        self.up = False
        for s in self.ports:
            s.shutdown(socket.SHUT_RDWR)
            s.close()
        until(lambda: not self.clients)


# ---- an ATAK phone on the same Wi-Fi
class Atak:
    SA, CHAT = ('239.2.3.1', 6969), ('224.10.10.1', 17012)

    def __init__(self, at):
        self.at, self.heard, self.direct = at, [], []

        def make():
            s = []
            for group, port in (self.SA, self.CHAT):
                u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
                u.bind(('', port))
                u.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, struct.pack('4s4s', socket.inet_aton(group), socket.inet_aton(at.ip)))
                s.append(u)
            return s + [socket.create_server(('', 4242))]
        self.sa, self.chat, self.tcp = at.inside(make)
        for s in (self.sa, self.chat):
            threading.Thread(target=self.listen, args=(s,), daemon=True).start()
        threading.Thread(target=self.accept, daemon=True).start()

    def listen(self, s):
        while True:
            d, a = s.recvfrom(65536)
            if a[0] != self.at.ip:
                self.heard.append((a[0], d))

    def accept(self):
        while True:
            c, a = self.tcp.accept()
            d = b''
            while (part := c.recv(65536)):
                d += part
            self.direct.append((a[0], d))

    def tell(self, group, xml, proto):
        d = bytes(takproto.xml2proto(xml)) if proto else xml.encode()
        (self.sa if group == self.SA else self.chat).sendto(d, group)

    def send(self, ip, xml):
        s = self.at.inside(lambda: socket.create_connection((ip, 4242), 5))
        for i in range(0, len(xml), 100):
            s.sendall(xml.encode()[i:i + 100])
        s.close()


def stamp(more=0):
    return time.strftime('%Y-%m-%dT%H:%M:%S.000Z', time.gmtime(time.time() + more))


def cot(uid, kind, detail, lat=38.95, lon=-77.1):
    return f'<?xml version="1.0" encoding="UTF-8" standalone="yes"?><event version="2.0" uid="{uid}" type="{kind}" time="{stamp()}" start="{stamp()}" stale="{stamp(75)}" how="m-g"><point lat="{lat}" lon="{lon}" hae="22.5" ce="4.9" le="9999999.0"/><detail>{detail}</detail></event>'


def geochat(sender, name, to, room, mid, text):
    return cot(f'GeoChat.{sender}.{to}.{mid}', 'b-t-f', f'<__chat parent="RootContactGroup" groupOwner="false" messageId="{mid}" chatroom="{room}" id="{to}" senderCallsign="{name}"><chatgrp uid0="{sender}" uid1="{to}" id="{to}"/></__chat><link uid="{sender}" type="a-f-G-U-C" relation="p-p"/><remarks source="BAO.F.ATAK.{sender}" to="{to}" time="{stamp()}">{text}</remarks>')


def same_wifi(a_at, b_at, c_at):
    a, b, viper = Nomad('Ann', a_at), Nomad('Bo', b_at), Atak(c_at)
    a.do('where 38.90000 -77.03000')
    time.sleep(.6)
    ok(not viper.heard and not a.people, 'switched off, NOMAD sends nothing')
    a.do('wifi on')
    b.do('wifi on')
    ok(until(lambda: b.people.get('Ann', {}).get('lat') == 38.9 and 'Bo' in a.people), 'two NOMADs on one Wi-Fi find each other')
    a.do('all Hello everyone')
    ok(b.got(text='Hello everyone', private=False) and a.got(text='Hello everyone', state=2), 'a message to everyone arrives')
    b.do('to Ann Just <you> & me')
    ok(a.got(text='Just <you> & me', private=True) and b.got(text='Just <you> & me', state=3), 'a private one too, and is confirmed')
    ok(not any(b'Just' in d for _, d in viper.heard), 'and nobody else on the Wi-Fi was sent it')

    mine = until(lambda: [d for ip, d in viper.heard if ip == a_at.ip and b'type="a-f-G-U-C" time=' in d and b'38.9' in d])
    e = xml2message(mine[-1]).cotEvent
    ok(e.type == 'a-f-G-U-C' and abs(e.lat - 38.9) < 1e-6 and abs(e.lon + 77.03) < 1e-6 and e.detail.contact.callsign == 'Ann' and e.detail.contact.endpoint == a_at.ip + ':4242:tcp' and e.detail.group.name == 'Cyan' and
       e.detail.group.role == 'Team Member' and e.detail.status.battery == 80 and e.detail.takv.platform == 'NOMAD' and 170000 < e.staleTime - e.startTime < 190000 and abs(e.sendTime / 1000 - time.time()) < 20, 'takproto reads NOMAD\'s position message as NOMAD meant it')

    me = '<takv os="34" version="5.4" device="PIXEL" platform="ATAK-CIV"/><contact endpoint="{}:4242:tcp" callsign="VIPER"/><uid Droid="VIPER"/><precisionlocation altsrc="GPS" geopointsrc="GPS"/><__group role="Medic" name="Dark Green"/><status battery="55"/><track course="90.5" speed="10.0"/>'.format(c_at.ip)
    want = {'lat': 38.95, 'lon': -77.1, 'pos': True, 'team': 'Dark Green', 'role': 'Medic', 'battery': 55, 'kmh': 36.0, 'server': False, 'host': c_at.ip, 'fresh': True}
    viper.tell(Atak.SA, cot('ANDROID-1', 'a-f-G-U-C', me), True)
    ok(until(lambda: a.people.get('VIPER') == want), 'an ATAK phone that speaks the newer format (written by takproto)')
    viper.tell(Atak.SA, cot('ANDROID-1', 'a-f-G-U-C', me.replace('battery="55"', 'battery="54"')), False)
    ok(until(lambda: a.people.get('VIPER') == {**want, 'battery': 54}), 'the same in the older one')
    viper.tell(Atak.CHAT, geochat('ANDROID-1', 'VIPER', 'All Chat Rooms', 'All Chat Rooms', 'm1', 'Rally at the mill'), True)
    ok(a.got(text='Rally at the mill', **{'from': 'VIPER', 'private': False}) and b.got(text='Rally at the mill'), 'its message to everyone')
    viper.send(a_at.ip, geochat('ANDROID-1', 'VIPER', a.news['uid'], 'Ann', 'm2', 'Ann, are you there?'))
    ok(a.got(text='Ann, are you there?', private=True), 'its private message, in small pieces')
    ok(until(lambda: [1 for _, d in viper.direct if b'"b-t-f-d"' in d and b'uid="m2"' in d]), 'is confirmed to it')
    a.do('to VIPER On my way')
    d = until(lambda: [d for _, d in viper.direct if b'On my way' in d])
    chat = ET.fromstring(d[0]) if d else None
    ok(d and chat.get('type') == 'b-t-f' and chat.find('detail/__chat').get('id') == 'ANDROID-1' and chat.find('detail/__chat/chatgrp').get('uid0') == a.news['uid'] and chat.find('detail/remarks').text == 'On my way', 'and gets an answer straight from NOMAD')
    viper.tell(Atak.SA, cot('ANDROID-1-9-1-1', 'b-a-o-tbl', '<link uid="ANDROID-1" type="a-f-G-U-C" relation="p-p"/><contact callsign="VIPER-Alert"/><emergency type="911 Alert">VIPER</emergency>'), True)
    ok(a.got(text='EMERGENCY: 911 Alert', alarm=True), 'its emergency is an alarm')
    a.do('where')
    ok(until(lambda: not b.people['Ann']['pos']), 'no position any more: Ann leaves the map')

    a.do('address')                                     # out of range, then another network
    ok(until(lambda: a.news['wifi'] is False), 'Wi-Fi gone')
    a.do('all Anybody?')
    ok(until(lambda: a.refused), 'a message is refused, not lost silently')
    a.do('address ' + a_at.ip)
    ok(until(lambda: a.news['wifi'] is True), 'and back by itself')
    b.do('wifi off')
    until(lambda: b.news['wifi'] is False)
    n = len([1 for ip, _ in viper.heard if ip == b_at.ip])
    b.do('where 1 1')
    time.sleep(.5)
    ok(n == len([1 for ip, _ in viper.heard if ip == b_at.ip]), 'switched off again: silent')
    return a, b


def tak_server(a, b):
    ours, other, public = Authority('Unit-CA'), Authority('Stranger-CA'), Authority('Public-CA')
    cert = ours.server('tak')
    server = TakServer(ours, cert, cert)
    a.signin('10.9.0.1')
    der = ssl.PEM_cert_to_DER_cert(open(cert[0]).read()[open(cert[0]).read().index('-----BEGIN'):])
    ok(a.sign(ASK) and a.news['print'] == hashlib.sha256(der).hexdigest().upper(), 'a private server: NOMAD shows its fingerprint and asks')
    ok(not server.asked, 'and has sent nothing, no user name and no password')
    a.do('no')
    ok(a.sign(NONE) and not server.asked, 'the answer no: still nothing')
    a.signin('10.9.0.1')
    a.sign(ASK)
    server.stop()
    time.sleep(.1)
    trick = other.server('trick')
    server = TakServer(other, trick, trick)
    a.do('yes')
    ok(a.sign(FAILED) and not server.asked, 'another server in its place after the answer yes: refused, and it got no password')
    server.stop()
    server = TakServer(ours, cert, cert)
    a.signin('10.9.0.1', 'wrong')
    a.sign(ASK)
    a.do('yes')
    ok(a.sign(FAILED) and 'user name and password' in a.news['problem'], 'a wrong password')
    for n in (a, b):
        n.signin('10.9.0.1')
        n.sign(ASK)
        n.do('yes')
    ok(a.server(ONLINE, 20) and b.server(ONLINE, 20), 'the right one: signed in, and connected with a certificate')
    ok(all('CN=ann' in s and 'O=Test\\, Unit' in s and 'OU=TAK' in s for s in server.names) and len(server.names) == 2, 'the certificate has the name the server wants')
    ok(not any('PRIVATE' in str(q) for q in server.asked), 'the private key stays in NOMAD')

    a.do('where 38.5 -77.5')
    ok(until(lambda: b.people.get('Ann', {}).get('server') and b.people['Ann']['lat'] == 38.5) and until(lambda: a.people.get('Bo', {}).get('server')), 'they see each other through the server')
    a.do('to Bo Through the server')
    ok(b.got(text='Through the server', private=True) and a.got(text='Through the server', state=3), 'a private message there and its receipt back')

    server.stop()
    ok(a.server(TROUBLE), 'the server stops: NOMAD notices')
    fake = TakServer(other, trick, trick)
    time.sleep(7)
    ok(a.news['server'] != ONLINE and not fake.heard, 'a stranger with another authority takes its place: NOMAD tells it nothing')
    fake.stop()
    server = TakServer(ours, cert, cert)
    crowd = ''.join(cot(f'U{i}', 'a-f-G-U-C', f'<contact endpoint="*:-1:stcp" callsign="P{i}"/><__group role="HQ" name="Red"/>') for i in range(3000))
    server.burst = (crowd + geochat('U7', 'P7', 'All Chat Rooms', 'All Chat Rooms', 'last', 'After the crowd')).encode()
    ok(a.server(ONLINE, 25), 'the real one is back: connected again by itself')
    ok(a.got(text='After the crowd', sec=15), '3,000 people at once (%d KB): the message after them still arrives' % (len(server.burst) // 1024))
    ok(until(lambda: 100 < len(a.people) <= 200), 'and the list of people stays within its limit')
    until(lambda: b.server(ONLINE, 25))
    b.p.kill()
    a.do('later 5')
    server.stop()
    ok(a.server(TROUBLE) and 'broke off' in a.news['problem'], 'the server stops again: NOMAD says so')
    a.do('wifi off')                                    # any change in the settings makes it try at once
    ok( until(lambda: 'has run out' in a.news['problem'], 12), 'five days later the certificate for two days is over: NOMAD says what to do')
    server = TakServer(ours, cert, cert)
    a.do('later 0')
    a.do('wifi on')
    ok(a.server(ONLINE, 25) and not a.news['problem'], 'and does not say so without need')
    a.do('signout')
    ok(a.server(OFF) and until(lambda: not server.clients), 'signed out: the connection is closed')
    server.stop()

    site = public.server('site', 'DNS:localhost')
    wrong = public.server('wrong', 'DNS:elsewhere.example')
    server = TakServer(ours, site, cert, '127.0.0.1')
    c = Nomad('Cy', roots=public.pem)
    c.signin('localhost')
    ok(c.server(ONLINE, 20) and c.news['sign'] == DONE, 'a server with a public certificate: no question')
    server.stop()
    server = TakServer(ours, wrong, cert, '127.0.0.1')
    d = Nomad('Dee', roots=public.pem)
    d.signin('localhost')
    ok(d.sign(ASK) and not server.asked, 'a public certificate for another name: NOMAD asks')
    server.stop()
    d.signin('10.9.0.1')
    ok(d.sign(FAILED) and 'No TAK Server answered' in d.news['problem'], 'no server at that address')


def open_tak_server():
    pod = lambda *a: run('podman', *a).decode()
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'opentakserver')
    pod('build', '-q', '-t', 'nomad-ots-test', here)
    pod('pod', 'rm', '-f', '-i', 'nomad-ots')
    pod('pod', 'create', '--name', 'nomad-ots', '-p', '127.0.0.1:8446:8446', '-p', '127.0.0.1:8089:8089')
    try:
        pod('run', '-d', '--pod', 'nomad-ots', '--name', 'nomad-ots-db', '-e', 'POSTGRES_USER=ots', '-e', 'POSTGRES_PASSWORD=ots', '-e', 'POSTGRES_DB=ots', 'docker.io/postgis/postgis:17-3.5')
        pod('run', '-d', '--pod', 'nomad-ots', 'docker.io/library/rabbitmq:4-alpine', 'sh', '-c',
            'echo "deprecated_features.permit.transient_nonexcl_queues = true" > /etc/rabbitmq/conf.d/20-ots.conf; exec docker-entrypoint.sh rabbitmq-server')      # OpenTAKServer 1.8 needs that
        pod('run', '-d', '--pod', 'nomad-ots', '--name', 'nomad-ots-server', 'nomad-ots-test')

        def fingerprint():
            try:
                return hashlib.sha256(ssl.PEM_cert_to_DER_cert(ssl.get_server_certificate(('127.0.0.1', 8446)))).hexdigest().upper()
            except (OSError, ValueError):
                return None
        want = until(fingerprint, 180)
        # Its owner puts people in a group. Without one, this server does not say when somebody leaves.
        pod('exec', 'nomad-ots-db', 'psql', '-U', 'ots', '-c', "INSERT INTO groups_users SELECT u.id, g.id, d, true FROM \"user\" u, groups g, (VALUES ('IN'), ('OUT')) v(d) WHERE g.name = '__ANON__'")
        a, b = Nomad('Ann', ip='127.0.0.1'), Nomad('Bo', ip='127.0.0.1')
        a.do('where 38.90000 -77.03000')
        a.do('signin 127.0.0.1 administrator wrong')
        ok(a.sign(ASK) and a.news['print'] == want, 'OpenTAKServer: its fingerprint')
        a.do('yes')
        ok(a.sign(FAILED) and 'user name and password' in a.news['problem'], 'OpenTAKServer: a wrong password')
        for n in (a, b):
            n.do('signin 127.0.0.1 administrator password')
            time.sleep(.1)
            n.sign(ASK)
            n.do('yes')
        ok(a.server(ONLINE, 30) and b.server(ONLINE, 30), 'OpenTAKServer: signed in, and connected with its certificate')
        ok(until(lambda: b.people.get('Ann', {}).get('lat') == 38.9 and 'Bo' in a.people, 90), 'OpenTAKServer: they see each other')
        a.do('all Hello server')
        ok(b.got(text='Hello server', private=False), 'OpenTAKServer: a message to everyone')
        b.do('to Ann Only you')
        ok(a.got(text='Only you', private=True) and b.got(text='Only you', state=3), 'OpenTAKServer: a private one, and its receipt')
        b.p.kill()
        ok(until(lambda: not a.people.get('Bo', {'fresh': True})['fresh'], 20), 'OpenTAKServer: it says when somebody leaves')
    finally:
        print(pod('logs', '--tail', '15', 'nomad-ots-server') if bad else '', end='')
        pod('pod', 'rm', '-f', 'nomad-ots')


keep = []
try:
    if sys.argv[2] == 'ots':
        open_tak_server()
    else:
        network()
        keep = [Computer(n) for n in (2, 3, 4)]
        tak_server(*same_wifi(*keep))
    said = ''.join(everything)
    ok(PASS not in said and 'PRIVATE' not in said and 'BEGIN' not in said, 'nothing NOMAD printed has the password, a key or a certificate')
finally:
    for c in keep:
        c.keeper.kill()
    shutil.rmtree(box)
print('ALL PASSED' if not bad else f'{len(bad)} FAILED: {bad}')
sys.stdout.flush()
os._exit(bool(bad))
