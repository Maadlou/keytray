// Doing what a key says: pressing keys, typing, media, opening things, the microphone. In order, on one thread.
#include "win.h"
#include <initguid.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

// The headers only give these to C++.
DEFINE_GUID(CLSID_MMDeviceEnumerator, 0xBCDE0395, 0xE52F, 0x467C, 0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E);
DEFINE_GUID(IID_IMMDeviceEnumerator, 0xA95664D2, 0x9614, 0x4F35, 0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6);
DEFINE_GUID(IID_IAudioEndpointVolume, 0x5CDF2C82, 0x841E, 0x4546, 0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A);

// `Kind` in src/model.blood, in its order.
enum { NONE, KEYS, MEDIA, LAYER, OPEN, WEB, SHORTCUT, TEXT, MIC };

// Keycodes. A QMK code is a USB keyboard usage with modifiers above it: 1 control, 2 shift, 4 alt, 8 Windows, 16 for the
// right-hand ones. Keys are pressed by scan code, so they're where a U.S. keyboard has them, as on the pad itself.

static const uint16_t SCAN_OF[0x74] = { // by usage, 0 for none
    0, 0, 0, 0, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C,
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x0C, 0x0D, 0x1A, 0x1B, 0x2B, 0x2B, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3A,
    0x3B, 0x3C, 0x3D, 0x3E, 0x3F, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58, 0xE037, 0x46, 0xE046, 0xE052, 0xE047, 0xE049, 0xE053, 0xE04F, 0xE051, 0xE04D, 0xE04B, 0xE050, 0xE048,
    0xE045, 0xE035, 0x37, 0x4A, 0x4E, 0xE01C, 0x4F, 0x50, 0x51, 0x4B, 0x4C, 0x4D, 0x47, 0x48, 0x49, 0x52, 0x53, 0x56, 0xE05D, 0xE05E, 0x59,
    0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x76,
};
static const uint16_t MODIFIER[8] = {0x1D, 0x2A, 0x38, 0xE05B, 0xE01D, 0x36, 0xE038, 0xE05C};

uint16_t kt_scan(uint32_t code) {
    const uint32_t u = code & 0xFF;
    if (code > 0x1FFF) return 0;
    if (u >= 0xE0 && u <= 0xE7) return MODIFIER[u - 0xE0];
    return u < ARRAYSIZE(SCAN_OF) ? SCAN_OF[u] : 0;
}
uint32_t kt_usage(uint16_t scan) {
    for (uint32_t u = 4; u < ARRAYSIZE(SCAN_OF); u++) if (u != 0x32 && SCAN_OF[u] == scan) return u; // 0x32 is another name for backslash
    return 0;
}
UINT kt_virtual_key(uint32_t code) {
    const uint32_t u = code & 0xFF;
    if (u >= 0x68 && u <= 0x73) return VK_F13 + (u - 0x68);
    if (u == 0x48) return VK_PAUSE;
    if (u == 0x53) return VK_NUMLOCK;
    return MapVirtualKeyW(kt_scan(code), MAPVK_VSC_TO_VK_EX);
}
static WORD media_key(uint32_t code) {
    switch (code) {
    case 0xA8: return VK_VOLUME_MUTE;
    case 0xA9: return VK_VOLUME_UP;
    case 0xAA: return VK_VOLUME_DOWN;
    case 0xAB: return VK_MEDIA_NEXT_TRACK;
    case 0xAC: return VK_MEDIA_PREV_TRACK;
    case 0xAD: return VK_MEDIA_STOP;
    case 0xAE: return VK_MEDIA_PLAY_PAUSE;
    default: return 0;
    }
}

// Pressing keys

