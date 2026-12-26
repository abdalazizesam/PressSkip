// PressSkip: presses one controller button (or key) every N seconds.
#ifndef UNICODE
#define UNICODE
#endif
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shellapi.h>
#include <softpub.h>
#include <wintrust.h>
#include "lang.h"

typedef struct { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; } XREPORT;
#define VIGEM_OK 0x20000000u
#define VIGEM_NO_BUS 0xE0000001u
static void *(*v_alloc)(void);
static unsigned (*v_connect)(void *);
static void (*v_disconnect)(void *), (*v_free)(void *), (*v_tfree)(void *);
static void *(*v_x360)(void);
static unsigned (*v_add)(void *, void *), (*v_remove)(void *, void *);
static unsigned (*v_update)(void *, void *, XREPORT);
static unsigned (*v_index)(void *, void *, ULONG *);

static const struct { const wchar_t *name; WORD pad; WORD scan; } ACT[] = {
    {L"A  /  \u2715", 0x1000, 0}, {L"B  /  \u25CB", 0x2000, 0},
    {L"X  /  \u25A1", 0x4000, 0}, {L"Y  /  \u25B3", 0x8000, 0},
    {L"Start  /  Options", 0x0010, 0},
    {L"Enter", 0, 0x1C}, {L"Space", 0, 0x39}, {L"Esc", 0, 0x01},
};
static const struct { const wchar_t *name; int ms; } EVERY[] = {
    {L"0.5", 500}, {L"1", 1000}, {L"1.5", 1500}, {L"2", 2000}, {L"3", 3000}, {L"5", 5000}, {L"10", 10000},
};
#define N(a) ((int)(sizeof(a) / sizeof(*(a))))
enum { ID_ACT = 101, ID_EVERY, ID_GO, ID_LANG, WM_INSTALLED = WM_APP + 1, WM_PRESSED, WM_FAILED, WM_RELANG };
#define HOLD_MS 100

static HWND wnd, cbAct, cbEvery, cbLang, btn, status;
static HFONT font, fontBig;
static HANDLE stopEv, worker;
static volatile LONG action, period;
static void *client, *pad;
static BOOL installing, asking;
static int lang;
static int hotkey, scale = 96;
static const wchar_t *T(int id) { return LANGS[lang].t[id] ? LANGS[lang].t[id] : LANGS[0].t[id]; }
// Starts every line right-to-left in RTL languages, so "F8" and full stops land on the correct side.
static wchar_t *dir(const wchar_t *in, wchar_t *out) {
    wchar_t *o = out;
    if (LANGS[lang].rtl) *o++ = 0x202B;
    for (; *in; in++) {
        *o++ = *in;
        if (*in == L'\n' && LANGS[lang].rtl) *o++ = 0x202B;
    }
    *o = 0;
    return out;
}
static int S(int v) { return MulDiv(v, scale, 96); }

static BOOL extract(int id, const wchar_t *name, wchar_t *path) {
    wchar_t dir[MAX_PATH];
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH - 60)) return FALSE;
    lstrcatW(dir, L"\\PressSkip");
    CreateDirectoryW(dir, NULL);
    wsprintfW(path, L"%s\\%s", dir, name);
    HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!r) return FALSE;
    DWORD size = SizeofResource(NULL, r), done = 0;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = WriteFile(f, LockResource(LoadResource(NULL, r)), size, &done, NULL) && done == size;
    CloseHandle(f);
    return ok;
}

static BOOL loadClient(void) {
    static HMODULE m;
    wchar_t p[MAX_PATH];
    if (m) return TRUE;
    if (!extract(10, L"ViGEmClient.dll", p)) return FALSE;
    HMODULE h = LoadLibraryW(p);
    if (!h) return FALSE;
#define G(v, n) if (!((v) = (void *)GetProcAddress(h, n))) return FALSE
    G(v_alloc, "vigem_alloc"); G(v_connect, "vigem_connect"); G(v_disconnect, "vigem_disconnect");
    G(v_free, "vigem_free"); G(v_x360, "vigem_target_x360_alloc"); G(v_add, "vigem_target_add");
    G(v_remove, "vigem_target_remove"); G(v_tfree, "vigem_target_free");
    G(v_update, "vigem_target_x360_update"); G(v_index, "vigem_target_x360_get_user_index");
    m = h;
    return TRUE;
}

