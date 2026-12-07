#define _POSIX_C_SOURCE 200809L
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/types.h>

/* Managed by the Forx collector; C only calls it. */
void *forx_gc_alloc(size_t size);

static const char *forx_os_text(const char *value) { return value ? value : ""; }

static const char *forx_os_managed_copy(const char *text) {
    size_t length = strlen(text);
    char *copy = forx_gc_alloc(length + 1);
    if (!copy) return "";
    memcpy(copy, text, length + 1);
    return copy;
}

const char *forx_os_getenv(const char *name) { return forx_os_text(getenv(name)); }
long long forx_os_hasEnv(const char *name) { return getenv(name) != NULL; }
long long forx_os_setEnv(const char *name, const char *value) { return setenv(name, value, 1) == 0; }

const char *forx_os_cwd(void) {
    char buffer[PATH_MAX];
    if (!getcwd(buffer, sizeof buffer)) return "";
    return forx_os_managed_copy(buffer);
}

const char *forx_os_hostname(void) {
    char buffer[256];
    if (gethostname(buffer, sizeof buffer) != 0) return "";
    buffer[sizeof buffer - 1] = '\0';
    return forx_os_managed_copy(buffer);
}

long long forx_os_pid(void) { return (long long)getpid(); }
long long forx_os_time(void) { return (long long)time(NULL); }

long long forx_os_monotonicMs(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (long long)ts.tv_sec * 1000LL + ts.tv_nsec / 1000000LL;
}

long long forx_os_exists(const char *path) { return access(path, F_OK) == 0; }

long long forx_os_isDir(const char *path) {
    struct stat info;
    return stat(path, &info) == 0 && S_ISDIR(info.st_mode);
}

long long forx_os_mkdir(const char *path) { return mkdir(path, 0755) == 0; }
long long forx_os_remove(const char *path) { return remove(path) == 0; }

long long forx_os_shell(const char *command) {
    int status = system(command);
    if (status == -1) return -1;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

void forx_os_exit(long long code) { exit((int)code); }
