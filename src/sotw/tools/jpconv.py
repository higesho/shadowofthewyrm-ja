"""訳の文字の整え・EUC-JP への変換・折り返し用の空白（ソフト空白）の差し込み"""
import re
import unicodedata

_budoux = None

# EUC-JP（JIS X 0208）に無い・紛らわしい字の置き換え
CHAR_MAP = {
    '～': '〜',   # ～ → 〜
    '—': '―',   # — → ―
    '–': '―',
    '─': '―',
    '‒': '―',
    '−': '－',   # − → －
    '·': '・',   # · → ・
    '•': '・',
    '…': '…',
    '“': '「', '”': '」', '‘': '『', '’': '』',
    ' ': ' ',
    '　': '　',
    'Ⅰ': 'I', 'Ⅱ': 'II', 'Ⅲ': 'III', 'Ⅳ': 'IV', 'Ⅴ': 'V',
    '①': '(1)', '②': '(2)', '③': '(3)',
    '♪': '',
    '♥': '',
    'é': 'e', 'è': 'e', 'ê': 'e', 'à': 'a', 'â': 'a', 'ô': 'o', 'û': 'u',
    'ï': 'i', 'ç': 'c', 'ö': 'o', 'ü': 'u', 'ä': 'a',
}


def normalize(s):
    out = []
    for ch in s:
        o = ord(ch)
        if 0xFF10 <= o <= 0xFF19 or 0xFF21 <= o <= 0xFF3A or 0xFF41 <= o <= 0xFF5A:
            ch = chr(o - 0xFEE0)          # 全角英数 → 半角
        elif 0xFF61 <= o <= 0xFF9F:
            ch = unicodedata.normalize('NFKC', ch)   # 半角カナ → 全角
        ch = CHAR_MAP.get(ch, ch)
        out.append(ch)
    return ''.join(out)


def to_euc(s):
    """EUC-JP に。表せない字は〓にして、その字を返す"""
    bad = []
    b = bytearray()
    for ch in s:
        try:
            b += ch.encode('euc_jp')
        except UnicodeEncodeError:
            bad.append(ch)
            b += '〓'.encode('euc_jp')
    for x in (0x8E, 0x8F):   # 半角カナ・補助漢字は DLL が描けない
        if x in b:
            pass
    return bytes(b), bad


def is_wide(ch):
    return ord(ch) >= 0x80


NO_BREAK_BEFORE = set('、。，．・：；？！ー」』）〕］｝〉》】…―〜ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ々')
NO_BREAK_AFTER = set('「『（〔［｛〈《【')


_KATA = re.compile('[ァ-ヺー・]')


def soft_spaces(s, min_len=4, max_len=18):
    """全角の字が続く所に、文節の切れ目で半角空白を入れる（表示では詰めて描かれる）"""
    global _budoux
    if _budoux is None:
        import budoux
        _budoux = budoux.load_default_japanese_parser()
    out = []
    # 全角の連なりごとに処理
    for m in re.finditer(r'[^\x00-\x7f]+|[\x00-\x7f]+', s):
        run = m.group(0)
        if not is_wide(run[0]) or len(run) <= max_len // 2:
            out.append(run)
            continue
        phrases = _budoux.parse(run)
        # 短すぎる文節は前とまとめる、長すぎるものは割る
        chunks = []
        for p in phrases:
            if chunks and (len(chunks[-1]) < min_len or len(p) < 2):
                chunks[-1] += p
            else:
                chunks.append(p)
        final = []
        for c in chunks:
            while len(c) > max_len:
                cut = max_len
                # 禁則と、カタカナ語の途中（「ワー ム」のような割れ）を避ける
                while cut > 4 and (c[cut] in NO_BREAK_BEFORE or c[cut - 1] in NO_BREAK_AFTER
                                   or (_KATA.match(c[cut - 1]) and _KATA.match(c[cut]))):
                    cut -= 1
                if cut <= 4:
                    cut = max_len
                final.append(c[:cut])
                c = c[cut:]
            final.append(c)
        # 区切りの前後の字の決まりを確かめる
        res = final[0]
        for c in final[1:]:
            if c[0] in NO_BREAK_BEFORE or res[-1] in NO_BREAK_AFTER:
                res += c
            else:
                res += ' ' + c
        out.append(res)
    return ''.join(out)


def width(s):
    return sum(2 if ord(ch) >= 0x80 else 1 for ch in s)
