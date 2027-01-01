// Checks the Windows half without pressing a key, showing a window or touching a pad. Run with scripts/test-native.sh.
#include "../win.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int bad;
#define CHECK(...) do { const bool ok = (__VA_ARGS__); if (!ok) bad++; printf("%s %s\n", ok ? "  ok" : "FAIL", #__VA_ARGS__); } while (0)
static char event[1 << 20];
// Waits for an event of this kind. Its text, or NULL.
static const char *wait_for(const char *kind, DWORD ms) {
    const size_t k = strlen(kind);
    for (const ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(5)) {
        for (size_t n; (n = kt_next((uint8_t *)event, sizeof event - 1));) {
            event[n] = 0;
            if (!strncmp(event, kind, k) && (event[k] == ' ' || !event[k])) return event[k] ? event + k + 1 : event + k;
        }
    }
    return NULL;
}

static void keys(void) {
    puts("Keycodes");
    int lost = 0, none = 0;
    for (uint32_t u = 4; u < 0x74; u++) { const uint16_t s = kt_scan(u); none += !s; if (s && u != 0x32 && kt_usage(s) != u) lost++; }
    CHECK(lost == 0 && none == 0);
    CHECK(kt_scan(0x04) == 0x1E && kt_scan(0x1D) == 0x2C && kt_scan(0x27) == 0x0B && kt_scan(0x2C) == 0x39 && kt_scan(0x52) == 0xE048);
    CHECK(kt_scan(0x0E04) == 0x1E && !kt_scan(0x5201) && !kt_scan(0) && !kt_scan(0xA9) && kt_scan(0xE3) == 0xE05B);
    CHECK(kt_virtual_key(0x3A) == VK_F1 && kt_virtual_key(0x45) == VK_F12 && kt_virtual_key(0x4F) == VK_RIGHT && kt_virtual_key(0x48) == VK_PAUSE && kt_virtual_key(0x53) == VK_NUMLOCK);
    // What the pad sends for the hidden shortcuts.
    CHECK(kt_virtual_key(0x0E68) == VK_F13 && kt_virtual_key(0x6B) == VK_F16 && kt_virtual_key(0x6F) == VK_F20 && kt_virtual_key(0x73) == VK_F24);
}
static bool opens(const wchar_t *text, const wchar_t *as) { wchar_t *s = kt_web_address(text); const bool ok = as ? s && !wcscmp(s, as) : !s; free(s); return ok; }
static void addresses(void) {
    puts("Addresses");
    CHECK(opens(L"https://figma.com/files", L"https://figma.com/files") && opens(L" figma.com ", L"https://figma.com") && opens(L"HTTPS://figma.com", L"https://figma.com"));
    CHECK(opens(L"localhost:3000/a", L"http://localhost:3000/a") && opens(L"example.com:8080", L"https://example.com:8080"));
    CHECK(opens(L"mailto:a@example.com", L"mailto:a@example.com") && opens(L"figma://file/abc", L"figma://file/abc") && opens(L"ms-settings:sound", L"ms-settings:sound"));
    static const wchar_t *const no[] = {L"", L"file:///C:/Windows/System32/calc.exe", L"FILE:///c:/x", L"javascript:alert(1)", L"data:text/html,hi", L"C:\\Windows\\System32\\calc.exe", L"c:/x", L"\\\\server\\share", L"//server/share", L"/etc", L"~/x", L"../x",
        L"java\nscript:alert(1)", L"shell:startup", L"ms-msdt:/id", L"search-ms:query=x&crumb=location:\\\\server", L"ms-officecmd:x", L"ms-appinstaller:?source=https://x", L"smb://server", L"ssh://server", L"ldap://server", L"https://", L"https:///x", L"https://a b", L"https://a\" b"};
    int let = 0;
    for (size_t i = 0; i < ARRAYSIZE(no); i++) if (!opens(no[i], NULL)) { let++; printf("     let in: %ls\n", no[i]); }
    CHECK(let == 0);
}

static uint8_t answer[1 << 16];
static struct { const char *say; uint64_t got; } call;
static DWORD WINAPI call_thread(void *a) { (void)a; call.got = kt_call((const uint8_t *)call.say, strlen(call.say), false, answer, sizeof answer); return 0; }
static HANDLE say(const char *line) { call.say = line; return CreateThread(NULL, 0, call_thread, NULL, 0, NULL); }
static bool answered(HANDLE t, const char *with) { const bool in = WaitForSingleObject(t, 5000) == WAIT_OBJECT_0; CloseHandle(t); return in && call.got == strlen(with) && !memcmp(answer, with, call.got); }
static void agents(void) {
    puts("Agents");
    CHECK(kt_call((const uint8_t *)"{}", 2, false, answer, sizeof answer) == 0); // nobody is listening yet
    CHECK(kt_link_start(NULL, 0) == 0);
    HANDLE t = say("{\"tool\":\"get\",\n\"args\":{\"client\":\"no\"},\"client\":\"Zo\\u00eb \\\"x\\\"\"}");
    const char *e = wait_for("ask", 3000);
    unsigned id = 0;
    CHECK(e && sscanf(e, "%u ", &id) == 1 && id && strstr(e, "\"tool\":\"get\"") && !strchr(e, '\n'));
    kt_reply(id + 1, (const uint8_t *)"wrong", 5);
    kt_reply(id, (const uint8_t *)"{\"ok\":\ntrue}", 12);
    CHECK(answered(t, "{\"ok\": true}"));
    t = say("not json");
    CHECK(answered(t, "{\"ok\":false,\"text\":\"That wasn't JSON.\"}"));
    // The same line stays open, and another name on it means the first agent left.
    t = say("{\"client\":\"Codex\"}");
    e = wait_for("gone", 3000);
    CHECK(e && !strcmp(e, "Zo\xC3\xAB \"x\""));
    e = wait_for("ask", 3000);
    if (e && sscanf(e, "%u ", &id) == 1) kt_reply(id, (const uint8_t *)"{}", 2);
    CHECK(answered(t, "{}"));
    CHECK(kt_link_start(NULL, 0) == -2 && wait_for("reopen", 3000)); // a second Keytray shows the first one
}
static void apps(void) {
    puts("Apps");
    kt_list(0);
    const char *e = wait_for("apps", 20000);
    int lines = 0, whole = 0;
    for (const char *p = e; p && *p; lines++) {
        const char *end = strchr(p, '\n'), *a = strchr(p, '\t'), *b = a ? strchr(a + 1, '\t') : NULL;
        if (b && a > p && b > a + 1 && (!end || b < end) && !strncmp(b + 1, "shell:AppsFolder\\", 17)) whole++;
        p = end ? end + 1 : NULL;
    }
    CHECK(lines > 0 && whole == lines);
    printf("     %d apps\n", lines);
    uint8_t path[2048];
    const uint64_t n = kt_self(path, sizeof path);
    CHECK(n > 4 && !memcmp(path + n - 4, ".exe", 4));
    CHECK(kt_running((const uint8_t *)"test-native.exe", 15));
    CHECK(!kt_running((const uint8_t *)"no-such-program.exe", 19));
}

int main(void) {
    wchar_t home[MAX_PATH], temp[MAX_PATH];
    GetTempPathW(ARRAYSIZE(temp), temp);
    swprintf(home, ARRAYSIZE(home), L"%lskeytray-test-%lu", temp, GetCurrentProcessId());
    SetEnvironmentVariableW(L"KEYTRAY_HOME", home);
    _putenv("KEYTRAY_PAD=off");
    keys();
    addresses();
    agents();
    apps();
    puts(bad ? "FAILED" : "all good");
    return bad != 0;
}
