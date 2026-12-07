#define _POSIX_C_SOURCE 200809L
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_ROUTES 64
#define MAX_ERRORS 64
#define MAX_MODELS 24
#define MAX_FIELDS 32
#define MAX_HEADERS 24
#define MAX_REQ (64 * 1024)
#define MAX_BODY (32 * 1024)
#define MAX_RESP (128 * 1024)
#define MAX_HEADER_VALUE 4096

extern void *forx_gc_alloc(size_t size);

typedef struct { char method[16]; char path[2048]; int used; } Route;
typedef struct { int code; char message[256]; } ErrorEntry;
typedef struct {
    char name[64];
    char type[8];
    int max_bytes;
    int required;
    long long min_value;
    long long max_value;
} ModelField;
typedef struct {
    char name[64];
    ModelField fields[MAX_FIELDS];
    int field_count;
    int used;
} Model;
typedef struct {
    char method[16];
    char path[2048];
    char query[8192];
    char headers[MAX_REQ];
    size_t headers_len;
    unsigned char body[MAX_BODY + 1];
    size_t body_len;
    int valid;
} Request;
typedef struct {
    int status;
    char headers[MAX_HEADERS][MAX_HEADER_VALUE + 320];
    int header_count;
    char body[MAX_RESP];
    size_t body_len;
} Response;

static struct {
    int listener_fd;
    int healthy;
    Route routes[MAX_ROUTES];
    ErrorEntry errors[MAX_ERRORS];
    int error_count;
    int error_next;
    char recent[512];
    Model models[MAX_MODELS];
    int model_count;
    char middleware[MAX_HEADERS][MAX_HEADER_VALUE + 320];
    int middleware_count;
    Request request;
    Response response;
    pthread_mutex_t lock;
} g = { .listener_fd = -1, .healthy = 1, .lock = PTHREAD_MUTEX_INITIALIZER };

