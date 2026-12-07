# Forja architecture

Forja is a synchronous, single-process HTTP engine. It intentionally avoids callback registries, implicit routing, and hidden request lifetimes.

## Layers

1. The Forx facade in Forja/main.fx exposes typed handles and explicit operations.
2. The native layer owns the TCP listener, HTTP request parser, route table, response builder, diagnostics, and model registry.
3. Applications own the control loop: hang, parseRequest, inspect route and method, build a response, responseEnd, and rawClose.

## Invariants

- Route slots are fixed and bounded. Slot zero is reserved as fallback.
- Only one request context is active at a time.
- Request, response, and model capacities are bounded.
- Validation errors do not set the server health flag to false.
- Socket errors and malformed requests are recorded with numeric codes.