static void send(INPUT *in, UINT n) {
    static ULONGLONG told;
    if (!n || SendInput(n, in, sizeof *in) == n) return;
    if (told && GetTickCount64() - told < 10000) return;
    told = GetTickCount64();
    kt_failed(L"Windows didn't let Keytray press this key. That happens in apps that run as administrator.");
}
static INPUT key_input(uint16_t scan, bool down) {
    const DWORD up = down ? 0 : KEYEVENTF_KEYUP;
    // These two share a scan code with others, so Windows only knows them by number.
    if (scan == 0xE046 || scan == 0xE045) return (INPUT){.type = INPUT_KEYBOARD, .ki = {.wVk = scan == 0xE046 ? VK_PAUSE : VK_NUMLOCK, .dwFlags = up, .dwExtraInfo = KT_MINE}};
    return (INPUT){.type = INPUT_KEYBOARD, .ki = {.wScan = scan & 0xFF, .dwFlags = KEYEVENTF_SCANCODE | (scan >> 8 ? KEYEVENTF_EXTENDEDKEY : 0) | up, .dwExtraInfo = KT_MINE}};
}
static uint32_t holding; // the lone modifiers held down for the pad, 1 2 4 8; only used on the thread

// Every step of pressing a code or letting go of it. Modifiers already held down join in and aren't pressed again.
static UINT plan(uint32_t code, bool down, uint32_t held, uint16_t out[5]) {
    const uint16_t key = kt_scan(code);
    const uint32_t mods = code >> 8 & 15 & ~held, right = code >> 12 & 1 ? 4 : 0;
    UINT n = 0;
    if (!key) return 0;
    if (!down) out[n++] = key;
    for (int k = 0; k < 4; k++) { const int i = down ? k : 3 - k; if (mods >> i & 1) out[n++] = MODIFIER[i + right]; }
    if (down) out[n++] = key;
    return n;
}
static void send_plan(uint32_t code, bool down) {
    uint16_t scan[5];
    INPUT in[5];
    const UINT n = plan(code, down, holding, scan);
    for (UINT i = 0; i < n; i++) in[i] = key_input(scan[i], down);
    send(in, n);
}
static bool can_press(uint32_t code) {
    if (kt_scan(code)) return true;
    kt_failed(L"Only the pad itself can press this key, when it does the same in every profile.");
    return false;
}
// The hidden shortcut's own modifiers are still down on the pad. Lift them first, so they don't join what gets pressed.
static void lift_trigger(void) {
    const uint32_t held = kt_held_modifiers() >> 8;
    INPUT in[6];
    UINT n = 0;
    // Alt or the Windows key going up by itself opens a menu. A key that means nothing in between prevents it.
    if (held & 12 & ~holding) for (int down = 1; down >= 0; down--) in[n++] = (INPUT){.type = INPUT_KEYBOARD, .ki = {.wVk = 0xE8, .dwFlags = down ? 0 : KEYEVENTF_KEYUP, .dwExtraInfo = KT_MINE}};
    for (int i = 0; i < 4; i++) if (held >> i & 1 && !(holding >> i & 1)) in[n++] = key_input(MODIFIER[i + (held >> 4 & 1 ? 4 : 0)], false);
    send(in, n);
}
static void press(uint32_t code) {
    if (!can_press(code)) return;
    lift_trigger();
    send_plan(code, true);
    Sleep(8);
    send_plan(code, false);
}
static void type_text(const wchar_t *t) {
    lift_trigger();
    while (*t) {
        if (*t == L'\r' || *t == L'\n' || *t == 0x2028 || *t == 0x2029 || *t == L'\t') {
            const uint32_t code = *t == L'\t' ? 0x2B : 0x28;
            if (*t == L'\r' && t[1] == L'\n') t++;
            t++;
            send_plan(code, true);
            send_plan(code, false);
        } else {
            INPUT in[40];
            UINT n = 0;
            while (*t && !wcschr(L"\r\n\t\x2028\x2029", *t) && n + 4 <= ARRAYSIZE(in)) {
                const int units = IS_HIGH_SURROGATE(*t) && IS_LOW_SURROGATE(t[1]) ? 2 : 1;
                for (int i = 0; i < units; i++, t++) for (int down = 1; down >= 0; down--) in[n++] = (INPUT){.type = INPUT_KEYBOARD, .ki = {.wScan = *t, .dwFlags = KEYEVENTF_UNICODE | (down ? 0 : KEYEVENTF_KEYUP), .dwExtraInfo = KT_MINE}};
            }
            send(in, n);
        }
        Sleep(4);
    }
}