static char *gc_copy_n(const char *value, size_t length) {
    char *copy = (char *)forx_gc_alloc(length + 1);
    if (!copy) return "";
    if (length) memcpy(copy, value, length);
    copy[length] = '\0';
    return copy;
}
static char *gc_copy(const char *value) {
    if (!value) value = "";
    return gc_copy_n(value, strlen(value));
}
static void push_error(int code, const char *message) {
    pthread_mutex_lock(&g.lock);
    int slot = g.error_next;
    g.errors[slot].code = code;
    snprintf(g.errors[slot].message, sizeof(g.errors[slot].message), "%s",
             message ? message : "unknown error");
    g.error_next = (g.error_next + 1) % MAX_ERRORS;
    if (g.error_count < MAX_ERRORS) g.error_count++;
    snprintf(g.recent, sizeof(g.recent), "%s", message ? message : "unknown error");
    pthread_mutex_unlock(&g.lock);
}
static int valid_token(const char *value) {
    if (!value || !*value) return 0;
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        unsigned char c = *p;
        if (!(isalnum(c) || strchr("!#$%&'*+-.^_\x60|~", c))) return 0;
    }
    return 1;
}
static int safe_header_value(const char *value) {
    if (!value) return 0;
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        if (*p == '\r' || *p == '\n' || *p == 0x7f || (*p < 0x20 && *p != '\t')) return 0;
    }
    return 1;
}
static int send_all(int fd, const void *buffer, size_t length) {
    const unsigned char *bytes = (const unsigned char *)buffer;
    size_t sent = 0;
    while (sent < length) {
        ssize_t count = send(fd, bytes + sent, length - sent, MSG_NOSIGNAL);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        sent += (size_t)count;
    }
    return 0;
}
static int find_header_end(const unsigned char *data, size_t length) {
    if (!data || length < 4) return -1;
    for (size_t i = 0; i + 3 < length; ++i)
        if (data[i] == '\r' && data[i + 1] == '\n' &&
            data[i + 2] == '\r' && data[i + 3] == '\n') return (int)i;
    return -1;
}
static int parse_content_length(char *headers, size_t length, size_t *content_length) {
    int seen = 0;
    size_t parsed = 0, offset = 0;
    while (offset < length) {
        char *line = headers + offset;
        char *end = strstr(line, "\r\n");
        if (!end) return -1;
        size_t line_length = (size_t)(end - line);
        offset += line_length + 2;
        if (!line_length) break;
        char *colon = memchr(line, ':', line_length);
        if (!colon || colon == line) return -1;
        size_t name_length = (size_t)(colon - line);
        for (size_t i = 0; i < name_length; ++i) {
            char one[2] = { line[i], '\0' };
            if (!valid_token(one)) return -1;
        }
        char *value = colon + 1;
        while (value < end && (*value == ' ' || *value == '\t')) ++value;
        if (name_length == 17 && strncasecmp(line, "Transfer-Encoding", 17) == 0) return -2;
        if (name_length == 14 && strncasecmp(line, "Content-Length", 14) == 0) {
            if (value == end) return -1;
            size_t n = 0;
            for (char *p = value; p < end; ++p) {
                if (*p < '0' || *p > '9') return -1;
                unsigned digit = (unsigned)(*p - '0');
                if (n > (SIZE_MAX - digit) / 10) return -1;
                n = n * 10 + digit;
            }
            if (seen && n != parsed) return -1;
            parsed = n;
            seen = 1;
        }
    }
    *content_length = seen ? parsed : 0;
    return 0;
}
static int read_request_bytes(int fd, unsigned char *buffer, size_t capacity,
                              size_t *received, size_t needed) {
    while (*received < needed) {
        if (*received >= capacity) return -1;
        ssize_t count = recv(fd, buffer + *received, capacity - *received, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return -1;
        *received += (size_t)count;
    }
    return 0;
}

long long forx_Forja_create(void) {
    g.listener_fd = -1;
    g.healthy = 1;
    g.error_count = 0;
    g.error_next = 0;
    g.recent[0] = '\0';
    g.model_count = 0;
    g.middleware_count = 0;
    memset(g.routes, 0, sizeof(g.routes));
    memset(g.models, 0, sizeof(g.models));
    memset(&g.request, 0, sizeof(g.request));
    memset(&g.response, 0, sizeof(g.response));
    return 1;
}
long long forx_Forja_listen(long long app, const char *host, long long port) {
    (void)app;
    if (port < 1 || port > 65535) {
        push_error(1001, "port must be between 1 and 65535");
        g.healthy = 0;
        return -1;
    }
    const char *bind_host = (host && *host) ? host : "127.0.0.1";
    struct in_addr address;
    if (inet_pton(AF_INET, bind_host, &address) != 1) {
        push_error(1002, "listen host must be a dotted IPv4 address");
        g.healthy = 0;
        return -1;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        push_error(1003, "socket() failed");
        g.healthy = 0;
        return -1;
    }
    int enabled = 1;
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof(enabled));
    struct sockaddr_in server;
    memset(&server, 0, sizeof(server));
    server.sin_family = AF_INET;
    server.sin_port = htons((uint16_t)port);
    server.sin_addr = address;
    if (bind(fd, (struct sockaddr *)&server, sizeof(server)) != 0) {
        push_error(1004, "bind() failed");
        close(fd);
        g.healthy = 0;
        return -1;
    }
    if (listen(fd, 128) != 0) {
        push_error(1005, "listen() failed");
        close(fd);
        g.healthy = 0;
        return -1;
    }
    g.listener_fd = fd;
    g.healthy = 1;
    return fd;
}
long long forx_Forja_hang(long long app) {
    (void)app;
    if (g.listener_fd < 0 || !g.healthy) return -1;
    int client = accept(g.listener_fd, NULL, NULL);
    if (client < 0) {
        if (errno != EINTR) push_error(1006, "accept() failed");
        return -1;
    }
    return client;
}
long long forx_Forja_healthy(long long app) { (void)app; return g.healthy ? 1 : 0; }
void forx_Forja_shutdown(long long app) {
    (void)app;
    if (g.listener_fd >= 0) {
        shutdown(g.listener_fd, SHUT_RDWR);
        close(g.listener_fd);
        g.listener_fd = -1;
    }
    g.healthy = 0;
}
char *forx_Forja_recentError(long long app) {
    (void)app;
    pthread_mutex_lock(&g.lock);
    char copy[sizeof(g.recent)];
    snprintf(copy, sizeof(copy), "%s", g.recent);
    pthread_mutex_unlock(&g.lock);
    return gc_copy(copy);
}
void forx_Forja_printErrorList(long long app) {
    (void)app;
    pthread_mutex_lock(&g.lock);
    int first = (g.error_next - g.error_count + MAX_ERRORS) % MAX_ERRORS;
    for (int i = 0; i < g.error_count; ++i) {
        int slot = (first + i) % MAX_ERRORS;
        fprintf(stderr, "[Forja:%d] %s\n", g.errors[slot].code, g.errors[slot].message);
    }
    pthread_mutex_unlock(&g.lock);
}
void forx_Forja_clearErrors(long long app) {
    (void)app;
    pthread_mutex_lock(&g.lock);
    g.error_count = 0;
    g.error_next = 0;
    g.recent[0] = '\0';
    pthread_mutex_unlock(&g.lock);
}
long long forx_Forja_routeSet(long long app, long long slot,
                              const char *method, const char *path) {
    (void)app;
    if (slot < 1 || slot >= MAX_ROUTES || !valid_token(method) || !path ||
        path[0] != '/' || strlen(path) >= sizeof(g.routes[0].path) ||
        strpbrk(path, "\r\n ")) {
        push_error(1101, "invalid route definition or route slot");
        return -1;
    }
    Route *route = &g.routes[slot];
    snprintf(route->method, sizeof(route->method), "%s", method);
    snprintf(route->path, sizeof(route->path), "%s", path);
    route->used = 1;
    return slot;
}
long long forx_Forja_matchRoute(long long app, const char *method, const char *path) {
    (void)app;
    if (!method || !path) return 0;
    for (int i = 1; i < MAX_ROUTES; ++i) {
        Route *route = &g.routes[i];
        if (route->used && strcmp(route->method, method) == 0 &&
            strcmp(route->path, path) == 0) return i;
    }
    return 0;
}
long long forx_Forja_parseRequest(long long fd_value) {
    int fd = (int)fd_value;
    unsigned char input[MAX_REQ + 1];
    size_t received = 0;
    int header_end = -1;
    memset(&g.request, 0, sizeof(g.request));
    while (header_end < 0) {
        if (received >= MAX_REQ) {
            push_error(1201, "request headers exceed the configured limit");
            return -1;
        }
        ssize_t count = recv(fd, input + received, MAX_REQ - received, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            push_error(1202, "request header read failed");
            return -1;
        }
        received += (size_t)count;
        header_end = find_header_end(input, received);
    }
    if (header_end > 16 * 1024) {
        push_error(1203, "request headers exceed 16 KiB");
        return -1;
    }
    input[received] = '\0';
    char header_block[16 * 1024 + 1];
    memcpy(header_block, input, (size_t)header_end + 2);
    header_block[header_end + 2] = '\0';
    char *line_end = strstr(header_block, "\r\n");
    if (!line_end) {
        push_error(1204, "malformed request line");
        return -1;
    }
    *line_end = '\0';
    char *space1 = strchr(header_block, ' ');
    char *space2 = space1 ? strchr(space1 + 1, ' ') : NULL;
    if (!space1 || !space2 || (strcmp(space2 + 1, "HTTP/1.1") != 0 &&
        strcmp(space2 + 1, "HTTP/1.0") != 0)) {
        push_error(1205, "invalid HTTP request line");
        return -1;
    }
    *space1 = '\0';
    *space2 = '\0';
    if (!valid_token(header_block) || strlen(header_block) >= sizeof(g.request.method)) {
        push_error(1206, "invalid or overlong HTTP method");
        return -1;
    }
    snprintf(g.request.method, sizeof(g.request.method), "%s", header_block);
    const char *target = space1 + 1;
    if (!target[0] || target[0] != '/' || strlen(target) >= 10240 ||
        strpbrk(target, "\r\n\t ")) {
        push_error(1207, "invalid request target");
        return -1;
    }
    const char *question = strchr(target, '?');
    size_t path_length = question ? (size_t)(question - target) : strlen(target);
    if (path_length >= sizeof(g.request.path)) {
        push_error(1208, "request path exceeds 2047 bytes");
        return -1;
    }
    memcpy(g.request.path, target, path_length);
    g.request.path[path_length] = '\0';
    if (question) snprintf(g.request.query, sizeof(g.request.query), "%s", question + 1);
    char *headers_begin = line_end + 2;
    size_t headers_length = (size_t)(header_end + 2) - (size_t)(headers_begin - header_block);
    if (headers_length >= sizeof(g.request.headers)) {
        push_error(1209, "request headers exceed the configured limit");
        return -1;
    }
    memcpy(g.request.headers, headers_begin, headers_length);
    g.request.headers[headers_length] = '\0';
    g.request.headers_len = headers_length;
    size_t content_length = 0;
    int length_status = parse_content_length(g.request.headers, headers_length, &content_length);
    if (length_status == -2) {
        push_error(1210, "Transfer-Encoding is not supported; send Content-Length");
        return -1;
    }
    if (length_status != 0 || content_length > MAX_BODY) {
        push_error(1211, "invalid Content-Length or body exceeds 32 KiB");
        return -1;
    }
    size_t body_start = (size_t)header_end + 4;
    size_t needed = body_start + content_length;
    if (needed > MAX_REQ || read_request_bytes(fd, input, MAX_REQ, &received, needed) != 0) {
        push_error(1212, "request body is incomplete or exceeds the request limit");
        return -1;
    }
    if (content_length) memcpy(g.request.body, input + body_start, content_length);
    g.request.body[content_length] = '\0';
    g.request.body_len = content_length;
    g.request.valid = 1;
    return 0;
}
char *forx_Forja_requestMethod(void) { return gc_copy(g.request.valid ? g.request.method : ""); }
char *forx_Forja_requestPath(void) { return gc_copy(g.request.valid ? g.request.path : ""); }
char *forx_Forja_requestQueryRaw(void) { return gc_copy(g.request.valid ? g.request.query : ""); }

