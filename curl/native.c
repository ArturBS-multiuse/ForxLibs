/* Declares only the parts of the libcurl ABI it uses, so no curl headers are needed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *forx_gc_alloc(size_t size);

typedef void CURL;
struct curl_slist;
typedef int CURLcode;

CURL *curl_easy_init(void);
CURLcode curl_easy_perform(CURL *handle);
void curl_easy_cleanup(CURL *handle);
CURLcode curl_easy_setopt(CURL *handle, int option, ...);
CURLcode curl_easy_getinfo(CURL *handle, int info, ...);
const char *curl_easy_strerror(CURLcode code);
struct curl_slist *curl_slist_append(struct curl_slist *list, const char *value);
void curl_slist_free_all(struct curl_slist *list);
CURLcode curl_global_init(long flags);

/* Stable public option and info numbers from curl/curl.h. */
#define CURLOPT_WRITEDATA 10001
#define CURLOPT_URL 10002
#define CURLOPT_TIMEOUT 13
#define CURLOPT_POSTFIELDSIZE 60
#define CURLOPT_FOLLOWLOCATION 52
#define CURLOPT_NOSIGNAL 99
#define CURLOPT_POSTFIELDS 10015
#define CURLOPT_USERAGENT 10018
#define CURLOPT_HTTPHEADER 10023
#define CURLOPT_WRITEFUNCTION 20011
#define CURLOPT_CUSTOMREQUEST 10036
#define CURLINFO_RESPONSE_CODE 0x200002
#define CURL_GLOBAL_ALL 3L

typedef struct { char *data; size_t length; } forx_curl_buffer;

static long long forx_curl_last_status = 0;
static char forx_curl_last_error[256] = "";
static int forx_curl_initialized = 0;

static size_t forx_curl_write(char *ptr, size_t size, size_t count, void *userdata) {
    forx_curl_buffer *buffer = (forx_curl_buffer *)userdata;
    size_t bytes = size * count;
    char *grown = realloc(buffer->data, buffer->length + bytes + 1);
    if (!grown) return 0;
    buffer->data = grown;
    memcpy(buffer->data + buffer->length, ptr, bytes);
    buffer->length += bytes;
    buffer->data[buffer->length] = '\0';
    return bytes;
}

static const char *forx_curl_managed(const char *data, size_t length) {
    char *copy = forx_gc_alloc(length + 1);
    if (!copy) return "";
    if (length) memcpy(copy, data, length);
    copy[length] = '\0';
    return copy;
}

static const char *forx_curl_perform(const char *method, const char *url, const char *body, const char *contentType) {
    if (!forx_curl_initialized) { curl_global_init(CURL_GLOBAL_ALL); forx_curl_initialized = 1; }
    forx_curl_last_status = 0;
    forx_curl_last_error[0] = '\0';
    CURL *handle = curl_easy_init();
    if (!handle) { strcpy(forx_curl_last_error, "could not initialize libcurl"); return ""; }

    forx_curl_buffer buffer = { NULL, 0 };
    struct curl_slist *headers = NULL;
    curl_easy_setopt(handle, CURLOPT_URL, url);
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(handle, CURLOPT_USERAGENT, "Forx-curl/0.1.00");
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, forx_curl_write);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &buffer);
    if (method && strcmp(method, "GET") != 0 && *method) curl_easy_setopt(handle, CURLOPT_CUSTOMREQUEST, method);
    if (body && *body) {
        curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE, (long)strlen(body));
        curl_easy_setopt(handle, CURLOPT_POSTFIELDS, body);
    }
    if (contentType && *contentType) {
        char header[512];
        snprintf(header, sizeof header, "Content-Type: %s", contentType);
        headers = curl_slist_append(headers, header);
        curl_easy_setopt(handle, CURLOPT_HTTPHEADER, headers);
    }

    CURLcode code = curl_easy_perform(handle);
    if (code == 0) {
        long http = 0;
        curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &http);
        forx_curl_last_status = http;
    } else {
        strncpy(forx_curl_last_error, curl_easy_strerror(code), sizeof forx_curl_last_error - 1);
    }
    curl_slist_free_all(headers);
    curl_easy_cleanup(handle);

    const char *result = code == 0 ? forx_curl_managed(buffer.data ? buffer.data : "", buffer.length) : "";
    free(buffer.data);
    return result;
}

const char *forx_curl_get(const char *url) { return forx_curl_perform("GET", url, NULL, NULL); }

const char *forx_curl_post(const char *url, const char *body, const char *contentType) {
    return forx_curl_perform("POST", url, body, contentType);
}

const char *forx_curl_request(const char *method, const char *url, const char *body, const char *contentType) {
    return forx_curl_perform(method, url, body, contentType);
}

long long forx_curl_status(void) { return forx_curl_last_status; }
const char *forx_curl_lastError(void) { return forx_curl_managed(forx_curl_last_error, strlen(forx_curl_last_error)); }
