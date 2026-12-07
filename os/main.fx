// os: process, environment, time, and file-system helpers implemented in C (native.c).
// Called as os.name(...). Paths are relative to the current working directory unless absolute.

extern func getenv(name string) string;
extern func hasEnv(name string) bool;
extern func setEnv(name string, value string) bool;
extern func cwd() string;
extern func hostname() string;
extern func pid() int;
extern func time() int;
extern func monotonicMs() int;
extern func exists(path string) bool;
extern func isDir(path string) bool;
extern func mkdir(path string) bool;
extern func remove(path string) bool;
extern func shell(command string) int;
extern func exit(code int) void;
