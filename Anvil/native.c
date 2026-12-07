// Anvil native — improved version
// Solid sockets, better HTTP/1.1 parsing, Temper Models with real checks,
// response building, and error isolation.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <ctype.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <pthread.h>

#define MAX_ROUTES      64
#define MAX_ERRORS      128
#define MAX_MODELS      32
#define MAX_FIELDS      32
#define BUF_SIZE        32768
#define MAX_BODY        (1024 * 1024)
#define MAX_HEADER      8192

extern void *forx_gc_alloc(size_t);

typedef struct {
    char msg[320];
    int code;
} ErrorEntry;

typedef struct {
    char path[256];
    char method[16];
    int used;
} Route;

typedef struct {
    char name[64];
    char typ[16];
    int maxBytes;
    int required;
} Field;

typedef struct {
    char name[64];
    Field fields[MAX_FIELDS];
    int fieldCount;
    int used;
} TemperModel;

static struct {
    int listener_fd;
    int healthy;
    char recentError[512];
    ErrorEntry errors[MAX_ERRORS];
    int errorCount;
    Route routes[MAX_ROUTES];
    int routeCount;
    TemperModel models[MAX_MODELS];
    int modelCount;
    pthread_mutex_t lock;
} g = {
    .listener_fd = -1,
    .healthy = 1,
    .errorCount = 0,
    .routeCount = 0,
    .modelCount = 0
};

static void add_error(const char *msg, int code) {
    pthread_mutex_lock(&g.lock);
    if (g.errorCount < MAX_ERRORS) {
        snprintf(g.errors[g.errorCount].msg, sizeof(g.errors[g.errorCount].msg), "%s", msg);
        g.errors[g.errorCount].code = code;
        g.errorCount++;
    }
    snprintf(g.recentError, sizeof(g.recentError), "%s", msg);
    pthread_mutex_unlock(&g.lock);
}

static char *gc_strdup(const char *s) {
    if (!s) s = "";
    size_t n = strlen(s) + 1;
    char *p = forx_gc_alloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

static char *gc_strndup(const char *s, size_t n) {
    char *p = forx_gc_alloc(n + 1);
    if (!p) return gc_strdup("");
    memcpy(p, s, n);
    p[n] = 0;
    return p;
}

// ========== Lifecycle ==========

long long forx_Anvil_create(void) {
    pthread_mutex_init(&g.lock, NULL);
    g.healthy = 1;
    g.errorCount = 0;
    g.routeCount = 0;
    g.modelCount = 0;
    memset(g.routes, 0, sizeof(g.routes));
    memset(g.models, 0, sizeof(g.models));
    g.recentError[0] = 0;
    return 1;
}

long long forx_Anvil_serve(long long app, const char *host, long long port) {
    (void)app;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        add_error("socket() failed", 1001);
        g.healthy = 0;
        return -1;
    }
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr = {0};
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host && *host ? host : "127.0.0.1", &addr.sin_addr) != 1) {
        add_error("invalid host", 1005);
        close(fd);
        g.healthy = 0;
        return -1;
    }
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        add_error("bind failed", 1002);
        close(fd);
        g.healthy = 0;
        return -1;
    }
    if (listen(fd, 128) < 0) {
        add_error("listen failed", 1003);
        close(fd);
        g.healthy = 0;
        return -1;
    }
    g.listener_fd = fd;
    g.healthy = 1;
    return fd;
}

long long forx_Anvil_hang(long long app) {
    (void)app;
    if (g.listener_fd < 0 || !g.healthy) return -1;

    struct sockaddr_in cli;
    socklen_t len = sizeof(cli);
    int client = accept(g.listener_fd, (struct sockaddr *)&cli, &len);
    if (client < 0) {
        if (errno != EINTR && errno != EAGAIN) {
            add_error("accept failed", 1004);
        }
        return -1;
    }
    return client;
}

void forx_Anvil_shutdown(long long app) {
    (void)app;
    if (g.listener_fd >= 0) {
        close(g.listener_fd);
        g.listener_fd = -1;
    }
    g.healthy = 0;
}

long long forx_Anvil_isHealthy(long long app) { (void)app; return g.healthy; }
char *forx_Anvil_recentError(long long app) { (void)app; return gc_strdup(g.recentError); }

