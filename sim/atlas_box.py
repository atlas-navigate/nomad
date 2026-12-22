"""The real, patched Atlas app behind a real nginx, with its view service, on this PC. For test_view.py.
The app runs in a sandbox without D-Bus and without this PC's devices, so it can't touch its Wi-Fi, Bluetooth or USB radios."""
import http.client, json, os, shutil, signal, ssl, subprocess, sys, tempfile, time

REPO = os.environ['ATLAS_REPO']
sys.path[:0] = [REPO, REPO + '/tests']
APP_PORT, HTTPS_PORT = 5055, 8443
IMAGE = 'nomad-nginx-test'


class AtlasBox:
    def __init__(self, browser, linger=3, tiles=None):
        self.dir = tempfile.mkdtemp(prefix='atlas-box-')
        self.log = open(self.dir + '/log.txt', 'w')
        self.procs = []
        from engine_sandbox import Sandbox
        self.sandbox = Sandbox()
        from atlas_engine import identity, paths
        identity.ensure()
        self.identity = paths.IDENTITY
        self.device = json.load(open(self.identity + '/device.json'))
        self.setup_code = open(self.identity + '/setup_code').read().strip()
        self.pin = self.device['tls_spki_sha256']
        self.state = self.dir + '/state'
        self.socket_dir = self.dir + '/view'
        for d in ('/state/data', '/state/static/tiles', '/state/static/fonts', '/state/logs', '/view', '/nginx/snippets', '/empty'):
            os.makedirs(self.dir + d)
        open(self.state + '/data/minimal_mode', 'w').close()
        if tiles:
            shutil.copy(tiles, self.state + '/static/tiles/map.pmtiles')
        self.env = {'PATH': '/usr/bin', 'HOME': self.dir, 'PYTHONUNBUFFERED': '1', 'PYTHONDONTWRITEBYTECODE': '1'}
        self.start_app()
        self.start_nginx()
        self.view_env = dict(self.env, ATLAS_VIEW_SOCKET=self.socket_dir + '/socket', ATLAS_VIEW_HTTPS_PORT=str(HTTPS_PORT), ATLAS_VIEW_BROWSER=browser,
                             ATLAS_IDENTITY_FILE=self.identity + '/device.json', ATLAS_VIEW_LINGER=str(linger))
        self.start_view()
        self.wait_for(lambda: self.call('GET', '/api/health')[0] == 200, 60, 'Atlas did not start')

    def start_app(self):
        env = dict(self.env, ATLAS_STATE_DIR=self.state, ATLAS_IDENTITY_DIR=self.identity, ATLAS_PROXY_SECRET_FILE=self.identity + '/proxy_secret', ATLAS_PAIRING='on', ATLAS_WEB_PORT=str(APP_PORT))
        box = ['bwrap', '--ro-bind', '/', '/', '--dev', '/dev', '--proc', '/proc', '--tmpfs', '/run', '--bind', self.dir, self.dir, '--ro-bind', self.sandbox.root if hasattr(self.sandbox, 'root') else self.identity, self.sandbox.root if hasattr(self.sandbox, 'root') else self.identity, '--die-with-parent']
        self.app = self.spawn(box + [sys.executable, '-s', REPO + '/app.py'], env)

    def start_nginx(self):
        def render(name):
            s = open(REPO + '/system/nginx/' + name).read()
            for a, b in {'@ATLAS_PROXY_SECRET_CONF@': '/etc/atlas/secret.conf', '@ATLAS_TLS_CERT@': '/etc/atlas/tls/cert.pem', '@ATLAS_TLS_KEY@': '/etc/atlas/tls/key.pem', '@ATLAS_STATE_DIR@': '/state',
                         '/opt/atlas/current/': '/repo/', '127.0.0.1:5000': f'127.0.0.1:{APP_PORT}', '443 ssl': f'{HTTPS_PORT} ssl', 'listen 80 ': 'listen 8080 ', '[::]:80 ': '[::]:8080 '}.items():
                s = s.replace(a, b)
            return s
        n = self.dir + '/nginx/'
        open(n + 'site.conf', 'w').write(render('atlas.conf'))
        for f in ('atlas-proxy.conf', 'atlas-headers.conf'):
            open(n + 'snippets/' + f, 'w').write(render(f))
        shutil.copy(self.identity + '/nginx-proxy-secret.conf', n + 'secret.conf')
        shutil.copytree(self.identity + '/tls', n + 'tls')
        self.container = 'atlas-box-%d' % os.getpid()
        volumes = [n + 'site.conf:/etc/nginx/sites-enabled/default', n + 'snippets:/etc/nginx/snippets', n + 'secret.conf:/etc/atlas/secret.conf', n + 'tls:/etc/atlas/tls', self.state + ':/state', REPO + ':/repo']
        cmd = ['podman', 'run', '--rm', '--name', self.container, '--network', 'host', '--security-opt', 'label=disable']
        for v in volumes:
            cmd += ['-v', v + ':ro']
        cmd += ['-v', self.socket_dir + ':/run/atlas-nomad-view', IMAGE, 'sh', '-c', "sed -i 's/^user .*/user root;/' /etc/nginx/nginx.conf && exec nginx -g 'daemon off;'"]
        self.spawn(cmd, dict(os.environ))

    def start_view(self):
        self.view = self.spawn([sys.executable, '-s', REPO + '/nomad_view.py'], self.view_env)

    def spawn(self, cmd, env):
        p = subprocess.Popen(cmd, env=env, stdout=self.log, stderr=subprocess.STDOUT, cwd=self.dir)
        self.procs.append(p)
        return p

    @staticmethod
    def wait_for(f, seconds, what):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            try:
                r = f()
                if r:
                    return r
            except OSError:
                pass
            time.sleep(.05)
        raise AssertionError(what)

    def call(self, method, path, body=None, token=None):
        ctx = ssl._create_unverified_context()
        c = http.client.HTTPSConnection('127.0.0.1', HTTPS_PORT, context=ctx, timeout=30)
        h = {'Host': '127.0.0.1'}
        if token:
            h['Authorization'] = 'Bearer ' + token
        if body is not None:
            h['Content-Type'] = 'application/json'
        c.request(method, path, json.dumps(body) if body is not None else None, h)
        r = c.getresponse()
        data = r.read()
        c.close()
        try:
            return r.status, json.loads(data)
        except ValueError:
            return r.status, data

    def pair(self):
        """A phone as the primary user, then a NOMAD it allows. Returns (owner token, nomad token, nomad client id)."""
        owner = self.call('POST', '/api/pair/claim', {'setup_code': self.setup_code, 'name': 'Phone', 'kind': 'android'})[1]['token']
        return (owner,) + self.pair_nomad(owner)

    def pair_nomad(self, owner):
        r = self.call('POST', '/api/pair/request', {'kind': 'nomad', 'name': 'NOMAD', 'nonce': 'n'})[1]
        assert self.call('POST', '/api/pair/request/%s/approve' % r['request_id'], {}, owner)[0] == 200
        a = self.call('GET', '/api/pair/request/%s?kind=nomad&secret=%s' % (r['request_id'], r['secret']))[1]
        return a['token'], a['client_id']

    def text(self):
        self.log.flush()
        return open(self.dir + '/log.txt').read()

    def close(self):
        subprocess.run(['podman', 'stop', '-t', '1', self.container], capture_output=True)
        for p in reversed(self.procs):
            if p.poll() is None:
                p.send_signal(signal.SIGTERM)
        for p in self.procs:
            try:
                p.wait(8)
            except subprocess.TimeoutExpired:
                p.kill()
        self.sandbox.cleanup()
        shutil.rmtree(self.dir, ignore_errors=True)
