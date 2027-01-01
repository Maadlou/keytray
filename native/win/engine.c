// Events for the app, and everything it needs from Windows itself: hidden shortcuts, the app in front, the list of apps, the
// icon by the clock, recording a shortcut, the clipboard, light and dark, signing in. Actions are in act.c, agents in link.c.
#include "win.h"
#include <initguid.h>
#include <appmodel.h>
#include <knownfolders.h>
#include <propkeydef.h>
#include <math.h>
#include <propsys.h>
#include <shellapi.h>
#include <shlguid.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <wtsapi32.h>

// Text

wchar_t *kt_wide(const void *t, size_t n) {
    const int k = n ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t, (int)n, NULL, 0) : 0;
    wchar_t *w = calloc((size_t)k + 1, sizeof *w);
    if (!w) abort();
    if (k) MultiByteToWideChar(CP_UTF8, 0, t, (int)n, w, k);
    return w;
}
char *kt_utf8(const wchar_t *t) {
    const int k = WideCharToMultiByte(CP_UTF8, 0, t, -1, NULL, 0, NULL, NULL);
    char *s = calloc((size_t)k + 1, 1);
    if (!s) abort();
    if (k) WideCharToMultiByte(CP_UTF8, 0, t, -1, s, k, NULL, NULL);
    return s;
}
// Copies text out for Blood. Its length, or 0 when it doesn't fit.
static uint64_t give(const wchar_t *t, uint8_t *out, size_t n) {
    char *s = kt_utf8(t);
    size_t len = strlen(s);
    if (len <= n) memcpy(out, s, len); else len = 0;
    free(s);
    return len;
}

// Events

enum { LARGEST_EVENT = 1 << 20, WM_BLOOD_WAKE = WM_APP + 1 };
typedef struct event { struct event *next; size_t n; char text[]; } event;
static SRWLOCK lock = SRWLOCK_INIT;
static event *first, **last = &first;
static DWORD main_thread;

static BOOL CALLBACK wake(HWND w, LPARAM x) { (void)x; PostMessageW(w, WM_BLOOD_WAKE, 0, 0); return TRUE; }
void kt_post(const char *kind, const void *text, size_t n) {
    const size_t k = strlen(kind), all = k + (text && n ? n + 1 : 0);
    event *e = all <= LARGEST_EVENT ? malloc(sizeof *e + all) : NULL;
    if (!e) return;
    e->next = NULL;
    e->n = all;
    memcpy(e->text, kind, k);
    if (all > k) { e->text[k] = ' '; memcpy(e->text + k + 1, text, n); }
    AcquireSRWLockExclusive(&lock);
    *last = e;
    last = &e->next;
    ReleaseSRWLockExclusive(&lock);
    // Blood can't watch for anything but window messages on Windows. It looks for events after this one of its own.
    if (main_thread) EnumThreadWindows(main_thread, wake, 0);
}
void kt_post_text(const char *kind, const wchar_t *text) {
    char *s = kt_utf8(text);
    kt_post(kind, s, strlen(s));
    free(s);
}
void kt_failed(const wchar_t *format, ...) {
    wchar_t t[1024];
    va_list v;
    va_start(v, format);
    if (_vsnwprintf_s(t, ARRAYSIZE(t), _TRUNCATE, format, v)) kt_post_text("failed", t);
    va_end(v);
}
bool kt_waiting(void) {
    AcquireSRWLockShared(&lock);
    const bool yes = first;
    ReleaseSRWLockShared(&lock);
    return yes;
}
uint64_t kt_next(uint8_t *out, size_t n) {
    for (;;) {
        AcquireSRWLockExclusive(&lock);
        event *e = first;
        if (e && !(first = e->next)) last = &first;
        ReleaseSRWLockExclusive(&lock);
        if (!e) return 0;
        const size_t k = e->n;
        if (k <= n) memcpy(out, e->text, k);
        free(e);
        if (k <= n) return k;
    }
}

// Hidden shortcuts, all on the engine's own thread, which has a window nobody sees

enum { MOST = 128, WM_TRIGGERS = WM_APP + 10, WM_LET_GO, WM_MENU_TEXT, WM_RECORD, WM_TRAY, TIMER_KEYS = 1, TIMER_THEME };
static HWND window;
static struct { uint32_t code, id; UINT vk; bool down; } hot[MOST];
static size_t hot_n;
static _Atomic uint32_t held_modifiers;

