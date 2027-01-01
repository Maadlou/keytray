// The line between `keytray --mcp`, which an agent starts, and the running app: a named pipe only this user can open,
// carrying one JSON value a line. The app's end answers through kt_reply. It also makes sure only one Keytray runs.
#include "win.h"
#include <sddl.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LARGEST_LINE = 1 << 20, ANSWER_MS = 30000, MOST = 64 };

// One pipe for each folder Keytray saves in.
static const wchar_t *pipe_name(void) {
    static wchar_t name[64];
    uint64_t h = 14695981039346656037u;
    for (const wchar_t *p = kt_folder(); *p; p++) {
        wchar_t c = *p == L'/' ? L'\\' : *p;
        CharLowerBuffW(&c, 1);
        h = (h ^ c) * 1099511628211u;
    }
    swprintf(name, ARRAYSIZE(name), L"\\\\.\\pipe\\keytray-%016llx", (unsigned long long)h);
    return name;
}
static TOKEN_USER *user_of(HANDLE process) {
    HANDLE t = NULL;
    DWORD n = 0;
    TOKEN_USER *u = NULL;
    if (!OpenProcessToken(process, TOKEN_QUERY, &t)) return NULL;
    GetTokenInformation(t, TokenUser, NULL, 0, &n);
    if (n && (u = malloc(n)) && !GetTokenInformation(t, TokenUser, u, n, &n)) { free(u); u = NULL; }
    CloseHandle(t);
    return u;
}
// Whether the program at the other end belongs to this user.
static bool same_user(ULONG pid) {
    const HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    TOKEN_USER *a = p ? user_of(p) : NULL, *b = user_of(GetCurrentProcess());
    const bool same = a && b && EqualSid(a->User.Sid, b->User.Sid);
    free(a); free(b);
    if (p) CloseHandle(p);
    return same;
}
static HANDLE dial(void) {
    for (int try = 0; try < 20; try++) {
        // The pipe's owner may find out who asks, and nothing more.
        const HANDLE h = CreateFileW(pipe_name(), GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            ULONG pid = 0;
            if (GetNamedPipeServerProcessId(h, &pid) && same_user(pid)) return h;
            CloseHandle(h);
            return NULL;
        }
        if (GetLastError() != ERROR_PIPE_BUSY) return NULL;
        WaitNamedPipeW(pipe_name(), 100);
    }
    return NULL;
}
// Reads or writes, waiting at most `ms`. How much, or 0 when it didn't work.
static DWORD move(HANDLE h, void *b, DWORD n, bool write, DWORD ms) {
    OVERLAPPED o = {.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL)};
    DWORD got = 0;
    if (!o.hEvent) return 0;
    if ((write ? WriteFile(h, b, n, NULL, &o) : ReadFile(h, b, n, NULL, &o)) || GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(o.hEvent, ms) != WAIT_OBJECT_0) CancelIoEx(h, &o);
        if (!GetOverlappedResult(h, &o, &got, TRUE)) got = 0;
    }
    CloseHandle(o.hEvent);
    return got;
}
static bool put(HANDLE h, const char *t, size_t n) {
    while (n) {
        const DWORD k = move(h, (void *)t, (DWORD)min(n, 65536), true, 1000);
        if (!k) return false;
        t += k; n -= k;
    }
    return true;
}
// Line breaks in JSON are only decoration, so they can go.
static char *one_line(const uint8_t *t, size_t n) {
    char *p = malloc(n + 1);
    if (!p) return NULL;
    for (size_t i = 0; i < n; i++) p[i] = t[i] == '\n' || t[i] == '\r' ? ' ' : (char)t[i];
    p[n] = '\n';
    return p;
}

// The app's end. Each agent has a thread that reads its lines and waits for the answers, one at a time.

typedef struct { bool here; char name[256]; uint32_t asking; char *answer; size_t answer_n; } agent;
static SRWLOCK mu = SRWLOCK_INIT; // guards everything below
static CONDITION_VARIABLE answered = CONDITION_VARIABLE_INIT;
static agent agents[MOST];
static uint32_t last_id;