static int hex_value(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static char *url_decode(const char *value, size_t length) {
    char *output = (char *)forx_gc_alloc(length + 1);
    if (!output) return "";
    size_t out = 0;
    for (size_t i = 0; i < length; ++i) {
        if (value[i] == '+') output[out++] = ' ';
        else if (value[i] == '%' && i + 2 < length) {
            int high = hex_value((unsigned char)value[i + 1]);
            int low = hex_value((unsigned char)value[i + 2]);
            if (high < 0 || low < 0) return "";
            unsigned char decoded = (unsigned char)((high << 4) | low);
            if (decoded == 0) return "";
            output[out++] = (char)decoded;
            i += 2;
        } else output[out++] = value[i];
    }
    output[out] = '\0';
    return output;
}
char *forx_Forja_requestQuery(const char *key) {
    if (!g.request.valid || !key || !*key) return "";
    const char *cursor = g.request.query;
    while (*cursor) {
        const char *end = strchr(cursor, '&');
        size_t part_len = end ? (size_t)(end - cursor) : strlen(cursor);
        const char *equals = memchr(cursor, '=', part_len);
        size_t name_len = equals ? (size_t)(equals - cursor) : part_len;
        char *decoded_name = url_decode(cursor, name_len);
        if (strcmp(decoded_name, key) == 0) {
            const char *value = equals ? equals + 1 : "";
            size_t value_len = equals ? part_len - name_len - 1 : 0;
            return url_decode(value, value_len);
        }
        if (!end) break;
        cursor = end + 1;
    }
    return "";
}
char *forx_Forja_requestHeader(const char *name) {
    if (!g.request.valid || !name || !*name) return "";
    const char *cursor = g.request.headers;
    const char *limit = cursor + g.request.headers_len;
    size_t name_len = strlen(name);
    while (cursor < limit && *cursor) {
        const char *end = strstr(cursor, "\r\n");
        if (!end || end > limit || end == cursor) break;
        const char *colon = memchr(cursor, ':', (size_t)(end - cursor));
        if (colon && (size_t)(colon - cursor) == name_len &&
            strncasecmp(cursor, name, name_len) == 0) {
            const char *value = colon + 1;
            while (value < end && (*value == ' ' || *value == '\t')) ++value;
            return gc_copy_n(value, (size_t)(end - value));
        }
        cursor = end + 2;
    }
    return "";
}
char *forx_Forja_requestCookie(const char *name) {
    if (!name || !*name) return "";
    char *cookies = forx_Forja_requestHeader("Cookie");
    const char *cursor = cookies;
    size_t name_len = strlen(name);
    while (*cursor) {
        while (*cursor == ' ' || *cursor == ';' || *cursor == '\t') ++cursor;
        const char *end = strchr(cursor, ';');
        const char *pair_end = end ? end : cursor + strlen(cursor);
        const char *equals = memchr(cursor, '=', (size_t)(pair_end - cursor));
        if (equals && (size_t)(equals - cursor) == name_len &&
            strncmp(cursor, name, name_len) == 0) {
            const char *value = equals + 1;
            while (value < pair_end && *value == ' ') ++value;
            return gc_copy_n(value, (size_t)(pair_end - value));
        }
        if (!end) break;
        cursor = end + 1;
    }
    return "";
}
char *forx_Forja_requestBody(void) {
    if (!g.request.valid || memchr(g.request.body, '\0', g.request.body_len)) return "";
    return gc_copy_n((const char *)g.request.body, g.request.body_len);
}
long long forx_Forja_requestBodyLength(void) {
    return g.request.valid ? (long long)g.request.body_len : 0;
}
long long forx_Forja_requestBodyRead(void *buffer, long long capacity) {
    if (!g.request.valid || !buffer || capacity < 0) return -1;
    size_t amount = g.request.body_len;
    if (amount > (size_t)capacity) amount = (size_t)capacity;
    if (amount) memcpy(buffer, g.request.body, amount);
    return (long long)amount;
}

void forx_Forja_responseInit(void) {
    memset(&g.response, 0, sizeof(g.response));
    g.response.status = 200;
}
void forx_Forja_responseStatus(long long code) {
    if (code < 100 || code > 599) {
        push_error(1301, "HTTP status must be between 100 and 599");
        return;
    }
    g.response.status = (int)code;
}
static int append_response_header(char *destination, size_t capacity,
                                  const char *name, const char *value) {
    if (!valid_token(name) || !safe_header_value(value)) return -1;
    int written = snprintf(destination, capacity, "%s: %s\r\n", name, value);
    return written < 0 || (size_t)written >= capacity ? -1 : written;
}
long long forx_Forja_responseHeader(const char *name, const char *value) {
    if (g.response.header_count >= MAX_HEADERS) {
        push_error(1302, "response header limit reached");
        return -1;
    }
    int result = append_response_header(g.response.headers[g.response.header_count],
        sizeof(g.response.headers[0]), name, value);
    if (result < 0) {
        push_error(1303, "invalid response header name or value");
        return -1;
    }
    g.response.header_count++;
    return 0;
}
long long forx_Forja_responseWrite(const char *data) {
    if (!data) return -1;
    size_t length = strlen(data);
    if (length > MAX_RESP - g.response.body_len) {
        push_error(1304, "response body exceeds 128 KiB");
        return -1;
    }
    memcpy(g.response.body + g.response.body_len, data, length);
    g.response.body_len += length;
    return (long long)length;
}
long long forx_Forja_useHeader(const char *name, const char *value) {
    if (g.middleware_count >= MAX_HEADERS) return -1;
    int result = append_response_header(g.middleware[g.middleware_count],
        sizeof(g.middleware[0]), name, value);
    if (result < 0) {
        push_error(1305, "invalid middleware response header");
        return -1;
    }
    g.middleware_count++;
    return 0;
}
void forx_Forja_clearHeaders(void) {
    memset(g.middleware, 0, sizeof(g.middleware));
    g.middleware_count = 0;
}
static const char *reason_phrase(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 301: return "Moved Permanently";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 408: return "Request Timeout";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default: return "Response";
    }
}
long long forx_Forja_responseEnd(long long fd_value) {
    int fd = (int)fd_value;
    char headers[MAX_HEADERS * (MAX_HEADER_VALUE + 320) + 512];
    size_t used = 0;
    int status = g.response.status ? g.response.status : 200;
    size_t body_length = (status == 204 || status == 304) ? 0 : g.response.body_len;
    int written = snprintf(headers, sizeof(headers),
        "HTTP/1.1 %d %s\r\nContent-Length: %zu\r\nConnection: close\r\n",
        status, reason_phrase(status), body_length);
    if (written < 0 || (size_t)written >= sizeof(headers)) return -1;
    used = (size_t)written;
    int has_content_type = 0;
    for (int i = 0; i < g.response.header_count; ++i) {
        const char *header = g.response.headers[i];
        if (strncasecmp(header, "Content-Type:", 13) == 0) has_content_type = 1;
        size_t length = strlen(header);
        if (length > sizeof(headers) - used - 4) return -1;
        memcpy(headers + used, header, length);
        used += length;
    }
    for (int i = 0; i < g.middleware_count; ++i) {
        const char *header = g.middleware[i];
        if (strncasecmp(header, "Content-Type:", 13) == 0) has_content_type = 1;
        size_t length = strlen(header);
        if (length > sizeof(headers) - used - 4) return -1;
        memcpy(headers + used, header, length);
        used += length;
    }
    if (!has_content_type) {
        static const char default_type[] = "Content-Type: text/plain; charset=utf-8\r\n";
        memcpy(headers + used, default_type, sizeof(default_type) - 1);
        used += sizeof(default_type) - 1;
    }
    memcpy(headers + used, "\r\n", 2);
    used += 2;
    if (send_all(fd, headers, used) != 0) {
        push_error(1306, "response header send failed");
        return -1;
    }
    if (body_length && send_all(fd, g.response.body, body_length) != 0) {
        push_error(1307, "response body send failed");
        return -1;
    }
    size_t total = used + body_length;
    forx_Forja_responseInit();
    return (long long)total;
}

