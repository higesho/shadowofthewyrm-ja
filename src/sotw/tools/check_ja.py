"""訳の検査
  python -I tools/check_ja.py [束の名 ...]   … 省くと out/ にある全部
誤り: 行の欠け・番号違い、%s 類の数、%b %p %P %S、[[...]]、[キー]、maxw、csv の項目数、EUC-JP にない字、訳が空・英語のまま
"""
import os, re, sys, glob
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import jpconv
W = os.path.abspath(os.path.join(HERE, '..'))
T = os.path.join(W, 'translation')


def ph(s):
    a = sorted(re.findall(r'%s[1-9]?|%[bpPS](?![a-z])', s))
    return a


def keys(s):
    return sorted(re.findall(r'\[[A-Za-z0-9/.,=+\-<>?!]{1,8}\]', s))


def check(name):
    bp = os.path.join(T, 'batches', name + '.tsv')
    op = os.path.join(T, 'out', name + '.tsv')
    errs = []
    if not os.path.exists(op):
        return ['出力が無い']
    src = [l.rstrip('\n').split('\t') for l in open(bp, encoding='utf-8')]
    out = {}
    order = []
    for n, l in enumerate(open(op, encoding='utf-8-sig'), 1):
        l = l.rstrip('\r\n')
        if not l:
            continue
        if '\t' not in l:
            errs.append('%d 行目にタブが無い: %s' % (n, l[:40]))
            continue
        i, v = l.split('\t', 1)
        if '\t' in v:
            errs.append('%s 訳にタブ' % i)
        out[i] = v
        order.append(i)
    ids = [r[0] for r in src]
    miss = [i for i in ids if i not in out]
    extra = [i for i in order if i not in set(ids)]
    if miss:
        errs.append('欠け %d: %s' % (len(miss), ' '.join(miss[:10])))
    if extra:
        errs.append('余分 %d: %s' % (len(extra), ' '.join(extra[:10])))
    for r in src:
        i, k, en, note = r[0], r[1], r[2], (r[3] if len(r) > 3 else '')
        if i not in out:
            continue
        ja = out[i]
        if not ja.strip():
            errs.append('%s %s 訳が空' % (i, k))
            continue
        if ph(en) != ph(ja):
            errs.append('%s %s 記号 %s → %s' % (i, k, ph(en), ph(ja)))
        if '[[' in en and re.findall(r'\[\[.*?\]\]', en) != re.findall(r'\[\[.*?\]\]', ja):
            errs.append('%s %s ファイル指定' % (i, k))
        ke, kj = keys(en), keys(ja)
        if ke != kj:
            errs.append('%s %s キー表示 %s → %s' % (i, k, ke, kj))
        for tok in re.finditer(r'%[bpP](?![a-z])', ja):
            a, b = tok.start(), tok.end()
            if (a > 0 and ja[a - 1] != ' ') or (b < len(ja) and ja[b] != ' '):
                errs.append('%s %s %s の前後に空白が無い' % (i, k, tok.group(0)))
                break
        m = re.search(r'maxw=(\d+)', note)
        nj = jpconv.normalize(ja)
        if m and jpconv.width(nj) > int(m.group(1)):
            errs.append('%s %s 幅 %d > %s: %s' % (i, k, jpconv.width(nj), m.group(1), ja))
        if 'csv' in note.split() and en.count(',') != ja.count(','):
            errs.append('%s %s 一覧の項目数 %d → %d' % (i, k, en.count(',') + 1, ja.count(',') + 1))
        _, bad = jpconv.to_euc(nj)
        if bad:
            errs.append('%s %s EUC-JP にない字 %s' % (i, k, ''.join(sorted(set(bad)))))
        if re.fullmatch(r'[\x00-\x7f]*', ja) and re.search(r'[a-z]{3}', en) and ja.strip() == en.strip() and len(en) > 3:
            errs.append('%s %s 英語のまま: %s' % (i, k, ja[:50]))
    return errs


def main():
    names = sys.argv[1:] or sorted(os.path.basename(p)[:-4] for p in glob.glob(os.path.join(T, 'out', '*.tsv')) if '.part' not in p)
    total = 0
    for n in names:
        e = check(n)
        total += len(e)
        print('%s: 誤り %d' % (n, len(e)))
        for x in e[:40]:
            print('   ', x)
    print('合計', total)


if __name__ == '__main__':
    main()
