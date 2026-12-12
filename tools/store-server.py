#!/usr/bin/env python3
"""store-server.py - the SX-ELKS software store, served from a PC on the LAN.

Usage:  python3 tools/store-server.py [FOLDER] [--port 8386] [--github]

FOLDER (default ./store) holds program packages: .tar files made by
tools/mkpkg.sh, or folders with app.txt, bin/ and lib/, which are packed
into .tar files when the list is asked for. The Store program on the laptop
(sxstore) reads http://<this PC>:8386/index.txt and downloads packages from
here. Set the address in the Store with Server... (it is kept in
/etc/sxstore.conf on the laptop).

index.txt has one line per package:  id|version|name|KB|file|about
Package file names are kept 8.3 so the laptop's FAT partition can hold them.

--github keeps FOLDER up to date with the latest build on GitHub: the
packages of the "nightly" release (sx-elks-store.tar.gz), fetched at start
and again when the Store asks for the list, at most every 10 minutes. They
include the System Update (sxsys.tar), which brings the desktop and its
programs on the laptop up to that build without writing the card again.
Packages of your own in FOLDER are kept.
"""
import argparse
import http.server
import io
import os
import re
import socket
import sys
import tarfile
import threading
import time
import urllib.request

GITHUB_STORE = ('https://github.com/RapidFire770/sx-elks/releases/download/'
                'nightly/sx-elks-store.tar.gz')
GITHUB_EVERY = 600          # seconds between checks
github_lock = threading.Lock()
github_last = [0.0]

SHORT = re.compile(r'^[a-z0-9_-]{1,8}(\.[a-z0-9_-]{1,3})?$')


def app_info(text):
    info = {}
    for line in text.splitlines():
        if '=' in line:
            k, v = line.split('=', 1)
            info[k.strip()] = v.strip()
    return info


def pack_folder(folder, out):
    """Pack a package folder (app.txt, bin/, lib/) into out, like mkpkg.sh."""
    with tarfile.open(out, 'w', format=tarfile.USTAR_FORMAT) as t:
        def norm(ti):
            ti.uid = ti.gid = 0
            ti.uname = ti.gname = 'root'
            return ti
        t.add(os.path.join(folder, 'app.txt'), 'app.txt', filter=norm)
        for part in ('bin', 'lib'):
            p = os.path.join(folder, part)
            if os.path.isdir(p):
                t.add(p, part, filter=norm)


def check_names(tar, system=False):
    for m in tar.getmembers():
        if m.name == 'app.txt':
            continue
        # a System Update's files go to the SX-ELKS (MINIX) partition, so
        # their names need not be 8.3: only its download is on FAT
        if system and m.name.strip('./').split('/')[0] == 'sys':
            continue
        for part in m.name.strip('./').split('/'):
            if part not in ('bin', 'lib') and not SHORT.match(part):
                return part
    return None


def build_index(folder):
    lines, problems = [], []
    # package folders first: (re)pack them when they changed
    for name in sorted(os.listdir(folder)):
        p = os.path.join(folder, name)
        if os.path.isdir(p) and os.path.isfile(os.path.join(p, 'app.txt')):
            info = app_info(open(os.path.join(p, 'app.txt')).read())
            pid = info.get('id', '')
            if not re.match(r'^[a-z0-9_-]{1,8}$', pid):
                problems.append(f'{name}: app.txt needs id= (up to 8 letters/digits)')
                continue
            out = os.path.join(folder, pid + '.tar')
            newest = max(os.path.getmtime(os.path.join(r, f))
                         for r, _, fs in os.walk(p) for f in fs)
            if not os.path.exists(out) or os.path.getmtime(out) < newest:
                pack_folder(p, out)
    for name in sorted(os.listdir(folder)):
        if not name.endswith('.tar'):
            continue
        p = os.path.join(folder, name)
        if not SHORT.match(name):
            problems.append(f'{name}: the file name must be 8.3 (e.g. pong.tar)')
            continue
        try:
            with tarfile.open(p) as t:
                info = app_info(t.extractfile('app.txt').read().decode('latin-1'))
                bad = check_names(t, info.get('system') == 'yes')
                if bad:
                    problems.append(f'{name}: {bad} is not an 8.3 lower-case name')
                    continue
        except (KeyError, tarfile.TarError, OSError) as e:
            problems.append(f'{name}: not a package ({e})')
            continue
        system = info.get('system') == 'yes'
        if not info.get('id') or not (info.get('run') or system):
            problems.append(f'{name}: app.txt needs id= and run=')
            continue
        kb = (os.path.getsize(p) + 1023) // 1024
        fields = [info['id'], info.get('version', ''), info.get('name', info['id']),
                  str(kb), name, info.get('about', '')]
        lines.append('|'.join(f.replace('|', '/') for f in fields))
    return ''.join(l + '\n' for l in lines), problems