// Call with `mu` held, after `name` is no longer in the list.
static void gone(const char *name) {
    if (!*name) return;
    for (int i = 0; i < MOST; i++) if (agents[i].here && !strcmp(agents[i].name, name)) return; // still here on another line
    kt_post("gone", name, strlen(name));
}
static int hex4(const char *p) {
    int v = 0;
    for (int i = 0; i < 4; i++) {
        const char c = p[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
        if (d < 0) return -1;
        v = v << 4 | d;
    }
    return v;
}
// Reads a JSON string that starts at `p`, past its quote. Returns where it ends, or NULL. `out` may be NULL.
static const char *json_text(const char *p, const char *end, char *out, size_t cap) {
    wchar_t w[2];
    size_t n = 0;
    while (p < end && *p != '"') {
        char b[8];
        int k = 1;
        b[0] = *p++;
        if (b[0] == '\\') {
            if (p >= end) return NULL;
            const char c = *p++;
            if (c == 'u') {
                if (end - p < 4) return NULL;
                int v = hex4(p), units = 1;
                if (v < 0) return NULL;
                p += 4;
                w[0] = (wchar_t)v;
                if (IS_HIGH_SURROGATE(w[0]) && end - p >= 6 && p[0] == '\\' && p[1] == 'u' && (v = hex4(p + 2)) >= 0 && IS_LOW_SURROGATE(v)) { w[1] = (wchar_t)v; units = 2; p += 6; }
                k = WideCharToMultiByte(CP_UTF8, 0, w, units, b, sizeof b, NULL, NULL);
            } else b[0] = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
        }
        if (out && n + (size_t)k < cap) { memcpy(out + n, b, (size_t)k); n += (size_t)k; }
    }
    if (out) out[n] = 0;
    return p < end ? p + 1 : NULL;
}
// The `client` of a JSON object into `out`. False when the line isn't an object. src/agent.blood reads the rest.
static bool client_of(const char *p, size_t n, char *out, size_t cap) {
    const char *end = p + n;
    int deep = 0;
    bool key = false;
    while (p < end && *p == ' ') p++;
    if (p >= end || *p != '{') return false;
    while (p < end) {
        const char c = *p++;
        if (c == '{' || c == '[') { deep++; key = c == '{'; }
        else if (c == '}' || c == ']') { if (!--deep) { while (p < end && (*p == ' ' || *p == '\t')) p++; return p == end; } key = false; }
        else if (c == ',') key = true;
        else if (c == '"') {
            char name[16];
            const bool mine = deep == 1 && key;
            if (!(p = json_text(p, end, mine ? name : NULL, sizeof name))) return false;
            key = false;
            if (!mine || strcmp(name, "client")) continue;
            while (p < end && (*p == ' ' || *p == ':')) p++;
            if (p < end && *p == '"' && !(p = json_text(p + 1, end, out, cap))) return false;
        }
    }
    return false;
}
// Takes one line. False when the agent has to go.
static bool take_line(agent *a, HANDLE h, char *line, size_t n) {
    static const char no[] = "{\"ok\":false,\"text\":\"That wasn't JSON.\"}\n", late[] = "{\"ok\":false,\"text\":\"Keytray took too long to answer. Try again.\"}\n";
    if (n == 5 && !memcmp(line, "front", 5)) { kt_post("reopen", NULL, 0); return true; }
    char name[sizeof a->name], was[sizeof a->name];
    strcpy(name, a->name);
    if (!client_of(line, n, name, sizeof name)) return put(h, no, sizeof no - 1);
    AcquireSRWLockExclusive(&mu);
    strcpy(was, a->name);
    strcpy(a->name, name);
    if (strcmp(was, name)) gone(was);
    if (!++last_id) last_id = 1;
    const uint32_t id = a->asking = last_id;
    ReleaseSRWLockExclusive(&mu);
    char *e = malloc(n + 16);
    if (!e) return false;
    const int k = sprintf(e, "%u ", id);
    memcpy(e + k, line, n);
    kt_post("ask", e, (size_t)k + n);
    free(e);
    const ULONGLONG until = GetTickCount64() + ANSWER_MS;
    AcquireSRWLockExclusive(&mu);
    for (ULONGLONG now; !a->answer && (now = GetTickCount64()) < until;) {
        SleepConditionVariableSRW(&answered, &mu, (DWORD)min(until - now, 250), 0);
        // An agent that hangs up while it waits is gone right away.
        if (!a->answer && !PeekNamedPipe(h, NULL, 0, NULL, NULL, NULL)) break;
    }
    char *answer = a->answer;
    const size_t answer_n = a->answer_n;
    a->answer = NULL;
    a->asking = 0;
    ReleaseSRWLockExclusive(&mu);
    const bool ok = answer ? put(h, answer, answer_n) : put(h, late, sizeof late - 1);
    free(answer);
    return ok;
}
static DWORD WINAPI agent_thread(void *pipe) {
    const HANDLE h = pipe;
    agent *a = NULL;
    AcquireSRWLockExclusive(&mu);
    for (int i = 0; i < MOST && !a; i++) if (!agents[i].here) { a = &agents[i]; *a = (agent){.here = true}; }
    ReleaseSRWLockExclusive(&mu);
    char *in = a ? malloc(LARGEST_LINE) : NULL;
    size_t n = 0;
    for (bool ok = in; ok;) {
        const DWORD k = n < LARGEST_LINE - 64 ? move(h, in + n, (DWORD)(LARGEST_LINE - 64 - n), false, INFINITE) : 0;
        if (!k) break;
        n += k;
        size_t at = 0;
        for (char *end; ok && (end = memchr(in + at, '\n', n - at));) {
            const size_t len = (size_t)(end - in) - at;
            if (len) ok = take_line(a, h, in + at, len);
            at += len + 1;
        }
        memmove(in, in + at, n - at);
        n -= at;
    }
    free(in);
    if (a) {
        AcquireSRWLockExclusive(&mu);
        a->here = false;
        free(a->answer);
        a->answer = NULL;
        gone(a->name);
        ReleaseSRWLockExclusive(&mu);
    }
    DisconnectNamedPipe(h);
    CloseHandle(h);
    return 0;
}
static HANDLE new_door(bool first) {
    TOKEN_USER *me = user_of(GetCurrentProcess());
    wchar_t *sid = NULL, rules[256];
    SECURITY_ATTRIBUTES who = {.nLength = sizeof who};
    HANDLE h = INVALID_HANDLE_VALUE;
    if (me && ConvertSidToStringSidW(me->User.Sid, &sid)) {
        swprintf(rules, ARRAYSIZE(rules), L"D:P(A;;GA;;;%ls)", sid); // this user and nobody else
        if (ConvertStringSecurityDescriptorToSecurityDescriptorW(rules, SDDL_REVISION_1, &who.lpSecurityDescriptor, NULL))
            h = CreateNamedPipeW(pipe_name(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0), PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, &who);
    }
    if (sid) LocalFree(sid);
    if (who.lpSecurityDescriptor) LocalFree(who.lpSecurityDescriptor);
    free(me);
    return h;
}
static DWORD WINAPI door_thread(void *pipe) {
    for (HANDLE h = pipe;;) {
        OVERLAPPED o = {.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL)};
        DWORD n;
        const bool came = ConnectNamedPipe(h, &o) || GetLastError() == ERROR_PIPE_CONNECTED || (GetLastError() == ERROR_IO_PENDING && GetOverlappedResult(h, &o, &n, TRUE));
        if (o.hEvent) CloseHandle(o.hEvent);
        // The next one is ready before this one is looked after, so nobody finds the door closed.
        HANDLE next = new_door(false);
        ULONG pid = 0;
        const HANDLE t = came && GetNamedPipeClientProcessId(h, &pid) && same_user(pid) ? CreateThread(NULL, 0, agent_thread, h, 0, NULL) : NULL;
        if (t) CloseHandle(t); else CloseHandle(h);
        while (next == INVALID_HANDLE_VALUE) { Sleep(500); next = new_door(false); }
        h = next;
    }
}
int32_t kt_link_start(const uint8_t *home, size_t n) {
    (void)home; (void)n;
    wchar_t path[MAX_PATH * 2];
    if (!*kt_folder()) return -1;
    CreateDirectoryW(kt_folder(), NULL);
    swprintf(path, ARRAYSIZE(path), L"%ls\\agent.lock", kt_folder());
    // Held until this process ends, however it ends.
    const HANDLE lock = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, NULL);
    if (lock == INVALID_HANDLE_VALUE) {
        if (GetLastError() != ERROR_SHARING_VIOLATION) return -1;
        const HANDLE h = dial();
        if (h) {
            ULONG pid = 0;
            if (GetNamedPipeServerProcessId(h, &pid)) AllowSetForegroundWindow(pid);
            put(h, "front\n", 6);
            FlushFileBuffers(h);
            CloseHandle(h);
        }
        return -2;
    }
    const HANDLE h = new_door(true);
    if (h == INVALID_HANDLE_VALUE) return -1;
    const HANDLE t = CreateThread(NULL, 0, door_thread, h, 0, NULL);
    if (!t) { CloseHandle(h); return -1; }
    CloseHandle(t);
    return 0;
}
void kt_reply(uint32_t id, const uint8_t *t, size_t n) {
    char *line = id ? one_line(t, n) : NULL;
    if (!line) return;
    AcquireSRWLockExclusive(&mu);
    for (int i = 0; i < MOST && line; i++) if (agents[i].here && agents[i].asking == id && !agents[i].answer) { agents[i].answer = line; agents[i].answer_n = n + 1; line = NULL; }
    WakeAllConditionVariable(&answered);
    ReleaseSRWLockExclusive(&mu);
    free(line);
}

