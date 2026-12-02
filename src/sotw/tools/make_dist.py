"""dist/ShadowOfTheWyrm_JP.zip を作る
  先に dll/build.bat（配布版）と tools/build_text.py --out dist/SOTWJP を走らせる
中身: winmm.dll, SOTWJP\（訳の ini と本）, 日本語化MOD_はじめにお読みください.txt
"""
import os, zipfile, hashlib, glob, subprocess, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
os.chdir(ROOT)
README = '日本語化MOD_はじめにお読みください.txt'
DLL = 'build/release/winmm.dll'
zp = 'dist/ShadowOfTheWyrm_JP.zip'
data = open(DLL, 'rb').read()
if b'SOTWJP_TEST' in data or b'cmd.txt' in data or 'drawn.txt'.encode('utf-16-le') in data:
    raise SystemExit('配布版でない DLL です。dll/build.bat（引数なし）で作ってください')
subprocess.check_call([sys.executable, '-I', '-X', 'utf8', 'tools/build_text.py', '--out', 'dist/SOTWJP'])
files = [(DLL, 'winmm.dll')]
for p in sorted(glob.glob('dist/SOTWJP/**/*', recursive=True)):
    if os.path.isfile(p):
        files.append((p, 'SOTWJP/' + os.path.relpath(p, 'dist/SOTWJP').replace('\\', '/')))
files.append(('dist_src/LICENSE_ShadowOfTheWyrm.txt', 'SOTWJP/LICENSE_ShadowOfTheWyrm.txt'))
pad = open('dist_src/pad.ini', encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
txt = open('dist_src/はじめにお読みください.txt', encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
    for src, dst in files:
        z.write(src, dst)
    z.writestr(README, txt.encode('utf-8'))
    z.writestr('SOTWJP/pad.ini', b'\xff\xfe' + pad.encode('utf-16-le'))   # Windows の ini は UTF-16 なら日本語の注も読める
print(DLL, os.path.getsize(DLL), hashlib.md5(data).hexdigest())
print(zp, os.path.getsize(zp), len(files) + 2, 'ファイル')
