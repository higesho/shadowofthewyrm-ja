/* SDL のキー入力を作ってゲームへ送る（パッドと試験の操作で使う） */

static void push_text(const char *s)
{
    u8 ev[64];
    if (!p_PushEvent) return;
    memset(ev, 0, sizeof ev);
    *(u32 *)ev = 0x303;            /* SDL_TEXTINPUT */
    *(u32 *)(ev + 4) = GetTickCount();
    lstrcpynA((char *)ev + 12, s, 32);
    p_PushEvent(ev);
}

static void push_key(int sym, int mod)
{
    u8 ev[64];
    if (!p_PushEvent) return;
    memset(ev, 0, sizeof ev);
    *(u32 *)ev = 0x300;            /* SDL_KEYDOWN */
    *(u32 *)(ev + 4) = GetTickCount();
    ev[12] = 1;                    /* pressed */
    *(int *)(ev + 20) = sym;
    *(unsigned short *)(ev + 24) = (unsigned short)mod;
    p_PushEvent(ev);
    *(u32 *)ev = 0x301;            /* SDL_KEYUP */
    ev[12] = 0;
    p_PushEvent(ev);
}

static int key_sym(const char *n)
{
    static const struct { const char *n; int s; } t[] = {
        {"return", 13}, {"enter", 13}, {"esc", 27}, {"escape", 27}, {"bs", 8}, {"backspace", 8},
        {"tab", 9}, {"space", 32}, {"right", 0x4000004F}, {"left", 0x40000050}, {"down", 0x40000051},
        {"up", 0x40000052}, {"pageup", 0x4000004B}, {"pagedown", 0x4000004E}, {"home", 0x4000004A},
        {"end", 0x4000004D}, {"kp1", 0x40000059}, {"kp2", 0x4000005A}, {"kp3", 0x4000005B},
        {"kp4", 0x4000005C}, {"kp5", 0x4000005D}, {"kp6", 0x4000005E}, {"kp7", 0x4000005F},
        {"kp8", 0x40000060}, {"kp9", 0x40000061},
    };
    int i;
    if (n[0] == 'f' && n[1] >= '1' && n[1] <= '9') return 0x4000003A + atoi(n + 1) - 1;
    for (i = 0; i < (int)(sizeof t / sizeof t[0]); i++) if (!_stricmp(t[i].n, n)) return t[i].s;
    if (n[0] && !n[1]) return (u8)n[0];
    return atoi(n);
}