uint32_t kt_held_modifiers(void) { return held_modifiers; }
static void hot_changed(size_t i, bool down) {
    if (hot[i].down == down) return;
    hot[i].down = down;
    uint32_t m = 0;
    bool any = false;
    for (size_t k = 0; k < hot_n; k++) if (hot[k].down) { m |= hot[k].code & 0x1F00; any = true; }
    held_modifiers = m;
    // Windows says when a shortcut is pressed and not when it's let go of, so look.
    if (any) SetTimer(window, TIMER_KEYS, 10, NULL); else KillTimer(window, TIMER_KEYS);
    char id[16];
    kt_post(down ? "hot" : "hotup", id, (size_t)sprintf(id, "%u", hot[i].id));
}
static void look_for_up(void) { for (size_t i = 0; i < hot_n; i++) if (hot[i].down && !(GetAsyncKeyState((int)hot[i].vk) & 0x8000)) hot_changed(i, false); }
static void let_go(void) { for (size_t i = 0; i < hot_n; i++) hot_changed(i, false); }
// When the pad is pulled out, the screen locks or the PC sleeps, a key may never come up.
void kt_let_go(void) { if (window) PostMessageW(window, WM_LET_GO, 0, 0); }

typedef struct { const uint32_t *p; size_t n; } pairs;
static uint32_t set_triggers(const pairs *t) {
    let_go();
    for (size_t i = 0; i < hot_n; i++) UnregisterHotKey(window, (int)i);
    hot_n = 0;
    for (size_t i = 0; i + 1 < t->n && hot_n < MOST; i += 2) {
        const UINT vk = kt_virtual_key(t->p[i]);
        const uint32_t m = t->p[i] >> 8;
        if (!vk || !RegisterHotKey(window, (int)hot_n, MOD_NOREPEAT | (m & 1 ? MOD_CONTROL : 0) | (m & 2 ? MOD_SHIFT : 0) | (m & 4 ? MOD_ALT : 0) | (m & 8 ? MOD_WIN : 0), vk)) continue;
        hot[hot_n].code = t->p[i]; hot[hot_n].id = t->p[i + 1]; hot[hot_n].vk = vk; hot[hot_n].down = false;
        hot_n++;
    }
    return (uint32_t)hot_n;
}
uint32_t kt_triggers(const uint32_t *p, size_t n) { return window ? (uint32_t)SendMessageW(window, WM_TRIGGERS, 0, (LPARAM)&(pairs){p, n}) : 0; }

// Recording a shortcut. Windows would keep some for itself, such as the Windows key with S, so this looks before it does.

