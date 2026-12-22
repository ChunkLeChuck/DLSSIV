// The options in the game's own Graphics tab (added in the KieranDevvs/DLSSIV fork, 2026-12-22): "DLSS Mode" and "DLSS Sharpness", ordinary rows of
// update\common\data\frontend_menus.xml (and the TLAD and TBoGT copies), put there by tools/add-menu-rows.py. The game draws and moves them like any other row and
// keeps their values in its preference array; this file reads the two values, applies them and saves them in DLSS-IV.cfg.
// The rows use two preferences the game names but never reads: PREF_FRAME_LIMITER (the mode, 0..4) and PREF_BASS (the
// sharpness, 0..100 for 0.00..1.00, a bar like View Distance), and the empty value list MENU_DISPLAY_EXTRA_0.
// DLSS-IV.cfg is the truth: a value changed while no menu is up is the game loading its settings, and is put back.
// The mode: RsDecideRenderSize reads ivtCfg.quality at every successful device Reset and the transport rebuilds after one, so
// a new mode needs a Reset and nothing else: the game's own Alt+Enter, there and back (FusionFix's Windowed option sends the
// same message). Included at the end of DLSS-IV.cpp.

static int* moPref[2] = {};             // the mode's and the sharpness's slot in the game's array; null = no menu rows
static int  moLast[2] = { -1, -1 };     // what each held after the last look
static ULONGLONG moMenuSince = 0;       // 0 = no menu up
static ULONGLONG moModeAt = 0;          // the last change: the switch waits until the player has stopped choosing
static bool moModeWaits = false;
static ULONGLONG moSharpAt = 0;         // the same for the sharpness: it applies at once, and is saved when the bar rests
static bool moSharpWaits = false;
static int  moStep = 0;                 // 0 idle, 1 Alt+Enter sent, 2 the second one due, 3 the second one sent
static ULONGLONG moStepAt = 0;
static LONG moResetsWas = 0;
enum { MO_SETTLE_MS = 900, MO_BACK_MS = 1500, MO_GIVEUP_MS = 6000, MO_LOAD_MS = 500 };

// One key's value in DLSS-IV.cfg, every other byte kept: a new file beside it, then moved over it.
static bool MoSaveKey(const char* key, const char* value)
{
    if (!ivtCfgPath[0]) return false;
    FILE* f = _fsopen(ivtCfgPath, "rb", _SH_DENYNO);
    if (!f) return false;
    fseek(f, 0, SEEK_END); const long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0 || n > 1024 * 1024) { fclose(f); return false; }
    std::string s((size_t)n, '\0');
    const bool rd = n == 0 || fread(&s[0], 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    if (!rd) return false;
    const size_t kl = strlen(key);
    bool done = false;
    for (size_t a = 0; a < s.size(); )
    {
        size_t e = s.find('\n', a); if (e == std::string::npos) e = s.size();
        size_t end = e; if (end > a && s[end - 1] == '\r') end--;
        size_t p = a; while (p < end && (s[p] == ' ' || s[p] == '\t')) p++;
        if (end - p > kl && _strnicmp(&s[p], key, kl) == 0)
        {
            size_t q = p + kl; while (q < end && (s[q] == ' ' || s[q] == '\t')) q++;
            if (q < end && s[q] == '=')
            {
                const std::string line = std::string(key) + "=" + value;
                s.replace(a, end - a, line);
                e = a + line.size() + (e - end);
                done = true;                       // every such line: the parser takes the last
            }
        }
        a = e + 1;
    }
    if (!done) { if (!s.empty() && s.back() != '\n') s += "\r\n"; s += std::string(key) + "=" + value + "\r\n"; }
    char tmp[MAX_PATH + 8] = {};
    _snprintf_s(tmp, sizeof(tmp), _TRUNCATE, "%s.new", ivtCfgPath);
    f = _fsopen(tmp, "wb", _SH_DENYWR);
    if (!f) return false;
    const bool wr = fwrite(s.data(), 1, s.size(), f) == s.size();
    const bool cl = fclose(f) == 0;
    if (!wr || !cl || !MoveFileExA(tmp, ivtCfgPath, MOVEFILE_REPLACE_EXISTING)) { DeleteFileA(tmp); return false; }
    return true;
}