void forx_Anvil_printErrorList(long long app) {
    (void)app;
    pthread_mutex_lock(&g.lock);
    for (int i = 0; i < g.errorCount; i++) {
        fprintf(stderr, "[Anvil %d] %s\n", g.errors[i].code, g.errors[i].msg);
    }
    pthread_mutex_unlock(&g.lock);
}

void forx_Anvil_clearErrors(long long app) {
    (void)app;
    pthread_mutex_lock(&g.lock);
    g.errorCount = 0;
    g.recentError[0] = 0;
    pthread_mutex_unlock(&g.lock);
}

// ========== Routing ==========

long long forx_Anvil_routeSet(long long app, long long slot, const char *path, const char *method) {
    (void)app;
    if (slot < 0 || slot >= MAX_ROUTES) return -1;
    strncpy(g.routes[slot].path, path ? path : "", sizeof(g.routes[slot].path) - 1);
    strncpy(g.routes[slot].method, method ? method : "", sizeof(g.routes[slot].method) - 1);
    g.routes[slot].used = 1;
    if (slot >= g.routeCount) g.routeCount = (int)slot + 1;
    return slot;
}

long long forx_Anvil_routeCount(long long app) { (void)app; return g.routeCount; }

long long forx_Anvil_matchRoute(long long app, const char *method, const char *path) {
    (void)app;
    if (!path) path = "/";
    if (!method) method = "GET";
    for (int i = 1; i < g.routeCount && i < MAX_ROUTES; i++) {
        if (!g.routes[i].used) continue;
        if (strcmp(g.routes[i].path, path) == 0) {
            if (g.routes[i].method[0] == 0 || strcasecmp(g.routes[i].method, method) == 0) {
                return i;
            }
        }
    }
    return 0; // default slot
}

// ========== Request parsing ==========

static struct {
    char method[16];
    char path[512];
    char query[1024];
    char headers[MAX_HEADER];
    char body[MAX_BODY];
    int contentLength;
    int keepAlive;
    char remote[64];
    int valid;
} lastReq;

long long forx_Anvil_parseRequest(long long fd) {
    memset(&lastReq, 0, sizeof(lastReq));
    char buf[BUF_SIZE];
    ssize_t n = recv((int)fd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) {
        lastReq.valid = 0;
        return -1;
    }
    buf[n] = 0;

    // Request line
    char *lineEnd = strstr(buf, "\r\n");
    if (!lineEnd) {
        lastReq.valid = 0;
        return -1;
    }
    *lineEnd = 0;
    char *sp1 = strchr(buf, ' ');
    char *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL;
    if (!sp1 || !sp2) {
        lastReq.valid = 0;
        return -1;
    }
    size_t ml = (size_t)(sp1 - buf);
    if (ml >= sizeof(lastReq.method)) ml = sizeof(lastReq.method) - 1;
    memcpy(lastReq.method, buf, ml);
    lastReq.method[ml] = 0;

    char *pathStart = sp1 + 1;
    char *qmark = strchr(pathStart, '?');
    if (qmark && qmark < sp2) {
        size_t pl = (size_t)(qmark - pathStart);
        if (pl >= sizeof(lastReq.path)) pl = sizeof(lastReq.path) - 1;
        memcpy(lastReq.path, pathStart, pl);
        lastReq.path[pl] = 0;
        size_t ql = (size_t)(sp2 - qmark - 1);
        if (ql >= sizeof(lastReq.query)) ql = sizeof(lastReq.query) - 1;
        memcpy(lastReq.query, qmark + 1, ql);
        lastReq.query[ql] = 0;
    } else {
        size_t pl = (size_t)(sp2 - pathStart);
        if (pl >= sizeof(lastReq.path)) pl = sizeof(lastReq.path) - 1;
        memcpy(lastReq.path, pathStart, pl);
        lastReq.path[pl] = 0;
    }

    // Headers
    char *headersStart = lineEnd + 2;
    char *bodyStart = strstr(headersStart, "\r\n\r\n");
    if (bodyStart) {
        size_t hlen = (size_t)(bodyStart - headersStart);
        if (hlen >= sizeof(lastReq.headers)) hlen = sizeof(lastReq.headers) - 1;
        memcpy(lastReq.headers, headersStart, hlen);
        lastReq.headers[hlen] = 0;
        bodyStart += 4;
        size_t blen = strlen(bodyStart);
        if (blen >= sizeof(lastReq.body)) blen = sizeof(lastReq.body) - 1;
        memcpy(lastReq.body, bodyStart, blen);
        lastReq.body[blen] = 0;
        lastReq.contentLength = (int)blen;
    } else {
        strncpy(lastReq.headers, headersStart, sizeof(lastReq.headers) - 1);
    }

    // Simple Content-Length / Connection detection
    if (strcasestr(lastReq.headers, "Connection: keep-alive") ||
        strcasestr(lastReq.headers, "connection: keep-alive")) {
        lastReq.keepAlive = 1;
    }
    lastReq.valid = 1;
    return 0;
}