// The agent's end

static void open_app(void) {
    wchar_t me[MAX_PATH * 4], line[MAX_PATH * 4 + 32];
    const DWORD n = GetModuleFileNameW(NULL, me, ARRAYSIZE(me));
    if (!n || n == ARRAYSIZE(me)) return;
    swprintf(line, ARRAYSIZE(line), L"\"%ls\" --background", me);
    // It inherits nothing, so its output can't end up in the agent's conversation. An agent may end everything it started,
    // and Keytray should go on after that when it's allowed to.
    STARTUPINFOW how = {.cb = sizeof how};
    PROCESS_INFORMATION p;
    const DWORD flags = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP;
    if (!CreateProcessW(me, line, NULL, NULL, FALSE, flags | CREATE_BREAKAWAY_FROM_JOB, NULL, NULL, &how, &p) && !CreateProcessW(me, line, NULL, NULL, FALSE, flags, NULL, NULL, &how, &p)) return;
    CloseHandle(p.hThread);
    CloseHandle(p.hProcess);
}
// One line up to `cap` long, or 0.
static size_t read_line(HANDLE h, uint8_t *out, size_t cap) {
    size_t n = 0;
    while (n < cap) {
        const DWORD k = move(h, out + n, (DWORD)min(cap - n, 65536), false, ANSWER_MS + 5000);
        if (!k) return 0;
        const uint8_t *end = memchr(out + n, '\n', k);
        if (end) return (size_t)(end - out);
        n += k;
    }
    return 0;
}
uint64_t kt_call(const uint8_t *t, size_t n, bool start, uint8_t *out, size_t cap) {
    static SRWLOCK one = SRWLOCK_INIT;
    static HANDLE h;
    size_t got = 0;
    char *line = one_line(t, n);
    if (!line) return 0;
    AcquireSRWLockExclusive(&one);
    for (int try = 0; try < 2 && !got; try++) {
        const bool kept = h;
        if (!kept) h = dial();
        if (!h && start) {
            open_app();
            for (int i = 0; i < 80 && !h; i++) { Sleep(100); h = dial(); }
        }
        if (!h) break;
        if (put(h, line, n + 1)) got = read_line(h, out, cap);
        if (!got) { CloseHandle(h); h = NULL; }
        if (!kept) break; // only a line left over from an app that has since quit is worth a second try
    }
    ReleaseSRWLockExclusive(&one);
    free(line);
    return got;
}
bool kt_no_input(uint32_t ms) {
    const HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE) return WaitForSingleObject(in, ms) == WAIT_TIMEOUT;
    for (const ULONGLONG until = GetTickCount64() + ms;;) {
        DWORD n = 0;
        if (!PeekNamedPipe(in, NULL, 0, NULL, &n, NULL) || n) return false; // something to read, or the end
        if (GetTickCount64() >= until) return true;
        Sleep(10);
    }
}
