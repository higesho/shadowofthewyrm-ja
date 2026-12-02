/*
 * Shadow of the Wyrm 日本語化 winmm.dll（代理）
 *
 *  - SDL2.dll が読む winmm.dll として入り、本物（System32）へ転送する
 *  - sotw.exe の取り込み表（IAT）を書き換える
 *      CreateFileW/A : 読み込みのとき SOTWJP\<同じ相対パス> があればそちらを開く
 *      IMG_Load / SDL_CreateTextureFromSurface : 字の絵（assets/fonts/*.png）の texture を覚える
 *      SDL_RenderCopy : 字の絵から 1 字ずつ描くところで EUC-JP の 2 バイトを全角 1 字として描く
 *      SDL_SetWindowTitle / SDL_CreateWindow : 窓の題を EUC-JP から UTF-8 に
 *      SDL_StartTextInput : IME を切る（キーがそのままゲームに届くように）
 *  - 全角の字と字の間の半角空白 1 つは「折り返し用の印」とみなして描かず、
 *    その行のあとの字を 1 桁ずつ左へ寄せる
 *
 * MIT License
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <imm.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

typedef unsigned char u8;
typedef unsigned int u32;

/* ---- SDL の最小限の型 ---- */
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { u32 flags; void *format; int w, h; } SDL_Surface;
typedef void SDL_Renderer;
typedef void SDL_Texture;
typedef void SDL_Window;

#define SDL_PIXELFORMAT_ARGB8888 0x16362004u
#define SDL_TEXTUREACCESS_STATIC 0
#define SDL_BLENDMODE_BLEND 1

typedef int (__cdecl *RenderCopy_fn)(SDL_Renderer *, SDL_Texture *, const SDL_Rect *, const SDL_Rect *);
typedef int (__cdecl *SetTextureColorMod_fn)(SDL_Texture *, u8, u8, u8);
typedef SDL_Texture *(__cdecl *CreateTextureFromSurface_fn)(SDL_Renderer *, SDL_Surface *);
typedef int (__cdecl *SetRenderTarget_fn)(SDL_Renderer *, SDL_Texture *);
typedef void (__cdecl *DestroyTexture_fn)(SDL_Texture *);
typedef SDL_Surface *(__cdecl *IMG_Load_fn)(const char *);
typedef void (__cdecl *SetWindowTitle_fn)(SDL_Window *, const char *);
typedef SDL_Window *(__cdecl *CreateWindow_fn)(const char *, int, int, int, int, u32);
typedef void (__cdecl *StartTextInput_fn)(void);
typedef int (__cdecl *SetWindowFullscreen_fn)(SDL_Window *, u32);
typedef SDL_Texture *(__cdecl *CreateTexture_fn)(SDL_Renderer *, u32, int, int, int);
typedef int (__cdecl *UpdateTexture_fn)(SDL_Texture *, const SDL_Rect *, const void *, int);
typedef int (__cdecl *SetTextureBlendMode_fn)(SDL_Texture *, int);
typedef int (__cdecl *PushEvent_fn)(void *);
typedef HANDLE (WINAPI *CreateFileW_fn)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE (WINAPI *CreateFileA_fn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);

static RenderCopy_fn o_RenderCopy;
static SetTextureColorMod_fn o_SetTextureColorMod;
static CreateTextureFromSurface_fn o_CreateTextureFromSurface;
static SetRenderTarget_fn o_SetRenderTarget;
static DestroyTexture_fn o_DestroyTexture;
static IMG_Load_fn o_IMG_Load;
static SetWindowTitle_fn o_SetWindowTitle;
static CreateWindow_fn o_CreateWindow;
static StartTextInput_fn o_StartTextInput;
static SetWindowFullscreen_fn o_SetWindowFullscreen;
static CreateTexture_fn p_CreateTexture;
static UpdateTexture_fn p_UpdateTexture;
static SetTextureBlendMode_fn p_SetTextureBlendMode;
static PushEvent_fn p_PushEvent;
static CreateFileW_fn o_CreateFileW, o_CreateFileW_x;
static CreateFileA_fn o_CreateFileA;

static WCHAR g_dir[MAX_PATH];     /* ゲームのフォルダ（末尾 \ なし） */
static WCHAR g_jpdir[MAX_PATH];   /* ...\SOTWJP */
static int g_test;                /* 試験用（SOTWJP_TEST が立っている） */
static int g_windowed;            /* 試験用：窓表示にする */