static HHOOK recorder;
static uint32_t record_mods;
static _Atomic bool recording;
static bool mine_in_front(void) {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
static void stop_recording(void) {
    recording = false;
    if (recorder) UnhookWindowsHookEx(recorder);
    recorder = NULL;
}
static void recorded(uint32_t code) {
    char t[16];
    recording = false;
    PostMessageW(window, WM_RECORD, 0, 0);
    kt_post("recorded", t, (size_t)sprintf(t, "%u", code));
}
static LRESULT CALLBACK on_key(int n, WPARAM w, LPARAM l) {
    const KBDLLHOOKSTRUCT *k = (const KBDLLHOOKSTRUCT *)l;
    if (n != HC_ACTION || !recording || k->dwExtraInfo == KT_MINE) return CallNextHookEx(NULL, n, w, l);
    const bool down = w == WM_KEYDOWN || w == WM_SYSKEYDOWN;
    uint32_t bit = 0;
    switch (k->vkCode) {
    case VK_LCONTROL: case VK_RCONTROL: bit = 0x100; break;
    case VK_LSHIFT: case VK_RSHIFT: bit = 0x200; break;
    case VK_LMENU: case VK_RMENU: bit = 0x400; break;
    case VK_LWIN: case VK_RWIN: bit = 0x800; break;
    }
    if (bit) {
        if (down) record_mods |= bit; else record_mods &= ~bit;
        return bit == 0x800 || bit == 0x400 ? 1 : CallNextHookEx(NULL, n, w, l); // or their menus open
    }
    if (!down) return CallNextHookEx(NULL, n, w, l);
    uint16_t scan = (uint16_t)(k->scanCode & 0xFF) | (k->flags & LLKHF_EXTENDED ? 0xE000 : 0);
    if (k->vkCode == VK_PAUSE || k->vkCode == VK_CANCEL) scan = 0xE046;
    if (k->vkCode == VK_NUMLOCK) scan = 0xE045;
    const uint32_t usage = kt_usage(scan);
    recorded(k->vkCode == VK_ESCAPE && !record_mods ? 0 : usage ? record_mods | usage : 0);
    return 1;
}
void kt_record(bool on) { if (window) SendMessageW(window, WM_RECORD, on, 0); }

// Apps. Where a Mac has bundle ids, this uses the program's file name in small letters, such as `figma.exe`, and for apps
// from the Microsoft Store the name Windows starts them by.

DEFINE_PROPERTYKEY(KT_LinkTarget, 0xB9B4B3FC, 0x2B51, 0x4A42, 0xB5, 0xD8, 0x32, 0x41, 0x46, 0xAF, 0xCF, 0x25, 2);
DEFINE_PROPERTYKEY(KT_LinkArguments, 0x436F2667, 0x14E2, 0x4FEB, 0xB3, 0x0A, 0x14, 0x6C, 0x53, 0xB5, 0xB6, 0x74, 100);

static void app_line(wchar_t *out, size_t cap, const wchar_t *id, const wchar_t *name, const wchar_t *path) {
    const wchar_t *part[3] = {id, name, path};
    size_t n = 0;
    for (int i = 0; i < 3; i++) {
        if (i && n + 1 < cap) out[n++] = L'\t';
        for (const wchar_t *p = part[i]; *p && n + 1 < cap; p++) out[n++] = wcschr(L"\t\r\n", *p) ? L' ' : *p;
    }
    out[n] = 0;
}
static void exe_id(const wchar_t *path, wchar_t *out, size_t cap) {
    wcsncpy_s(out, cap, PathFindFileNameW(path), _TRUNCATE);
    CharLowerW(out);
}
// Some programs start through their updater: `Update.exe --processStart Discord.exe`.
static void real_program(const wchar_t *arguments, wchar_t *id, size_t cap) {
    const wchar_t *p = StrStrIW(arguments, L"--processStart");
    if (!p) return;
    p += 14;
    while (*p == L' ' || *p == L'=' || *p == L'"') p++;
    const size_t n = wcscspn(p, L"\" ");
    if (!n || n >= cap) return;
    wcsncpy_s(id, cap, p, n);
    CharLowerW(id);
}
static int by_name(const void *a, const void *b) { return StrCmpLogicalW(wcschr(*(wchar_t *const *)a, L'\t'), wcschr(*(wchar_t *const *)b, L'\t')); }
static void list_apps(void) {
    IShellItem *folder = NULL;
    IEnumShellItems *all = NULL;
    wchar_t **line = NULL;
    size_t n = 0, room = 0, size = 1;
    if (SUCCEEDED(SHGetKnownFolderItem(&FOLDERID_AppsFolder, KF_FLAG_DEFAULT, NULL, &IID_IShellItem, (void **)&folder))) {
        (void)IShellItem_BindToHandler(folder, NULL, &BHID_EnumItems, &IID_IEnumShellItems, (void **)&all);
        IShellItem_Release(folder);
    }
    for (IShellItem *i; all && IEnumShellItems_Next(all, 1, &i, NULL) == S_OK; IShellItem_Release(i)) {
        wchar_t *name = NULL, *start = NULL, *target = NULL, *arguments = NULL, id[512] = L"", path[1200], text[2400];
        IShellItem2 *more = NULL;
        (void)IShellItem_GetDisplayName(i, SIGDN_NORMALDISPLAY, &name);
        (void)IShellItem_GetDisplayName(i, SIGDN_PARENTRELATIVEPARSING, &start);
        if (SUCCEEDED(IShellItem_QueryInterface(i, &IID_IShellItem2, (void **)&more))) {
            (void)IShellItem2_GetString(more, &KT_LinkTarget, &target);
            (void)IShellItem2_GetString(more, &KT_LinkArguments, &arguments);
            IShellItem2_Release(more);
        }
        if (target && !_wcsicmp(PathFindExtensionW(target), L".exe")) { exe_id(target, id, ARRAYSIZE(id)); if (arguments) real_program(arguments, id, ARRAYSIZE(id)); }
        else if (!target && start && wcschr(start, L'!')) wcsncpy_s(id, ARRAYSIZE(id), start, _TRUNCATE);
        // Help files, websites and uninstallers are in the Start menu too.
        if (name && start && *id && !StrStrIW(name, L"uninstall")) {
            _snwprintf_s(path, ARRAYSIZE(path), _TRUNCATE, L"shell:AppsFolder\\%ls", start);
            app_line(text, ARRAYSIZE(text), id, name, path);
            if (n == room) { room = room ? room * 2 : 256; wchar_t **bigger = realloc(line, room * sizeof *line); if (!bigger) abort(); line = bigger; }
            if ((line[n] = _wcsdup(text))) size += wcslen(line[n++]) + 1;
        }
        CoTaskMemFree(name); CoTaskMemFree(start); CoTaskMemFree(target); CoTaskMemFree(arguments);
    }
    if (all) IEnumShellItems_Release(all);
    if (n) qsort(line, n, sizeof *line, by_name);
    wchar_t *text = calloc(size, sizeof *text), *p = text;
    for (size_t i = 0; i < n; i++) {
        if (p) { if (i) *p++ = L'\n'; const size_t k = wcslen(line[i]); wmemcpy(p, line[i], k); p += k; }
        free(line[i]);
    }
    if (text) kt_post_text("apps", text);
    free(text);
    free(line);
}
static DWORD WINAPI list_thread(void *what) {
    const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (!what) list_apps(); else kt_post("shortcuts", NULL, 0);
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
static void begin(LPTHREAD_START_ROUTINE work, void *with) {
    const HANDLE t = CreateThread(NULL, 0, work, with, 0, NULL);
    if (t) CloseHandle(t);
}
void kt_list(uint32_t what) { if (what < 2) begin(list_thread, (void *)(uintptr_t)what); }

static BOOL CALLBACK find_inner(HWND w, LPARAM l) {
    DWORD *pid = (DWORD *)l, its = 0;
    GetWindowThreadProcessId(w, &its);
    if (its == pid[0]) return TRUE;
    pid[1] = its;
    return FALSE;
}
static bool program_of(DWORD pid, wchar_t *path, DWORD cap, wchar_t *id, UINT32 id_cap) {
    const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return false;
    const bool ok = QueryFullProcessImageNameW(p, 0, path, &cap);
    if (ok && GetApplicationUserModelId(p, &id_cap, id) != ERROR_SUCCESS) exe_id(path, id, id_cap ? 512 : 0);
    CloseHandle(p);
    return ok;
}
static void post_front(HWND w) {
    wchar_t path[1024], id[512], name[256] = L"", text[2048];
    DWORD pid[2] = {0};
    GetWindowThreadProcessId(w, &pid[0]);
    if (!pid[0]) return;
    if (pid[0] == GetCurrentProcessId()) { kt_post("app", "app.keytray.mac\tKeytray\t", 24); return; }
    if (!program_of(pid[0], path, ARRAYSIZE(path), id, ARRAYSIZE(id))) return;
    // Store apps live in a frame that belongs to Windows.
    if (!wcscmp(id, L"applicationframehost.exe")) {
        EnumChildWindows(w, find_inner, (LPARAM)pid);
        if (!pid[1] || !program_of(pid[1], path, ARRAYSIZE(path), id, ARRAYSIZE(id))) return;
    }
    wcsncpy_s(name, ARRAYSIZE(name), PathFindFileNameW(path), _TRUNCATE);
    PathRemoveExtensionW(name);
    app_line(text, ARRAYSIZE(text), id, name, path);
    kt_post_text("app", text);
}
static void CALLBACK on_front(HWINEVENTHOOK h, DWORD e, HWND w, LONG object, LONG child, DWORD thread, DWORD time) {
    (void)h; (void)e; (void)child; (void)thread; (void)time;
    if (object == OBJID_WINDOW) post_front(w);
    if (recording && !mine_in_front()) recorded(0);
}

// The icon by the clock

static wchar_t *menu_text;
static NOTIFYICONDATAW tray = {.cbSize = sizeof tray, .uID = 1, .uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP, .uCallbackMessage = WM_TRAY, .szTip = L"Keytray"};
static bool tray_on;
static UINT taskbar_made;

static DWORD setting(const wchar_t *name, DWORD other) {
    DWORD v = other, n = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name, RRF_RT_REG_DWORD, NULL, &v, &n);
    return v;
}
// How much of a pixel lies in a rounded square.
static float covered(float x, float y, float left, float top, float side, float r) {
    const float h = side / 2, qx = fabsf(x - left - h) - h + r, qy = fabsf(y - top - h) - h + r;
    const float d = hypotf(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - r;
    return min(max(0.5f - d, 0), 1);
}
// The pad: a rounded square with 12 keys, the roller, the knob and two touch marks.
static HICON tray_icon(void) {
    const int px = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
    const float k = (float)px / 18;
    const uint32_t ink = setting(L"SystemUsesLightTheme", 0) ? 0 : 255;
    BITMAPV5HEADER b = {.bV5Size = sizeof b, .bV5Width = px, .bV5Height = -px, .bV5Planes = 1, .bV5BitCount = 32, .bV5Compression = BI_BITFIELDS, .bV5RedMask = 0xFF0000, .bV5GreenMask = 0xFF00, .bV5BlueMask = 0xFF, .bV5AlphaMask = 0xFF000000};
    uint32_t *p = NULL;
    const HDC dc = GetDC(NULL);
    const HBITMAP color = CreateDIBSection(dc, (const BITMAPINFO *)&b, DIB_RGB_COLORS, (void **)&p, NULL, 0), mask = CreateBitmap(px, px, 1, 1, NULL);
    ReleaseDC(NULL, dc);
    for (int y = 0; p && y < px; y++) for (int x = 0; x < px; x++) {
        const float cx = (float)x + .5f, cy = (float)y + .5f;
        float a = covered(cx, cy, 1 * k, 1 * k, 16 * k, 4.2f * k) - covered(cx, cy, 2.2f * k, 2.2f * k, 13.6f * k, 3 * k);
        for (int row = 0; row < 4; row++) for (int col = 0; col < 4; col++) {
            const bool round = (row == 0 && col == 3) || (row == 3 && (col == 0 || col == 3));
            a = max(a, covered(cx, cy, (3.8f + (float)col * 2.8f) * k, (3.8f + (float)row * 2.8f) * k, 2 * k, (round ? 1 : .4f) * k));
        }
        const uint32_t alpha = (uint32_t)(min(max(a, 0), 1) * 255);
        p[y * px + x] = alpha << 24 | ink << 16 | ink << 8 | ink;
    }
    const HICON i = CreateIconIndirect(&(ICONINFO){.fIcon = TRUE, .hbmMask = mask, .hbmColor = color});
    DeleteObject(color);
    DeleteObject(mask);
    return i;
}
static void show_tray(void) {
    const HICON old = tray.hIcon;
    tray.hWnd = window;
    tray.hIcon = tray_icon();
    if (!tray_on || !Shell_NotifyIconW(NIM_MODIFY, &tray)) tray_on = Shell_NotifyIconW(NIM_ADD, &tray);
    if (old) DestroyIcon(old);
}
static void hide_tray(void) {
    if (tray_on) Shell_NotifyIconW(NIM_DELETE, &tray);
    tray_on = false;
}
static void open_menu(void) {
    if (!menu_text) return;
    wchar_t *text = _wcsdup(menu_text), *id[256];
    const HMENU m = CreatePopupMenu();
    UINT n = 0;
    wchar_t *next = text;
    while (next && n < ARRAYSIZE(id)) {
        wchar_t *line = next, *end = wcschr(line, L'\n');
        next = end ? end + 1 : NULL;
        if (end) *end = 0;
        if (!*line) continue;
        if (!wcscmp(line, L"-")) { AppendMenuW(m, MF_SEPARATOR, 0, NULL); continue; }
        wchar_t *title = wcschr(line, L'\t'), *flags = title ? wcschr(title + 1, L'\t') : NULL, label[512];
        if (title) *title++ = 0; else title = line;
        if (flags) *flags++ = 0;
        size_t k = 0;
        for (const wchar_t *p = title; *p && k + 3 < ARRAYSIZE(label); p++) { if (*p == L'&') label[k++] = L'&'; label[k++] = *p; } // one alone underlines a letter
        label[k] = 0;
        id[n++] = line;
        AppendMenuW(m, MF_STRING | (flags && wcschr(flags, L'c') ? MF_CHECKED : 0) | (flags && wcschr(flags, L'd') ? MF_GRAYED : 0), n, label);
    }
    POINT at;
    GetCursorPos(&at);
    SetForegroundWindow(window); // or the menu stays when you click somewhere else
    const UINT picked = (UINT)TrackPopupMenuEx(m, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, at.x, at.y, window, NULL);
    PostMessageW(window, WM_NULL, 0, 0);
    if (picked) kt_post_text("menu", id[picked - 1]);
    DestroyMenu(m);
    free(text);
}
void kt_menu(const uint8_t *t, size_t n) { if (window) PostMessageW(window, WM_MENU_TEXT, 0, (LPARAM)(n ? kt_wide(t, n) : NULL)); }

// The thread

static LRESULT CALLBACK on_message(HWND w, UINT m, WPARAM a, LPARAM b) {
    if (m == taskbar_made && m) { if (tray_on) { tray_on = false; show_tray(); } return 0; }
    switch (m) {
    case WM_HOTKEY: if (a < hot_n && !recording) hot_changed(a, true); return 0;
    case WM_TIMER:
        if (a == TIMER_KEYS) look_for_up();
        if (a == TIMER_THEME) { KillTimer(w, TIMER_THEME); kt_post("theme", kt_is_dark() ? "1" : "0", 1); if (tray_on) show_tray(); }
        return 0;
    case WM_TRIGGERS: return set_triggers((const pairs *)b);
    case WM_LET_GO: let_go(); return 0;
    case WM_RECORD:
        if (!a) { if (!recording) stop_recording(); else stop_recording(); return 0; }
        if (recorder) return 0;
        record_mods = 0;
        recorder = SetWindowsHookExW(WH_KEYBOARD_LL, on_key, GetModuleHandleW(NULL), 0);
        recording = recorder;
        return 0;
    case WM_MENU_TEXT:
        free(menu_text);
        menu_text = (wchar_t *)b;
        if (!menu_text) hide_tray(); else if (!tray_on) show_tray();
        return 0;
    case WM_TRAY:
        if (LOWORD(b) == WM_LBUTTONUP) kt_post("reopen", NULL, 0);
        if (LOWORD(b) == WM_RBUTTONUP) open_menu();
        return 0;
    case WM_SETTINGCHANGE: if (b && !wcscmp((const wchar_t *)b, L"ImmersiveColorSet")) SetTimer(w, TIMER_THEME, 100, NULL); return 0;
    case WM_POWERBROADCAST: if (a == PBT_APMSUSPEND) let_go(); return TRUE;
    case WM_WTSSESSION_CHANGE: if (a == WTS_SESSION_LOCK || a == WTS_CONSOLE_DISCONNECT) let_go(); return 0;
    }
    return DefWindowProcW(w, m, a, b);
}
static DWORD WINAPI engine_thread(void *ready) {
    const WNDCLASSW c = {.lpfnWndProc = on_message, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"KeytrayEngine"};
    (void)CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    RegisterClassW(&c);
    // Not a message-only window: those don't hear about the theme or the taskbar.
    window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, c.hInstance, NULL);
    taskbar_made = RegisterWindowMessageW(L"TaskbarCreated");
    if (window) {
        WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
        SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL, on_front, 0, 0, WINEVENT_OUTOFCONTEXT);
        post_front(GetForegroundWindow());
    }
    SetEvent(ready);
    for (MSG m; GetMessageW(&m, NULL, 0, 0) > 0;) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}

