"""ATLAS's page on NOMAD, from end to end on a PC: NOMAD's real app and connection (view_host), real TLS, a real nginx with ATLAS's real
   configuration, the real ATLAS app, the real view service and a real browser.
   ATLAS_REPO=... VIEW_BROWSER=.../chrome-headless-shell python3 test_view.py ./view_host shots-folder map.pmtiles
   Needs podman and the image nomad-nginx-test (see sim/run_all.sh)."""
import json, os, socket, ssl, subprocess, sys, threading, time
from atlas_box import HTTPS_PORT, AtlasBox

HOST, SHOTS, TILES = (os.path.abspath(a) for a in sys.argv[1:4])
bad = []


def ok(good, what):
    print(('ok    ' if good else 'FAIL  ') + what, flush=True)
    if not good:
        bad.append(what)


class Nomad:
    def __init__(self, pin, token, port=HTTPS_PORT):
        self.p = subprocess.Popen([HOST, '127.0.0.1', str(port), pin, token], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def do(self, line):
        self.p.stdin.write(line + '\n')
        self.p.stdin.flush()
        self.s = json.loads(self.p.stdout.readline())
        return self.s

    def until(self, f, seconds):
        began = time.monotonic()
        while time.monotonic() - began < seconds:
            if f(self.do('state')):
                return time.monotonic() - began
            time.sleep(.02)
        return None

    def tap(self, x, y, hold=.06):
        self.do(f'down {x} {y}')
        time.sleep(hold)
        self.do('up')

    def quit(self):
        self.do('quit')
        self.p.wait(10)


def processes(word):
    n = 0
    for d in filter(str.isdigit, os.listdir('/proc')):
        try:
            n += word in open(f'/proc/{d}/cmdline').read()
        except OSError:
            pass
    return n


def browsers():
    n = 0
    for d in filter(str.isdigit, os.listdir('/proc')):
        try:
            n += os.path.basename(os.readlink(f'/proc/{d}/exe')) == 'chrome-headless-shell'
        except OSError:
            pass
    return n


def shows(s):
    return s['screen'] == s['view'] and s['rows'] > 0


box = AtlasBox(os.environ['VIEW_BROWSER'], linger=3, tiles=TILES)
try:
    owner, token, client = box.pair()
    ok(box.call('GET', '/nomad-view')[0] == 401, 'without a token: refused')
    ok(box.call('GET', '/nomad-view', token=owner)[0] == 403, "a phone's token: refused")
    ok(box.call('GET', '/api/nomad/view/open', token=token)[0] == 404, 'the inner sign-in address is closed from outside')
    ok(browsers() == 0, 'no browser runs before a NOMAD comes')

    n = Nomad(box.pin, token)
    n.do('target 1')
    calc = n.do('state')['calc']
    n.do(f'screen {calc}')
    n.do('online 1')
    time.sleep(4)
    ok(n.do('state')['screen'] == calc, 'a calculation is not interrupted')
    n.do('screen %d' % n.s['home'])
    t = n.until(shows, 20)
    ok(t is not None, 'ATLAS comes up by itself afterwards' + (f' ({t:.1f} s, with starting the browser)' if t else ''))
    n.until(lambda s: s['last'] > 700, 10)
    n.do(f'shot {SHOTS}/atlas_first.ppm')
    n.tap(240, 480)
    ok(n.do('state')['screen'] == n.s['view'], 'the note about messages is there first')
    n.do('told 1')

    lags = []
    for x in (170, 300, 430, 36):                       # the page's own buttons at the bottom
        n.tap(x, 775)
        n.until(lambda s: s['lag'], 3)
        lags.append(n.s['lag'])
        n.until(lambda s: s['last'] > 500, 6)
        n.do(f'shot {SHOTS}/atlas_{x}.ppm')
    print('      from touch to picture:', lags, 'ms')
    ok(all(0 < l < 250 for l in lags), 'under 250 ms from touch to picture, on this PC')

    n.tap(430, 775)                                     # Setup. Its first page has a box for a network name
    time.sleep(2)
    n.do('down 240 600')
    for i in range(30):
        n.do('move 240 %d' % (600 - i * 13))
        time.sleep(.02)
    n.do('up')
    time.sleep(1)
    ok(n.do('state')['rows'] == 768, 'no keyboard without a text box')
    n.tap(200, 588)
    ok(n.until(lambda s: s['rows'] == 528, 4) is not None, 'a text box is selected: the keyboard slides up, and the page makes room')
    n.until(lambda s: s['last'] > 500, 4)
    for x in (216, 24, 264, 264):                       # c, a, and two more: see the picture
        n.tap(x, 740 if x == 216 else 650)
    n.tap(440, 710)                                     # backspace
    time.sleep(1)
    n.do(f'shot {SHOTS}/atlas_typing.ppm')
    n.tap(420, 770)                                     # Enter
    n.tap(240, 100)                                     # beside the box
    ok(n.until(lambda s: s['rows'] == 768, 4) is not None, 'and slides away again')

    n.tap(376, 163)                                     # Settings: a long page
    time.sleep(2)
    before, began = n.do('state')['pictures'], time.monotonic()
    for up in (True, False, True, False):
        n.do('down 240 %d' % (600 if up else 200))
        for i in range(30):
            n.do('move 240 %d' % (600 - i * 13 if up else 200 + i * 13))
            time.sleep(.033)
        n.do('up')
    fps = (n.do('state')['pictures'] - before) / (time.monotonic() - began)
    ok(fps >= 8, f'scrolling: {fps:.0f} pictures a second, on this PC')
    n.do(f'shot {SHOTS}/atlas_settings.ppm')
    n.until(lambda s: s['last'] > 1000, 6)
    before = n.do('state')['pictures']
    time.sleep(4)
    still = n.do('state')['pictures'] - before
    ok(still <= 8, f'a still page sends next to nothing ({still} pictures in 4 s)')

    ports = subprocess.run(['ss', '-ltnp'], capture_output=True, text=True).stdout
    ok('headless' not in ports and 'node' not in ports, 'the browser has no control port on the network')
    ok(processes(token) <= 1, "NOMAD's token is in no command line")                    # 1: view_host's own
    memory = 0
    for d in filter(str.isdigit, os.listdir('/proc')):
        try:
            if any(w in open(f'/proc/{d}/cmdline').read() for w in ('chrome-headless-shell', 'nomad_view.py', 'playwright/driver')):
                memory += sum(int(l.split()[1]) for l in open(f'/proc/{d}/smaps_rollup') if l.startswith('Pss:'))
        except OSError:
            pass
    ok(memory < 700 * 1024, f'{memory // 1024} MB of memory, on this PC')

    # ATLAS goes silent, without a word.
    subprocess.run(['podman', 'pause', box.container], check=True, capture_output=True)
    t = n.until(lambda s: s['screen'] == s['home'], 6)
    ok(t is not None and t < 2.3, f'ATLAS disappears: back on NOMAD\'s own screen after {t:.1f} s' if t else 'ATLAS disappears')
    n.do(f'shot {SHOTS}/atlas_gone.ppm')
    subprocess.run(['podman', 'unpause', box.container], check=True, capture_output=True)
    t = n.until(shows, 25)
    ok(t is not None, 'and it comes back by itself')

    n.do('action')
    ok(n.do('state')['screen'] == n.s['map'], 'the side button goes back to NOMAD')
    time.sleep(1)
    count = n.do('state')['pictures']
    time.sleep(1)
    ok(n.do('state')['pictures'] == count, 'no pictures while another screen is open')
    t = box.wait_for(lambda: browsers() == 0, 10, 'the browser still runs')
    ok(t, 'the browser stops after NOMAD has left')

    n.do('screen %d' % n.s['view'])
    ok(n.until(shows, 20) is not None, 'opened again by hand')
    box.call('DELETE', '/api/pair/clients/' + client, token=owner)
    t = n.until(lambda s: s['screen'] == s['home'], 5)
    ok(t is not None and t < 1.5, f'removed by the owner: ended after {t:.1f} s' if t else 'removed by the owner')
    box.wait_for(lambda: browsers() == 0, 10, 'the browser still runs')
    n.quit()

    # An impostor with another key gets nothing.
    from engine_sandbox import Sandbox
    heard = []
    listener = socket.create_server(('127.0.0.1', 0))
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-subj', '/CN=atlas', '-keyout', box.dir + '/bad.key', '-out', box.dir + '/bad.pem'], check=True, capture_output=True)
    ctx.load_cert_chain(box.dir + '/bad.pem', box.dir + '/bad.key')

    def impostor():
        while True:
            try:
                c = listener.accept()[0]
            except OSError:
                return
            try:
                heard.append(ctx.wrap_socket(c, server_side=True).recv(4096))
            except OSError:                             # it hung up
                heard.append(b'')
    threading.Thread(target=impostor, daemon=True).start()
    n = Nomad(box.pin, 'secret-token', listener.getsockname()[1])
    n.do('target 1')
    n.do('screen %d' % n.do('state')['view'])
    n.until(lambda s: heard, 5)
    ok(heard and not any(heard), 'an impostor with another key never gets the token')
    n.quit()

    log = box.text()
    ok(token not in log and owner not in log and 'atlas_client' not in log, 'no tokens in the logs')
    noise = [l for l in log.splitlines() if 'Traceback' in l or 'never retrieved' in l]
    ok(not noise, 'no errors in the logs')
except AssertionError as e:
    ok(False, str(e))
finally:
    if bad:
        print(box.text()[-3000:])
    box.close()
sys.exit(bool(bad))