// The two slots. The names' table {id, name} is read by the menu file's parser; the array is named by the loops that clear a
// range of it (FusionFix leaves both alone, and replaces the menu's own readers and writers). At least two loops must agree.
static void MenuOptionsFind()
{
    BYTE* s = nullptr; size_t n = 0;
    BYTE* const img = (BYTE*)GetModuleHandleA(nullptr);
    if (!img || !TextRange(&s, &n) || n < 32) return;
    const size_t imgSize = ((IMAGE_NT_HEADERS*)(img + ((IMAGE_DOS_HEADER*)img)->e_lfanew))->OptionalHeader.SizeOfImage;
    struct Name { int id; const char* name; };
    const Name* tab = nullptr; unsigned count = 0; int tabs = 0, loops = 0; bool agree = true;
    int* arr = nullptr;
    for (size_t i = 0; i + 32 <= n; i++)
    {
        const BYTE* p = s + i;
        if (p[0] == 0xFF && p[1] == 0x34 && p[2] == 0xFD && p[7] == 0x56 && p[8] == 0xE8 && p[13] == 0x83 && p[14] == 0xC4 && p[15] == 0x08
            && p[16] == 0x85 && p[17] == 0xC0 && p[18] == 0x0F && p[19] == 0x84 && p[24] == 0x47 && p[25] == 0x81 && p[26] == 0xFF)
        { tab = (const Name*)(*(const BYTE* const*)(p + 3) - 4); count = *(const unsigned*)(p + 27); tabs++; }
        else if (p[0] == 0xC7 && p[1] == 0x04 && p[2] == 0x85 && *(const unsigned*)(p + 7) == 0 && p[11] == 0x40 && p[12] == 0x3D
            && *(const unsigned*)(p + 13) == 0x88)
        { int* const a = *(int* const*)(p + 3); if (loops++ && a != arr) agree = false; arr = a; }
    }
    static const char* const want[2] = { "PREF_FRAME_LIMITER", "PREF_BASS" };
    int id[2] = { -1, -1 };
    const auto inside = [&](const void* a, size_t len) { return (const BYTE*)a >= img && (const BYTE*)a + len <= img + imgSize && IsReadable(a, len); };
    if (tabs == 1 && loops >= 2 && agree && count > 0 && count < 1024 && inside(tab, count * sizeof(Name)) && inside(arr, count * sizeof(int)))
        for (unsigned i = 0; i < count; i++)
            for (int k = 0; k < 2; k++)
                if (inside(tab[i].name, 24) && strcmp(tab[i].name, want[k]) == 0 && tab[i].id >= 0 && (unsigned)tab[i].id < count) id[k] = tab[i].id;
    if (id[0] < 0 || id[1] < 0)
    {
        LogRecord("  graphics tab: the game's preferences were not found (%d table(s), %d loop(s), %s): DLSS Mode and DLSS Sharpness do nothing",
            tabs, loops, agree ? "agreed" : "NOT agreed");
        return;
    }
    moPref[0] = arr + id[0]; moPref[1] = arr + id[1];
    LogRecord("  graphics tab: DLSS Mode is preference %d, DLSS Sharpness %d (array GTAIV.exe+0x%IX)", id[0], id[1], (size_t)((BYTE*)arr - img));
}

