# Forja security boundaries

- HTTP header names and response values are checked before serialization to prevent CR/LF response splitting.
- Request header size, request body size, response body size, route slots, model fields, and diagnostic count are bounded.
- Transfer-Encoding is rejected; request bodies use a validated Content-Length.
- Hard Models reject unknown and duplicate JSON keys and enforce exact primitive types.
- Query percent escapes are decoded only when valid. Decoded NUL bytes are rejected.
- sanitizeHtml escapes HTML metacharacters for text insertion; it is not a general-purpose URL or JavaScript sanitizer.
- The API is synchronous and uses a single global request context; do not call it concurrently from worker threads.

The project should be deployed behind an appropriate TLS-terminating proxy if HTTPS is required.
