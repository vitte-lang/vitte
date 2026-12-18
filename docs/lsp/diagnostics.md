# Diagnostics

Each opened or fully changed document is checked by the installed Vitte
compiler with `--check --diagnostic-format json`. LSP diagnostics preserve the
compiler code and message, use source `vittec`, and carry the document version.
The server maps compiler line/column locations to the position encoding
negotiated at initialization. It publishes an empty list after a successful
check or on document close, clearing stale errors.

The compiler currently reports errors; the server does not invent warning or
hint diagnostics. If `vittec` is missing, cannot be started, emits malformed
diagnostic data, or exceeds the five-second analysis limit, a server diagnostic
is published and a detailed log is written to stderr.

For stable code meanings, see `DIAGNOSTICS_SYSTEM.md` and `vittec explain CODE`.
