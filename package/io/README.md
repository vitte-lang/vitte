# Vitte I/O modules

Import the directory with `#import <io>` or one module with, for example,
`#import <io/reader>`. This package uses caller-owned byte slices and raw
integer descriptors. It does not allocate or retain caller memory.

## Modules and public procedures

- `standard.vitl`: `IO_STDIN`, `IO_STDOUT`, `IO_STDERR`.
- `error.vitl`: `IO_OK`, `IO_EOF`, `IO_TRUNCATED`, `IO_INVALID`, `IO_ERROR`,
  `IO_BYTE_EOF`, `IO_BYTE_ERROR`, `io_last_error`.
- `descriptor.vitl`: `io_read`, `io_write`, `io_write_all`, byte-slice read and
  write helpers, `io_close`, `io_duplicate`, `io_open_read`, `io_open_write`,
  `io_open_append`.
- `input.vitl`: stdin byte, character, line, token, typed line parsing, exact,
  and delimiter reads, plus key readiness checks.
- `output.vitl`: checked stdout/stderr string output, line output, `flush()`,
  and explicit `stdout_write`, `stderr_write`, `stdout_flush`, and
  `stderr_flush`; keeps legacy `write(String)` and `write_line(String)`.
- `reader.vitl`: descriptor reads, exact reads, bounded line/delimiter/token
  reads, typed line parsing, read-to-EOF, byte reads, and Unicode scalar reads.
- `writer.vitl`: descriptor writes for byte slices, strings, bytes, and Unicode
  scalar values; includes `write_all` and descriptor validation via flush.
- `stream.vitl`, `seek.vitl`: close, flush, tell, rewind, absolute/relative/end
  seeking, and skip.
- `pipe.vitl`: create a two-ended OS pipe and read/write/close its descriptors.
- `buffer.vitl`: caller-owned buffer initialization, bounded reserve/resize,
  append/write, insert/remove, copy/compare, search/extract, clear/consume,
  capacity/size/available helpers.
- `buffered_reader.vitl`: buffered byte read, peek, block read, line read, and
  state reset. The caller owns `position` and `available` counters.
- `buffered_writer.vitl`: `BufferedWriter` stores its descriptor, pending byte
  count, and open/closed state. The caller supplies and retains the byte storage.
  `buffered_writer_flush` sends pending bytes; `buffered_writer_close` flushes
  and closes the descriptor; `buffered_writer_discard` drops pending bytes.
- `binary.vitl`, `endian.vitl`: exact integer, float, and Bool serialization in
  little or big endian and native endian detection.
- `text.vitl`: ASCII and strict UTF-8 validation plus UTF-8 BOM detection.
- `scanner.vitl`: strict typed parsing of i8/i16/i32/i64, u8/u16/u32/u64,
  f32/f64, and Bool from an existing `String`.
- `format.vitl`: decimal and arbitrary-base integer formatting, fixed and
  scientific f64 formatting, and typed writes using a caller-owned scratch
  buffer.
- `console.vitl`, `terminal.vitl`: TTY detection, terminal dimensions,
  readiness checks, and guarded ANSI clear-line, cursor movement,
  save/restore/visibility, 8/256-color, RGB, and style helpers.

## Return contracts

- `io_read*` returns the number of bytes read; zero means EOF and `-1` means an
  OS error. A positive read may be short.
- `io_write` can write fewer bytes than requested. `io_write_all` retries
  interrupted calls and returns the full length or `-1`.
- `io_reader_read_exact` returns `IO_OK` for a complete read, `IO_EOF` if EOF
  occurred before any byte, `IO_TRUNCATED` if EOF followed a partial read, and
  `IO_ERROR` on a system error. `count` receives the number of bytes read.