// ---- The Graphics tab scrolls ----
// The tab has room for MS_FIT rows above the game's "Resource Usage" line; more ran into it. The game keeps a "shown" byte for
// every row and closes the gap a hidden one leaves, its arrow keys walk through hidden rows, and its mouse skips them. So the
// rows outside a window of MS_FIT are hidden, and the window follows the selected row. Only the slider bars go by the plain row
// number: their start is moved up by the rows hidden above, for the drawing and for the mouse, and a hidden row's bar is left out.
// The game shows every row again whenever it fills the list, so the hiding is done right before the list's text is drawn.
// The mouse looks for its row before that, with every row marked shown again, so its own test asks for the window too.
// The number beside a View Distance bar goes by the row's name, and the sharpness row gets its own.
// Six places in the game's code are changed, all or none, each only where its exact bytes are found once.
enum { MS_FIT = 25, MS_SHOWN = 0x33E4, MS_SEL = 0x361C, MS_ROWS = 50 };
static int  msTop = 0, msEnd = 0x7FFFFFFF;      // the rows shown: msTop <= row < msEnd (the stub below reads both)
static float msY = 0.0f;                        // what the two slider sites read in place of the game's list start
static const float* msBaseY = nullptr; static const float* msRowH = nullptr;
static const int*   msScreen = nullptr;         // the open tab
static const BYTE*  msScreens = nullptr;        // 24 bytes a tab: {rows, count, capacity} here
static BYTE* const* msMenus = nullptr;          // the lists, by handle
static const int* msHandle = nullptr;           // the pause menu's
static int  (__cdecl* msSelected)(int) = nullptr;
static void (__cdecl* msDrawText)(int) = nullptr;
static bool (__cdecl* msShown)(int, int) = nullptr;
static void* msBarBack = nullptr;
static void* msNumBack = nullptr; static const int* msPrefs = nullptr;
static BYTE* msHidIn = nullptr; static bool msHid[MS_ROWS] = {};    // the rows hidden here, and in which list

// The slider loop's "mov al,[eax+ebx+15h] / cmp al,65h": esi is the row. A hidden row reads as kind 0, which has no bar.
static __declspec(naked) void MsBarStub()
{
    __asm
    {
        mov al, [eax + ebx + 15h]
        cmp esi, msTop
        jl  hidden
        cmp esi, msEnd
        jl  shown
    hidden:
        xor al, al
    shown:
        cmp al, 65h
        jmp msBarBack
    }
}

static void MsFrame(int menu)
{
    BYTE* const m = msMenus[menu];
    const int sel = msSelected(menu);
    const int scr = *msScreen;
    int rows = 0;
    if (m && (scr == 49 || scr == 62)) rows = (int)*(const unsigned short*)(msScreens + scr * 24 + 4) - 1;    // 49 Graphics, 62 the title menu's
    if (rows > MS_ROWS) rows = 0;
    const int most = rows > MS_FIT ? rows - MS_FIT : 0;
    int top = msTop;
    if (!most) top = 0;
    else if (sel >= top + MS_FIT - 1) { top = sel - MS_FIT + 2; if (top < 2) top = 2; }     // one row ahead of the selected one
    else if (sel <= top) { top = sel - 1; if (top < 2) top = 0; }       // never 1: "Video Mode" and the line with its value stay together
    if (top > most) top = most;
    if (top < 0) top = 0;
    msTop = top; msEnd = most ? top + MS_FIT : 0x7FFFFFFF;
    msY = *msBaseY - (float)top * *msRowH;
    if (m != msHidIn) { memset(msHid, 0, sizeof(msHid)); msHidIn = m; }
    if (!m) return;
    static int said = 0, saidTop = -1;
    if (most && top != saidTop && said < 12) { said++; saidTop = top; LogRecord("  graphics tab: rows %d to %d of %d shown (row %d selected)", top + 1, top + MS_FIT, rows, sel + 1); }
    for (int i = 0; i < MS_ROWS; i++)
    {
        const bool out = i < rows && (i < msTop || i >= msEnd);
        if (out && m[MS_SHOWN + i]) { m[MS_SHOWN + i] = 0; msHid[i] = true; }
        else if (!out && msHid[i]) { m[MS_SHOWN + i] = 1; msHid[i] = false; }
    }
}
// In place of the call that draws a list's text; the slider bars are drawn right after it.
static void __cdecl MsDrawText(int menu)
{
    if (menu >= 0 && menu < 3 && menu == *msHandle) MsFrame(menu);
    msDrawText(menu);
}

