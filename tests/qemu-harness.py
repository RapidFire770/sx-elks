#!/usr/bin/env python3
"""Tiny QEMU harness: boot an ELKS disk image headless, type keys, take screenshots."""
import socket, subprocess, time, sys, os

KEYMAP = {' ':'spc','\n':'ret','-':'minus','=':'equal','/':'slash','.':'dot',',':'comma',
          ';':'semicolon','\'':'apostrophe','\\':'backslash','`':'grave_accent','[':'bracket_left',
          ']':'bracket_right','\t':'tab'}
SHIFT = {'_':'minus','+':'equal','?':'slash','>':'dot','<':'comma',':':'semicolon','"':'apostrophe',
         '|':'backslash','~':'grave_accent','{':'bracket_left','}':'bracket_right','!':'1','@':'2',
         '#':'3','$':'4','%':'5','^':'6','&':'7','*':'8','(':'9',')':'0'}

class VM:
    def __init__(self, img, tag, vga='cirrus', extra=()):
        self.tag = tag
        self.mon = f'/tmp/{tag}.mon'
        self.serial = f'/tmp/{tag}.ttyS0.log'
        for p in (self.mon, self.serial):
            if os.path.exists(p): os.unlink(p)
        cmd = ['qemu-system-i386', '-m', '16', '-cpu', '486', '-display', 'none', '-vga', vga,
               '-drive', f'file={img},format=raw,if=ide,index=0',
               '-serial', f'file:{self.serial}',
               '-chardev', 'msmouse,id=m1', '-device', 'isa-serial,chardev=m1',
               '-monitor', f'unix:{self.mon},server,nowait', '-no-reboot', *extra]
        self.p = subprocess.Popen(cmd, stdout=open(f'/tmp/{tag}.qemu.log','w'), stderr=subprocess.STDOUT)
        for _ in range(50):
            if os.path.exists(self.mon): break
            time.sleep(0.1)
        self.s = socket.socket(socket.AF_UNIX); self.s.connect(self.mon); self.s.settimeout(2)
        self._read()
    def _read(self):
        out=b''
        try:
            while True:
                d=self.s.recv(65536)
                if not d: break
                out+=d
                if out.endswith(b'(qemu) '): break
        except socket.timeout: pass
        return out.decode(errors='replace')
    def hmp(self, c):
        self.s.sendall((c+'\n').encode()); time.sleep(0.05); return self._read()
    def key(self, k): self.hmp(f'sendkey {k}'); time.sleep(0.04)
    def type(self, text):
        for ch in text:
            if ch in KEYMAP: self.key(KEYMAP[ch])
            elif ch in SHIFT: self.key('shift-'+SHIFT[ch])
            elif ch.isupper(): self.key('shift-'+ch.lower())
            else: self.key(ch)
    def shot(self, name):
        ppm=f'/tmp/{name}.ppm'; self.hmp(f'screendump {ppm}'); time.sleep(0.5)
        png=f'/home/user/shots/{name}.png'; os.makedirs('/home/user/shots',exist_ok=True)
        subprocess.run(['python3','-c',f'from PIL import Image; Image.open("{ppm}").save("{png}")'])
        return png
    def alive(self): return self.p.poll() is None
    def quit(self):
        try: self.hmp('quit')
        except Exception: pass
        try: self.p.wait(5)
        except Exception: self.p.kill()
