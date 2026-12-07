# Forja HTTP API

## Lifecycle

create, listen, hang, healthy, and shutdown control the listener. The caller owns the loop and closes each accepted descriptor with rawClose.

## Routing

routeSet(app, slot, method, path) registers an exact method/path pair. Slots 1 through 63 are explicit routes; slot zero is the fallback result from matchRoute.

## Requests

parseRequest(fd) reads one HTTP/1.x request. Access method, path, raw query, decoded query values, headers, cookies, and body length using request accessors. Use requestBodyRead for binary payloads.

## Responses

Call responseInit, set status and headers, append body fragments with responseWrite, then send using responseEnd(fd). The descriptor remains open until rawClose(fd).

## Middleware

useHeader(name, value) installs a validated response header for subsequent responses. clearHeaders removes the configured global headers. No implicit callback chain exists.