// In place of the mouse's "is this row shown": a row outside the window takes no room and cannot be pointed at.
static bool __cdecl MsShown(int menu, int row)
{
    if (menu == *msHandle && (*msScreen == 49 || *msScreen == 62) && (row < msTop || row >= msEnd)) return false;
    return msShown(menu, row);
}
// In place of "mov eax,[edi*4+prefs] / inc eax": edi is 0 for a row whose name the game does not know, which is only ours.
static __declspec(naked) void MsNumStub()
{
    __asm
    {
        mov eax, msPrefs
        test edi, edi
        jz  ours
        mov eax, [eax + edi * 4]
        inc eax
        jmp msNumBack
    ours:
        mov eax, dword ptr [moPref + 4]
        test eax, eax
        jz  none
        mov eax, [eax]
    none:
        jmp msNumBack
    }
}

static bool MsWrite(void* at, const void* b, size_t n)
{
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    memcpy(at, b, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return true;
}
static BYTE* MsOnce(BYTE* s, size_t n, const BYTE* b, const char* mask)
{
    const size_t len = strlen(mask); BYTE* at = nullptr;
    for (size_t i = 0; i + len <= n; i++)
    {
        size_t j = 0; while (j < len && (mask[j] != 'x' || s[i + j] == b[j])) j++;
        if (j == len) { if (at) return nullptr; at = s + i; }
    }
    return at;
}
static void MenuScrollInstall()
{
    BYTE* s = nullptr; size_t n = 0;
    if (!TextRange(&s, &n) || n < 256) return;
    static const BYTE pDraw[] = { 0xF3,0x0F,0x10,0x05,0,0,0,0, 0xF3,0x0F,0x58,0x05,0,0,0,0, 0xF3,0x0F,0x11,0x44,0x24,0x14, 0xE8,0,0,0,0, 0x83,0xC4,0x04,0x83,0xF8,0x20 };
    static const BYTE pMouse[] = { 0xF3,0x0F,0x10,0x1D,0,0,0,0, 0x0F,0x2F,0xC2, 0xF3,0x0F,0x11,0x4C,0x24,0x2C, 0xF3,0x0F,0x10,0x0D,0,0,0,0 };
    static const BYTE pBar[] = { 0x3B,0xF1, 0x0F,0x8D,0,0,0,0, 0x8B,0x80,0,0,0,0, 0x8A,0x44,0x18,0x15, 0x3C,0x65, 0x74 };
    static const BYTE pText[] = { 0x8B,0x44,0x24,0x04, 0xFF,0x34,0x85,0,0,0,0, 0xE8,0,0,0,0, 0x83,0xC4,0x04, 0xE9 };
    static const BYTE pHover[] = { 0x53, 0x57, 0xE8,0,0,0,0, 0x83,0xC4,0x08, 0x84,0xC0, 0x74,0x35, 0x8B,0x04,0xBD };
    static const BYTE pNum[] = { 0x8B,0x04,0xBD,0,0,0,0, 0x40, 0x50, 0x68 };
    BYTE* const h = MsOnce(s, n, pHover, "xxx????xxxxxxxxxx");
    BYTE* const u = MsOnce(s, n, pNum,   "xxx????xxx");
    BYTE* const t = MsOnce(s, n, pText,  "xxxxxxx????x????xxxx");
    BYTE* const v = t ? t + 24 + *(int*)(t + 20) : nullptr;     // the slider bars' function, which holds d
    BYTE* const d = MsOnce(s, n, pDraw,  "xxxx????xxxx????xxxxxxx????xxxxxx");
    BYTE* const q = MsOnce(s, n, pMouse, "xxxx????xxxxxxxxxxxxx????");
    BYTE* const b = MsOnce(s, n, pBar,   "xxxx????xx????xxxxxxx");
    BYTE* f = d ? d + 27 + *(int*)(d + 23) : nullptr;       // the call's target: the selected row of a list
    const bool ok = d && q && b && t && h && u && v < d && d - v < 0x200 && b - s > 0x2A && b[-0x2A] == 0xA1
        && *(BYTE**)(d + 4) == *(BYTE**)(q + 4) && *(BYTE**)(d + 12) == *(BYTE**)(q + 21)
        && f >= s && f + 0x24 <= s + n && f[9] == 0x8B && f[10] == 0x0C && f[11] == 0x85 && f[0x1D] == 0x8B && f[0x1E] == 0x81 && *(int*)(f + 0x1F) == MS_SEL
        && IsReadable(*(void**)(t + 7), 4) && IsReadable(*(void**)(d + 12), 4) && IsReadable(*(void**)(d + 4), 4) && IsReadable(*(void**)(f + 12), 4)
        && IsReadable(*(void**)(b - 0x29), 4) && IsReadable(*(BYTE**)(b + 10) , 73 * 24);
    if (!ok) { LogRecord("  graphics tab: its list code was not found (%d %d %d %d %d %d): it does not scroll", h != nullptr, u != nullptr, t != nullptr, d != nullptr, q != nullptr, b != nullptr); return; }
    msRowH = *(const float**)(d + 4); msBaseY = *(const float**)(d + 12);
    msScreen = *(const int**)(b - 0x29); msScreens = *(const BYTE**)(b + 10);
    msMenus = *(BYTE***)(f + 12); msSelected = (int(__cdecl*)(int))f;
    msHandle = *(const int**)(t + 7); msDrawText = (void(__cdecl*)(int))(t + 16 + *(int*)(t + 12));
    msShown = (bool(__cdecl*)(int, int))(h + 7 + *(int*)(h + 3));
    msPrefs = *(const int**)(u + 3); msNumBack = u + 8;
    msY = *msBaseY; msBarBack = b + 20;
    const float* const y = &msY;
    BYTE jmp[6] = { 0xE9, 0, 0, 0, 0, 0x90 };
    *(int*)(jmp + 1) = (int)((BYTE*)&MsBarStub - (b + 19));
    const int call = (int)((BYTE*)&MsDrawText - (t + 16));
    const int hov = (int)((BYTE*)&MsShown - (h + 7));
    BYTE num[8] = { 0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90 };
    *(int*)(num + 1) = (int)((BYTE*)&MsNumStub - (u + 5));
    const bool wrote = MsWrite(h + 3, &hov, 4) && MsWrite(u, num, 8) && MsWrite(d + 12, &y, 4) && MsWrite(q + 21, &y, 4) && MsWrite(b + 14, jmp, 6) && MsWrite(t + 12, &call, 4);
    LogRecord(wrote ? "  graphics tab: scrolls, %d rows at a time" : "  graphics tab: its list code could not be changed (%d rows)", (int)MS_FIT);
}

// Where the window stands: a frame or a client area of another size would put the mouse beside the picture.
static void MoLogWindow(const char* when)
{
    RECT w = {}, k = {}; POINT o = {};
    if (!hdrGameWnd || !GetWindowRect(hdrGameWnd, &w) || !GetClientRect(hdrGameWnd, &k) || !ClientToScreen(hdrGameWnd, &o)) return;
    LogRecord("  graphics tab: %s, window %ld,%ld %ldx%ld, picture at %ld,%ld %ldx%ld, style 0x%08lX", when, w.left, w.top, w.right - w.left, w.bottom - w.top,
        o.x, o.y, k.right, k.bottom, (unsigned long)GetWindowLongA(hdrGameWnd, GWL_STYLE));
}
static void MoAltEnter() { if (hdrGameWnd) PostMessageA(hdrGameWnd, WM_SYSKEYDOWN, VK_RETURN, 0); }

// The switch, one step a frame.
static void MoStep(ULONGLONG now)
{
    const bool reset = statDeviceResets != moResetsWas;
    if (moStep == 0)
    {
        if (!moModeWaits || now - moModeAt < MO_SETTLE_MS) return;
        moModeWaits = false;
        if (ivtCfg.quality == moRunQuality && ivtCfg.custom == moRunCustom) return;     // back where it was
        LogRecord("  graphics tab: mode %d -> %d: the game's own Alt+Enter, there and back", moRunQuality, ivtCfg.quality);
        MoLogWindow("before the switch");
        moResetsWas = statDeviceResets;
        MoAltEnter(); moStep = 1; moStepAt = now;
    }
    else if (moStep == 1)
    {
        if (reset) { moStep = 2; moStepAt = now; }
        else if (now - moStepAt > MO_GIVEUP_MS) { LogRecord("  graphics tab: Alt+Enter gave no reset: the mode is saved and starts with the next reset or launch"); moStep = 0; }
    }
    else if (moStep == 2)
    {
        if (now - moStepAt < MO_BACK_MS) return;
        moResetsWas = statDeviceResets;
        MoAltEnter(); moStep = 3; moStepAt = now;
    }
    else if (reset) { MoLogWindow("the switch is done"); moStep = 0; }
    else if (now - moStepAt > MO_GIVEUP_MS) { LogRecord("  graphics tab: the second Alt+Enter gave no reset"); moStep = 0; }
}

static void MoApply(int k, int v, ULONGLONG now)
{
    char t[16] = {};
    bool ok = true;
    if (k == 0)
    {
        ivtCfg.quality = v;
        _snprintf_s(t, sizeof(t), _TRUNCATE, "%d", v);
        ok = MoSaveKey("quality", t);
        if (ivtCfg.custom) { ivtCfg.custom = 0; ok = MoSaveKey("custom", "0") && ok; }
        moModeAt = now; moModeWaits = true;
    }
    else
    {
        const float f = (float)v / 100.0f;
        ivtCfg.sharpness = f;
        shpCon = powf(2.0f, -((1.0f - f) * 2.0f));      // DlssIvTransport.h's live path, the same two lines
        shpOn  = shpBuilt && f > 0.0f;
        moSharpAt = now; moSharpWaits = true;
        return;
    }
    LogRecord("  graphics tab: quality = %s%s", t, ok ? "" : " (NOT saved: the cfg could not be written)");
}

static void MoSaveSharpness(ULONGLONG now)
{
    if (!moSharpWaits || now - moSharpAt < MO_LOAD_MS) return;
    moSharpWaits = false;
    char t[16] = {};
    _snprintf_s(t, sizeof(t), _TRUNCATE, "%.2f", (double)ivtCfg.sharpness);
    const bool ok = MoSaveKey("sharpness", t);
    LogRecord("  graphics tab: sharpness = %s%s", t, ok ? "" : " (NOT saved: the cfg could not be written)");
}

// Every frame, at its end (hkEndScene).
static __declspec(noinline) void MenuOptionsFrame()
{
    if (!moPref[0]) return;
    const ULONGLONG now = GetTickCount64();
    if (!GameMenuUp()) moMenuSince = 0; else if (!moMenuSince) moMenuSince = now;
    const bool choosing = moMenuSince && now - moMenuSince >= MO_LOAD_MS;
    for (int k = 0; k < 2; k++)
    {
        const float sh = ivtCfg.sharpness < 0.0f ? 0.0f : ivtCfg.sharpness > 1.0f ? 1.0f : ivtCfg.sharpness;
        const int have = k == 0 ? ivtCfg.quality : (int)(sh * 100.0f + 0.5f), top = k == 0 ? 4 : 100;
        const int v = *moPref[k];
        if (v != have)
        {
            if (choosing && moLast[k] == have && v >= 0 && v <= top) MoApply(k, v, now);
            else *moPref[k] = have;
        }
        moLast[k] = *moPref[k];
    }
    MoSaveSharpness(now);
    if (!ivtFailed && !dead) MoStep(now);
}
