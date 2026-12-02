/* 試験用：描いた字を行ごとに覚え、画面を出すとき英語らしい行を SOTWJP\drawn.txt に書く
   （SOTWJP_DRAWLOG があるときだけ）。未訳の洗い出し用 */
#define DL_ROWS 32
#define DL_COLS 128
#define DL_TGTS 8
static int g_drawlog = -1;
static void *dl_tgt[DL_TGTS];
static char dl_grid[DL_TGTS][DL_ROWS][DL_COLS + 1];
static unsigned dl_seen[65536 / 32];
static SDL_Texture *g_target_dl;

static void drawlog_put(int row, int col, int code)
{
    int i;
    if (g_drawlog < 0) {
        WCHAR t[8];
        g_drawlog = GetEnvironmentVariableW(L"SOTWJP_DRAWLOG", t, 8) > 0;
    }
    if (!g_drawlog || row < 0 || row >= DL_ROWS || col < 0 || col >= DL_COLS) return;
    for (i = 0; i < DL_TGTS; i++) if (dl_tgt[i] == g_target_dl) break;
    if (i == DL_TGTS) {
        for (i = 0; i < DL_TGTS; i++) if (!dl_tgt[i]) break;
        if (i == DL_TGTS) i = 0;
        dl_tgt[i] = g_target_dl;
        memset(dl_grid[i], ' ', sizeof dl_grid[i]);
    }
    dl_grid[i][row][col] = (char)(code ? code : ' ');
}

static void drawlog_dump(void)
{
    int i, r;
    WCHAR path[MAX_PATH];
    HANDLE h = INVALID_HANDLE_VALUE;
    if (g_drawlog != 1) return;
    for (i = 0; i < DL_TGTS; i++) {
        if (!dl_tgt[i]) continue;
        for (r = 0; r < DL_ROWS; r++) {
            char line[DL_COLS + 1], *e;
            unsigned hsh = 2166136261u;
            int c, run = 0, eng = 0;
            const char *u;
            memcpy(line, dl_grid[i][r], DL_COLS);
            line[DL_COLS] = 0;
            for (c = 0; c < DL_COLS; c++) if (!line[c]) line[c] = ' ';
            e = line + DL_COLS;
            while (e > line && e[-1] == ' ') *--e = 0;
            for (c = 0; line[c]; c++) {
                if ((line[c] >= 'a' && line[c] <= 'z') || (line[c] >= 'A' && line[c] <= 'Z')) { if (++run >= 3) eng = 1; }
                else run = 0;
                hsh = (hsh ^ (u8)line[c]) * 16777619u;
            }
            if (!eng) continue;
            hsh &= 0xFFFF;
            if (dl_seen[hsh / 32] & (1u << (hsh % 32))) continue;
            dl_seen[hsh / 32] |= 1u << (hsh % 32);
            if (h == INVALID_HANDLE_VALUE) {
                lstrcpyW(path, g_jpdir); lstrcatW(path, L"\\drawn.txt");
                h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
                if (h == INVALID_HANDLE_VALUE) return;
            }
            u = has_high(line) ? euc_to_utf8(line) : line;
            {
                DWORD n;
                WriteFile(h, u, (DWORD)strlen(u), &n, NULL);
                WriteFile(h, "\r\n", 2, &n, NULL);
            }
        }
    }
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}