// Two fingers on a touchpad arrive as the wheel with Control, which Blood has no event for.
static LRESULT CALLBACK on_taken(int n, WPARAM how, LPARAM l) {
    MSG *m = (MSG *)l;
    if (n == HC_ACTION && how == PM_REMOVE && m->message == WM_MOUSEWHEEL && GET_KEYSTATE_WPARAM(m->wParam) & MK_CONTROL) {
        char by[16];
        kt_post("pinch", by, (size_t)snprintf(by, sizeof by, "%.4f", exp(-GET_WHEEL_DELTA_WPARAM(m->wParam) / 120.0 * 0.12)));
        m->message = WM_NULL;
    }
    return CallNextHookEx(NULL, n, how, l);
}

// The rest

void kt_copy(const uint8_t *t, size_t n) {
    wchar_t *w = kt_wide(t, n);
    const size_t size = (wcslen(w) + 1) * sizeof *w;
    const HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, size);
    if (g) { memcpy(GlobalLock(g), w, size); GlobalUnlock(g); }
    free(w);
    for (int i = 0; i < 5 && g; i++, Sleep(10)) {
        if (!OpenClipboard(window)) continue; // another app has it for a moment
        EmptyClipboard();
        const bool took = SetClipboardData(CF_UNICODETEXT, g);
        CloseClipboard();
        if (took) return;
        break;
    }
    if (g) GlobalFree(g);
}
uint64_t kt_pasted(uint8_t *out, size_t n) {
    uint64_t len = 0;
    for (int i = 0; i < 5; i++, Sleep(10)) {
        if (!OpenClipboard(NULL)) continue;
        const HANDLE g = GetClipboardData(CF_UNICODETEXT);
        const wchar_t *w = g ? GlobalLock(g) : NULL;
        if (w) { len = give(w, out, n); GlobalUnlock(g); }
        CloseClipboard();
        break;
    }
    return len;
}
bool kt_is_dark(void) { return !setting(L"AppsUseLightTheme", 1); }

