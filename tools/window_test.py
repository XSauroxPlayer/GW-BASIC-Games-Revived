"""Plays with the real window on a hidden desktop, without sound: python tools/window_test.py
Checks keys, resizing, full screen, minimising, CPU use and closing; pictures in scratch/run/window/."""
import ctypes as C, ctypes.wintypes as W, os, shutil, sys, time
from PIL import Image
import hidden_run as h

u, g, k = h.u, C.WinDLL('gdi32'), h.k
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(root, 'scratch', 'run', 'window')
shutil.rmtree(out, ignore_errors=True)
shutil.copytree(os.path.join(root, 'game'), out)
open(os.path.join(out, 'BasicGames.ini'), 'w').write('[Settings]\nLanguage=it\nVolume=0\n')
u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
process, job, pid = h.start(out, 'BasicGames.exe', [])
u.OpenDesktopW.restype = W.HANDLE
u.SetThreadDesktop.argtypes = [W.HANDLE]
assert u.SetThreadDesktop(u.OpenDesktopW('BasicTest', 0, False, 0x10000000))
for f in (g.CreateCompatibleDC, g.CreateCompatibleBitmap, g.SelectObject, u.GetDC): f.restype = C.c_void_p
g.CreateCompatibleDC.argtypes = [C.c_void_p]; g.CreateCompatibleBitmap.argtypes = [C.c_void_p, C.c_int, C.c_int]
g.SelectObject.argtypes = [C.c_void_p] * 2; g.DeleteObject.argtypes = g.DeleteDC.argtypes = [C.c_void_p]
g.GetDIBits.argtypes = [C.c_void_p, C.c_void_p, C.c_uint, C.c_uint, C.c_void_p, C.c_void_p, C.c_uint]
u.PrintWindow.argtypes = [W.HWND, C.c_void_p, C.c_uint]; u.GetDC.argtypes = [W.HWND]; u.ReleaseDC.argtypes = [W.HWND, C.c_void_p]
u.FindWindowW.restype = W.HWND
time.sleep(1.5)
w = u.FindWindowW('BasicGames', None)
assert w, 'no window'


def key(vk, times=1, pause=0.15):
    scan = u.MapVirtualKeyW(vk, 0)
    for _ in range(times):
        u.PostMessageW(w, 0x100, vk, scan << 16 | 1); u.PostMessageW(w, 0x101, vk, scan << 16 | 0xC0000001 - (1 << 32))
        time.sleep(pause)


def shot(name):
    r = W.RECT(); u.GetClientRect(w, C.byref(r))
    dc = u.GetDC(w); m = g.CreateCompatibleDC(dc); b = g.CreateCompatibleBitmap(dc, r.right, r.bottom); old = g.SelectObject(m, b)
    u.PrintWindow(w, m, 1)
    head = (C.c_uint32 * 10)(40, r.right, (-r.bottom) & 0xFFFFFFFF, 1 | 32 << 16)
    data = C.create_string_buffer(r.right * r.bottom * 4)
    g.SelectObject(m, old); g.GetDIBits(m, b, 0, r.bottom, data, head, 0)
    g.DeleteObject(b); g.DeleteDC(m); u.ReleaseDC(w, dc)
    Image.frombuffer('RGB', (r.right, r.bottom), data, 'raw', 'BGRX', 0, 1).save(os.path.join(out, name + '.png'))
    print(name, r.right, r.bottom)


def cpu(seconds):
    t = [W.FILETIME() for _ in range(4)]
    def used():
        k.GetProcessTimes(W.HANDLE(process), *map(C.byref, t))
        return sum((x.dwHighDateTime << 32) + x.dwLowDateTime for x in t[2:]) / 1e7
    a = used(); time.sleep(seconds); return (used() - a) / seconds * 100


ENTER, ESC, SPACE, DOWN, F11, F12 = 13, 27, 32, 40, 122, 123
try:
    shot('menu'); print('cpu menu %.1f%%' % cpu(3))
    key(DOWN, 4); key(ENTER); time.sleep(3); key(SPACE); time.sleep(8); shot('donkey')
    print('cpu donkey %.1f%%' % cpu(4))
    key(F11); time.sleep(0.5); shot('donkey_full'); print('cpu full screen %.1f%%' % cpu(4))
    key(F11); time.sleep(0.5)
    u.SetWindowPos(w, None, 0, 0, 700, 900, 6); time.sleep(0.5); shot('donkey_tall')
    u.ShowWindow(w, 6); time.sleep(1); u.ShowWindow(w, 9); time.sleep(0.5)
    key(F12); time.sleep(0.5); shot('menu_again')
    key(DOWN, 1); key(ENTER); time.sleep(4); key(ord('K')); time.sleep(12); shot('hopper')
    u.PostMessageW(w, 0x112, 0xF060, 0)  # Alt+F4
    t = time.time(); r = k.WaitForSingleObject(W.HANDLE(process), 5000)
    print('closed after %.2f s' % (time.time() - t) if r == 0 else 'STILL RUNNING')
    print(open(os.path.join(out, 'BasicGames.ini')).read(), os.listdir(os.path.join(out, 'games')))
finally:
    k.TerminateJobObject(job, 1)