static void json_ws(const char **cursor) {
    while (**cursor == ' ' || **cursor == '\t' || **cursor == '\r' || **cursor == '\n') ++*cursor;
}
static int json_hex4(const char **cursor, unsigned *value) {
    unsigned result = 0;
    for (int i = 0; i < 4; ++i) {
        int digit = hex_value((unsigned char)(*cursor)[i]);
        if (digit < 0) return -1;
        result = (result << 4) | (unsigned)digit;
    }
    *cursor += 4;
    *value = result;
    return 0;
}
static int utf8_width(unsigned cp) {
    if (cp <= 0x7f) return 1;
    if (cp <= 0x7ff) return 2;
    if (cp >= 0xd800 && cp <= 0xdfff) return 0;
    if (cp <= 0xffff) return 3;
    if (cp <= 0x10ffff) return 4;
    return 0;
}
static int json_string(const char **cursor, char *output, size_t output_capacity,
                       size_t *decoded_bytes) {
    if (**cursor != '"') return -1;
    ++*cursor;
    size_t bytes = 0, out = 0;
    while (**cursor && **cursor != '"') {
        unsigned cp;
        unsigned char c = (unsigned char)**cursor;
        if (c < 0x20) return -1;
        if (c == '\\') {
            ++*cursor;
            char esc = **cursor;
            if (!esc) return -1;
            ++*cursor;
            switch (esc) {
                case '"': cp = '"'; break;
                case '\\': cp = '\\'; break;
                case '/': cp = '/'; break;
                case 'b': cp = '\b'; break;
                case 'f': cp = '\f'; break;
                case 'n': cp = '\n'; break;
                case 'r': cp = '\r'; break;
                case 't': cp = '\t'; break;
                case 'u': {
                    if (json_hex4(cursor, &cp) != 0) return -1;
                    if (cp >= 0xd800 && cp <= 0xdbff) {
                        if ((*cursor)[0] != '\\' || (*cursor)[1] != 'u') return -1;
                        *cursor += 2;
                        unsigned low;
                        if (json_hex4(cursor, &low) != 0 || low < 0xdc00 || low > 0xdfff) return -1;
                        cp = 0x10000 + (((cp - 0xd800) << 10) | (low - 0xdc00));
                    } else if (cp >= 0xdc00 && cp <= 0xdfff) return -1;
                    break;
                }
                default: return -1;
            }
        } else {
            cp = c;
            ++*cursor;
        }
        int width = utf8_width(cp);
        if (!width) return -1;
        bytes += (size_t)width;
        if (output) {
            if (out + (size_t)width >= output_capacity) return -1;
            if (width == 1) output[out++] = (char)cp;
            else if (width == 2) {
                output[out++] = (char)(0xc0 | (cp >> 6));
                output[out++] = (char)(0x80 | (cp & 0x3f));
            } else if (width == 3) {
                output[out++] = (char)(0xe0 | (cp >> 12));
                output[out++] = (char)(0x80 | ((cp >> 6) & 0x3f));
                output[out++] = (char)(0x80 | (cp & 0x3f));
            } else {
                output[out++] = (char)(0xf0 | (cp >> 18));
                output[out++] = (char)(0x80 | ((cp >> 12) & 0x3f));
                output[out++] = (char)(0x80 | ((cp >> 6) & 0x3f));
                output[out++] = (char)(0x80 | (cp & 0x3f));
            }
        }
    }
    if (**cursor != '"') return -1;
    ++*cursor;
    if (output) output[out] = '\0';
    if (decoded_bytes) *decoded_bytes = bytes;
    return 0;
}
static int model_field_index(const Model *model, const char *name) {
    for (int i = 0; i < model->field_count; ++i)
        if (strcmp(model->fields[i].name, name) == 0) return i;
    return -1;
}
static char *model_failure(int code, const char *message) {
    push_error(code, message);
    return gc_copy(message);
}
long long forx_Forja_modelCreate(const char *name) {
    if (g.model_count >= MAX_MODELS) return -1;
    int id = g.model_count++;
    Model *model = &g.models[id];
    memset(model, 0, sizeof(*model));
    snprintf(model->name, sizeof(model->name), "%s", name ? name : "model");
    model->used = 1;
    return id;
}
long long forx_Forja_modelAddField(long long model_id, const char *name,
                                    const char *type, long long max_bytes,
                                    long long required, long long min_value,
                                    long long max_value) {
    if (model_id < 0 || model_id >= g.model_count || !g.models[model_id].used ||
        !name || !*name || strlen(name) >= sizeof(g.models[0].fields[0].name) ||
        !type || (strcmp(type, "string") && strcmp(type, "int") && strcmp(type, "bool")) ||
        max_bytes < 1 || max_bytes > MAX_BODY || min_value > max_value) {
        push_error(2001, "invalid Hard Model field definition");
        return -1;
    }
    Model *model = &g.models[model_id];
    if (model->field_count >= MAX_FIELDS || model_field_index(model, name) >= 0) {
        push_error(2002, "Hard Model field limit reached or duplicate field");
        return -1;
    }
    ModelField *field = &model->fields[model->field_count];
    snprintf(field->name, sizeof(field->name), "%s", name);
    snprintf(field->type, sizeof(field->type), "%s", type);
    field->max_bytes = (int)max_bytes;
    field->required = required ? 1 : 0;
    field->min_value = min_value;
    field->max_value = max_value;
    return model->field_count++;
}
char *forx_Forja_modelValidate(long long model_id, const char *raw) {
    if (model_id < 0 || model_id >= g.model_count || !g.models[model_id].used)
        return model_failure(2003, "unknown Hard Model handle");
    if (!raw) raw = "";
    if (strlen(raw) > MAX_BODY)
        return model_failure(2004, "payload exceeds the 32 KiB Hard Modelling limit");
    Model *model = &g.models[model_id];
    unsigned char seen[MAX_FIELDS] = {0};
    const char *cursor = raw;
    json_ws(&cursor);
    if (*cursor++ != '{') return model_failure(2005, "payload must be a JSON object");
    json_ws(&cursor);
    if (*cursor != '}') {
        for (;;) {
            char key[64];
            size_t key_bytes = 0;
            if (json_string(&cursor, key, sizeof(key), &key_bytes) != 0 || key_bytes == 0)
                return model_failure(2006, "invalid JSON object key");
            json_ws(&cursor);
            if (*cursor++ != ':') return model_failure(2007, "expected ':' after field name");
            json_ws(&cursor);
            int index = model_field_index(model, key);
            if (index < 0) return model_failure(2008, "payload contains a field outside the model");
            if (seen[index]) return model_failure(2009, "payload contains a duplicate field");
            seen[index] = 1;
            ModelField *field = &model->fields[index];
            if (strcmp(field->type, "string") == 0) {
                size_t bytes = 0;
                if (json_string(&cursor, NULL, 0, &bytes) != 0)
                    return model_failure(2010, "field must contain a valid JSON string");
                if (bytes > (size_t)field->max_bytes)
                    return model_failure(2011, "string field exceeds its maximum UTF-8 byte length");
            } else if (strcmp(field->type, "int") == 0) {
                const char *start = cursor;
                if (*cursor == '-') ++cursor;
                if (!isdigit((unsigned char)*cursor))
                    return model_failure(2012, "field must contain an integer");
                if (*cursor == '0' && isdigit((unsigned char)cursor[1]))
                    return model_failure(2013, "integer field has a leading zero");
                while (isdigit((unsigned char)*cursor)) ++cursor;
                if (*cursor == '.' || *cursor == 'e' || *cursor == 'E' || *cursor == '+')
                    return model_failure(2014, "integer field cannot contain a fraction or exponent");
                errno = 0;
                char number[64];
                size_t n = (size_t)(cursor - start);
                if (n >= sizeof(number)) return model_failure(2015, "integer field exceeds its byte limit");
                memcpy(number, start, n);
                number[n] = '\0';
                char *end = NULL;
                long long parsed = strtoll(number, &end, 10);
                if (errno == ERANGE || !end || *end)
                    return model_failure(2015, "integer field is outside the supported range");
                if (n > (size_t)field->max_bytes)
                    return model_failure(2016, "integer field exceeds its maximum byte length");
                if (parsed < field->min_value || parsed > field->max_value)
                    return model_failure(2017, "integer field is outside its configured range");
            } else {
                size_t token_bytes;
                if (strncmp(cursor, "true", 4) == 0) { cursor += 4; token_bytes = 4; }
                else if (strncmp(cursor, "false", 5) == 0) { cursor += 5; token_bytes = 5; }
                else return model_failure(2018, "field must contain a boolean");
                if (token_bytes > (size_t)field->max_bytes)
                    return model_failure(2019, "boolean field exceeds its maximum byte length");
                if (*cursor && *cursor != ',' && *cursor != '}' &&
                    *cursor != ' ' && *cursor != '\t' && *cursor != '\r' && *cursor != '\n')
                    return model_failure(2020, "invalid boolean token");
            }
            json_ws(&cursor);
            if (*cursor == '}') break;
            if (*cursor++ != ',') return model_failure(2021, "expected ',' between JSON fields");
            json_ws(&cursor);
        }
    }
    if (*cursor++ != '}') return model_failure(2022, "unterminated JSON object");
    json_ws(&cursor);
    if (*cursor != '\0') return model_failure(2023, "trailing data after JSON object");
    for (int i = 0; i < model->field_count; ++i)
        if (model->fields[i].required && !seen[i])
            return model_failure(2024, "payload is missing a required field");
    return gc_copy("");
}
void forx_Forja_modelDestroy(long long model_id) {
    if (model_id >= 0 && model_id < g.model_count)
        memset(&g.models[model_id], 0, sizeof(g.models[model_id]));
}
char *forx_Forja_sanitizeHtml(const char *value) {
    if (!value) value = "";
    size_t length = strlen(value);
    if (length > MAX_BODY || length > (SIZE_MAX - 1) / 6) return gc_copy("");
    char *output = (char *)forx_gc_alloc(length * 6 + 1);
    if (!output) return "";
    size_t out = 0;
    for (size_t i = 0; i < length; ++i) {
        const char *replacement = NULL;
        switch (value[i]) {
            case '&': replacement = "&amp;"; break;
            case '<': replacement = "&lt;"; break;
            case '>': replacement = "&gt;"; break;
            case '"': replacement = "&quot;"; break;
            case '\'': replacement = "&#39;"; break;
            default: output[out++] = value[i]; break;
        }
        if (replacement) {
            size_t n = strlen(replacement);
            memcpy(output + out, replacement, n);
            out += n;
        }
    }
    output[out] = '\0';
    return output;
}
void forx_Forja_rawClose(long long fd) {
    if (fd >= 0) close((int)fd);
}