char *forx_Anvil_reqMethod(void) { return gc_strdup(lastReq.method); }
char *forx_Anvil_reqPath(void) { return gc_strdup(lastReq.path); }
char *forx_Anvil_reqQueryRaw(void) { return gc_strdup(lastReq.query); }
char *forx_Anvil_reqHeaders(void) { return gc_strdup(lastReq.headers); }
char *forx_Anvil_reqBody(void) { return gc_strdup(lastReq.body); }
long long forx_Anvil_reqContentLength(void) { return lastReq.contentLength; }
long long forx_Anvil_reqKeepAlive(void) { return lastReq.keepAlive; }

char *forx_Anvil_reqQuery(const char *key) {
    if (!key || !lastReq.query[0]) return gc_strdup("");
    char needle[128];
    snprintf(needle, sizeof(needle), "%s=", key);
    char *p = strstr(lastReq.query, needle);
    if (!p) return gc_strdup("");
    p += strlen(needle);
    char *end = strchr(p, '&');
    size_t n = end ? (size_t)(end - p) : strlen(p);
    return gc_strndup(p, n);
}

char *forx_Anvil_reqHeader(const char *name) {
    if (!name || !lastReq.headers[0]) return gc_strdup("");
    char needle[128];
    snprintf(needle, sizeof(needle), "%s:", name);
    char *p = strcasestr(lastReq.headers, needle);
    if (!p) return gc_strdup("");
    p += strlen(needle);
    while (*p == ' ' || *p == '\t') p++;
    char *end = strstr(p, "\r\n");
    size_t n = end ? (size_t)(end - p) : strlen(p);
    return gc_strndup(p, n);
}

char *forx_Anvil_reqCookie(const char *name) {
    char *cookie = forx_Anvil_reqHeader("Cookie");
    if (!cookie || !name) return gc_strdup("");
    char needle[128];
    snprintf(needle, sizeof(needle), "%s=", name);
    char *p = strstr(cookie, needle);
    if (!p) return gc_strdup("");
    p += strlen(needle);
    char *end = strchr(p, ';');
    size_t n = end ? (size_t)(end - p) : strlen(p);
    while (n > 0 && p[n - 1] == ' ') n--;
    return gc_strndup(p, n);
}

// ========== Response ==========

static struct {
    int status;
    char headers[2048];
    char body[MAX_BODY];
    int bodyLen;
    int ended;
} lastRes;

void forx_Anvil_resInit(void) {
    lastRes.status = 200;
    lastRes.headers[0] = 0;
    lastRes.body[0] = 0;
    lastRes.bodyLen = 0;
    lastRes.ended = 0;
}

void forx_Anvil_resStatus(long long code) {
    lastRes.status = (int)code;
}

void forx_Anvil_resSetHeader(const char *name, const char *value) {
    if (!name || !value) return;
    size_t used = strlen(lastRes.headers);
    if (used >= sizeof(lastRes.headers) - 4) return;
    snprintf(lastRes.headers + used, sizeof(lastRes.headers) - used,
             "%s: %s\r\n", name, value);
}

