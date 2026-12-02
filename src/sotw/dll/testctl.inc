/* 試験用：SOTWJP\cmd.txt の命令を SDL のイベントにしてゲームへ送る
 *   text <文字列>      1 字ずつ SDL_TEXTINPUT
 *   key <名前|数> [shift|ctrl]   SDL_KEYDOWN（return esc bs tab space up down left right f1..f12 など）
 *   wait <ms>
 * 1 行ずつ処理し、終わったら cmd.txt を消す */

static DWORD WINAPI ctl_thread(LPVOID a)
{
    WCHAR path[MAX_PATH];
    (void)a;
    lstrcpyW(path, g_jpdir); lstrcatW(path, L"\\cmd.txt");
    for (;;) {
        HANDLE h;
        char buf[8192];
        DWORD n = 0;
        char *line, *next;
        Sleep(50);
        h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        ReadFile(h, buf, sizeof buf - 1, &n, NULL);
        CloseHandle(h);
        buf[n] = 0;
        if (!n || buf[n - 1] != '\n') continue;   /* 書きかけ */
        DeleteFileW(path);
        for (line = buf; line && *line; line = next) {
            char *e;
            next = strchr(line, '\n');
            if (next) *next++ = 0;
            e = line + strlen(line);
            while (e > line && (e[-1] == '\r')) *--e = 0;
            if (!strncmp(line, "text ", 5)) {
                const char *s = line + 5;
                for (; *s; s++) { char c[2] = { *s, 0 }; push_text(c); Sleep(30); }
            } else if (!strncmp(line, "key ", 4)) {
                char name[64] = { 0 }, mod[16] = { 0 };
                int m = 0;
                sscanf(line + 4, "%63s %15s", name, mod);
                if (!_stricmp(mod, "shift")) m = 0x0001;
                else if (!_stricmp(mod, "ctrl")) m = 0x0040;
                push_key(key_sym(name), m);
                Sleep(30);
            } else if (!strncmp(line, "pad ", 4)) {
                unsigned bt = 0; int lx = 0, ly = 0, ms = 300;
                sscanf(line + 4, "%x %d %d %d", &bt, &lx, &ly, &ms);
                g_fake_buttons = (WORD)bt; g_fake_lx = (SHORT)lx; g_fake_ly = (SHORT)ly;
                g_fake_until = GetTickCount() + ms;
                Sleep(ms + 50);
            } else if (!strncmp(line, "wait ", 5)) {
                Sleep(atoi(line + 5));
            }
        }
        LOG("命令を処理した");
    }
    return 0;
}

static void ctl_start(void)
{
    CreateThread(NULL, 0, ctl_thread, NULL, 0, NULL);
}
