/* ===================== ゲームパッド（XInput） =====================
 * コントローラーの入力を SDL のキー入力にしてゲームへ送る。
 *  左スティック・十字キー : 8 方向に移動（テンキーの 1〜9）
 *  LB を押している間      : 文字選び（十字キー上下で 1 字ずつ、左右で 5 字ずつ、A で送る）
 *                           画面の右上に選んでいる字を出す。メニューの [a] [b] … を選ぶのに使う
 *  そのほかのボタン        : SOTWJP\pad.ini の [pad] で変えられる（1 文字ならその字、
 *                           return esc tab space up down left right pageup pagedown f1〜f12 などはキー）
 *  確認の [y/n] が画面に出ているとき : A が y、B が n
 * ゲームの窓が前面のときだけ読む。
 */
typedef struct {
    WORD wButtons;
    BYTE bLeftTrigger, bRightTrigger;
    SHORT sThumbLX, sThumbLY, sThumbRX, sThumbRY;
} XPAD;
typedef struct { DWORD dwPacketNumber; XPAD Gamepad; } XSTATE;
typedef DWORD (WINAPI *XInputGetState_fn)(DWORD, XSTATE *);
static XInputGetState_fn p_XInputGetState;

#define XB_UP 0x0001
#define XB_DOWN 0x0002
#define XB_LEFT 0x0004
#define XB_RIGHT 0x0008
#define XB_START 0x0010
#define XB_BACK 0x0020
#define XB_LS 0x0040
#define XB_RS 0x0080
#define XB_LB 0x0100
#define XB_RB 0x0200
#define XB_A 0x1000
#define XB_B 0x2000
#define XB_X 0x4000
#define XB_Y 0x8000

/* ボタンの割り当て（pad.ini の名前、既定） */
enum { PB_A, PB_B, PB_X, PB_Y, PB_RB, PB_LT, PB_RT, PB_BACK, PB_START, PB_LS, PB_RS, PB_RLEFT, PB_RRIGHT, PB_RUP, PB_RDOWN, PB_N };
static const char *pb_name[PB_N] = { "A", "B", "X", "Y", "RB", "LT", "RT", "Back", "Start", "LS", "RS", "RStickLeft", "RStickRight", "RStickUp", "RStickDown" };
static const char *pb_def[PB_N] = { "return", "esc", ",", "i", "x", "<", ">", "M", "?", "5", "f", ",", ".", "pageup", "pagedown" };
static char pb_val[PB_N][32];