/* ===================== 記録 ===================== */
static void LOG(const char *fmt, ...)
{
    static int enabled = -1;
    char buf[1024];
    WCHAR path[MAX_PATH];
    HANDLE h;
    DWORD n;
    va_list ap;
    if (enabled < 0) {
        WCHAR t[8];
        enabled = GetEnvironmentVariableW(L"SOTWJP_LOG", t, 8) > 0 || g_test;
    }
    if (!enabled) return;
    va_start(ap, fmt);
    n = (DWORD)_vsnprintf(buf, sizeof buf - 3, fmt, ap);
    va_end(ap);
    if ((int)n < 0) n = sizeof buf - 3;
    buf[n++] = '\r'; buf[n++] = '\n';
    lstrcpyW(path, g_jpdir); lstrcatW(path, L"\\sotwjp.log");
    h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    WriteFile(h, buf, n, &n, NULL);
    CloseHandle(h);
}

/* ===================== IAT の書き換え ===================== */
static void *patch_iat(HMODULE m, const char *dll, const char *fn, void *repl)
{
    u8 *base = (u8 *)m;
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + dos->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    IMAGE_IMPORT_DESCRIPTOR *imp;
    if (!dd->VirtualAddress) return NULL;
    for (imp = (IMAGE_IMPORT_DESCRIPTOR *)(base + dd->VirtualAddress); imp->Name; imp++) {
        IMAGE_THUNK_DATA *oft, *ft;
        if (_stricmp((char *)(base + imp->Name), dll)) continue;
        oft = (IMAGE_THUNK_DATA *)(base + (imp->OriginalFirstThunk ? imp->OriginalFirstThunk : imp->FirstThunk));
        ft = (IMAGE_THUNK_DATA *)(base + imp->FirstThunk);
        for (; oft->u1.AddressOfData; oft++, ft++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            DWORD old;
            void *prev;
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            ibn = (IMAGE_IMPORT_BY_NAME *)(base + oft->u1.AddressOfData);
            if (strcmp((char *)ibn->Name, fn)) continue;
            prev = (void *)ft->u1.Function;
            VirtualProtect(&ft->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            ft->u1.Function = (ULONG_PTR)repl;
            VirtualProtect(&ft->u1.Function, sizeof(void *), old, &old);
            return prev;
        }
    }
    return NULL;
}

/* ===================== プログラムに直接書かれた文字列 =====================
 * exe の中の文字列 old（前が NUL の、まるごとの文字列）を指す push 命令を探し、
 * こちらの文字列 repl を指すように書き換える。見つかった数を返す。 */
static int patch_push_string(HMODULE m, const char *old, const char *repl)
{
    u8 *base = (u8 *)m;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_SECTION_HEADER *sec = IMAGE_FIRST_SECTION(nt);
    size_t len = strlen(old) + 1;
    u8 *text = NULL, *str = NULL;
    DWORD text_size = 0;
    int i, n = 0;
    for (i = 0; i < nt->FileHeader.NumberOfSections; i++) {
        u8 *s = base + sec[i].VirtualAddress;
        DWORD sz = sec[i].Misc.VirtualSize;
        if (sec[i].Characteristics & IMAGE_SCN_CNT_CODE) { text = s; text_size = sz; continue; }
        if (!str && !memcmp(sec[i].Name, ".rdata", 6)) {
            DWORD k;
            for (k = 1; k + len <= sz; k++)
                if (s[k - 1] == 0 && s[k] == (u8)old[0] && !memcmp(s + k, old, len)) { str = s + k; break; }
        }
    }
    if (!text || !str) return 0;
    for (i = 1; (DWORD)i + 4 <= text_size; i++) {
        if (text[i - 1] == 0x68 && *(u8 **)(text + i) == str) {
            DWORD o;
            VirtualProtect(text + i, 4, PAGE_EXECUTE_READWRITE, &o);
            *(const char **)(text + i) = repl;
            VirtualProtect(text + i, 4, o, &o);
            n++;
        }
    }
    return n;
}

/* ===================== ファイルの読み替え ===================== */
static int is_file(const WCHAR *p)
{
    DWORD a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* path がゲームのフォルダの中なら SOTWJP\ の同じ所にあるファイルを alt に返す */
static int redirect_path(const WCHAR *path, WCHAR *alt)
{
    WCHAR full[MAX_PATH * 2];
    DWORD n;
    size_t dl = wcslen(g_dir);
    WCHAR *p;
    if (!path || !*path || !g_jpdir[0]) return 0;
    n = GetFullPathNameW(path, MAX_PATH * 2, full, NULL);
    if (!n || n >= MAX_PATH * 2) return 0;
    for (p = full; *p; p++) if (*p == L'/') *p = L'\\';
    if (_wcsnicmp(full, g_dir, dl) || full[dl] != L'\\') return 0;
    if (!_wcsnicmp(full + dl + 1, L"SOTWJP\\", 7)) return 0;
    if (wcslen(g_jpdir) + wcslen(full + dl) + 1 >= MAX_PATH) return 0;
    lstrcpyW(alt, g_jpdir);
    lstrcatW(alt, full + dl);
    return is_file(alt);
}

static HANDLE WINAPI my_CreateFileW_impl(CreateFileW_fn orig, LPCWSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    WCHAR alt[MAX_PATH];
    if (disp == OPEN_EXISTING && !(acc & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA)) && redirect_path(name, alt)) {
        HANDLE h = orig(alt, acc, share, sa, disp, flags, tmpl);
        if (h != INVALID_HANDLE_VALUE) return h;
    }
    return orig(name, acc, share, sa, disp, flags, tmpl);
}
static HANDLE WINAPI my_CreateFileW(LPCWSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    return my_CreateFileW_impl(o_CreateFileW, name, acc, share, sa, disp, flags, tmpl);
}
static HANDLE WINAPI my_CreateFileW_x(LPCWSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    return my_CreateFileW_impl(o_CreateFileW_x, name, acc, share, sa, disp, flags, tmpl);
}
static HANDLE WINAPI my_CreateFileA(LPCSTR name, DWORD acc, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    WCHAR w[MAX_PATH], alt[MAX_PATH];
    if (name && disp == OPEN_EXISTING && !(acc & (GENERIC_WRITE | FILE_WRITE_DATA | FILE_APPEND_DATA))
        && MultiByteToWideChar(CP_ACP, 0, name, -1, w, MAX_PATH) && redirect_path(w, alt)) {
        HANDLE h = o_CreateFileW(alt, acc, share, sa, disp, flags, tmpl);
        if (h != INVALID_HANDLE_VALUE) return h;
    }
    return o_CreateFileA(name, acc, share, sa, disp, flags, tmpl);
}

/* ===================== 文字コード ===================== */
static int has_high(const char *s)
{
    for (; s && *s; s++) if ((u8)*s >= 0x80) return 1;
    return 0;
}
/* EUC-JP → UTF-8（結果は static） */
static const char *euc_to_utf8(const char *s)
{
    static char out[1024];
    WCHAR w[512];
    int n = MultiByteToWideChar(20932, 0, s, -1, w, 512);
    if (!n) return s;
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, sizeof out, NULL, NULL)) return s;
    return out;
}
static const char *window_title(const char *t)
{
    static char buf[1100];
    const char *u = (t && has_high(t)) ? euc_to_utf8(t) : (t ? t : "");
    if (!g_test) return u;
    _snprintf(buf, sizeof buf - 1, "%s [SOTWJP-TEST %lu]", u, GetCurrentProcessId());
    buf[sizeof buf - 1] = 0;
    return buf;
}

