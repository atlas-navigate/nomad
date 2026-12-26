"""An update from end to end on a PC: the real release script with a throwaway key, a web server that redirects as GitHub does, and NOMAD's real
   updater (update_host) with real TLS.   python3 test_update.py ./update_host"""
import http.server, json, os, pty, random, re, shutil, ssl, subprocess, sys, tempfile, threading, time

HOST = os.path.abspath(sys.argv[1])
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PASS = 'a throwaway passphrase'
HUB, STORE = 'github.com', 'release-assets.githubusercontent.com'
box = tempfile.mkdtemp(prefix='nomad-update-')
bad = []


def ok(good, what):
    print(('ok    ' if good else 'FAIL  ') + what, flush=True)
    if not good:
        bad.append(what)


def run(*cmd, **env):
    subprocess.run(cmd, check=True, env={**os.environ, **env}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def typed(cmd, env, passphrase=PASS):
    """Runs a program that asks for a passphrase on the terminal, and types it."""
    pid, fd = pty.fork()
    if not pid:
        os.execvpe(cmd[0], cmd, {**os.environ, **env})
    said, seen = '', 0
    while True:
        try:
            d = os.read(fd, 4096)
        except OSError:
            break
        if not d:
            break
        said += d.decode(errors='replace')
        asked = len(re.findall(r'Enter[^\n]*pass phrase[^\n]*:', said))
        while seen < asked:
            time.sleep(0.2)                             # OpenSSL stops the echo just after it has asked
            os.write(fd, (passphrase + '\n').encode())
            seen += 1
    return os.waitstatus_to_exitcode(os.waitpid(pid, 0)[1]), said


def certificate():
    c = lambda n: os.path.join(box, n)
    run('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', c('ca.key'), '-out', c('ca.pem'), '-subj', '/CN=Test authority', '-days', '2')
    run('openssl', 'req', '-newkey', 'rsa:2048', '-nodes', '-keyout', c('web.key'), '-out', c('web.csr'), '-subj', '/CN=' + HUB)
    with open(c('ext'), 'w') as f:
        f.write(f'subjectAltName=DNS:{HUB},DNS:{STORE}\n')
    run('openssl', 'x509', '-req', '-in', c('web.csr'), '-CA', c('ca.pem'), '-CAkey', c('ca.key'), '-CAcreateserial', '-extfile', c('ext'), '-out', c('web.pem'), '-days', '2')


class GitHub(http.server.BaseHTTPRequestHandler):
    release, version, protocol_version = '', '', 'HTTP/1.1'

    def do_GET(self):
        host, path = self.headers['Host'].split(':')[0], self.path.split('?')[0]
        name = path.rsplit('/', 1)[1]
        base = '/atlas-navigate/nomad/releases'
        to = body = None
        if host == HUB and path == f'{base}/latest/download/{name}':
            to = f'https://{HUB}{base}/download/v{self.version}/{name}'
        elif host == HUB and path == f'{base}/download/v{self.version}/{name}':
            to = f'https://{STORE}/github-production-release-asset/1/{name}?jwt={"x" * 900}'
        elif host == STORE and os.path.isfile(os.path.join(self.release, name)):
            with open(os.path.join(self.release, name), 'rb') as f:
                body = f.read()
        self.send_response(302 if to else 200 if body is not None else 404)
        if to:
            self.send_header('Location', to)
        self.send_header('Content-Length', str(len(body or b'')))
        self.end_headers()
        self.wfile.write(body or b'')

    def log_message(self, *a):
        pass


def program(version, build, seed):
    d = bytearray(random.Random(seed).randbytes(600_000))
    d[0], d[12:14] = 0xE9, b'\x12\x00'
    d[5000:5000] = f'NOMAD {version} for {build}\0'.encode()
    return bytes(d)


try:
    with open(ROOT + '/firmware/core/update.h') as f:
        version = re.search(r'#define NOMAD_VERSION "(.*)"', f.read())[1]
    major, minor, patch = map(int, version.split('.'))
    older = f'{major}.{minor}.{patch - 1}' if patch else f'{major}.{minor - 1}.9' if minor else f'{major - 1}.9.9'
    env = {'NOMAD_KEY': box + '/keys/release.pem', 'NOMAD_KEY_HEADER': box + '/release_key.h', 'NOMAD_PROGRAMS': box + '/build', 'NOMAD_OUT': box + '/release'}
    programs = {}
    for i, b in enumerate(('nomad', 'nomad_old_chip')):
        os.makedirs(f'{box}/build/{b}')
        programs[b] = program(version, b, i)
        for name in ('firmware.bin', 'firmware.factory.bin'):
            with open(f'{box}/build/{b}/{name}', 'wb') as f:
                f.write(programs[b])
    with open(box + '/notes.txt', 'w') as f:
        f.write('Updates over Wi-Fi.\nA "quote" and a \\ backslash.\n')

    os.chdir(ROOT)
    code, said = typed(['tools/release.sh', 'key'], env)
    with open(env['NOMAD_KEY']) as f:
        pem = f.read()
    ok(code == 0 and 'ENCRYPTED' in pem and os.stat(env['NOMAD_KEY']).st_mode & 0o77 == 0, 'the release key is made, locked with a passphrase, and only its owner can read it')
    with open(env['NOMAD_KEY'], 'rb') as f:
        before = f.read()
    code, said = typed(['tools/release.sh', 'key'], env)
    with open(env['NOMAD_KEY'], 'rb') as f:
        ok(code != 0 and f.read() == before, 'a second key never replaces the first')
    with open(box + '/print.cpp', 'w') as f:
        f.write('#include "release_key.h"\n#include <cstdio>\nint main() { fputs(nomad::RELEASE_KEY, stdout); }\n')
    run('g++', '-std=c++17', '-o', box + '/print', box + '/print.cpp')
    with open(box + '/public.pem', 'w') as f:
        subprocess.run([box + '/print'], stdout=f, check=True)

    code, said = typed(['tools/release.sh', 'try', box + '/notes.txt'], env)
    ok(code == 0 and PASS not in said, 'the release script signs a release' + ('' if code == 0 else ':\n' + said))
    files = sorted(os.listdir(box + '/release'))
    ok(files == ['nomad-update.json', 'nomad-update.json.sig', 'nomad_waveshare_p4_43.bin', 'nomad_waveshare_p4_43_old_chip.bin', 'update-nomad.bin', 'update-nomad_old_chip.bin'], 'with everything a NOMAD needs, over Wi-Fi and over USB')
    code, said = typed(['tools/release.sh', 'try', box + '/notes.txt'], {**env, 'NOMAD_OUT': box + '/wrong'}, 'not the passphrase')
    ok(code != 0, 'without the passphrase there is no release')
    swapped = {**env, 'NOMAD_PROGRAMS': box + '/swapped', 'NOMAD_OUT': box + '/wrong'}
    os.makedirs(box + '/swapped')
    shutil.copytree(box + '/build/nomad', box + '/swapped/nomad_old_chip')
    shutil.copytree(box + '/build/nomad_old_chip', box + '/swapped/nomad')
    ok(typed(['tools/release.sh', 'try', box + '/notes.txt'], swapped)[0] != 0, 'programs for the wrong chip are not signed')
    code, said = typed(['tools/release.sh', 'publish', box + '/notes.txt'], {**swapped, 'NOMAD_REPO': 'nobody.invalid/nothing'})
    ok(code != 0 and 'signing' not in said, 'publish stops at the first step that fails, before it signs')

    certificate()
    GitHub.release, GitHub.version = box + '/release', version
    web = http.server.ThreadingHTTPServer(('127.0.0.1', 0), GitHub)
    web.handle_error = lambda *a: None                  # a NOMAD that hangs up is expected below
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(box + '/web.pem', box + '/web.key')
    web.socket = tls.wrap_socket(web.socket, server_side=True)
    threading.Thread(target=web.serve_forever, daemon=True).start()

    def nomad(has, build='nomad', ca=box + '/ca.pem', key=box + '/public.pem'):
        out = box + '/flash'
        if os.path.exists(out):
            os.remove(out)
        r = json.loads(subprocess.run([HOST, str(web.server_port), ca, key, has, build, out], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, check=True, text=True, timeout=60).stdout)
        r['flash'] = open(out, 'rb').read() if os.path.exists(out) else None
        return r

    for b, p in programs.items():
        r = nomad(older, b)
        ok(r['offered'] == version and r['installed'] and r['flash'] == p, f'{b}: version {older} finds {version} and installs exactly that program')
    ok(r['notes'] == 'Updates over Wi-Fi.\nA "quote" and a \\ backslash.', 'and shows what is new')
    r = nomad(version)
    ok(not r['offered'] and not r['problem'] and r['flash'] is None, 'the newest version has nothing to install')
    run('openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', box + '/x.key', '-out', box + '/x.pem', '-subj', '/CN=Somebody else', '-days', '2')
    r = nomad(older, ca=box + '/x.pem')
    ok(not r['offered'] and 'reached' in r['problem'], 'a web server with a false certificate is refused')
    run('openssl', 'genpkey', '-algorithm', 'EC', '-pkeyopt', 'ec_paramgen_curve:P-256', '-out', box + '/other.key')
    run('openssl', 'pkey', '-in', box + '/other.key', '-pubout', '-out', box + '/other.pem')
    r = nomad(older, key=box + '/other.pem')
    ok(not r['offered'] and 'signed' in r['problem'], 'a release signed by somebody else is refused')
    with open(box + '/release/update-nomad.bin', 'r+b') as f:
        f.seek(300_000)
        f.write(b'NOT THE SAME')
    r = nomad(older)
    ok(r['offered'] == version and not r['installed'] and 'damaged' in r['problem'] and r['flash'] is None, 'a program changed on the server is thrown away')
finally:
    shutil.rmtree(box)
sys.exit(1 if bad else 0)
