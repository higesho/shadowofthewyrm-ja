"""試験の道具（前面の窓は使わない。窓は題名の目印 [SOTWJP-TEST <pid>] で探す）
  python -I tools/sotwctl.py start           … 試験版 build/test/winmm.dll を置いて窓表示で起動、PID を test/pid.txt に
  python -I tools/sotwctl.py shot NAME       … 窓を PrintWindow で test/shots/NAME.png に撮る
  python -I tools/sotwctl.py send 'text abc' 'key return' ...  … SOTWJP/cmd.txt で入力を送り、処理を待つ
  python -I tools/sotwctl.py stop            … その PID だけ終わらせる
  python -I tools/sotwctl.py release         … ゲームの winmm.dll を配布版に戻す
"""
import os, sys, time, subprocess, ctypes, shutil
from ctypes import wintypes
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.abspath(os.path.join(HERE, '..'))
GAME = os.path.abspath(os.path.join(W, '..'))
PIDF = os.path.join(W, 'test', 'pid.txt')
CMD = os.path.join(GAME, 'SOTWJP', 'cmd.txt')
user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32


def pid():
    return int(open(PIDF).read())


def find_window(p=None):
    p = p or pid()
    mark = '[SOTWJP-TEST %d]' % p
    res = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def cb(h, l):
        n = ctypes.create_unicode_buffer(512)
        user32.GetWindowTextW(h, n, 512)
        if mark in n.value and user32.IsWindowVisible(h):
            r = wintypes.RECT()
            user32.GetClientRect(h, ctypes.byref(r))
            res.append((h, r.right, r.bottom, n.value))
        return True
    user32.EnumWindows(cb, 0)
    return res[0] if res else None


def start(extra_env=None):
    shutil.copy(os.path.join(W, 'build', 'test', 'winmm.dll'), os.path.join(GAME, 'winmm.dll'))
    env = dict(os.environ)
    env['SOTWJP_TEST'] = '1'
    env['SOTWJP_WINDOW'] = '1'
    if extra_env:
        env.update(extra_env)
    pr = subprocess.Popen([os.path.join(GAME, 'sotw.exe')], cwd=GAME, env=env)
    open(PIDF, 'w').write(str(pr.pid))
    print('pid', pr.pid)
    for _ in range(100):
        if find_window(pr.pid):
            print('窓', find_window(pr.pid)[3])
            return
        time.sleep(0.2)
    print('窓が見つからない')


def shot(name):
    from PIL import Image
    wnd = find_window()
    if not wnd:
        print('窓が無い')
        return
    h, w, hh, t = wnd
    hdc = user32.GetDC(h)
    mdc = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, hh)
    gdi32.SelectObject(mdc, bmp)
    user32.PrintWindow(h, mdc, 3)

    class BIH(ctypes.Structure):
        _fields_ = [('biSize', wintypes.DWORD), ('biWidth', wintypes.LONG), ('biHeight', wintypes.LONG),
                    ('biPlanes', wintypes.WORD), ('biBitCount', wintypes.WORD), ('biCompression', wintypes.DWORD),
                    ('biSizeImage', wintypes.DWORD), ('a', wintypes.LONG), ('b', wintypes.LONG),
                    ('c', wintypes.DWORD), ('d', wintypes.DWORD)]
    bi = BIH(ctypes.sizeof(BIH), w, -hh, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * hh * 4)
    gdi32.GetDIBits(mdc, bmp, 0, hh, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mdc)
    user32.ReleaseDC(h, hdc)
    img = Image.frombuffer('RGBA', (w, hh), buf.raw, 'raw', 'BGRA', 0, 1).convert('RGB')
    os.makedirs(os.path.join(W, 'test', 'shots'), exist_ok=True)
    out = os.path.join(W, 'test', 'shots', name + '.png')
    img.save(out)
    print(out, w, hh)


def send(lines, timeout=30):
    with open(CMD + '.tmp', 'w', encoding='ascii') as f:
        f.write('\n'.join(lines) + '\n')
    os.replace(CMD + '.tmp', CMD)
    t = time.time()
    while os.path.exists(CMD) and time.time() - t < timeout:
        time.sleep(0.05)
    time.sleep(0.4)


def stop():
    subprocess.call(['taskkill', '/PID', str(pid()), '/F'])


def release():
    shutil.copy(os.path.join(W, 'build', 'release', 'winmm.dll'), os.path.join(GAME, 'winmm.dll'))


if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'start':
        start()
    elif c == 'shot':
        shot(sys.argv[2])
    elif c == 'send':
        send(sys.argv[2:])
    elif c == 'stop':
        stop()
    elif c == 'release':
        release()
    elif c == 'win':
        print(find_window())