/* ===================== 全角の字の絵 ===================== */
#define ATLAS_W 2048
#define ATLAS_H 2048
static SDL_Renderer *g_atlas_ren;
static SDL_Texture *g_atlas;
static int g_cw = 16, g_ch = 24;       /* 半角 1 桁の大きさ */
static int g_slot_cols, g_slot_rows, g_slot_next;
static short g_slot_of[94 * 94];       /* 0 = まだ, n = 枠 n-1 */
static HDC g_dc;
static HBITMAP g_bmp;
static u32 *g_bits;
static HFONT g_font;
static int g_fx, g_fy;                 /* 描く位置の補正 */
static int g_gamma = 100;
static u32 *g_glyph_px;

static int CALLBACK font_exists_cb(const LOGFONTW *lf, const TEXTMETRICW *tm, DWORD type, LPARAM lp)
{
    (void)lf; (void)tm; (void)type;
    *(int *)lp = 1;
    return 0;
}
static int font_exists(const WCHAR *name)
{
    LOGFONTW lf;
    int found = 0;
    HDC dc = GetDC(NULL);
    memset(&lf, 0, sizeof lf);
    lf.lfCharSet = DEFAULT_CHARSET;
    lstrcpynW(lf.lfFaceName, name, LF_FACESIZE);
    EnumFontFamiliesExW(dc, &lf, font_exists_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, dc);
    return found;
}