static const wchar_t RUN[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", RUN_OFF[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
bool kt_at_login(uint32_t set) {
    wchar_t me[MAX_PATH * 2], want[MAX_PATH * 2 + 32], is[MAX_PATH * 2 + 32] = L"";
    BYTE off[12] = {0};
    DWORD n = sizeof is, k = sizeof off;
    if (!GetModuleFileNameW(NULL, me, ARRAYSIZE(me))) return false;
    swprintf(want, ARRAYSIZE(want), L"\"%ls\" --background", me);
    if (set == 1 && RegSetKeyValueW(HKEY_CURRENT_USER, RUN, L"Keytray", REG_SZ, want, (DWORD)((wcslen(want) + 1) * sizeof *want))) kt_failed(L"Windows didn't let Keytray open when you sign in.");
    if (set == 2) RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, L"Keytray");
    if (RegGetValueW(HKEY_CURRENT_USER, RUN, L"Keytray", RRF_RT_REG_SZ, NULL, is, &n) || _wcsicmp(is, want)) return false;
    // Someone may have turned it off in Windows itself, which wins.
    if (!RegGetValueW(HKEY_CURRENT_USER, RUN_OFF, L"Keytray", RRF_RT_REG_BINARY, NULL, off, &k) && off[0] & 1) {
        if (set == 1) kt_failed(L"Keytray is turned off in Windows Settings, Apps, Startup. Turn it on there.");
        return false;
    }
    return true;
}
static BOOL CALLBACK to_front(HWND w, LPARAM l) {
    (void)l;
    if (!IsWindowVisible(w) || GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW || GetWindow(w, GW_OWNER)) return TRUE;
    if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
    SetForegroundWindow(w);
    return FALSE;
}
void kt_front(bool dock) { if (dock) EnumThreadWindows(main_thread, to_front, 0); }

