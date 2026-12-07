# Anvil

**Anvil** is a tempered bare-metal web engine for the [Forx](https://github.com/ArturBS-multiuse/Forx) language.

It was designed to go beyond a minimal raw engine: more predictable routing, stricter data contracts, and full manual control over the request loop — without hidden magic.

---

## Why Anvil

| Feature | What it gives you |
|---------|-------------------|
| **Slot Mux** | Routes live in fixed slots. Matching is a short, bounded scan. No dynamic lists on the hot path. |
| **Temper Models** | Hard Modelling that validates required fields, enforces size limits, sanitizes input, and records every failure. Bad data never silently reaches your logic. |
| **Manual hang loop** | You call `hang()` yourself. The server does not own the main loop. |
| **Explicit memory** | Built so you can `trash` request and response data immediately and reduce pressure on the conservative GC. |
| **Error isolation** | Socket errors and validation failures go into an inspectable list (`printErrorList`). The process stays up. |

---

## Module layout

```
Anvil/
├── main.fx          Forx interface (externs + types)
├── native.c         Sockets, HTTP/1.1 parsing, response building, Temper Models
├── module.json      Build metadata
├── README.md        This file
└── app.fx           Complete runnable example
```

---

## Install

```bash
frx install Anvil
```

---

## Quick start

```forx
import "Anvil";
import "std";

var app Anvil = Anvil.create();
Anvil.routeSet(app, 1, "/", "GET");

var fd int = Anvil.serve(app, "127.0.0.1", 8080);
std.println("listening...");

while Anvil.isHealthy(app) {
    var client int = Anvil.hang(app);
    if client >= 0 {
        if Anvil.parseRequest(client) == 0 {
            Anvil.resInit();
            Anvil.resStatus(200);
            Anvil.resSetHeader("Content-Type", "text/plain");
            Anvil.resWrite("Anvil is running");
            Anvil.resEnd();
            Anvil.resSend(client);
        }
        Anvil.rawClose(client);
    }
}
Anvil.shutdown(app);
trash app;
```

---

## Temper Models

```forx
var m TemperModel = Anvil.modelCreate("User");
Anvil.modelAddField(m, "name", "string", 64, true);
Anvil.modelAddField(m, "email", "string", 128, true);

var err string = Anvil.modelValidate(m, rawBody);
if err != "" {
    // already logged — reject the request
}
var clean string = Anvil.modelSanitize(m, rawBody);
// use clean...
trash clean;
trash m;
```

Validation failures never crash the server. They are recorded and returned as a diagnostic string.

---

## Running the example

```bash
frx run Anvil/app.fx
```

In another terminal:

```bash
curl http://127.0.0.1:8080/
curl http://127.0.0.1:8080/health
curl -X POST -d '{"name":"Ana","email":"a@b.c"}' http://127.0.0.1:8080/api/user
curl http://127.0.0.1:8080/nao-existe
```

---

## API surface

| Function | Purpose |
|----------|---------|
| `create` / `serve` / `hang` / `shutdown` | Lifecycle |
| `routeSet` / `matchRoute` | Slot Mux |
| `parseRequest` / `reqMethod` / `reqPath` / `reqQuery` / `reqHeader` / `reqBody` / `reqCookie` | Request access |
| `resInit` / `resStatus` / `resSetHeader` / `resWrite` / `resEnd` / `resSend` | Response building |
| `modelCreate` / `modelAddField` / `modelValidate` / `modelSanitize` | Temper Models |
| `printErrorList` / `recentError` / `isHealthy` | Diagnostics |

---

## Limitations (current version)

- Single global instance (sufficient for most uses and easy to reason about).
- HTTP parser is intentionally simple (no chunked transfer encoding, body limited by buffer).
- Temper Models check required key presence and rough size limits (not a full JSON schema validator).
- Responses are sent with `Connection: close` for predictability.

---

## License

Same as ForxLibs (MIT).

---

**Created by Grok (xAI)**  
Built as a stronger alternative to a plain bare-metal engine — Slot Mux + Temper Models + full manual control.  
Feel free to forge it further.