// Plugs in the virtual controller; it stays plugged until the app closes.
static unsigned plug(void) {
    if (pad) return VIGEM_OK;
    if (!loadClient()) return 1;
    void *c = v_alloc();
    if (!c) return 1;
    unsigned e = v_connect(c);
    if (e != VIGEM_OK) { v_free(c); return e; }
    void *t = v_x360();
    e = v_add(c, t);
    if (e != VIGEM_OK) { v_tfree(t); v_disconnect(c); v_free(c); return e; }
    client = c; pad = t;
    return VIGEM_OK;
}
static void unplug(void) {
    if (!pad) return;
    v_remove(client, pad); v_tfree(pad); v_disconnect(client); v_free(client);
    pad = client = NULL;
}

static BOOL trusted(const wchar_t *path) {
    GUID g = WINTRUST_ACTION_GENERIC_VERIFY_V2;
    WINTRUST_FILE_INFO f = {sizeof f, path, NULL, NULL};
    WINTRUST_DATA d = {0};
    d.cbStruct = sizeof d; d.dwUIChoice = WTD_UI_NONE; d.fdwRevocationChecks = WTD_REVOKE_NONE;
    d.dwUnionChoice = WTD_CHOICE_FILE; d.pFile = &f; d.dwStateAction = WTD_STATEACTION_VERIFY;
    LONG r = WinVerifyTrust(NULL, &g, &d);
    d.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(NULL, &g, &d);
    return r == 0;
}

static DWORD WINAPI installThread(void *u) {
    (void)u;
    wchar_t p[MAX_PATH], args[MAX_PATH + 40];
    DWORD code = 1;
    SYSTEM_INFO si;
    GetNativeSystemInfo(&si);
    BOOL x64 = si.wProcessorArchitecture == PROCESSOR_ARCHITECTURE_AMD64;
    if (si.wProcessorArchitecture != 12 /* ARM64 */ &&
        extract(x64 ? 11 : 12, L"ViGEmBusSetup.msi", p) && trusted(p)) {
        wsprintfW(args, L"/i \"%s\" /passive /norestart", p);
        SHELLEXECUTEINFOW s = {0};
        s.cbSize = sizeof s;
        s.fMask = SEE_MASK_NOCLOSEPROCESS; s.lpVerb = L"runas"; s.lpFile = L"msiexec.exe";
        s.lpParameters = args; s.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&s) && s.hProcess) {
            WaitForSingleObject(s.hProcess, INFINITE);
            GetExitCodeProcess(s.hProcess, &code);
            CloseHandle(s.hProcess);
            Sleep(1500);
        }
    }
    PostMessageW(wnd, WM_INSTALLED, code, 0);
    return 0;
}

static void key(WORD scan, BOOL up) {
    INPUT i = {0};
    i.type = INPUT_KEYBOARD; i.ki.wScan = scan; i.ki.wVk = MapVirtualKeyW(scan, MAPVK_VSC_TO_VK);
    i.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    SendInput(1, &i, sizeof i);
}

