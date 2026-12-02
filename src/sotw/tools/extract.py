"""原文を訳の表に抜き出す
  translation/entries.tsv : 番号 \t キー \t 英文 \t 種類 \t 注記
     種類 name = 短い名前・語（用語集で先に訳す） / text = 文 / dnt = 訳さない
     注記 maxw=N … 表示の幅の上限（半角で数える。全角は 2）
  translation/texts.tsv   : 番号(T:ファイル:段落) \t 英文（段落。改行は空白に）
"""
import os, re, glob
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.abspath(os.path.join(HERE, '..'))
ORIG = os.path.join(W, 'orig')
OUT = os.path.join(W, 'translation')

DNT_KEYS = {'DECISION_CONFIRM_KEY', 'DECISION_DENY_KEY', 'SW_TITLE', 'COPYRIGHT_NOTICE', 'GENERIC_MESSAGE'}


def is_name(k, v):
    if v.startswith('[['):
        return False
    if re.search(r'[.!?"]\s*$', v) or '%' in v:
        return False
    if re.search(r'(TEXT_DETAILS|CODEX|SPEECH|_DETAILS)', k):
        return False
    return len(v.split()) <= 6


def main():
    os.makedirs(OUT, exist_ok=True)
    rows = []
    for line in open(os.path.join(ORIG, 'shadowofthewyrmtext_en.ini'), encoding='ascii').read().split('\n'):
        if '=' not in line:
            continue
        k, v = line.split('=', 1)
        v = v.rstrip('\r').replace('\t', ' ')
        note = ''
        if k in DNT_KEYS or not v.strip() or v.startswith('[[') or v == '%s' or len(v) == 1 or re.fullmatch(r'[0-9 .,%s]*', v) or re.fullmatch(r'[\w/]+\.lua', v):
            kind = 'dnt'
        elif is_name(k, v):
            kind = 'name'
        else:
            kind = 'text'
        if kind != 'dnt' and (k.endswith('_ABRV') or '_ABRV_' in k or (k.startswith('STATUS_') and len(v) <= 3 and v.isalpha())):
            note = 'maxw=%d' % max(len(v), 2)
        rows.append((k, v, kind, note))
    with open(os.path.join(OUT, 'entries.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for i, (k, v, kind, note) in enumerate(rows, 1):
            f.write('%05d\t%s\t%s\t%s\t%s\n' % (i, k, v, kind, note))
    n = 0
    with open(os.path.join(OUT, 'texts.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        for p in sorted(glob.glob(os.path.join(ORIG, 'texts', '*_en.txt'))):
            name = os.path.basename(p)[:-len('_en.txt')]
            t = open(p, encoding='ascii').read().replace('\r', '')
            paras = re.split(r'\n?%p\n?', t)
            for j, para in enumerate(paras):
                para = para.strip('\n')
                if not para.strip():
                    continue
                f.write('T:%s:%03d\t%s\n' % (name, j, para.replace('\n', ' ')))
                n += 1
    from collections import Counter
    print(Counter(r[2] for r in rows), 'texts', n)


if __name__ == '__main__':
    main()