def github_update(folder, url, force=False):
    """Fetch the nightly packages into folder; quietly keep the old ones on errors."""
    with github_lock:
        if not force and time.time() - github_last[0] < GITHUB_EVERY:
            return
        github_last[0] = time.time()
        try:
            req = urllib.request.Request(url, headers={'User-Agent': 'sx-elks-store'})
            data = urllib.request.urlopen(req, timeout=30).read()
            with tarfile.open(fileobj=io.BytesIO(data)) as t:
                got = []
                for m in t.getmembers():
                    base = os.path.basename(m.name)
                    if not m.isfile() or not SHORT.match(base) or not base.endswith('.tar'):
                        continue
                    body = t.extractfile(m).read()
                    dest = os.path.join(folder, base)
                    if os.path.exists(dest) and open(dest, 'rb').read() == body:
                        continue
                    with open(dest + '.new', 'wb') as f:
                        f.write(body)
                    os.replace(dest + '.new', dest)
                    got.append(base)
            print('GitHub: ' + (', '.join(got) + ' updated' if got else 'up to date'))
        except (OSError, tarfile.TarError) as e:
            print(f'GitHub: could not fetch the nightly packages ({e})', file=sys.stderr)


class Handler(http.server.SimpleHTTPRequestHandler):
    github = None               # the URL, with --github

    def do_GET(self):
        if self.path.split('?')[0] in ('/index.txt', '/'):
            if self.github:
                github_update(self.directory, self.github)
            text, problems = build_index(self.directory)
            for p in problems:
                print('  skipped', p, file=sys.stderr)
            body = text.encode('latin-1', 'replace')
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        super().do_GET()


def main():
    ap = argparse.ArgumentParser(description='Serve SX-ELKS packages to the Store program.')
    ap.add_argument('folder', nargs='?', default='store')
    ap.add_argument('--port', type=int, default=8386)
    ap.add_argument('--github', nargs='?', const=GITHUB_STORE, metavar='URL',
                    help='keep the packages up to date with the nightly build on GitHub')
    a = ap.parse_args()
    folder = os.path.abspath(a.folder)
    os.makedirs(folder, exist_ok=True)
    if a.github:
        Handler.github = a.github
        github_update(folder, a.github, force=True)
    text, problems = build_index(folder)
    for p in problems:
        print('  skipped', p)
    print(f'{len(text.splitlines())} package(s) in {folder}')
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(('192.0.2.1', 9))     # no packet is sent; finds the LAN address
        ip = s.getsockname()[0]
        s.close()
    except OSError:
        ip = '<this PC>'
    print(f'Store server on port {a.port}. In the Store on the laptop, set the server to {ip}:{a.port}')
    handler = lambda *args, **kw: Handler(*args, directory=folder, **kw)
    http.server.ThreadingHTTPServer(('0.0.0.0', a.port), handler).serve_forever()


if __name__ == '__main__':
    main()
