// The line between `keytray --mcp`, which an agent starts, and the running app: a private Unix socket carrying one JSON
// value a line. The app's end answers through kt_reply. It also makes sure only one Keytray runs.
#include "kt.h"
#import <Foundation/Foundation.h>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <poll.h>
#include <pthread.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

extern char **environ;
enum { LARGEST_LINE = 1 << 20, ANSWER_S = 30 };

static NSString *folder(NSString *home) { return [home stringByAppendingPathComponent:@"Library/Application Support/Keytray"]; }
static int dial(NSString *home) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    const char *path = [folder(home) stringByAppendingPathComponent:@"agent.sock"].fileSystemRepresentation;
    if (strlcpy(a.sun_path, path, sizeof a.sun_path) >= sizeof a.sun_path) return -1;
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &(int){1}, sizeof(int));
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
    return fd;
}
static bool put(int fd, const void *bytes, size_t n) {
    for (const char *p = bytes; n;) {
        const ssize_t k = write(fd, p, n);
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return false;
        p += k; n -= (size_t)k;
    }
    return true;
}
// Line breaks in JSON are only decoration, so they can go.
static NSData *one_line(const uint8_t *t, size_t n) {
    NSMutableData *d = [NSMutableData dataWithBytes:t length:n];
    char *p = d.mutableBytes;
    for (size_t i = 0; i < n; i++) if (p[i] == '\n' || p[i] == '\r') p[i] = ' ';
    [d appendBytes:"\n" length:1];
    return d;
}

// The app's end. Everything here happens on `q`.

@interface KtAgent : NSObject {
  @public
    int fd;
    NSMutableData *in;
    NSString *name;
    uint32_t asking; // the request it waits for, or 0
    dispatch_source_t source;
}
@end
@implementation KtAgent @end

static dispatch_queue_t q;
static NSMutableArray<KtAgent *> *agents;
static dispatch_source_t door;

