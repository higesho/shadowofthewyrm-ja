"""訳から SOTWJP の中身を組み立てる
  python -I tools/build_text.py            … ゲームの SOTWJP\ に書く
  python -I tools/build_text.py --out DIR  … 別の所に書く
入力: translation/entries.tsv, texts.tsv, out/*.tsv（番号<TAB>訳）, ja_fix.tsv（キー<TAB>訳 で上書き）,
      keybindings_ja.txt（手で訳した表）
出力: shadowofthewyrmtext_en.ini（EUC-JP）, texts/*_en.txt（EUC-JP）
"""
import os, re, sys, glob
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import jpconv

W = os.path.abspath(os.path.join(HERE, '..'))
T = os.path.join(W, 'translation')
GAME = os.path.abspath(os.path.join(W, '..'))
SOFT_MIN_WIDTH = 30


def load_out():
    ja = {}
    for p in sorted(glob.glob(os.path.join(T, 'out', '*.tsv'))):
        if '.part' in os.path.basename(p):
            continue
        for line in open(p, encoding='utf-8-sig'):
            line = line.rstrip('\r\n')
            if '\t' not in line:
                continue
            i, v = line.split('\t', 1)
            ja[i.strip()] = v
    return ja


def load_fix():
    fix = {}
    p = os.path.join(T, 'ja_fix.tsv')
    if os.path.exists(p):
        for line in open(p, encoding='utf-8-sig'):
            line = line.rstrip('\r\n')
            if not line or line.startswith('#') or '\t' not in line:
                continue
            k, v = line.split('\t', 1)
            fix[k] = v
    return fix


REPL = []
_rp = os.path.join(T, 'replace.tsv')
if os.path.exists(_rp):
    for _l in open(_rp, encoding='utf-8-sig'):
        _a = _l.rstrip('\r\n').split('\t')
        if len(_a) >= 2 and _a[0] and not _a[0].startswith('#'):
            REPL.append((_a[0], _a[1]))


def finish(en, ja, soft):
    for a, b in REPL:
        ja = ja.replace(a, b)
    ja = jpconv.normalize(ja.strip())
    # 英字の名前どうしの間の「、」は「, 」にする（空白で折り返せるように。名前の一覧が行からはみ出す）
    ja = re.sub(r'(?<=[!-~])、(?=[!-~])', ', ', ja)
    if soft and jpconv.width(ja) >= SOFT_MIN_WIDTH:
        ja = jpconv.soft_spaces(ja)
    lead = en[:len(en) - len(en.lstrip(' '))]
    trail = en[len(en.rstrip(' ')):]
    return lead + ja + trail


def main():
    out_dir = os.path.join(GAME, 'SOTWJP')
    if '--out' in sys.argv:
        out_dir = sys.argv[sys.argv.index('--out') + 1]
    ja = load_out()
    fix = load_fix()
    bad_chars = {}
    lines = []
    done = miss = 0
    for line in open(os.path.join(T, 'entries.tsv'), encoding='utf-8'):
        i, k, en, kind, note = line.rstrip('\n').split('\t')
        v = en
        if k in fix:
            v = finish(en, fix[k], kind == 'text')
            done += 1
        elif kind != 'dnt' and i in ja and ja[i].strip():
            v = finish(en, ja[i], kind == 'text')
            done += 1
        elif kind != 'dnt':
            miss += 1
        b, bad = jpconv.to_euc(v)
        for ch in bad:
            bad_chars.setdefault(ch, []).append(k)
        lines.append(k.encode('ascii') + b'=' + b)
    os.makedirs(os.path.join(out_dir, 'texts'), exist_ok=True)
    with open(os.path.join(out_dir, 'shadowofthewyrmtext_en.ini'), 'wb') as f:
        f.write(b'\r\n'.join(lines) + b'\r\n')
    # 本
    tdone = tmiss = 0
    for p in sorted(glob.glob(os.path.join(W, 'orig', 'texts', '*_en.txt'))):
        base = os.path.basename(p)
        name = base[:-len('_en.txt')]
        if name == 'keybindings':
            kp = os.path.join(T, 'keybindings_ja.txt')
            if os.path.exists(kp):
                t = jpconv.normalize(open(kp, encoding='utf-8-sig').read().replace('\r', ''))
                b, bad = jpconv.to_euc(t.replace('\n', '\r\n'))
                for ch in bad:
                    bad_chars.setdefault(ch, []).append(base)
                open(os.path.join(out_dir, 'texts', base), 'wb').write(b)
            continue
        t = open(p, encoding='ascii').read().replace('\r', '')
        paras = re.split(r'\n?%p\n?', t)
        res = []
        for j, para in enumerate(paras):
            key = 'T:%s:%03d' % (name, j)
            if para.strip('\n').strip() and key in ja and ja[key].strip():
                res.append(finish('', ja[key], True))
                tdone += 1
            else:
                if para.strip():
                    tmiss += 1
                res.append(para)
        t2 = '\n%p\n'.join(res)
        b, bad = jpconv.to_euc(t2.replace('\n', '\r\n'))
        for ch in bad:
            bad_chars.setdefault(ch, []).append(base)
        open(os.path.join(out_dir, 'texts', base), 'wb').write(b)
    print('項目 訳あり %d / 未訳 %d、本の段落 訳あり %d / 未訳 %d' % (done, miss, tdone, tmiss))
    if bad_chars:
        print('EUC-JP にない字:', {c: v[:3] for c, v in bad_chars.items()})


if __name__ == '__main__':
    main()
