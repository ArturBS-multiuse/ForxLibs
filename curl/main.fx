// curl: HTTP and HTTPS client built on libcurl (native.c). Called as curl.name(...).
// Failed requests return an empty string; inspect curl.status() and curl.lastError().
// The last-status and last-error values are process-wide, so use one request at a time.

extern func get(url string) string;
extern func post(url string, body string, contentType string) string;
extern func request(method string, url string, body string, contentType string) string;
extern func status() int;
extern func lastError() string;