// Sound

static IAudioEndpointVolume *microphone(void) {
    IMMDeviceEnumerator *all = NULL;
    IMMDevice *d = NULL;
    IAudioEndpointVolume *v = NULL;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&all))) return NULL;
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(all, eCapture, eConsole, &d))) {
        if (FAILED(IMMDevice_Activate(d, &IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)&v))) v = NULL;
        IMMDevice_Release(d);
    }
    IMMDeviceEnumerator_Release(all);
    return v;
}
static void toggle_mic(void) {
    IAudioEndpointVolume *v = microphone();
    if (!v) { kt_failed(L"This PC has no microphone to mute."); return; }
    BOOL was = FALSE, now = FALSE;
    const bool worked = SUCCEEDED(IAudioEndpointVolume_GetMute(v, &was)) && SUCCEEDED(IAudioEndpointVolume_SetMute(v, !was, NULL)) && SUCCEEDED(IAudioEndpointVolume_GetMute(v, &now)) && !now == !!was;
    IAudioEndpointVolume_Release(v);
    if (worked) kt_post("mic", was ? "0" : "1", 1); else kt_failed(L"This microphone didn't let Keytray mute it.");
}
static void media(uint32_t code) {
    const WORD key = media_key(code);
    if (!key) { kt_failed(L"Only the pad itself can press this key, when it does the same in every profile."); return; }
    lift_trigger();
    INPUT in[2];
    for (int i = 0; i < 2; i++) in[i] = (INPUT){.type = INPUT_KEYBOARD, .ki = {.wVk = key, .dwFlags = KEYEVENTF_EXTENDEDKEY | (i ? KEYEVENTF_KEYUP : 0), .dwExtraInfo = KT_MINE}};
    send(in, 2);
}

// Opening things