- `io_reader_read_line` and `io_reader_read_until` omit the delimiter. A line
  consumes LF and removes the preceding CR in CRLF. EOF after data returns
  `IO_OK`; EOF before data returns `IO_EOF`. `IO_TRUNCATED` means the output
  slice filled; the next byte remains unread. Provide capacity beyond the
  expected content when EOF versus an exactly full line must be distinguished.
- `io_reader_read_all` returns `IO_OK` only after observing EOF. It returns
  `IO_TRUNCATED` when the destination fills, without probing beyond capacity.
- `io_reader_read_byte` and `io_reader_read_char` return the byte/scalar value,
  `IO_BYTE_EOF` at EOF, or `IO_BYTE_ERROR` on error. Character reads validate
  UTF-8 and return Unicode scalar values, not encoded bytes.
- `io_reader_read_token` skips leading ASCII whitespace and consumes one
  delimiter after a token. It returns `IO_EOF` only when no token byte was
  read, `IO_OK` for a token, `IO_TRUNCATED` when the destination fills, and
  `IO_ERROR` on a system error. Reserve one byte beyond the longest token if
  exact-capacity tokens must be distinguishable from longer tokens.
- `io_reader_read_i8` through `io_reader_read_bool` read one line into the
  caller's scratch slice and parse it. They return `IO_OK`, `IO_EOF`,
  `IO_TRUNCATED`, `IO_INVALID`, or `IO_ERROR`; invalid text and EOF leave the
  output value unchanged. The byte count excludes LF and the CR in CRLF.
- `io_buffer_resize` changes only the logical size within caller-provided
  capacity and fills newly exposed bytes with the requested byte. `reserve`
  validates existing storage and never allocates. `insert` rejects source
  overlap; `remove` clears vacated bytes; `extract` uses overlap-safe copying.
- `io_terminal_key_available` uses a zero-time readiness check and does not
  change terminal mode. In canonical mode, a key is reported only after the
  terminal delivers the line; `io_stdin_read_key` blocks and returns one
  validated Unicode scalar like `io_stdin_read_char`.
- Binary readers return the same `IO_OK`/`IO_EOF`/`IO_TRUNCATED`/`IO_ERROR`
  status. Bool encoding is exactly one byte (`0` or `1`); other values are
  invalid. Floating-point binary operations require 32-bit/64-bit binary
  floating representations supported by the host C ABI.
- `io_scan_*` returns false for invalid syntax, overflow, or a null output
  pointer and leaves the output value unchanged. Floating parsers follow the C
  runtime locale and accept `nan`/`inf` where `strtod` does; f32 rejects finite
  values outside binary32 range and values that underflow to zero.
- `io_last_error()` returns the host C `errno` value. Capture it immediately
  after a failed native call if another call might overwrite it.
- Formatted integer functions return the byte length or `-1`. Integer formatters
  write bytes without a terminator. Float formatters write a trailing NUL and
  return the visible byte length; reserve one extra byte. Float precision is
  limited to 0 through 100 decimal places.
- `io_flush` validates the descriptor and flushes the legacy C `stdout` or
  `stderr` stream when the matching standard descriptor is used. Raw descriptor
  writes have no library cache; `io_flush` does not call `fsync` and does not
  promise durable storage. Raw writes flush pending C stdio output first to
  preserve ordering when a program mixes the old output statements with IO.

## Language output statements

The existing `printn(value)` statement writes to stdout without a line feed;
`println(value)` writes the value followed by exactly one LF byte. Both accept
`String`, `Bool`, `rune`, signed and unsigned built-in integers, `size`,
`uintptr`, `f32`, and `f64`. The package procedures `print(String)` and
`eprint(String)` write without a line feed; `eprintln(String)` adds one LF.
They return a byte count or `-1`. Floats use the host C locale and `%g` formatting;
NaN and infinities use the C runtime spellings. Arrays, pointers, and structs
must be converted explicitly. The output statements return `Unit` and do not
expose OS write failures; use the package procedures or descriptor APIs when
the byte count and failure status matter.

## Ownership and safety