static void setup_gdi(void)
{
    WCHAR ini[MAX_PATH], name[LF_FACESIZE], list[512], *p, *q;
    int size, weight, width;
    BITMAPINFO bi;
    if (g_dc) return;
    lstrcpyW(ini, g_jpdir); lstrcatW(ini, L"\\sotwjp.ini");
    GetPrivateProfileStringW(L"font", L"name", L"BIZ UDゴシック,MS ゴシック,Meiryo", list, 512, ini);
    size = GetPrivateProfileIntW(L"font", L"size", 23, ini);
    weight = GetPrivateProfileIntW(L"font", L"weight", 700, ini);
    width = GetPrivateProfileIntW(L"font", L"width", 13, ini);
    g_fx = GetPrivateProfileIntW(L"font", L"x", 0, ini);
    g_fy = GetPrivateProfileIntW(L"font", L"y", -1, ini);
    g_gamma = GetPrivateProfileIntW(L"font", L"gamma", 100, ini);
    name[0] = 0;
    for (p = list; *p; p = q) {
        WCHAR one[LF_FACESIZE];
        int len;
        q = wcschr(p, L',');
        len = q ? (int)(q - p) : (int)wcslen(p);
        if (len >= LF_FACESIZE) len = LF_FACESIZE - 1;
        memcpy(one, p, len * sizeof(WCHAR)); one[len] = 0;
        if (font_exists(one)) { lstrcpyW(name, one); break; }
        if (!q) break;
        q++;
    }
    if (!name[0]) lstrcpyW(name, L"MS Gothic");
    g_dc = CreateCompatibleDC(NULL);
    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = 64;
    bi.bmiHeader.biHeight = -64;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    g_bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, (void **)&g_bits, NULL, 0);
    SelectObject(g_dc, g_bmp);
    g_font = CreateFontW(-size, width, 0, 0, weight, 0, 0, 0, SHIFTJIS_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, name);
    SelectObject(g_dc, g_font);
    SetBkMode(g_dc, OPAQUE);
    SetBkColor(g_dc, RGB(0, 0, 0));
    SetTextColor(g_dc, RGB(255, 255, 255));
    {
        char u[LF_FACESIZE * 3];
        WideCharToMultiByte(CP_UTF8, 0, name, -1, u, sizeof u, NULL, NULL);
        LOG("字体 %s 大きさ %d 幅 %d 太さ %d", u, size, width, weight);
    }
}

static int ensure_atlas(SDL_Renderer *ren)
{
    if (g_atlas && g_atlas_ren == ren) return 1;
    if (!p_CreateTexture || !p_UpdateTexture) return 0;
    g_atlas = p_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, ATLAS_W, ATLAS_H);
    if (!g_atlas) { LOG("字の絵の texture を作れない"); return 0; }
    if (p_SetTextureBlendMode) p_SetTextureBlendMode(g_atlas, SDL_BLENDMODE_BLEND);
    g_atlas_ren = ren;
    g_slot_cols = ATLAS_W / (g_cw * 2);
    g_slot_rows = ATLAS_H / g_ch;
    g_slot_next = 0;
    memset(g_slot_of, 0, sizeof g_slot_of);
    if (!g_glyph_px) g_glyph_px = (u32 *)malloc(64 * 64 * 4);
    setup_gdi();
    return 1;
}

