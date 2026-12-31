# Diagnostic lifetime regression

The minimized input queues a diagnostic with a live source location, releases the source tables, then feeds invalid UTF-8 to the tolerant parser. Before the fix, the next diagnostic flush could dereference a freed source table. `release_source_tables` now flushes while source paths are live and clears both global pointers.

Replay with `make fuzz-libfuzzer-smoke CC=clang CXX=clang++`; the input is also retained in the general libFuzzer seed corpus.
