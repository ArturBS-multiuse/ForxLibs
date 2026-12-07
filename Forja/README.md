# Forja

Forja is a low-level, synchronous HTTP engine for Forx. It exposes explicit sockets, request parsing, route slots, response buffers, diagnostic history, and strict JSON contracts through Hard Modelling.

## Install

~~~bash
frx libs sync
frx install Forja
~~~

## Quick start

~~~forx
import "Forja";
import "std";

var app Forja = Forja.create();
Forja.routeSet(app, 1, "GET", "/");
Forja.routeSet(app, 2, "GET", "/health");

var listener int = Forja.listen(app, "127.0.0.1", 8080);
if listener < 0 {
    std.println("Listen failed: " + Forja.recentError(app));
    Forja.printErrorList(app);
} else {
    std.println("Forja listening...");
    while Forja.healthy(app) {
        var client int = Forja.hang(app);
        if client >= 0 {
            if Forja.parseRequest(client) == 0 {
                var slot int = Forja.matchRoute(app, Forja.requestMethod(), Forja.requestPath());
                Forja.responseInit();
                if slot == 1 {
                    Forja.responseHeader("Content-Type", "text/html; charset=utf-8");
                    Forja.responseWrite("<h1>Forja is running</h1>");
                } else if slot == 2 {
                    Forja.responseHeader("Content-Type", "application/json");
                    Forja.responseWrite("{\"ok\":true}");
                } else {
                    Forja.responseStatus(404);
                    Forja.responseWrite("Not Found");
                }
                Forja.responseEnd(client);
            } else {
                Forja.responseInit();
                Forja.responseStatus(400);
                Forja.responseWrite("Bad Request");
                Forja.responseEnd(client);
            }
            Forja.rawClose(client);
        }
    }
    Forja.shutdown(app);
}
trash app;
~~~

## Hard Modelling

A model is a strict contract for a JSON object. The validator rejects malformed JSON, missing required fields, unknown fields, duplicate keys, type mismatches, oversized strings, invalid integers, and numeric values outside configured bounds. Failures are added to the server diagnostic ring and returned as text; they do not mark the listener unhealthy.

~~~forx
var user HardModel = Forja.modelCreate("User");
Forja.modelAddField(user, "name", "string", 64, true, 0, 0);
Forja.modelAddField(user, "age", "int", 3, true, 0, 130);
Forja.modelAddField(user, "active", "bool", 5, false, 0, 1);

var problem string = Forja.modelValidate(user, Forja.requestBody());
if problem != "" {
    Forja.responseStatus(400);
    Forja.responseWrite(problem);
} else {
    Forja.responseStatus(201);
    Forja.responseWrite("{\"accepted\":true}");
}
trash problem;
Forja.modelDestroy(user);
trash user;
~~~

## Limits and semantics

- One synchronous server instance and one active request context per process.
- IPv4 bind addresses are accepted; use an explicit dotted address such as 127.0.0.1.
- HTTP/1.0 and HTTP/1.1 request lines are supported. Request bodies require Content-Length; transfer-encoding/chunked bodies are rejected.
- Request headers are limited to 16 KiB, request bodies to 32 KiB, and response bodies to 128 KiB.
- Slot zero is the default route; explicit slots start at one.
- Middleware is manual: useHeader installs a validated global response header until clearHeaders.
- The C runtime uses a synchronous global request/response context. Do not share one process across concurrent request workers.
- For binary bodies, use requestBodyRead; requestBody() is intended for text without embedded NUL bytes.
- trash releases Forx references. Socket descriptors and model handles have explicit close/destroy calls.

## Build verification

Run frx run Forja/app.fx and frx build Forja/app.fx with a Forx installation before deploying. The authoring environment did not contain the Forx compiler, so these commands remain to be verified by maintainers.

## License

MIT, matching ForxLibs.