void forx_Anvil_resWrite(const char *data) {
    if (!data || lastRes.ended) return;
    size_t n = strlen(data);
    if (lastRes.bodyLen + n >= sizeof(lastRes.body)) n = sizeof(lastRes.body) - lastRes.bodyLen - 1;
    memcpy(lastRes.body + lastRes.bodyLen, data, n);
    lastRes.bodyLen += (int)n;
    lastRes.body[lastRes.bodyLen] = 0;
}

void forx_Anvil_resEnd(void) {
    lastRes.ended = 1;
}

long long forx_Anvil_resSend(long long fd) {
    char header[4096];
    const char *statusText = "OK";
    if (lastRes.status == 404) statusText = "Not Found";
    else if (lastRes.status == 400) statusText = "Bad Request";
    else if (lastRes.status == 201) statusText = "Created";
    else if (lastRes.status >= 500) statusText = "Internal Server Error";

    int hlen = snprintf(header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Length: %d\r\n"
        "Connection: close\r\n"
        "%s"
        "\r\n",
        lastRes.status, statusText, lastRes.bodyLen, lastRes.headers);

    if (send((int)fd, header, hlen, 0) < 0) return -1;
    if (lastRes.bodyLen > 0) {
        if (send((int)fd, lastRes.body, lastRes.bodyLen, 0) < 0) return -1;
    }
    return 0;
}

// ========== Temper Models ==========

long long forx_Anvil_modelCreate(const char *name) {
    if (g.modelCount >= MAX_MODELS) return -1;
    int id = g.modelCount++;
    strncpy(g.models[id].name, name ? name : "model", sizeof(g.models[id].name) - 1);
    g.models[id].fieldCount = 0;
    g.models[id].used = 1;
    return id;
}

long long forx_Anvil_modelAddField(long long mid, const char *name, const char *typ,
                                   long long maxBytes, long long required) {
    if (mid < 0 || mid >= g.modelCount || !g.models[mid].used) return -1;
    TemperModel *m = &g.models[mid];
    if (m->fieldCount >= MAX_FIELDS) return -1;
    Field *f = &m->fields[m->fieldCount++];
    strncpy(f->name, name ? name : "", sizeof(f->name) - 1);
    strncpy(f->typ, typ ? typ : "string", sizeof(f->typ) - 1);
    f->maxBytes = (int)maxBytes;
    f->required = required ? 1 : 0;
    return m->fieldCount - 1;
}

char *forx_Anvil_modelValidate(long long mid, const char *raw) {
    if (mid < 0 || mid >= g.modelCount || !g.models[mid].used) {
        return gc_strdup("invalid model");
    }
    if (!raw) raw = "";
    size_t len = strlen(raw);
    if (len > MAX_BODY) {
        add_error("payload exceeds MAX_BODY", 2001);
        return gc_strdup("payload too large");
    }

    TemperModel *m = &g.models[mid];
    for (int i = 0; i < m->fieldCount; i++) {
        Field *f = &m->fields[i];
        if (f->required) {
            char key[80];
            snprintf(key, sizeof(key), "\"%s\"", f->name);
            if (!strstr(raw, key)) {
                char err[160];
                snprintf(err, sizeof(err), "missing required field: %s", f->name);
                add_error(err, 2002);
                return gc_strdup(err);
            }
        }
        if (f->maxBytes > 0 && f->maxBytes < 1024 * 1024 && len > (size_t)(f->maxBytes * 8)) {
            char err[160];
            snprintf(err, sizeof(err), "payload too large for field %s (max %d)", f->name, f->maxBytes);
            add_error(err, 2003);
            return gc_strdup(err);
        }
    }
    return gc_strdup(""); // success
}

char *forx_Anvil_modelSanitize(long long mid, const char *raw) {
    (void)mid;
    if (!raw) return gc_strdup("");
    size_t n = strlen(raw);
    if (n > 8192) n = 8192;
    char *out = forx_gc_alloc(n + 1);
    if (!out) return gc_strdup("");
    size_t j = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)raw[i];
        if (c >= 32 && c != 127) out[j++] = (char)c;
    }
    out[j] = 0;
    return out;
}

void forx_Anvil_modelDestroy(long long mid) {
    if (mid >= 0 && mid < g.modelCount) g.models[mid].used = 0;
}

void forx_Anvil_rawClose(long long fd) {
    if (fd >= 0) close((int)fd);
}