/* 枠の番号を返す（-1 は失敗） */
static int glyph_slot(int lead, int trail)
{
    int idx = (lead - 0xA1) * 94 + (trail - 0xA1);
    int slot, w = g_cw * 2, h = g_ch, x, y;
    char euc[3];
    WCHAR wc[2];
    SDL_Rect r;
    if (idx < 0 || idx >= 94 * 94) return -1;
    if (g_slot_of[idx]) return g_slot_of[idx] - 1;
    if (g_slot_next >= g_slot_cols * g_slot_rows) {   /* いっぱいなら最初から */
        memset(g_slot_of, 0, sizeof g_slot_of);
        g_slot_next = 0;
    }
    slot = g_slot_next++;
    euc[0] = (char)lead; euc[1] = (char)trail; euc[2] = 0;
    if (!MultiByteToWideChar(20932, 0, euc, 2, wc, 2)) wc[0] = L'？';
    memset(g_bits, 0, 64 * 64 * 4);
    {
        SIZE sz;
        GetTextExtentPoint32W(g_dc, wc, 1, &sz);
        TextOutW(g_dc, (w - sz.cx) / 2 + g_fx, (h - sz.cy) / 2 + g_fy, wc, 1);
    }
    GdiFlush();
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            u32 p = g_bits[y * 64 + x];
            int a = (int)((p >> 8) & 0xFF);
            if (g_gamma != 100 && a > 0 && a < 255)
                a = (int)(pow(a / 255.0, 100.0 / g_gamma) * 255.0 + 0.5);
            g_glyph_px[y * w + x] = ((u32)a << 24) | 0xFFFFFFu;
        }
    r.x = (slot % g_slot_cols) * w;
    r.y = (slot / g_slot_cols) * h;
    r.w = w; r.h = h;
    p_UpdateTexture(g_atlas, &r, g_glyph_px, w * 4);
    g_slot_of[idx] = (short)(slot + 1);
    return slot;
}

/* ===================== 字の描画の横取り ===================== */
static SDL_Surface *g_font_surf;
static SDL_Texture *g_font_tex;
static SDL_Texture *g_target;
static u8 g_col_r = 255, g_col_g = 255, g_col_b = 255;
static int g_per_line = 16;

static struct {
    SDL_Texture *tgt;
    int row, nextcol;
    int shift;          /* 寄せる桁数 */
    int lead;           /* 待っている 1 バイト目（0 = なし） */
    SDL_Rect lead_src, lead_dst;
    int prev_wide;      /* 直前が全角の 2 バイト目 */
    int pend_space;     /* 全角の後の空白を 1 つ見た */
    int punct;          /* 全角の後の半角の句読点（次が空白なら全角で描く） */
    SDL_Rect punct_src, punct_dst;
    u8 pr, pg, pb;
} rs;

/* 確認の促し「[y/n]」が画面に出ているか（パッドの A/B を y/n にする） */
static volatile LONG g_yn;
static int f_glyphs, f_yn, yn_len;
static void yn_put(int contiguous, int code)
{
    static const char pat[] = "[y/n]";
    if (!contiguous) yn_len = 0;
    if (code == (u8)pat[yn_len]) yn_len++;
    else yn_len = (code == '[') ? 1 : 0;
    if (yn_len == 5) { f_yn = 1; yn_len = 0; }
    f_glyphs = 1;
}

#define IS_EUC(c) ((c) >= 0xA1 && (c) <= 0xFE)
#ifdef SOTWJP_TEST
#include "drawlog.inc"
#endif

static void flush_lead(SDL_Renderer *ren)
{
    if (rs.lead) {
        o_RenderCopy(ren, g_font_tex, &rs.lead_src, &rs.lead_dst);
        rs.lead = 0;
    }
}

static void flush_punct(SDL_Renderer *ren)
{
    if (rs.punct && g_font_tex) {
        o_SetTextureColorMod(g_font_tex, rs.pr, rs.pg, rs.pb);
        o_RenderCopy(ren, g_font_tex, &rs.punct_src, &rs.punct_dst);
        o_SetTextureColorMod(g_font_tex, g_col_r, g_col_g, g_col_b);
    }
    rs.punct = 0;
}

static void flush_all(SDL_Renderer *ren)
{
    if (rs.lead) flush_lead(ren);
    if (rs.punct) flush_punct(ren);
}

/* 半角の句読点 → 全角（EUC-JP の 2 バイト目、1 バイト目は 0xA1） */
static int wide_punct(int c)
{
    switch (c) {
    case '.': return 0xA3;   /* 。 */
    case ',': return 0xA2;   /* 、 */
    case ';': return 0xA2;   /* 、 */
    case ':': return 0xA7;   /* ： */
    case '!': return 0xAA;   /* ！ */
    case '?': return 0xA9;   /* ？ */
    }
    return 0;
}