static const wchar_t APPS[] = L"shell:AppsFolder\\";
static bool shell_open(const wchar_t *what) {
    SHELLEXECUTEINFOW e = {.cbSize = sizeof e, .fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC, .lpFile = what, .nShow = SW_SHOWNORMAL};
    return ShellExecuteExW(&e);
}
static void open_path(const wchar_t *target) {
    const bool app = !wcsncmp(target, APPS, ARRAYSIZE(APPS) - 1);
    // A drive and a path. A path on another computer would send it this user's name.
    const bool local = iswalpha(target[0]) && target[1] == L':' && target[2] == L'\\';
    if (!app && (!local || GetFileAttributesW(target) == INVALID_FILE_ATTRIBUTES)) {
        kt_failed(L"Keytray can't find %ls. Choose it again.", *target ? PathFindFileNameW(target) : L"what this key opens");
        return;
    }
    if (!shell_open(target)) kt_failed(L"Windows couldn't open %ls.", app ? L"this app" : PathFindFileNameW(target));
}
// Counts the letters of a scheme, when what follows its colon isn't a port.
static size_t scheme_length(const wchar_t *s) {
    size_t n = 0;
    if (!iswascii(s[0]) || !iswalpha(s[0])) return 0;
    while (iswascii(s[n]) && (iswalnum(s[n]) || wcschr(L"+.-", s[n])) && s[n]) n++;
    if (s[n] != L':') return 0;
    size_t d = 0;
    while (iswdigit(s[n + 1 + d])) d++;
    const wchar_t after = s[n + 1 + d];
    return d >= 1 && d <= 5 && (!after || after == L'/' || after == L'?' || after == L'#') ? 0 : n;
}
wchar_t *kt_web_address(const wchar_t *text) {
    while (iswspace(*text)) text++;
    size_t n = wcslen(text);
    while (n && iswspace(text[n - 1])) n--;
    if (!n || n > 8192) return NULL;
    for (size_t i = 0; i < n; i++) if (text[i] < 0x20 || text[i] == 0x7F || text[i] == L' ' || text[i] == L'"') return NULL;
    size_t k = scheme_length(text);
    if (k > n) return NULL;
    wchar_t *s = calloc(n + 9, sizeof *s);
    if (!s) return NULL;
    if (!k) {
        if (wcschr(L"/~.\\", text[0])) { free(s); return NULL; }
        const bool here = !_wcsnicmp(text, L"localhost", 9) || !wcsncmp(text, L"127.", 4);
        wcscpy(s, here ? L"http://" : L"https://");
        k = here ? 4 : 5;
    }
    wcsncat(s, text, n);
    for (size_t i = 0; i < k; i++) s[i] = (wchar_t)towlower(s[i]);
    if ((k == 4 && !wcsncmp(s, L"http", 4)) || (k == 5 && !wcsncmp(s, L"https", 5))) {
        if (!wcsncmp(s + k, L"://", 3) && s[k + 3] && !wcschr(L"/?#:", s[k + 3])) return s;
        free(s);
        return NULL;
    }
    // Everything else is an app's own link, except the ones that open files, run code or reach into Windows itself.
    static const wchar_t *const refused[] = {L"file", L"javascript", L"vbscript", L"data", L"blob", L"about", L"shell", L"res", L"ms-its", L"mk", L"hcp", L"ms-msdt", L"ms-officecmd", L"ms-appinstaller",
        L"ms-cxh", L"ms-cxh-full", L"search", L"search-ms", L"ldap", L"smb", L"nfs", L"ftp", L"ftps", L"sftp", L"cifs", L"ssh", L"telnet", L"rlogin", L"tn3270"};
    for (size_t i = 0; i < ARRAYSIZE(refused); i++) if (wcslen(refused[i]) == k && !wcsncmp(s, refused[i], k)) { free(s); return NULL; }
    // One letter is a drive.
    if (k < 2 || !s[k + 1]) { free(s); return NULL; }
    return s;
}
static void open_web(const wchar_t *text) {
    wchar_t *s = kt_web_address(text);
    if (!s) { kt_failed(L"Keytray can't open this address. Use one that starts with https://."); return; }
    wchar_t scheme[64] = {0}, by[1024];
    DWORD n = ARRAYSIZE(by);
    wcsncpy(scheme, s, min((size_t)(wcschr(s, L':') - s), ARRAYSIZE(scheme) - 1));
    if (FAILED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_COMMAND, scheme, NULL, by, &n)) && FAILED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_APPID, scheme, NULL, by, &(DWORD){ARRAYSIZE(by)})))
        kt_failed(L"No app on this PC opens %ls links.", scheme);
    else if (!shell_open(s)) kt_failed(L"Windows couldn't open this address.");
    free(s);
}

// The thread

typedef struct job { struct job *next; uint32_t kind, code, wait_ms; int hold; wchar_t *target; } job; // hold: 1 down, -1 up
static SRWLOCK mu = SRWLOCK_INIT;
static CONDITION_VARIABLE more = CONDITION_VARIABLE_INIT;
static job *first, **last = &first;
static bool busy;
static struct { uint32_t code; ULONGLONG due; } held[8];

