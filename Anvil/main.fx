// Anvil: Tempered bare-metal web engine for Forx.
// Improved version — signatures match the native implementation.
//
// Handlers are driven from Forx (no unsupported C→Forx callbacks).
// Native provides sockets, parsing, response building and Temper Models.

struct Listener {
    host string;
    port string;
}

struct TemperModel {
    id int;
}

struct Anvil {
    id int;
}

// Lifecycle
extern func create() Anvil;
extern func serve(app Anvil, host string, port int) int;
extern func hang(app Anvil) int;               // returns client fd or -1
extern func shutdown(app Anvil) void;
extern func isHealthy(app Anvil) bool;
extern func recentError(app Anvil) string;
extern func printErrorList(app Anvil) void;
extern func clearErrors(app Anvil) void;

// Routing
extern func routeSet(app Anvil, slot int, path string, method string) int;
extern func routeCount(app Anvil) int;
extern func matchRoute(app Anvil, method string, path string) int;

// Request (after parseRequest)
extern func parseRequest(fd int) int;
extern func reqMethod() string;
extern func reqPath() string;
extern func reqQueryRaw() string;
extern func reqHeaders() string;
extern func reqBody() string;
extern func reqContentLength() int;
extern func reqKeepAlive() bool;
extern func reqQuery(key string) string;
extern func reqHeader(name string) string;
extern func reqCookie(name string) string;

// Response
extern func resInit() void;
extern func resStatus(code int) void;
extern func resSetHeader(name string, value string) void;
extern func resWrite(data string) void;
extern func resEnd() void;
extern func resSend(fd int) int;

// Temper Models
extern func modelCreate(name string) TemperModel;
extern func modelAddField(m TemperModel, name string, typ string, maxBytes int, required bool) int;
extern func modelValidate(m TemperModel, raw string) string;
extern func modelSanitize(m TemperModel, raw string) string;
extern func modelDestroy(m TemperModel) void;

// Raw
extern func rawClose(fd int) void;
