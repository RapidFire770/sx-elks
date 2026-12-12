#!/usr/bin/env python3
"""store-server.py - the SX-ELKS software store, served from a PC on the LAN.

Usage:  python3 tools/store-server.py [FOLDER] [--port 8386]

FOLDER (default ./store) holds program packages: .tar files made by
tools/mkpkg.sh, or folders with app.txt, bin/ and lib/, which are packed
into .tar files when the list is asked for. The Store program on the laptop
(sxstore) reads http://<this PC>:8386/index.txt and downloads packages from
here. Set the address in the Store with Server... (it is kept in
/etc/sxstore.conf on the laptop).

index.txt has one line per package:  id|version|name|KB|file|about
Package file names are kept 8.3 so the laptop's FAT partition can hold them.
"""
import argparse
import http.server
import io
import os
import re
import socket
import sys
import tarfile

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


def check_names(tar):
    for m in tar.getmembers():
        if m.name == 'app.txt':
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
                bad = check_names(t)
                if bad:
                    problems.append(f'{name}: {bad} is not an 8.3 lower-case name')
                    continue
                info = app_info(t.extractfile('app.txt').read().decode('latin-1'))
        except (KeyError, tarfile.TarError, OSError) as e:
            problems.append(f'{name}: not a package ({e})')
            continue
        if not info.get('id') or not info.get('run'):
            problems.append(f'{name}: app.txt needs id= and run=')
            continue
        kb = (os.path.getsize(p) + 1023) // 1024
        fields = [info['id'], info.get('version', ''), info.get('name', info['id']),
                  str(kb), name, info.get('about', '')]
        lines.append('|'.join(f.replace('|', '/') for f in fields))
    return ''.join(l + '\n' for l in lines), problems


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_GET(self):
        if self.path.split('?')[0] in ('/index.txt', '/'):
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
    a = ap.parse_args()
    folder = os.path.abspath(a.folder)
    os.makedirs(folder, exist_ok=True)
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
