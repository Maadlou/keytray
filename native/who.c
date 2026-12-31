#include "kt.h"
#include <libproc.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <stdlib.h>
#include <string.h>

// Helpers of Karabiner and Logi Options+ aren't apps, so this looks at every process and not at NSWorkspace.
bool kt_running(const uint8_t *part, size_t n) {
    char want[128];
    if (!n || n >= sizeof want) return false;
    memcpy(want, part, n);
    want[n] = 0;
    int size = proc_listallpids(NULL, 0);
    pid_t *pids = size > 0 ? calloc((size_t)size + 64, sizeof *pids) : NULL;
    if (!pids) return false;
    int count = proc_listallpids(pids, (int)(((size_t)size + 64) * sizeof *pids));
    bool found = false;
    char path[PROC_PIDPATHINFO_MAXSIZE];
    for (int i = 0; i < count && !found; i++) found = proc_pidpath(pids[i], path, sizeof path) > 0 && strstr(path, want);
    free(pids);
    return found;
}

uint64_t kt_self(uint8_t *out, size_t n) {
    char raw[PATH_MAX], real[PATH_MAX];
    uint32_t size = sizeof raw;
    if (_NSGetExecutablePath(raw, &size) || !realpath(raw, real)) return 0;
    size_t len = strlen(real);
    if (len > n) return 0;
    memcpy(out, real, len);
    return len;
}