static void draw_wide(SDL_Renderer *ren, int lead, int trail, int x, int y)
{
    int slot;
    SDL_Rect s, d;
    if (!ensure_atlas(ren)) return;
    slot = glyph_slot(lead, trail);
    if (slot < 0) return;
    s.w = g_cw * 2; s.h = g_ch;
    s.x = (slot % g_slot_cols) * s.w;
    s.y = (slot / g_slot_cols) * s.h;
    d.x = x; d.y = y; d.w = s.w; d.h = s.h;
    o_SetTextureColorMod(g_atlas, g_col_r, g_col_g, g_col_b);
    o_RenderCopy(ren, g_atlas, &s, &d);
}

static int __cdecl my_RenderCopy(SDL_Renderer *ren, SDL_Texture *tex, const SDL_Rect *src, const SDL_Rect *dst)
{
    int code, row, col;
    SDL_Rect d;
    if (tex != g_font_tex || !g_font_tex || !src || !dst || src->w <= 0 || src->h <= 0) {
        if (tex != g_font_tex) { /* 字の途中で他の絵が来たら区切る */
            flush_all(ren);
            rs.tgt = NULL;
        }
        return o_RenderCopy(ren, tex, src, dst);
    }
    g_cw = src->w; g_ch = src->h;
    code = (src->y / src->h) * g_per_line + src->x / src->w;
    row = dst->y / src->h;
    col = dst->x / src->w;
#ifdef SOTWJP_TEST
    drawlog_put(row, col, code);
#endif
    yn_put(rs.tgt == g_target && rs.row == row && rs.nextcol == col, code);
    if (!(rs.tgt == g_target && rs.row == row && rs.nextcol == col)) {
        flush_all(ren);
        rs.shift = 0; rs.prev_wide = 0; rs.pend_space = 0;
    }
    rs.tgt = g_target; rs.row = row; rs.nextcol = col + 1;

    if (rs.punct) {
        if (code == ' ') {
            int t = wide_punct(rs.punct);
            rs.punct = 0;
            draw_wide(ren, 0xA1, t, rs.punct_dst.x, rs.punct_dst.y);
            rs.prev_wide = 1;
            return 0;
        }
        flush_punct(ren);
    }

    if (rs.lead) {
        if (IS_EUC(code)) {
            int lead = rs.lead;
            rs.lead = 0;
            draw_wide(ren, lead, code, rs.lead_dst.x, rs.lead_dst.y);
            rs.prev_wide = 1;
            return 0;
        }
        flush_lead(ren);
    }
    if (IS_EUC(code)) {
        if (rs.pend_space) rs.shift++;
        rs.pend_space = 0;
        rs.prev_wide = 0;
        rs.lead = code;
        rs.lead_src = *src;
        rs.lead_dst = *dst;
        rs.lead_dst.x -= rs.shift * src->w;
        return 0;
    }
    if (rs.prev_wide && wide_punct(code)) {
        /* 全角の後の半角の句読点：次が空白なら 2 桁を使って全角で描く */
        rs.punct = code;
        rs.punct_src = *src;
        rs.punct_dst = *dst;
        rs.punct_dst.x -= rs.shift * src->w;
        rs.pr = g_col_r; rs.pg = g_col_g; rs.pb = g_col_b;
        rs.prev_wide = 0;
        rs.pend_space = 0;
        return 0;
    }
    if (code == ' ' && rs.prev_wide) {
        /* 全角の後の空白：次も全角なら描かずに詰める（空白は描くものがない） */
        rs.pend_space = 1;
        rs.prev_wide = 0;
        return 0;
    }
    rs.pend_space = 0;
    rs.prev_wide = 0;
    if (!rs.shift) return o_RenderCopy(ren, tex, src, dst);
    d = *dst;
    d.x -= rs.shift * src->w;
    return o_RenderCopy(ren, tex, src, &d);
}

static int __cdecl my_SetTextureColorMod(SDL_Texture *t, u8 r, u8 g, u8 b)
{
    if (t == g_font_tex) { g_col_r = r; g_col_g = g; g_col_b = b; }
    return o_SetTextureColorMod(t, r, g, b);
}

static int __cdecl my_SetRenderTarget(SDL_Renderer *ren, SDL_Texture *t)
{
    if (t != g_target) flush_all(ren);
    g_target = t;
#ifdef SOTWJP_TEST
    g_target_dl = t;
#endif
    return o_SetRenderTarget(ren, t);
}

static void __cdecl my_DestroyTexture(SDL_Texture *t)
{
    if (t == g_font_tex) g_font_tex = NULL;
    if (t == g_atlas) { g_atlas = NULL; g_atlas_ren = NULL; }
    if (t == rs.tgt) rs.tgt = NULL;
    o_DestroyTexture(t);
}