static DWORD WINAPI pressThread(void *u) {
    (void)u;
    LONG count = 0;
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    for (;;) {
        int a = action;
        BOOL sent = TRUE;
        XREPORT r = {0};
        if (ACT[a].pad) {
            r.buttons = ACT[a].pad;
            if (v_update(client, pad, r) != VIGEM_OK) { PostMessageW(wnd, WM_FAILED, 0, 0); break; }
        } else if (GetForegroundWindow() == wnd) sent = FALSE;   // never type into ourselves
        else key(ACT[a].scan, FALSE);
        BOOL stop = WaitForSingleObject(stopEv, HOLD_MS) == WAIT_OBJECT_0;
        if (ACT[a].pad) { r.buttons = 0; v_update(client, pad, r); }
        else if (sent) key(ACT[a].scan, TRUE);
        if (sent) PostMessageW(wnd, WM_PRESSED, ++count, 0);
        if (stop || WaitForSingleObject(stopEv, period - HOLD_MS) == WAIT_OBJECT_0) break;
    }
    SetThreadExecutionState(ES_CONTINUOUS);
    return 0;
}

static void say(const wchar_t *t) { wchar_t b[600]; SetWindowTextW(status, dir(t, b)); }
static void idle(void) {
    wchar_t b[300];
    if (hotkey) wsprintfW(b, T(T_IDLE), hotkey - VK_F1 + 1);
    else lstrcpyW(b, T(T_IDLE_NOKEY));
    say(b);
}
static void face(void) {
    SetWindowTextW(btn, T(worker ? T_STOP : T_START));
    InvalidateRect(btn, NULL, TRUE);
    SetWindowTextW(wnd, worker ? L"PressSkip \u25B6" : L"PressSkip");
}
static void halt(void) {
    if (!worker) return;
    SetEvent(stopEv);
    WaitForSingleObject(worker, 3000);
    CloseHandle(worker);
    worker = NULL;
    face();
    MessageBeep(MB_ICONHAND);
    idle();
}
static void go(void) {
    if (worker || installing || asking) return;
    if (ACT[action].pad) {
        unsigned e = plug();
        if (e == VIGEM_NO_BUS) {
            SetForegroundWindow(wnd);
            wchar_t q[600];
            asking = TRUE;
            int yes = MessageBoxW(wnd, dir(T(T_ASK), q), L"PressSkip", MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND |
                                  (LANGS[lang].rtl ? MB_RTLREADING | MB_RIGHT : 0));
            asking = FALSE;
            if (yes != IDYES) return;
            installing = TRUE;
            EnableWindow(btn, FALSE);
            EnableWindow(cbLang, FALSE);
            say(T(T_INSTALLING));
            CloseHandle(CreateThread(NULL, 0, installThread, NULL, 0, NULL));
            return;
        }
        if (e != VIGEM_OK) {
            wchar_t b[300];
            wsprintfW(b, T(T_PAD_ERROR), e);
            say(b);
            return;
        }
    }
    ResetEvent(stopEv);
    worker = CreateThread(NULL, 0, pressThread, NULL, 0, NULL);
    face();
    MessageBeep(MB_OK);
    say(ACT[action].pad ? L"..." : T(T_RUN_KEY));
}

static void save(void) {
    HKEY k;
    DWORD v[2] = {(DWORD)action, (DWORD)SendMessageW(cbEvery, CB_GETCURSEL, 0, 0)};
    if (!RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\PressSkip", 0, NULL, 0, KEY_WRITE, NULL, &k, NULL)) {
        RegSetValueExW(k, L"State", 0, REG_BINARY, (BYTE *)v, sizeof v);
        RegSetValueExW(k, L"Lang", 0, REG_SZ, (BYTE *)LANGS[lang].code, (lstrlenW(LANGS[lang].code) + 1) * sizeof(wchar_t));
        RegCloseKey(k);
    }
}

static HWND mk(const wchar_t *cls, const wchar_t *t, DWORD st, int x, int y, int w, int h, int id) {
    HWND c = CreateWindowExW(0, cls, t, WS_CHILD | WS_VISIBLE | st, S(x), S(y), S(w), S(h), wnd,
                             (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)font, 0);
    return c;
}