bool kt_started_with(const wchar_t *flag) {
    int n = 0;
    wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &n);
    bool yes = false;
    for (int i = 1; a && i < n; i++) yes |= !wcscmp(a[i], flag);
    LocalFree(a);
    return yes;
}
bool kt_quiet(void) { return kt_started_with(L"--background"); }
const wchar_t *kt_folder(void) {
    static wchar_t f[MAX_PATH * 2];
    if (*f) return f;
    DWORD n = GetEnvironmentVariableW(L"KEYTRAY_HOME", f, ARRAYSIZE(f));
    if (!n || n >= ARRAYSIZE(f)) {
        n = GetEnvironmentVariableW(L"APPDATA", f, ARRAYSIZE(f) - 16);
        if (!n || n >= ARRAYSIZE(f) - 16) { *f = 0; return f; }
        wcscat(f, L"\\Keytray");
    }
    return f;
}
uint64_t kt_assets(uint8_t *out, size_t n) {
    wchar_t me[MAX_PATH * 2], p[MAX_PATH * 2];
    const DWORD k = GetModuleFileNameW(NULL, me, ARRAYSIZE(me));
    if (!k || k == ARRAYSIZE(me)) return 0;
    PathRemoveFileSpecW(me);
    for (int i = 0; i < 3; i++) {
        if (i < 2) { if (!PathCombineW(p, me, i ? L"..\\assets" : L"assets")) continue; } else wcscpy(p, L"assets");
        if (!PathIsDirectoryW(p)) continue;
        for (wchar_t *c = p; *c; c++) if (*c == L'\\') *c = L'/';
        return give(p, out, n);
    }
    return 0;
}
uint64_t kt_self(uint8_t *out, size_t n) {
    wchar_t me[MAX_PATH * 2];
    const DWORD k = GetModuleFileNameW(NULL, me, ARRAYSIZE(me));
    return k && k < ARRAYSIZE(me) ? give(me, out, n) : 0;
}
bool kt_running(const uint8_t *part, size_t n) {
    if (!n) return false;
    wchar_t *want = kt_wide(part, n), path[1024];
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e = {.dwSize = sizeof e};
    bool found = false;
    for (BOOL more = all != INVALID_HANDLE_VALUE && Process32FirstW(all, &e); more && !found; more = Process32NextW(all, &e)) {
        const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
        DWORD k = ARRAYSIZE(path);
        found = StrStrIW(e.szExeFile, want) || (p && QueryFullProcessImageNameW(p, 0, path, &k) && StrStrIW(path, want));
        if (p) CloseHandle(p);
    }
    if (all != INVALID_HANDLE_VALUE) CloseHandle(all);
    free(want);
    return found;
}

