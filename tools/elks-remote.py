#!/usr/bin/env python3
"""Run commands on, and copy files to/from, an SX-ELKS machine on the network.

ELKS has telnetd and ftpd (started by "net start ne0") but no ssh. This
script logs in over telnet, runs commands and prints their output, and
uses FTP for files. Python 3 standard library only.

  tools/elks-remote.py HOST run 'dmesg | tail' 'nicinfo'
  tools/elks-remote.py HOST put local-file /root/remote-file
  tools/elks-remote.py HOST get /root/remote-file local-file
  tools/elks-remote.py HOST ping            # just log in and log out

Options (environment): ELKS_USER (default root), ELKS_PASS (default empty),
ELKS_PORT (telnet, default 23), ELKS_FTP_PORT (default 21), ELKS_TIMEOUT (seconds per command, default 30).
"""
import ftplib, os, re, socket, sys, time

IAC, DONT, DO, WONT, WILL, SB, SE = 255, 254, 253, 252, 251, 250, 240
USER = os.environ.get('ELKS_USER', 'root')
PASS = os.environ.get('ELKS_PASS', '')
PORT = int(os.environ.get('ELKS_PORT', '23'))
FTP_PORT = int(os.environ.get('ELKS_FTP_PORT', '21'))
TIMEOUT = float(os.environ.get('ELKS_TIMEOUT', '30'))


class Telnet:
    def __init__(self, host, port):
        self.s = socket.create_connection((host, port), timeout=10)
        self.buf = b''

    def _feed(self, data):
        """Strip telnet negotiation from data, refusing every option."""
        out = bytearray()
        i = 0
        while i < len(data):
            b = data[i]
            if b != IAC:
                out.append(b); i += 1; continue
            if i + 1 >= len(data):
                break
            cmd = data[i + 1]
            if cmd in (DO, DONT, WILL, WONT) and i + 2 < len(data):
                opt = data[i + 2]
                if cmd == DO:
                    self.s.sendall(bytes([IAC, WONT, opt]))
                elif cmd == WILL:
                    # let the server echo and suppress go-ahead; refuse the rest
                    self.s.sendall(bytes([IAC, DO if opt in (1, 3) else DONT, opt]))
                i += 3
            elif cmd == SB:
                end = data.find(bytes([IAC, SE]), i)
                i = len(data) if end < 0 else end + 2
            elif cmd == IAC:
                out.append(IAC); i += 2
            else:
                i += 2
        return bytes(out)

    def read_until(self, pattern, timeout):
        rx = re.compile(pattern)
        end = time.time() + timeout
        while True:
            m = rx.search(self.buf)
            if m:
                got, self.buf = self.buf[:m.end()], self.buf[m.end():]
                return got
            left = end - time.time()
            if left <= 0:
                raise TimeoutError('timed out waiting for %r; got %r' % (pattern, self.buf[-200:]))
            self.s.settimeout(left)
            try:
                d = self.s.recv(4096)
            except socket.timeout:
                continue
            if not d:
                raise ConnectionError('connection closed; got %r' % self.buf[-200:])
            self.buf += self._feed(d)

    def send(self, line):
        self.s.sendall(line.encode() + b'\r\n')


def login(host):
    t = Telnet(host, PORT)
    t.read_until(rb'login: ?$', 20)
    t.send(USER)
    got = t.read_until(rb'(Password: ?$|[#$] $)', 20)
    if got.rstrip().endswith(b'Password:'):
        t.send(PASS)
        t.read_until(rb'[#$] $', 20)
    return t


def run(t, cmd):
    """Run one shell command; return (output, exit status)."""
    t.send('echo __S""TART__; %s; echo __E""ND__ $?' % cmd)
    t.read_until(rb'__START__\r?\n', TIMEOUT)
    got = t.read_until(rb'__END__ (\d+)', TIMEOUT)
    status = int(re.search(rb'__END__ (\d+)', got).group(1))
    out = got[:got.rfind(b'__END__')].replace(b'\r\n', b'\n')
    return out.decode(errors='replace'), status


def ftp(host):
    f = ftplib.FTP()
    f.connect(host, FTP_PORT, timeout=30)
    f.login(USER, PASS)
    return f


def main(argv):
    if len(argv) < 3:
        print(__doc__); return 2
    host, what, args = argv[1], argv[2], argv[3:]
    if what == 'ping':
        t = login(host); t.send('exit'); print('logged in OK'); return 0
    if what == 'run':
        t = login(host)
        rc = 0
        for cmd in args:
            out, status = run(t, cmd)
            print('$ ' + cmd); sys.stdout.write(out)
            if status:
                print('[exit status %d]' % status); rc = 1
        t.send('exit')
        return rc
    if what == 'put' and len(args) == 2:
        f = ftp(host)
        with open(args[0], 'rb') as fh:
            f.storbinary('STOR ' + args[1], fh)
        f.quit(); print('sent %s -> %s' % tuple(args)); return 0
    if what == 'get' and len(args) == 2:
        f = ftp(host)
        with open(args[1], 'wb') as fh:
            f.retrbinary('RETR ' + args[0], fh.write)
        f.quit(); print('got %s -> %s' % tuple(args)); return 0
    print(__doc__); return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
