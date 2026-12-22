#!/usr/bin/env python3
"""Lets pmtiles continue a broken download.

  range_cache.py https://build.protomaps.com <cache folder> <port>

pmtiles asks this program, on this PC only, for parts of the big map file. Every part is kept in the cache folder as it
arrives. A lost connection is picked up where it stopped, and a part that is already there is never downloaded again.
"""
import http.client, http.server, os, re, sys, threading, time, urllib.parse

SOURCE, CACHE, PORT = urllib.parse.urlsplit(sys.argv[1]), sys.argv[2], int(sys.argv[3])
BLOCK = 1 << 16
locks, guard = {}, threading.Lock()


def lock_for(name):
    with guard:
        return locks.setdefault(name, threading.Lock())


def same_file(folder, etag):
    """Parts of two different map files must never be mixed."""
    path = os.path.join(folder, 'etag')
    with lock_for(path):
        if not os.path.exists(path):
            with open(path, 'w') as f:
                f.write(etag)
        with open(path) as f:
            return f.read() == etag


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def do_GET(self):
        want = re.fullmatch(r'bytes=(\d+)-(\d+)', self.headers.get('Range', ''))
        if not want or not re.fullmatch(r'/[0-9]{8}\.pmtiles', self.path):
            self.send_error(400, 'only parts of a daily map file')
            return
        a, b = int(want[1]), int(want[2])
        folder = os.path.join(CACHE, self.path[1:])
        os.makedirs(folder, exist_ok=True)
        path = os.path.join(folder, f'{a}-{b}')
        with lock_for(path):
            self.part(path, folder, a, b)

    def part(self, path, folder, a, b):
        size, sent, tries = b - a + 1, 0, 0
        open(path, 'ab').close()
        with open(path, 'r+b') as f:
            have = os.path.getsize(path)
            if have and os.path.exists(os.path.join(folder, 'etag')):
                with open(os.path.join(folder, 'etag')) as e:
                    self.start(a, size, e.read())
                while sent < have:
                    d = f.read(min(BLOCK, have - sent))
                    self.wfile.write(d)
                    sent += len(d)
            while have < size:
                link = None
                try:
                    link = http.client.HTTPSConnection(SOURCE.netloc, timeout=60)
                    link.request('GET', self.path, headers={'Range': f'bytes={a + have}-{b}'})
                    r = link.getresponse()
                    if r.status in (403, 404, 416):
                        print(f'the server answered {r.status}', file=sys.stderr, flush=True)
                        break
                    start = re.match(r'bytes (\d+)-', r.headers.get('Content-Range', ''))
                    if r.status != 206 or not start or int(start[1]) != a + have:
                        raise OSError(f'answer {r.status}')
                    etag = r.headers.get('ETag', '')
                    if not same_file(folder, etag):
                        print('the map file on the server has changed', file=sys.stderr, flush=True)
                        break
                    if not sent and not have:
                        self.start(a, size, etag)
                    while have < size:
                        d = r.read1(min(BLOCK, size - have))
                        if not d:
                            raise OSError('cut off')
                        f.seek(have)
                        f.write(d)
                        have += len(d)
                        tries = 0
                        self.wfile.write(d)
                        sent += len(d)
                except (BrokenPipeError, ConnectionResetError) as e:
                    if sent < have:                      # pmtiles went away, not the server
                        self.close_connection = True
                        return
                    tries += 1
                except (OSError, http.client.HTTPException):
                    tries += 1
                finally:
                    if link:
                        link.close()
                if tries > 60:                           # about an hour without anything
                    break
                if have < size:
                    f.flush()
                    time.sleep(min(60, 2 * tries))
        if sent < size:
            self.close_connection = True                 # too short: pmtiles sees that as an error

    def start(self, a, size, etag):
        self.send_response(206)
        self.send_header('Content-Range', f'bytes {a}-{a + size - 1}/*')
        self.send_header('Content-Length', str(size))
        self.send_header('Content-Type', 'application/octet-stream')
        self.send_header('ETag', etag)
        self.end_headers()


server = http.server.ThreadingHTTPServer(('127.0.0.1', PORT), Handler)
server.daemon_threads = True
server.serve_forever()