static DWORD WINAPI choose_thread(void *owner) {
    IFileOpenDialog *d = NULL;
    IShellItem *i = NULL;
    wchar_t *path = NULL;
    const HRESULT com = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (SUCCEEDED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_ALL, &IID_IFileOpenDialog, (void **)&d))) {
        IFileOpenDialog_SetOptions(d, FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_NODEREFERENCELINKS);
        IFileOpenDialog_SetTitle(d, L"Choose a file or app to open");
        IFileOpenDialog_SetOkButtonLabel(d, L"Use on this key");
        if (SUCCEEDED(IFileOpenDialog_Show(d, owner)) && SUCCEEDED(IFileOpenDialog_GetResult(d, &i))) {
            if (SUCCEEDED(IShellItem_GetDisplayName(i, SIGDN_FILESYSPATH, &path))) kt_post_text("chosen", path);
            CoTaskMemFree(path);
            IShellItem_Release(i);
        }
        IFileOpenDialog_Release(d);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
void kt_choose_file(void) { begin(choose_thread, mine_in_front() ? GetForegroundWindow() : NULL); }

// Blood counts from the top left on Windows, and the app asks from the bottom as on a Mac; src/ui_peek.blood knows.
void kt_screen(float *out, size_t n) {
    POINT at;
    MONITORINFO m = {.cbSize = sizeof m};
    GetCursorPos(&at);
    const HMONITOR h = MonitorFromPoint(at, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoW(h, &m)) return;
    const float k = (float)GetDpiForSystem() / 96;
    const float v[4] = {(float)m.rcWork.left / k, (float)m.rcWork.top / k, (float)(m.rcWork.right - m.rcWork.left) / k, (float)(m.rcWork.bottom - m.rcWork.top) / k};
    memcpy(out, v, min(n, 4) * sizeof *v);
}
uint64_t kt_layout(uint8_t *out, size_t n) {
    static const char us[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890";
    const HKL now = GetKeyboardLayout(0);
    bool same = true;
    for (uint32_t i = 0; i < 36 && same; i++) same = MapVirtualKeyExW(kt_scan(4 + i), MAPVK_VSC_TO_VK, now) == (UINT)us[i];
    if (same) return 0;
    wchar_t id[KL_NAMELENGTH], key[128], name[256] = L"";
    DWORD k = sizeof name;
    if (!GetKeyboardLayoutNameW(id)) return 0;
    swprintf(key, ARRAYSIZE(key), L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts\\%ls", id);
    return RegGetValueW(HKEY_LOCAL_MACHINE, key, L"Layout Text", RRF_RT_REG_SZ, NULL, name, &k) ? 0 : give(name, out, n);
}

static void clean_up(void) { hide_tray(); }
int32_t kt_start(const uint8_t *assets, size_t an, const uint8_t *home, size_t hn) {
    (void)assets; (void)an;
    if (main_thread) return -1;
    const int32_t listening = kt_link_start(home, hn);
    if (listening == -2) return -2;
    main_thread = GetCurrentThreadId();
    if (listening) kt_failed(L"Agents can't connect to Keytray right now. Open Keytray again to fix it.");
    if (kt_started_with(L"--headless")) return 0; // only the agents' line: no icon, no pad
    const HANDLE ready = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!ready) return -1;
    begin(engine_thread, ready);
    WaitForSingleObject(ready, 5000);
    atexit(clean_up);
    SetWindowsHookExW(WH_GETMESSAGE, on_taken, NULL, main_thread);
    kt_pad_start();
    return 0; // nothing to watch: kt_post wakes the window
}