static void gone(NSString *name) {
    for (KtAgent *b in agents) if ([b->name isEqualToString:name]) return; // still here on another line
    NSData *d = [name dataUsingEncoding:NSUTF8StringEncoding];
    if (d.length) kt_post("gone", d.bytes, d.length);
}
static void leave(KtAgent *a) {
    if (![agents containsObject:a]) return;
    [agents removeObject:a];
    dispatch_source_cancel(a->source);
    gone(a->name);
}
static void next_line(KtAgent *a);
static void answer(KtAgent *a, NSData *line) {
    a->asking = 0;
    if (put(a->fd, line.bytes, line.length)) next_line(a); else leave(a);
}
static void take_line(KtAgent *a, NSData *line) {
    static uint32_t last;
    if ([line isEqualToData:[NSData dataWithBytes:"front" length:5]]) { kt_post("reopen", NULL, 0); return; }
    NSDictionary *d = [NSJSONSerialization JSONObjectWithData:line options:0 error:nil];
    if (![d isKindOfClass:NSDictionary.class]) {
        static const char no[] = "{\"ok\":false,\"text\":\"That wasn't JSON.\"}\n";
        if (!put(a->fd, no, sizeof no - 1)) leave(a);
        return;
    }
    NSString *was = a->name;
    if ([d[@"client"] isKindOfClass:NSString.class]) a->name = d[@"client"];
    if (was && ![was isEqualToString:a->name]) gone(was);
    if (!++last) last = 1;
    const uint32_t id = a->asking = last;
    NSMutableData *e = [[NSString stringWithFormat:@"%u ", id] dataUsingEncoding:NSUTF8StringEncoding].mutableCopy;
    [e appendData:line];
    kt_post("ask", e.bytes, e.length);
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, ANSWER_S * NSEC_PER_SEC), q, ^{
        static const char late[] = "{\"ok\":false,\"text\":\"Keytray took too long to answer. Try again.\"}\n";
        if (a->asking == id && [agents containsObject:a]) answer(a, [NSData dataWithBytes:late length:sizeof late - 1]);
    });
}
// One request at a time per agent, so answers come back in order.
static void next_line(KtAgent *a) {
    const char *b = a->in.bytes;
    size_t at = 0;
    while (!a->asking && [agents containsObject:a]) {
        const char *end = at < a->in.length ? memchr(b + at, '\n', a->in.length - at) : NULL;
        if (!end) break;
        NSData *line = [NSData dataWithBytes:b + at length:(size_t)(end - b) - at];
        at += line.length + 1;
        if (line.length) take_line(a, line);
    }
    [a->in replaceBytesInRange:NSMakeRange(0, at) withBytes:NULL length:0];
}
static void welcome(int fd) {
    uid_t who; gid_t group;
    if (getpeereid(fd, &who, &group) || who != getuid() || agents.count >= 64) { close(fd); return; }
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, 0); // it inherits not waiting from the door
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &(int){1}, sizeof(int));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &(struct timeval){.tv_sec = 1}, sizeof(struct timeval));
    KtAgent *a = [KtAgent new];
    a->fd = fd;
    a->in = [NSMutableData new];
    a->source = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
    dispatch_source_set_event_handler(a->source, ^{
        char b[65536];
        const ssize_t n = recv(fd, b, sizeof b, MSG_DONTWAIT);
        if (n < 0 && (errno == EINTR || errno == EAGAIN)) return;
        if (n <= 0 || a->in.length + (size_t)n > LARGEST_LINE - 64) { leave(a); return; }
        [a->in appendBytes:b length:(NSUInteger)n];
        next_line(a);
    });
    dispatch_source_set_cancel_handler(a->source, ^{ close(fd); });
    [agents addObject:a];
    dispatch_resume(a->source);
}
int32_t kt_link_start(const uint8_t *home, size_t n) {
    NSString *h = [[NSString alloc] initWithBytes:home length:n encoding:NSUTF8StringEncoding], *dir = folder(h);
    if (!h.length || ![NSFileManager.defaultManager createDirectoryAtPath:dir withIntermediateDirectories:YES attributes:nil error:nil]) return -1;
    chmod(dir.fileSystemRepresentation, 0700);
    // Held until this process ends, however it ends. That also makes a socket file left behind safe to replace.
    const int lock = open([dir stringByAppendingPathComponent:@"agent.lock"].fileSystemRepresentation, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (lock < 0) return -1;
    if (flock(lock, LOCK_EX | LOCK_NB)) {
        close(lock);
        const int fd = dial(h);
        if (fd >= 0) { put(fd, "front\n", 6); close(fd); }
        return -2;
    }
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    const char *path = [dir stringByAppendingPathComponent:@"agent.sock"].fileSystemRepresentation;
    if (strlcpy(a.sun_path, path, sizeof a.sun_path) >= sizeof a.sun_path) return -1;
    unlink(path);
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    if (bind(fd, (struct sockaddr *)&a, sizeof a) || chmod(path, 0600) || listen(fd, 16)) { close(fd); return -1; }
    fcntl(fd, F_SETFL, O_NONBLOCK); // whoever knocked may be gone before accept
    q = dispatch_queue_create("keytray.agents", DISPATCH_QUEUE_SERIAL);
    agents = [NSMutableArray new];
    door = dispatch_source_create(DISPATCH_SOURCE_TYPE_READ, (uintptr_t)fd, 0, q);
    dispatch_source_set_event_handler(door, ^{
        const int c = accept(fd, NULL, NULL);
        if (c >= 0) welcome(c);
    });
    dispatch_resume(door);
    return 0;
}
void kt_reply(uint32_t id, const uint8_t *t, size_t n) {
    if (!q || !id) return;
    NSData *line = one_line(t, n);
    dispatch_async(q, ^{
        for (KtAgent *a in agents) if (a->asking == id) { answer(a, line); return; }
    });
}

// The agent's end

static void open_app(void) {
    pid_t child;
    NSString *app = NSBundle.mainBundle.bundlePath;
    if ([app hasSuffix:@".app"]) {
        char *args[] = {"open", "-g", "-a", (char *)app.fileSystemRepresentation, "--args", "--background", NULL};
        posix_spawn(&child, "/usr/bin/open", NULL, NULL, args, environ);
        return;
    }
    // Straight from the build folder. Its output must not end up in the agent's conversation.
    char me[4096];
    uint32_t n = sizeof me;
    if (_NSGetExecutablePath(me, &n)) return;
    posix_spawn_file_actions_t files;
    posix_spawnattr_t how;
    posix_spawn_file_actions_init(&files);
    for (int fd = 0; fd < 3; fd++) posix_spawn_file_actions_addopen(&files, fd, "/dev/null", O_RDWR, 0);
    posix_spawnattr_init(&how);
    posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSID | POSIX_SPAWN_CLOEXEC_DEFAULT);
    char *args[] = {me, "--background", NULL};
    posix_spawn(&child, me, &files, &how, args, environ);
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&how);
}
// One line up to `cap` long, or 0.
static size_t read_line(int fd, uint8_t *out, size_t cap) {
    size_t n = 0;
    while (n < cap && poll(&(struct pollfd){fd, POLLIN, 0}, 1, (ANSWER_S + 5) * 1000) > 0) {
        const ssize_t k = read(fd, out + n, cap - n);
        if (k <= 0) return 0;
        uint8_t *end = memchr(out + n, '\n', (size_t)k);
        if (end) return (size_t)(end - out);
        n += (size_t)k;
    }
    return 0;
}
uint64_t kt_call(const uint8_t *t, size_t n, bool start, uint8_t *out, size_t cap) {
    static pthread_mutex_t one = PTHREAD_MUTEX_INITIALIZER;
    static int fd = -1;
    size_t got = 0;
    @autoreleasepool {
        NSString *home = @(getenv("HOME") ?: "");
        NSData *line = one_line(t, n);
        pthread_mutex_lock(&one);
        for (int try = 0; try < 2 && !got; try++) {
            const bool kept = fd >= 0;
            if (!kept) fd = dial(home);
            if (fd < 0 && start) {
                open_app();
                for (int i = 0; i < 80 && fd < 0; i++) { usleep(100000); fd = dial(home); }
            }
            if (fd < 0) break;
            if (put(fd, line.bytes, line.length)) got = read_line(fd, out, cap);
            if (!got) { close(fd); fd = -1; }
            if (!kept) break; // only a line left over from an app that has since quit is worth a second try
        }
        pthread_mutex_unlock(&one);
    }
    return got;
}
bool kt_no_input(uint32_t ms) { return poll(&(struct pollfd){STDIN_FILENO, POLLIN, 0}, 1, (int)ms) == 0; }