static volatile int g_dial_on;      /* 文字選びの小窓を出している */
static volatile int g_dial_idx;
static const char DIAL_CHARS[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789*-+=!?#$@<>,.;:/_";

#ifdef SOTWJP_TEST
static volatile WORD g_fake_buttons;
static volatile SHORT g_fake_lx, g_fake_ly;
static volatile DWORD g_fake_until;
#endif

static void push_key(int sym, int mod);
static void push_text(const char *s);
static int key_sym(const char *n);

static void send_value(const char *v)
{
    if (!v[0]) return;
    if (!v[1]) { push_text(v); return; }
    push_key(key_sym(v), 0);
}

/* 画面を描き直させる（ゲームはこの窓のイベントで画面を出し直す） */
static void push_redraw(void)
{
    u8 ev[64];
    if (!p_PushEvent) return;
    memset(ev, 0, sizeof ev);
    *(u32 *)ev = 0x200;            /* SDL_WINDOWEVENT */
    *(u32 *)(ev + 4) = GetTickCount();
    ev[12] = 12;                   /* SDL_WINDOWEVENT_FOCUS_GAINED */
    p_PushEvent(ev);
}

static int pad_game_in_front(void)
{
    DWORD pid = 0;
    HWND f = GetForegroundWindow();
    if (!f) return 0;
    GetWindowThreadProcessId(f, &pid);
    return pid == GetCurrentProcessId();
}

/* 押し続けたときの繰り返し */
typedef struct { int held; DWORD next; } REP;
static int rep_fire(REP *r, int now_on, DWORD t)
{
    if (!now_on) { r->held = 0; return 0; }
    if (!r->held) { r->held = 1; r->next = t + 280; return 1; }
    if ((int)(t - r->next) >= 0) { r->next = t + 110; return 1; }
    return 0;
}

static int stick_dir(SHORT x, SHORT y)
{
    /* テンキーの方向（0 = なし）。斜めは 22.5〜67.5 度 */
    const int dz = 12000;
    double ax = x, ay = y, a;
    if (ax * ax + ay * ay < (double)dz * dz) return 0;
    a = atan2(ay, ax) * 180.0 / 3.14159265358979;
    if (a < 0) a += 360.0;
    if (a < 22.5 || a >= 337.5) return 6;
    if (a < 67.5) return 9;
    if (a < 112.5) return 8;
    if (a < 157.5) return 7;
    if (a < 202.5) return 4;
    if (a < 247.5) return 1;
    if (a < 292.5) return 2;
    return 3;
}

static DWORD WINAPI pad_thread(LPVOID arg)
{
    XSTATE st, prev;
    REP rdir = { 0, 0 }, rdial = { 0, 0 };
    int prev_dir = 0, prev_dial_dir = 0, prev_lt = 0, prev_rt = 0, prev_rs[4] = { 0, 0, 0, 0 };
    (void)arg;
    memset(&prev, 0, sizeof prev);
    for (;;) {
        DWORD t = GetTickCount(), r = 1;
        WORD b, nb;
        int dir, lt, rt, i, rs[4];
        Sleep(16);
        memset(&st, 0, sizeof st);
        if (p_XInputGetState) {
            for (i = 0; i < 4 && r; i++) r = p_XInputGetState(i, &st);
        }
#ifdef SOTWJP_TEST
        if ((int)(g_fake_until - t) > 0) {
            r = 0;
            st.Gamepad.wButtons = g_fake_buttons;
            st.Gamepad.sThumbLX = g_fake_lx;
            st.Gamepad.sThumbLY = g_fake_ly;
        } else
#endif
        if (r != 0 || !pad_game_in_front()) {
            if (g_dial_on) { g_dial_on = 0; push_redraw(); }
            memset(&prev, 0, sizeof prev);
            prev_dir = 0; rdir.held = 0; rdial.held = 0;
            continue;
        }
        b = st.Gamepad.wButtons;
        nb = b & ~prev.Gamepad.wButtons;     /* 押した瞬間 */
        /* 十字キーとスティックを 1 つの方向に */
        dir = 0;
        {
            int up = !!(b & XB_UP), dn = !!(b & XB_DOWN), lf = !!(b & XB_LEFT), rg = !!(b & XB_RIGHT);
            if (up && lf) dir = 7; else if (up && rg) dir = 9; else if (dn && lf) dir = 1; else if (dn && rg) dir = 3;
            else if (up) dir = 8; else if (dn) dir = 2; else if (lf) dir = 4; else if (rg) dir = 6;
        }
        if (!dir) dir = stick_dir(st.Gamepad.sThumbLX, st.Gamepad.sThumbLY);

        if (b & XB_LB) {
            /* 文字選び */
            int n = (int)strlen(DIAL_CHARS);
            if (!g_dial_on) { g_dial_on = 1; push_redraw(); }
            if (dir != prev_dial_dir) rdial.held = 0;
            if (rep_fire(&rdial, dir == 8 || dir == 2 || dir == 4 || dir == 6, t)) {
                int step = dir == 8 ? -1 : dir == 2 ? 1 : dir == 4 ? -5 : 5;
                g_dial_idx = ((g_dial_idx + step) % n + n) % n;
                push_redraw();
            }
            prev_dial_dir = dir;
            if (nb & XB_A) {
                char c[2] = { DIAL_CHARS[g_dial_idx], 0 };
                push_text(c);
            }
            if (nb & XB_B) { g_dial_on = 0; push_redraw(); }
            rdir.held = 0;
            prev_dir = 0;
        } else {
            if (g_dial_on) { g_dial_on = 0; push_redraw(); }
            prev_dial_dir = 0;
            if (dir != prev_dir) rdir.held = 0;
            if (rep_fire(&rdir, dir != 0, t)) {
                char c[2] = { (char)('0' + dir), 0 };
                push_text(c);
            }
            prev_dir = dir;
            if (nb & XB_A) send_value(g_yn ? "y" : pb_val[PB_A]);   /* [y/n] の時は y / n */
            if (nb & XB_B) send_value(g_yn ? "n" : pb_val[PB_B]);
            if (nb & XB_X) send_value(pb_val[PB_X]);
            if (nb & XB_Y) send_value(pb_val[PB_Y]);
            if (nb & XB_RB) send_value(pb_val[PB_RB]);
            if (nb & XB_BACK) send_value(pb_val[PB_BACK]);
            if (nb & XB_START) send_value(pb_val[PB_START]);
            if (nb & XB_LS) send_value(pb_val[PB_LS]);
            if (nb & XB_RS) send_value(pb_val[PB_RS]);
            lt = st.Gamepad.bLeftTrigger > 100;
            rt = st.Gamepad.bRightTrigger > 100;
            if (lt && !prev_lt) send_value(pb_val[PB_LT]);
            if (rt && !prev_rt) send_value(pb_val[PB_RT]);
            prev_lt = lt; prev_rt = rt;
            rs[0] = st.Gamepad.sThumbRX < -20000;
            rs[1] = st.Gamepad.sThumbRX > 20000;
            rs[2] = st.Gamepad.sThumbRY > 20000;
            rs[3] = st.Gamepad.sThumbRY < -20000;
            for (i = 0; i < 4; i++) {
                if (rs[i] && !prev_rs[i]) send_value(pb_val[PB_RLEFT + i]);
                prev_rs[i] = rs[i];
            }
        }
        prev = st;
    }
    return 0;
}

static void pad_start(void)
{
    static const char *dlls[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    WCHAR ini[MAX_PATH], key[32], val[32];
    HMODULE x = NULL;
    int i;
    lstrcpyW(ini, g_jpdir); lstrcatW(ini, L"\\pad.ini");
    if (GetPrivateProfileIntW(L"pad", L"enable", 1, ini) == 0) return;
    for (i = 0; i < PB_N; i++) {
        WCHAR def[32];
        MultiByteToWideChar(CP_ACP, 0, pb_name[i], -1, key, 32);
        MultiByteToWideChar(CP_ACP, 0, pb_def[i], -1, def, 32);
        GetPrivateProfileStringW(L"pad", key, def, val, 32, ini);
        WideCharToMultiByte(CP_ACP, 0, val, -1, pb_val[i], 32, NULL, NULL);
    }
    for (i = 0; i < 3 && !x; i++) x = LoadLibraryA(dlls[i]);
    if (x) p_XInputGetState = (XInputGetState_fn)GetProcAddress(x, "XInputGetState");
#ifndef SOTWJP_TEST
    if (!p_XInputGetState) return;
#endif
    CreateThread(NULL, 0, pad_thread, NULL, 0, NULL);
}

/* ---- 文字選びの小窓（画面を出す直前に窓へ直接描く） ---- */
typedef int (__cdecl *SetRenderDrawColor_fn)(SDL_Renderer *, u8, u8, u8, u8);
typedef int (__cdecl *RenderFillRect_fn)(SDL_Renderer *, const SDL_Rect *);
static SetRenderDrawColor_fn p_SetRenderDrawColor;
static RenderFillRect_fn p_RenderFillRect;

static void overlay_text(SDL_Renderer *ren, int x, int y, const char *utf8, u8 r, u8 g, u8 b)
{
    WCHAR w[64];
    char e[128];
    int n, i;
    n = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, 64);
    if (!n) return;
    n = WideCharToMultiByte(20932, 0, w, -1, e, sizeof e, NULL, NULL);
    if (!n || !g_font_tex) return;
    for (i = 0; e[i]; i++) {
        int c = (u8)e[i];
        if (IS_EUC(c) && IS_EUC((u8)e[i + 1])) {
            g_col_r = r; g_col_g = g; g_col_b = b;
            draw_wide(ren, c, (u8)e[i + 1], x, y);
            x += g_cw * 2;
            i++;
        } else {
            SDL_Rect s, d;
            s.w = g_cw; s.h = g_ch;
            s.x = (c % g_per_line) * g_cw;
            s.y = (c / g_per_line) * g_ch;
            d.x = x; d.y = y; d.w = g_cw; d.h = g_ch;
            o_SetTextureColorMod(g_font_tex, r, g, b);
            o_RenderCopy(ren, g_font_tex, &s, &d);
            x += g_cw;
        }
    }
}

static void draw_dial(SDL_Renderer *ren)
{
    u8 sr = g_col_r, sg = g_col_g, sb = g_col_b;
    SDL_Rect box;
    char cur[8];
    int cols = 26, x;
    if (!g_dial_on || !g_font_tex || g_target) return;
    if (!p_SetRenderDrawColor || !p_RenderFillRect) return;
    x = 1280 - cols * g_cw;
    box.x = x - 4; box.y = 0; box.w = cols * g_cw + 4; box.h = g_ch * 2 + 4;
    p_SetRenderDrawColor(ren, 20, 20, 60, 255);
    p_RenderFillRect(ren, &box);
    _snprintf(cur, sizeof cur, "[%c]", DIAL_CHARS[g_dial_idx]);
    overlay_text(ren, x, 2, "文字を選ぶ ", 200, 200, 200);
    overlay_text(ren, x + 11 * g_cw, 2, cur, 255, 255, 80);
    overlay_text(ren, x, 2 + g_ch, "十字:選ぶ A:送る B:やめる", 160, 160, 160);
    g_col_r = sr; g_col_g = sg; g_col_b = sb;
    o_SetTextureColorMod(g_font_tex, sr, sg, sb);
}