static void hold(uint32_t code, bool down) {
    int at = -1;
    for (int i = 0; i < 8; i++) if (held[i].due && held[i].code == code) at = i;
    if (!down) {
        if (at < 0) return;
        held[at].due = 0;
        holding = 0;
        for (int i = 0; i < 8; i++) if (held[i].due && (held[i].code & 0xFF) >= 0xE0) holding |= 1u << (held[i].code & 3);
        send_plan(code, false);
        return;
    }
    if (at >= 0) return;
    for (int i = 0; i < 8 && at < 0; i++) if (!held[i].due) at = i;
    if (at < 0) return;
    lift_trigger();
    send_plan(code, true);
    int delay = 1;
    SystemParametersInfoW(SPI_GETKEYBOARDDELAY, 0, &delay, 0);
    held[at].code = code;
    held[at].due = (code & 0xFF) >= 0xE0 ? ULLONG_MAX : GetTickCount64() + 250u * (unsigned)(delay + 1);
    if ((code & 0xFF) >= 0xE0) holding |= 1u << (code & 3);
}
static void repeat(void) {
    DWORD speed = 31;
    SystemParametersInfoW(SPI_GETKEYBOARDSPEED, 0, &speed, 0);
    const ULONGLONG now = GetTickCount64(), every = (ULONGLONG)(1000 / (2.5 + 27.5 * speed / 31));
    for (int i = 0; i < 8; i++) if (held[i].due && held[i].due <= now) {
        INPUT in = key_input(kt_scan(held[i].code), true);
        send(&in, 1);
        held[i].due = now + every;
    }
}
static DWORD WINAPI act_thread(void *a) {
    (void)a;
    (void)CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    for (;;) {
        AcquireSRWLockExclusive(&mu);
        busy = false;
        WakeAllConditionVariable(&more);
        while (!first) {
            ULONGLONG due = ULLONG_MAX;
            for (int i = 0; i < 8; i++) if (held[i].due) due = min(due, held[i].due);
            const ULONGLONG now = GetTickCount64();
            if (due <= now) break;
            SleepConditionVariableSRW(&more, &mu, due == ULLONG_MAX ? INFINITE : (DWORD)(due - now), 0);
        }
        job *j = first;
        if (j && !(first = j->next)) last = &first;
        busy = true;
        ReleaseSRWLockExclusive(&mu);
        repeat();
        if (!j) continue;
        if (j->hold) hold(j->code, j->hold > 0);
        else switch (j->kind) {
        case NONE: break;
        case KEYS: press(j->code); break;
        case MEDIA: media(j->code); break;
        case OPEN: open_path(j->target); break;
        case WEB: open_web(j->target); break;
        case SHORTCUT: kt_failed(L"macOS Shortcuts only run on a Mac. Choose something else for this key."); break;
        case TEXT: type_text(j->target); break;
        case MIC: toggle_mic(); break;
        default: kt_failed(L"Only the pad itself can do this. Put it on the pad first.");
        }
        Sleep(min(j->wait_ms, 10000u));
        free(j->target);
        free(j);
    }
}
// Gives keys let go of while quitting the time to really go up.
static void finish(void) {
    const ULONGLONG end = GetTickCount64() + 500;
    AcquireSRWLockExclusive(&mu);
    while ((first || busy) && GetTickCount64() < end) SleepConditionVariableSRW(&more, &mu, 50, 0);
    ReleaseSRWLockExclusive(&mu);
}
static void queue(job what) {
    job *j = malloc(sizeof *j);
    if (!j) { free(what.target); return; }
    *j = what;
    AcquireSRWLockExclusive(&mu);
    static bool started;
    if (!started) {
        const HANDLE t = CreateThread(NULL, 0, act_thread, NULL, 0, NULL);
        if (t) { CloseHandle(t); started = true; atexit(finish); }
    }
    *last = j;
    last = &j->next;
    WakeAllConditionVariable(&more);
    ReleaseSRWLockExclusive(&mu);
}
void kt_hold(uint32_t code, bool down) {
    if (down ? !can_press(code) : !kt_scan(code)) return;
    queue((job){.hold = down ? 1 : -1, .code = code});
}
void kt_run(uint32_t kind, uint32_t code, const uint8_t *t, size_t n, uint32_t wait_ms) {
    queue((job){.kind = kind, .code = code, .wait_ms = wait_ms, .target = kt_wide(t, n)});
}
// Windows lets every app press keys.
bool kt_may_press(bool ask) { (void)ask; return true; }
