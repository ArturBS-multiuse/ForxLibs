// Forja: raw synchronous HTTP engine for Forx.
// Handle-based and explicit by design; Forx functions are not first-class values.
struct Forja { id int; }
struct HardModel { id int; }

// Server lifecycle.
extern func create() Forja;
extern func listen(app Forja, host string, port int) int;
extern func hang(app Forja) int;
extern func healthy(app Forja) bool;
extern func shutdown(app Forja) void;
extern func recentError(app Forja) string;
extern func printErrorList(app Forja) void;
extern func clearErrors(app Forja) void;

// Exact route slots. Slot zero is the fallback result; explicit routes start at one.
extern func routeSet(app Forja, slot int, method string, path string) int;
extern func matchRoute(app Forja, method string, path string) int;

// Request access. requestBodyRead is the binary-safe body accessor.
extern func parseRequest(fd int) int;
extern func requestMethod() string;
extern func requestPath() string;
extern func requestQueryRaw() string;
extern func requestQuery(key string) string;
extern func requestHeader(name string) string;
extern func requestCookie(name string) string;
extern func requestBody() string;
extern func requestBodyLength() int;
extern func requestBodyRead(buffer *int, capacity int) int;

// Explicit response assembly; responseEnd sends bytes but does not close fd.
extern func responseInit() void;
extern func responseStatus(code int) void;
extern func responseHeader(name string, value string) int;
extern func responseWrite(data string) int;
extern func responseEnd(fd int) int;

// Manually-installed global response headers.
extern func useHeader(name string, value string) int;
extern func clearHeaders() void;

// Hard Modelling. Types: string, int, bool. Integer bounds are inclusive.
extern func modelCreate(name string) HardModel;
extern func modelAddField(model HardModel, name string, type string, maxBytes int, required bool, min int, max int) int;
extern func modelValidate(model HardModel, raw string) string;
extern func modelDestroy(model HardModel) void;

// Escaping and descriptor cleanup.
extern func sanitizeHtml(value string) string;
extern func rawClose(fd int) void;