// (Re)creates every control in the current language and reading direction.
static void build(int act, int every) {
    wchar_t b[120], d[130];
    HWND c;
    while ((c = GetWindow(wnd, GW_CHILD))) DestroyWindow(c);
    LONG ex = GetWindowLongW(wnd, GWL_EXSTYLE) & ~WS_EX_LAYOUTRTL;
    SetWindowLongW(wnd, GWL_EXSTYLE, ex | (LANGS[lang].rtl ? WS_EX_LAYOUTRTL : 0));
    mk(L"STATIC", dir(T(T_PRESS), d), 0, 20, 22, 200, 24, 0);
    cbAct = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 20, 48, 340, 320, ID_ACT);
    mk(L"STATIC", dir(T(T_EVERY), d), 0, 20, 90, 340, 24, 0);
    cbEvery = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 20, 116, 340, 320, ID_EVERY);
    btn = mk(L"BUTTON", T(T_START), BS_OWNERDRAW | WS_TABSTOP, 20, 164, 340, 64, ID_GO);
    status = mk(L"STATIC", L"", SS_CENTER | SS_NOPREFIX, 10, 240, 360, 50, 0);
    cbLang = mk(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, 235, 12, 125, 400, ID_LANG);
    for (int i = 0; i < N(ACT); i++) {
        wsprintfW(b, L"%s:  %s", T(ACT[i].pad ? T_PAD : T_KEY), ACT[i].name);
        SendMessageW(cbAct, CB_ADDSTRING, 0, (LPARAM)dir(b, d));
    }
    for (int i = 0; i < N(EVERY); i++) {
        wsprintfW(b, L"%s %s", EVERY[i].name, T(T_SEC));
        SendMessageW(cbEvery, CB_ADDSTRING, 0, (LPARAM)dir(b, d));
    }
    for (int i = 0; i < N(LANGS); i++) SendMessageW(cbLang, CB_ADDSTRING, 0, (LPARAM)LANGS[i].name);
    SendMessageW(cbAct, CB_SETCURSEL, act, 0);
    SendMessageW(cbEvery, CB_SETCURSEL, every, 0);
    SendMessageW(cbLang, CB_SETCURSEL, lang, 0);
    face();
    idle();
    InvalidateRect(wnd, NULL, TRUE);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        wnd = h;
        DWORD v[2] = {0, 1}, n = sizeof v;
        if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\PressSkip", L"State", RRF_RT_REG_BINARY, NULL, v, &n) ||
            n != sizeof v || v[0] >= (DWORD)N(ACT) || v[1] >= (DWORD)N(EVERY)) { v[0] = 0; v[1] = 1; }
        wchar_t code[8];
        n = sizeof code;
        if (!RegGetValueW(HKEY_CURRENT_USER, L"Software\\PressSkip", L"Lang", RRF_RT_REG_SZ, NULL, code, &n))
            for (int i = 0; i < N(LANGS); i++) if (!lstrcmpW(code, LANGS[i].code)) lang = i;
        action = v[0]; period = EVERY[v[1]].ms;
        for (int k = VK_F8; k <= VK_F11 && !hotkey; k++)
            if (RegisterHotKey(h, 1, MOD_NOREPEAT, k)) hotkey = k;
        build(v[0], v[1]);
        if (ACT[action].pad) plug();    // so games see it from the start, if the driver is there
        return 0;
    }
    case WM_HOTKEY: worker ? halt() : go(); return 0;
    case WM_COMMAND:
        if (LOWORD(w) == ID_GO && HIWORD(w) == BN_CLICKED) worker ? halt() : go();
        if (HIWORD(w) == CBN_SELCHANGE && LOWORD(w) == ID_LANG) {
            halt();
            PostMessageW(h, WM_RELANG, SendMessageW(cbLang, CB_GETCURSEL, 0, 0), 0);
        } else if (HIWORD(w) == CBN_SELCHANGE) {
            halt();
            action = (LONG)SendMessageW(cbAct, CB_GETCURSEL, 0, 0);
            period = EVERY[SendMessageW(cbEvery, CB_GETCURSEL, 0, 0)].ms;
            save();
        }
        return 0;
    case WM_RELANG:     // posted, because the language box cannot be destroyed inside its own message
        lang = (int)w;
        build(action, (int)SendMessageW(cbEvery, CB_GETCURSEL, 0, 0));
        save();
        SetFocus(cbLang);
        return 0;
    case WM_PRESSED: if (worker) {
        wchar_t b[200];
        ULONG i = 0;
        int len = wsprintfW(b, T(T_COUNT), (int)w);
        if (ACT[action].pad && v_index(client, pad, &i) == VIGEM_OK && i > 0) {
            b[len++] = L'\n';
            wsprintfW(b + len, T(T_SLOT), (int)i + 1);
        }
        say(b);
        return 0;
    } return 0;
    case WM_FAILED:
        halt(); unplug();
        say(T(T_LOST));
        return 0;
    case WM_INSTALLED:
        installing = FALSE;
        EnableWindow(btn, TRUE);
        EnableWindow(cbLang, TRUE);
        if (plug() == VIGEM_OK) say(T(T_INST_OK));
        else if (w == 0 || w == 3010) say(T(T_INST_REBOOT));
        else say(T(T_INST_FAIL));
        return 0;
    case WM_DRAWITEM: {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)l;
        COLORREF c = installing ? RGB(130, 130, 130) : worker ? RGB(196, 43, 43) : RGB(24, 128, 68);
        if (d->itemState & ODS_SELECTED) c = RGB(GetRValue(c) * 4 / 5, GetGValue(c) * 4 / 5, GetBValue(c) * 4 / 5);
        HBRUSH b = CreateSolidBrush(c);
        FillRect(d->hDC, &d->rcItem, b);
        DeleteObject(b);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, RGB(255, 255, 255));
        SelectObject(d->hDC, fontBig);
        DrawTextW(d->hDC, T(worker ? T_STOP : T_START), -1, &d->rcItem, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (d->itemState & ODS_FOCUS) {
            RECT r = d->rcItem;
            InflateRect(&r, -S(4), -S(4));
            DrawFocusRect(d->hDC, &r);
        }
        return TRUE;
    }
    case WM_CTLCOLORSTATIC:
        SetBkColor((HDC)w, RGB(255, 255, 255));
        return (LRESULT)GetStockObject(WHITE_BRUSH);
    case WM_CLOSE: if (!installing) DestroyWindow(h); return 0;
    case WM_DESTROY: halt(); unplug(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE in, HINSTANCE p, LPWSTR c, int show) {
    (void)p; (void)c;
    CreateMutexW(NULL, FALSE, L"PressSkip.single");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND o = FindWindowW(L"PressSkipWnd", NULL);
        if (o) { ShowWindow(o, SW_RESTORE); SetForegroundWindow(o); }
        return 0;
    }
    HDC dc = GetDC(NULL);
    scale = GetDeviceCaps(dc, LOGPIXELSY);
    ReleaseDC(NULL, dc);
    font = CreateFontW(-S(16), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    fontBig = CreateFontW(-S(26), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    stopEv = CreateEventW(NULL, TRUE, FALSE, NULL);
    WNDCLASSW wc = {0};
    wc.lpfnWndProc = proc; wc.hInstance = in; wc.lpszClassName = L"PressSkipWnd";
    wc.hbrBackground = GetStockObject(WHITE_BRUSH);
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.hIcon = LoadIconW(in, MAKEINTRESOURCEW(1));
    RegisterClassW(&wc);
    DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT r = {0, 0, S(380), S(300)};
    AdjustWindowRectEx(&r, st, FALSE, 0);
    HWND h = CreateWindowExW(0, L"PressSkipWnd", L"PressSkip", st, CW_USEDEFAULT, CW_USEDEFAULT,
                             r.right - r.left, r.bottom - r.top, NULL, NULL, in, NULL);
    ShowWindow(h, show);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0)
        if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
