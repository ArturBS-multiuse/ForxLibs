# Hard Modelling

Hard Modelling is a strict JSON-object contract system.

Each model defines fields with a name, declared type, maximum byte length, required flag, and integer range. Supported types are string, int, and bool.

The validator rejects malformed JSON, non-object top-level values, trailing bytes, unknown keys, duplicate keys, missing required fields, mismatched JSON value types, strings or integer lexemes exceeding field byte limits, and integers outside the configured inclusive range.

A validation failure returns a non-empty diagnostic and adds an entry to the server error ring. It does not terminate the process or mark the listener unhealthy.

The validator deliberately does not coerce values: "23" is not an integer, 23.0 is not an integer, and "true" is not a boolean.