static SDL_Surface *__cdecl my_IMG_Load(const char *file)
{
    SDL_Surface *s = o_IMG_Load(file);
    if (s && file && (strstr(file, "fonts") || strstr(file, "FONTS"))) {
        g_font_surf = s;
        if (g_cw > 0 && s->w >= g_cw) g_per_line = 16;
        LOG("字の絵 %s (%d x %d)", file, s->w, s->h);
    }
    return s;
}

static SDL_Texture *__cdecl my_CreateTextureFromSurface(SDL_Renderer *ren, SDL_Surface *s)
{
    SDL_Texture *t = o_CreateTextureFromSurface(ren, s);
    if (s && s == g_font_surf && t) {
        g_font_tex = t;
        if (g_atlas_ren != ren) { g_atlas = NULL; g_atlas_ren = NULL; }
    }
    return t;
}

/* ===================== キー送り・パッド ===================== */
#include "keys.inc"
#include "pad.inc"

typedef void (__cdecl *RenderPresent_fn)(SDL_Renderer *);
static RenderPresent_fn o_RenderPresent;
static void __cdecl my_RenderPresent(SDL_Renderer *r)
{
#ifdef SOTWJP_TEST
    drawlog_dump();
#endif
    if (f_glyphs) {   /* 字を描き直した時だけ判定し直す */
#ifdef SOTWJP_TEST
        if (g_yn != f_yn) LOG("y/n %d", f_yn);
#endif
        InterlockedExchange(&g_yn, f_yn);
    }
    f_glyphs = f_yn = 0;
    draw_dial(r);
    o_RenderPresent(r);
}

/* ===================== 窓 ===================== */
static HWND g_hwnd;
static BOOL CALLBACK find_wnd_cb(HWND h, LPARAM lp)
{
    DWORD pid;
    WCHAR cls[64];
    (void)lp;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    GetClassNameW(h, cls, 64);
    if (lstrcmpW(cls, L"SDL_app")) return TRUE;
    if (!IsWindowVisible(h)) return TRUE;
    g_hwnd = h;
    return FALSE;
}

static void __cdecl my_SetWindowTitle(SDL_Window *w, const char *t)
{
    o_SetWindowTitle(w, window_title(t));
}

static SDL_Window *__cdecl my_CreateWindow(const char *t, int x, int y, int w, int h, u32 flags)
{
    if (g_windowed) flags &= ~(0x00000001u | 0x00001000u);
    return o_CreateWindow(window_title(t), x, y, w, h, flags);
}

static int __cdecl my_SetWindowFullscreen(SDL_Window *w, u32 flags)
{
    if (g_windowed) flags = 0;
    return o_SetWindowFullscreen(w, flags);
}

static void __cdecl my_StartTextInput(void)
{
    o_StartTextInput();
    if (!g_hwnd || !IsWindow(g_hwnd)) { g_hwnd = NULL; EnumWindows(find_wnd_cb, 0); }
    if (g_hwnd) ImmAssociateContextEx(g_hwnd, NULL, 0);
}

#ifdef SOTWJP_TEST
#include "testctl.inc"
#endif

/* ===================== 取り付け ===================== */
#define HOOK(dll, name, var, fn) \
    do { *(void **)&var = patch_iat(m, dll, name, (void *)fn); if (!var) LOG("取り込みが見つからない %s", name); } while (0)