The caller owns every descriptor and buffer. `io_open_write` truncates or
creates a file; `io_open_append` creates or appends; close each descriptor once.
Closing stdin/stdout/stderr or a descriptor shared by other code affects the
entire process. Slices expose only their logical length as usable capacity.
Buffer append and copy validate lengths; callers must still pass valid memory
for the declared slice. `allow_overlap` must be true for overlapping copy.

On POSIX, the first Vitte descriptor write process-wide ignores `SIGPIPE` so a
closed pipe is reported as an ordinary write failure (`EPIPE`) instead of
terminating the process. This changes the process signal disposition; programs
that require their own SIGPIPE handler should configure it after Vitte I/O use.
Windows paths currently use the active ANSI code page through the CRT, not a
fully Unicode `_wopen` conversion. Never pass untrusted paths without applying
the application's own path policy.

## Current limitations

The compiler does not yet support generic procedures, generic callbacks/traits,
variadic type-safe formatting, or library-managed dynamic values. Consequently
this API does not provide generic `read<T>`/`write<T>`, automatic owned
String-returning line readers, dynamic buffer allocation/reservation, custom
Reader/Writer implementations, or formatted structures/arrays. The scanner
parses a `String` already available to the caller; converting a filled `u8[]`
into an owned `String` is not currently exposed.

The legacy `io_console_read_line()` compatibility API returns a `String` view
into a 4096-byte runtime scratch buffer. The view is overwritten by the next
call and is not safe for concurrent calls; use caller-owned reader slices for
reentrant input. Raw terminal mode, echo changes, and descriptor blocking-mode
changes currently return `false` as unsupported.

Sockets, timeouts, async I/O, Windows handle duplication/overlapped I/O, and
reliable ANSI capability negotiation on legacy Windows consoles are not
implemented. No socket module is
available in the current repository to integrate with.

The POSIX branch uses `read`, `write`, `open`, `pipe`, `dup`, `lseek`, `poll`,
`isatty`, `ioctl(TIOCGWINSZ)`, PTYs, and ANSI sequences. The current revision's
runtime tests pass on macOS ARM64 and Debian GNU/Linux ARM64/glibc in a
container. The compiler frontend successfully checks the IO and time Vitte
sources in that Linux container, but LLVM was unavailable there, so Linux native
executable generation was not verified. BSD validation has not been run. The
Windows CRT branch is present but has not been compiled or run; Windows, BSD,
x86, and Windows ARM64 compatibility are not claimed. See [IO_SYSTEM.md](../../IO_SYSTEM.md)
for the test matrix and exact evidence.

## Tests

`tests/vitte/io.vit` records the intended redirected stdin, pipe read/write and
EOF, scanner validation, UTF-8 validation, and numeric output coverage. The
current LLVM backend does not lower Vitte pointer types or by-value `String`
and slice arguments for external C calls, so this source-level integration
case is not currently executable through LLVM AOT. Runtime behavior is covered
at the C boundary by `tests/runtime.c`; frontend module checks do not prove
native ABI compatibility.
`tests/buffered_writer.vit` verifies buffered state transitions, flush, and close.
`tests/runtime.c` covers runtime-level EOF, truncation, files and seeking,
broken pipes, numeric limits, binary data, overlap, UTF-8 edge cases, time
helpers, and PTY terminal sequences/dimensions. `sh tests/io/benchmark.sh`
compares read and write throughput at 256 B, 1 KiB, 4 KiB, 8 KiB, and 64 KiB
caller-owned buffers with direct one-byte IO. It reports elapsed time, average
time per byte, explicit buffer bytes, and counted OS read/write attempts. It
uses `/dev/zero` and `/dev/null`; it does not measure storage durability or
end-to-end application throughput. `make check` exercises the compiler, editor integrations, package manager, and standard-library suites. The checked-in test result should be regenerated on
each supported host because native target availability differs by platform.