static void install(HINSTANCE self)
{
    HMODULE m = GetModuleHandleW(NULL), sdl, x;
    WCHAR *p, t[8];
    GetModuleFileNameW(self, g_dir, MAX_PATH);
    p = wcsrchr(g_dir, L'\\'); if (p) *p = 0;
    lstrcpyW(g_jpdir, g_dir); lstrcatW(g_jpdir, L"\\SOTWJP");
#ifdef SOTWJP_TEST
    g_test = GetEnvironmentVariableW(L"SOTWJP_TEST", t, 8) > 0;
    g_windowed = GetEnvironmentVariableW(L"SOTWJP_WINDOW", t, 8) > 0;
#else
    (void)t;
#endif
    {
        WCHAR exe[MAX_PATH];
        GetModuleFileNameW(m, exe, MAX_PATH);
        p = wcsrchr(exe, L'\\');
        if (!p || _wcsicmp(p + 1, L"sotw.exe")) return;   /* ゲーム以外では何もしない */
    }
    if (GetFileAttributesW(g_jpdir) == INVALID_FILE_ATTRIBUTES) return;
    sdl = GetModuleHandleW(L"SDL2.dll");
    if (sdl) {
        p_CreateTexture = (CreateTexture_fn)GetProcAddress(sdl, "SDL_CreateTexture");
        p_UpdateTexture = (UpdateTexture_fn)GetProcAddress(sdl, "SDL_UpdateTexture");
        p_SetTextureBlendMode = (SetTextureBlendMode_fn)GetProcAddress(sdl, "SDL_SetTextureBlendMode");
        p_PushEvent = (PushEvent_fn)GetProcAddress(sdl, "SDL_PushEvent");
        p_SetRenderDrawColor = (SetRenderDrawColor_fn)GetProcAddress(sdl, "SDL_SetRenderDrawColor");
        p_RenderFillRect = (RenderFillRect_fn)GetProcAddress(sdl, "SDL_RenderFillRect");
    }
    o_CreateFileW = (CreateFileW_fn)patch_iat(m, "KERNEL32.dll", "CreateFileW", (void *)my_CreateFileW);
    o_CreateFileA = (CreateFileA_fn)patch_iat(m, "KERNEL32.dll", "CreateFileA", (void *)my_CreateFileA);
    if (!o_CreateFileW) o_CreateFileW = CreateFileW;
    if (!o_CreateFileA) o_CreateFileA = CreateFileA;
    x = GetModuleHandleW(L"xerces-c_3_3.dll");
    if (x) {
        o_CreateFileW_x = (CreateFileW_fn)patch_iat(x, "KERNEL32.dll", "CreateFileW", (void *)my_CreateFileW_x);
        if (!o_CreateFileW_x) o_CreateFileW_x = CreateFileW;
    }
    HOOK("SDL2.dll", "SDL_RenderCopy", o_RenderCopy, my_RenderCopy);
    HOOK("SDL2.dll", "SDL_SetTextureColorMod", o_SetTextureColorMod, my_SetTextureColorMod);
    HOOK("SDL2.dll", "SDL_CreateTextureFromSurface", o_CreateTextureFromSurface, my_CreateTextureFromSurface);
    HOOK("SDL2.dll", "SDL_SetRenderTarget", o_SetRenderTarget, my_SetRenderTarget);
    HOOK("SDL2.dll", "SDL_DestroyTexture", o_DestroyTexture, my_DestroyTexture);
    HOOK("SDL2.dll", "SDL_SetWindowTitle", o_SetWindowTitle, my_SetWindowTitle);
    HOOK("SDL2.dll", "SDL_CreateWindow", o_CreateWindow, my_CreateWindow);
    HOOK("SDL2.dll", "SDL_StartTextInput", o_StartTextInput, my_StartTextInput);
    HOOK("SDL2.dll", "SDL_SetWindowFullscreen", o_SetWindowFullscreen, my_SetWindowFullscreen);
    HOOK("SDL2_image.dll", "IMG_Load", o_IMG_Load, my_IMG_Load);
    HOOK("SDL2.dll", "SDL_RenderPresent", o_RenderPresent, my_RenderPresent);
    /* 重さの単位（Weight::str の " lbs"）→「ポンド」（EUC-JP） */
    LOG("重さの単位 %d か所", patch_push_string(m, " lbs", "\xA5\xDD\xA5\xF3\xA5\xC9"));
    pad_start();
    LOG("取り付け完了 パッド %s", p_XInputGetState ? "あり" : "なし");
#ifdef SOTWJP_TEST
    if (g_test) ctl_start();
#endif
}

/* ===================== winmm の転送 ===================== */
#include "winmm_exports.h"
#define DECL(n) static FARPROC p_##n;
WINMM_FUNCS(DECL)
static void load_winmm(void)
{
    char path[MAX_PATH];
    HMODULE w;
    GetSystemDirectoryA(path, MAX_PATH);
    lstrcatA(path, "\\winmm.dll");
    w = LoadLibraryA(path);
    if (!w) return;
#define GETP(n) p_##n = GetProcAddress(w, #n);
    WINMM_FUNCS(GETP)
}
#define THUNK(n) __declspec(naked) void ex_##n(void) { __asm { jmp dword ptr [p_##n] } }
WINMM_FUNCS(THUNK)

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        load_winmm();
        install(h);
    }
    return TRUE;
}
