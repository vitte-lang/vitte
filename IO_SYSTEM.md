# Vitte I/O system

This document describes the interfaces present in `package/io/` and the
native runtime in `rt/vitte_io.c`. It records the tested behavior separately
from features that remain unavailable. The package does not change Vitte's
grammar and does not add an `io.vitl` umbrella module.

## Architecture and imports

The package is split into `.vitl` modules. Import the directory package or an
individual module:

```vitte
#import <io>
#import <io/terminal>
#import <io/reader>
```

`package/io/descriptor.vitl` is the shared boundary for OS-backed operations.
High-level modules delegate to these functions instead of maintaining their
own descriptor code. C is used for system calls, platform ABI details, UTF-8
byte decoding, and binary representation. Parsing and API composition remain
in Vitte. Buffers and descriptors are caller-owned; the library does not keep
references to them or allocate a second general-purpose buffer allocator.

The standard descriptor values are `IO_STDIN = 0`, `IO_STDOUT = 1`, and
`IO_STDERR = 2`. POSIX file descriptors and Windows CRT descriptors are
represented as `i32` by this API. This is not a Windows `HANDLE` abstraction.

## Output

The existing output statements are unchanged syntactically. `printn(value)`
writes to stdout without a line feed; `println(value)` writes the value and
one LF. They support `String`, `Bool`, `rune`, signed and unsigned built-in
integers, `size`, `uintptr`, `f32`, and `f64`. A statement does not return the
write status. Use `print(String)`, `eprint(String)`, `eprintln(String)`,
`stdout_write(String)`, or `stderr_write(String)` when a byte count is needed.
These are ordinary package procedures, not keywords. `flush()` and the
stdout/stderr flush procedures return `Bool`.

Floating output uses the host C locale and `%g` spelling. Arrays, pointers,
and structures do not have an implicit text representation; convert them
explicitly. Do not mix buffered stdio output and raw descriptor writes without
flushing: the runtime flushes the matching legacy stdout/stderr stream before
a descriptor write to preserve ordering.

## Reading and status values

The APIs use caller-provided `u8[]` storage. They do not return an owned
dynamic `String`. Reads and writes may be partial unless the procedure name
includes `exact` or `all`.

| Constant | Meaning |
| --- | --- |
| `IO_OK` (`0`) | Operation completed according to its contract. |
| `IO_EOF` (`1`) | EOF before any data for an EOF-aware read. |
| `IO_TRUNCATED` (`2`) | Destination filled before the operation completed. |
| `IO_ERROR` (`-1`) | OS or descriptor error; inspect `io_last_error()` promptly. |
| `IO_INVALID` (`-2`) | Input text or encoded value was invalid. |
| `IO_BYTE_EOF` (`-1`) | Byte/character read reached EOF. |
| `IO_BYTE_ERROR` (`-2`) | Byte/character read failed. |

`io_read` returns a byte count, `0` at EOF, or `-1` on error. A positive read
can be short. `io_write` can write fewer bytes than requested;
`io_write_all` retries `EINTR` and completes the request or returns `-1`.
EOF, an empty line, an invalid value, and an OS error are distinct outcomes.

Line and delimiter reads omit the delimiter. LF is consumed, and CR immediately
before LF is removed. EOF after data returns `IO_OK`; EOF before data returns
`IO_EOF`. A full destination returns `IO_TRUNCATED` without consuming the
next byte. `read_all` succeeds only after seeing EOF, so a full destination
returns `IO_TRUNCATED` without probing past it. Exact reads distinguish clean
EOF from a partial read. Token reads skip leading ASCII whitespace and consume
one trailing delimiter. These operations block when the underlying descriptor
blocks.

Typed reader procedures read one line into caller-provided scratch storage and
parse it. On invalid input, EOF, or error, the output value is left unchanged.
The parser accepts surrounding whitespace, strict base-10 integers, decimal
floating values supported by the C runtime, and `true`/`false` or `1`/`0` for
Bool. Floating parsing follows the host C locale and accepts `nan` and `inf`.
The scanner procedures parse an existing `String`; they do not construct one
from a byte slice.

`read<T>()` is not available: the compiler has no generic procedures or
type-directed library dispatch. The explicit `io_reader_read_i32`,
`io_reader_read_f64`, and related procedures are the supported interface.

## Readers, writers, and buffers

Readers and writers are descriptor-based procedure groups, not extensible
traits or heap-allocated objects. They work with standard streams, files, and
POSIX pipes when those are represented by compatible descriptors. Socket
integration is unavailable because the repository has no socket runtime
module.

The buffered reader keeps `position` and `available` in caller-owned `u64`
variables. A refill may read ahead from the descriptor. The buffered writer
keeps pending bytes and a caller-owned length. It writes full buffers as
needed; call its explicit flush procedure before closing. On failed flush,
pending length is retained for retry. Closing a descriptor does not implicitly
flush an IO buffer.

`io_buffer_*` operates on a fixed caller-provided slice. `reserve` validates
available capacity but does not allocate or grow storage. `resize` changes
the logical length only when it fits. The append, insert, remove, copy,
compare, search, and extract operations validate logical lengths and preserve
their documented overlap rules. `io_buffer_copy` requires the caller to set
`allow_overlap` when the regions overlap. No procedure can validate whether
an arbitrary non-null pointer actually names accessible memory.

## Formatting, binary data, and text

Integer formatters write un-terminated bytes and return their visible length
or `-1`. Float formatters also write a trailing NUL, so reserve one additional
byte. Float precision is limited to 0 through 100. There is no variadic or
type-safe `{}` formatter, width/alignment engine, or aggregate formatter.

Binary helpers serialize fixed-width integers and IEEE-style f32/f64 values
with explicit byte order. Bool is exactly one byte (`0` or `1`); other values
are rejected on read. Float binary operations return `ENOTSUP` when the host C
ABI does not provide the required binary representation. Structures are not
serialized, so padding bytes are never included implicitly. Exact binary
reads use `IO_EOF`, `IO_TRUNCATED`, and `IO_ERROR` as described above.

Text helpers validate UTF-8, test ASCII, and detect the UTF-8 BOM. Character
reads validate UTF-8 and return a Unicode scalar value. The module does not
normalize line endings for arbitrary streams, replace malformed sequences,
or implement an incremental owned-string decoder. Line reads specifically
recognize LF and strip CRLF.

## Terminal and readiness

The implemented terminal calls provide TTY detection, terminal dimensions,
basic ANSI clearing and cursor movement, cursor save/restore and visibility,
8/256-color sequences, True Color sequence emission, and bold/dim/italic/
underline/reverse/reset styles. Every emitting operation checks the current
ANSI heuristic and returns `false` for a redirected or unsupported stream.
`io_terminal_supports_color` currently means the same as the ANSI heuristic;
it does not negotiate 256-color or RGB support with the terminal.

The ANSI heuristic requires a TTY and a non-empty `TERM` other than `dumb` on
POSIX. It is not a full terminal capability database. On Windows the runtime
checks common terminal environment variables but does not enable virtual
terminal processing on a legacy console. Color, style, Unicode glyph, and
key-event support must not be assumed from this heuristic.

`io_terminal_key_available` performs a zero-time readiness check. It does not
change canonical mode: in canonical mode the terminal typically reports
input only after Enter. `io_stdin_read_key` reads one UTF-8 scalar, not a
portable key event. Raw/no-echo mode, terminal state save/restore, interrupt
restoration, escape-sequence parsing, modifier decoding, alternate screen,
and Windows console mode management remain unimplemented. Therefore the
package does not yet support real-time Snake/Pong keyboard controls.

## Pipes, descriptors, and errors

`io_pipe_create` returns two OS descriptors, one for each direction. Close
each descriptor once. Standard descriptors and duplicate descriptors may be
shared with other code; closing one affects the process. On POSIX, the first
Vitte descriptor write ignores `SIGPIPE` process-wide so a broken pipe is
reported as `EPIPE`; applications needing a custom handler must install it
after using Vitte IO. The Windows branch uses CRT descriptors and does not
provide native handle inheritance or overlapped IO.

`io_last_error()` returns the host C `errno`; capture it immediately after a
failed call. Status values are not a full typed error hierarchy. The caller
can distinguish EOF, truncation, invalid text, and system failure, then map
`errno` to platform-specific diagnostics. `io_flush` flushes C stdout/stderr
when given descriptor 1 or 2. Raw descriptor writes have no pending library
buffer; flush is not `fsync` and does not guarantee durable storage.

## Time helpers used by interactive applications

The adjacent `package/time/time.vitl` now exposes `sleep_ms`, `sleep_us`,
`monotonic_ms`, and `monotonic_ns`, in addition to wall-clock time. POSIX
sleep uses `nanosleep` and resumes after `EINTR`; the Windows sleep path uses
`Sleep` in bounded chunks. POSIX monotonic values use `CLOCK_MONOTONIC`;
Windows uses `QueryPerformanceCounter`. These helpers are not part of IO.
There is no timer, async event loop, or descriptor timeout API yet.

## Compatibility evidence

| Platform / architecture | Status | Evidence and limits |
| --- | --- | --- |
| macOS ARM64 | Tested | Current host: C runtime tests, PTY ANSI sequences/dimensions, Vitte IO and time examples, exact stdout/stderr checks, focused LLVM scalar/control-flow build and execution. |
| Debian GNU/Linux ARM64, glibc | Partially tested | Current Docker container: runtime C tests including PTY and buffer/descriptor cases; compiler built from C sources and IO/time Vitte sources passed semantic/IR generation. the current LLVM backend does not lower the pointer and aggregate features used by the IO packages, so Linux executable generation and execution were not verified in this run. |
| Linux x86_64 | Not tested in this revision | No current evidence. |
| FreeBSD and other BSDs | Not tested | POSIX branches are present; no compile or runtime validation was performed. |
| Windows x86_64 / ARM64 / x86 | Not tested; incomplete | CRT code exists, but no Windows compiler/runtime test was performed. Unicode path conversion, native handle management, raw console mode, reliable ANSI setup, and overlapped IO are absent. Do not treat Windows as supported based on this code alone. |

These are test results, not a promise that every compiler target or OS release
is supported. The compiler/backend target matrix remains independent from
this runtime test matrix.

## Tests and measured buffering

The host run covered:

- `make .bin/vitte-runtime-test` and `VITTE_RUNTIME_TEST_ENV=present .bin/vitte-runtime-test`.
- `tests/vitte/io.vit`: compiled and executed with piped input; expected
  output was `before-raw:` followed by the IO status values and `io-ok`.
- `tests/vitte/io_output.vit`: compiled and executed; stdout and stderr were
  byte-for-byte compared with expected output, including Unicode rune output.
- `examples/stdlib/time_example.vit`: compiled and executed, producing
  `time-ok`.
- `python3 editors/sync_grammar.py --check`: passed; no new keywords were
  added.
- `sh tests/io/benchmark.sh`: ran on macOS ARM64 and in Debian ARM64.

The benchmark sends 200,000 one-byte operations to `/dev/null` or reads from
`/dev/zero`, repeats each case three times, reports the median elapsed time,
mean time per byte, explicit caller buffer size, and raw read/write syscall
attempt counts collected by test-only instrumentation. It measures memory
only as allocated buffer capacity, not process RSS. On the Mac host, direct
single-byte operations made 200,000 syscalls and took 138.4 ms for writes and
96.7 ms for reads. With 8 KiB buffers, the benchmark recorded 25 syscalls,
2.44 ms for writes, and 1.49 ms for reads. On the Debian container, direct
operations made 200,000 syscalls and took 60.3 ms for writes and 59.0 ms for
reads; 8 KiB buffering recorded 25 syscalls, 2.44 ms for writes, and 1.34 ms
for reads. These synthetic device results are not disk, terminal, or
application throughput guarantees.

`make check` currently does **not** pass as a whole. The out-of-range
`LIMIT_F64_MIN_SUBNORMAL` literal and the scalar-pointer indexing failures were
fixed in the memory/compiler work. The current run passes runtime, memory C,
lexer, and parser tests, then stops in `package/core/numeric.vitl` on
unreachable expressions after `return` and implicit integer-to-`f64`
initializers. The remaining suite therefore does not run in this checkout.
This blocker is outside the IO package; the IO-specific test results above were
run independently.

## Remaining work

- Generic `read<T>()`, owned/dynamic strings, trait-based Reader/Writer, and
  variadic formatting require compiler capabilities that do not exist.
- Dynamic buffer growth, allocator ownership, and freeing are intentionally
  absent; fixed storage belongs to the caller.
- Nonblocking reads/writes, timed `poll`, sockets, async IO, and process-child
  descriptor inheritance are not implemented.
- Raw terminal mode, safe restoration on signals, portable key events,
  extended capability negotiation, and true Windows console integration are
  not implemented. Real-time Snake/Pong are therefore not validated.
- The example suite does not yet contain a separately validated program for
  each requested IO scenario.
- Windows, FreeBSD, Linux x86_64, and other untested targets need their own
  compiler/runtime/LLVM integration jobs before compatibility can be claimed.

## Public procedure signatures

The following inventory is generated from current `proc` declarations. The
import path is the corresponding `package/io/<module>.vitl`; `#import <io>`
can also expose the directory package. Shared contracts and caveats are listed
in the module sections above. C `extern proc` implementation symbols are
omitted because they are internal ABI details, not the Vitte wrapper API.
### `io/binary`

```vitte
proc io_binary_read_i8(descriptor: i32, output: *i8) -> i32
proc io_binary_read_u8(descriptor: i32, output: *u8) -> i32
proc io_binary_read_i16(descriptor: i32, output: *i16, little_endian: Bool) -> i32
proc io_binary_read_i32(descriptor: i32, output: *i32, little_endian: Bool) -> i32
proc io_binary_read_i64(descriptor: i32, output: *i64, little_endian: Bool) -> i32
proc io_binary_read_u16(descriptor: i32, output: *u16, little_endian: Bool) -> i32
proc io_binary_read_u32(descriptor: i32, output: *u32, little_endian: Bool) -> i32
proc io_binary_read_u64(descriptor: i32, output: *u64, little_endian: Bool) -> i32
proc io_binary_read_f32(descriptor: i32, output: *f32, little_endian: Bool) -> i32
proc io_binary_read_f64(descriptor: i32, output: *f64, little_endian: Bool) -> i32
proc io_binary_read_bool(descriptor: i32, output: *Bool) -> i32
proc io_binary_write_i8(descriptor: i32, value: i8) -> i32
proc io_binary_write_u8(descriptor: i32, value: u8) -> i32
proc io_binary_write_i16(descriptor: i32, value: i16, little_endian: Bool) -> i32
proc io_binary_write_i32(descriptor: i32, value: i32, little_endian: Bool) -> i32
proc io_binary_write_i64(descriptor: i32, value: i64, little_endian: Bool) -> i32
proc io_binary_write_u16(descriptor: i32, value: u16, little_endian: Bool) -> i32
proc io_binary_write_u32(descriptor: i32, value: u32, little_endian: Bool) -> i32
proc io_binary_write_u64(descriptor: i32, value: u64, little_endian: Bool) -> i32
proc io_binary_write_f32(descriptor: i32, value: f32, little_endian: Bool) -> i32
proc io_binary_write_f64(descriptor: i32, value: f64, little_endian: Bool) -> i32
proc io_binary_write_bool(descriptor: i32, value: Bool) -> i32
```

### `io/buffer`

```vitte
proc io_buffer_append(destination: u8[], current_length: size, source: u8[]) -> i32
proc io_buffer_copy(destination: u8[], source: u8[], count: u64, allow_overlap: Bool) -> Bool
proc io_buffer_clear(data: u8[], length: *size) -> Bool
proc io_buffer_consume(data: u8[], length: *size, count: size) -> Bool
proc io_buffer_capacity(data: u8[]) -> size
proc io_buffer_init(data: u8[], length: *size) -> Bool
proc io_buffer_size(length: *size) -> size
proc io_buffer_space_available(data: u8[], length: *size, available: *size) -> Bool
proc io_buffer_reserve(data: u8[], required: size) -> Bool
proc io_buffer_resize(data: u8[], length: *size, new_length: size, fill: u8) -> Bool
proc io_buffer_write(data: u8[], length: *size, source: u8[]) -> i32
proc io_buffer_insert(data: u8[], length: *size, position: size, source: u8[]) -> i32
proc io_buffer_remove(data: u8[], length: *size, position: size, count: size) -> i32
proc io_buffer_find(data: u8[], length: size, needle: u8[]) -> i64
proc io_buffer_compare(left: u8[], left_length: size, right: u8[], right_length: size, order: *i32) -> Bool
proc io_buffer_extract(data: u8[], length: size, position: size, count: size, destination: u8[]) -> i64
```

### `io/buffered_reader`

```vitte
proc io_buffered_reader_read_byte(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
proc io_buffered_reader_peek_byte(descriptor: i32, buffer: u8[], position: *u64, available: *u64) -> i32
proc io_buffered_reader_read(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[]) -> i64
proc io_buffered_reader_read_line(descriptor: i32, buffer: u8[], position: *u64, available: *u64, destination: u8[], count: *u64) -> i32
proc io_buffered_reader_reset(position: *u64, available: *u64) -> Bool
```

### `io/buffered_writer`

```vitte
proc io_buffered_writer_write(descriptor: i32, buffer: u8[], length: *u64, source: u8[]) -> i64
proc io_buffered_writer_flush(descriptor: i32, buffer: u8[], length: *u64) -> i32
```

### `io/console`

```vitte
proc io_console_is_interactive() -> Bool
proc io_console_read_line(destination: u8[], count: *u64) -> i32
proc io_console_write(value: String) -> i64
proc io_console_error(value: String) -> i64
```

### `io/descriptor`

```vitte
proc io_read(descriptor: i32, buffer: *u8, length: u64) -> i64
proc io_write(descriptor: i32, buffer: *const u8, length: u64) -> i64
proc io_write_all(descriptor: i32, buffer: *const u8, length: u64) -> i64
proc io_read_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_write_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_write_all_bytes(descriptor: i32, buffer: u8[]) -> i64
proc io_close(descriptor: i32) -> Bool
proc io_duplicate(descriptor: i32) -> i32
proc io_open_read(path: String) -> i32
proc io_open_write(path: String) -> i32
proc io_open_append(path: String) -> i32
```

### `io/endian`

```vitte
proc io_native_is_little_endian() -> Bool
```

### `io/error`

```vitte
proc io_last_error() -> i32
```

### `io/format`

```vitte
proc io_format_i32(value: i32, buffer: *u8, capacity: u64) -> i64
proc io_format_i64(value: i64, buffer: *u8, capacity: u64) -> i64
proc io_format_u64(value: u64, buffer: *u8, capacity: u64) -> i64
proc io_format_hex_u64(value: u64, buffer: *u8, capacity: u64) -> i64
proc io_format_base_u64(value: u64, base: u32, buffer: *u8, capacity: u64) -> i64
proc io_format_f64(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
proc io_format_f64_scientific(value: f64, precision: i32, buffer: *u8, capacity: u64) -> i64
proc io_write_i32(descriptor: i32, value: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_i32(value: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_i64(value: i64, scratch: *u8, capacity: u64) -> i64
proc io_print_u64(value: u64, scratch: *u8, capacity: u64) -> i64
proc io_write_i64(descriptor: i32, value: i64, scratch: *u8, capacity: u64) -> i64
proc io_write_u64(descriptor: i32, value: u64, scratch: *u8, capacity: u64) -> i64
proc io_write_f64(descriptor: i32, value: f64, precision: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_f64(value: f64, precision: i32, scratch: *u8, capacity: u64) -> i64
proc io_eprint_i32(value: i32, scratch: *u8, capacity: u64) -> i64
proc io_eprint_i64(value: i64, scratch: *u8, capacity: u64) -> i64
proc io_eprint_u64(value: u64, scratch: *u8, capacity: u64) -> i64
proc io_eprint_f64(value: f64, precision: i32, scratch: *u8, capacity: u64) -> i64
proc io_print_bool(value: Bool) -> i64
proc io_eprint_bool(value: Bool) -> i64
```

### `io/input`

```vitte
proc io_stdin_read(destination: u8[]) -> i64
proc io_stdin_read_exact(destination: u8[], count: *u64) -> i32
proc io_stdin_read_line(destination: u8[], count: *u64) -> i32
proc io_stdin_read_until(destination: u8[], delimiter: u8, count: *u64) -> i32
proc io_stdin_read_token(destination: u8[], count: *u64) -> i32
proc io_stdin_read_byte() -> i32
proc io_stdin_read_i8(line_buffer: u8[], count: *u64, output: *i8) -> i32
proc io_stdin_read_i16(line_buffer: u8[], count: *u64, output: *i16) -> i32
proc io_stdin_read_i32(line_buffer: u8[], count: *u64, output: *i32) -> i32
proc io_stdin_read_i64(line_buffer: u8[], count: *u64, output: *i64) -> i32
proc io_stdin_read_u8(line_buffer: u8[], count: *u64, output: *u8) -> i32
proc io_stdin_read_u16(line_buffer: u8[], count: *u64, output: *u16) -> i32
proc io_stdin_read_u32(line_buffer: u8[], count: *u64, output: *u32) -> i32
proc io_stdin_read_u64(line_buffer: u8[], count: *u64, output: *u64) -> i32
proc io_stdin_read_f32(line_buffer: u8[], count: *u64, output: *f32) -> i32
proc io_stdin_read_f64(line_buffer: u8[], count: *u64, output: *f64) -> i32
proc io_stdin_read_bool(line_buffer: u8[], count: *u64, output: *Bool) -> i32
proc io_stdin_read_char() -> i32
proc io_stdin_read_key() -> i32
proc io_stdin_key_available() -> Bool
```

### `io/output`

```vitte
proc io_print(value: String) -> i64
proc io_println(value: String) -> i64
proc io_eprint(value: String) -> i64
proc io_eprintln(value: String) -> i64
proc print(value: String) -> i64
proc eprint(value: String) -> i64
proc eprintln(value: String) -> i64
proc io_eprint_i64_value(value: i64) -> i64
proc write(value: String)
proc write_line(value: String)
proc io_stdout_flush() -> Bool
proc io_stderr_flush() -> Bool
proc stdout_write(value: String) -> i64
proc stderr_write(value: String) -> i64
proc stdout_flush() -> Bool
proc stderr_flush() -> Bool
proc flush() -> Bool
```

### `io/pipe`

```vitte
proc io_pipe_create(read_descriptor: *i32, write_descriptor: *i32) -> Bool
proc io_pipe_read(descriptor: i32, destination: u8[]) -> i64
proc io_pipe_write(descriptor: i32, source: u8[]) -> i64
proc io_pipe_close(descriptor: i32) -> Bool
```

### `io/reader`

```vitte
proc io_reader_read(descriptor: i32, destination: u8[]) -> i64
proc io_reader_read_exact(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_line(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_until(descriptor: i32, destination: u8[], delimiter: u8, count: *u64) -> i32
proc io_reader_read_token(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_all(descriptor: i32, destination: u8[], count: *u64) -> i32
proc io_reader_read_i8(descriptor: i32, line_buffer: u8[], count: *u64, output: *i8) -> i32
proc io_reader_read_i16(descriptor: i32, line_buffer: u8[], count: *u64, output: *i16) -> i32
proc io_reader_read_i32(descriptor: i32, line_buffer: u8[], count: *u64, output: *i32) -> i32
proc io_reader_read_i64(descriptor: i32, line_buffer: u8[], count: *u64, output: *i64) -> i32
proc io_reader_read_u8(descriptor: i32, line_buffer: u8[], count: *u64, output: *u8) -> i32
proc io_reader_read_u16(descriptor: i32, line_buffer: u8[], count: *u64, output: *u16) -> i32
proc io_reader_read_u32(descriptor: i32, line_buffer: u8[], count: *u64, output: *u32) -> i32
proc io_reader_read_u64(descriptor: i32, line_buffer: u8[], count: *u64, output: *u64) -> i32
proc io_reader_read_f32(descriptor: i32, line_buffer: u8[], count: *u64, output: *f32) -> i32
proc io_reader_read_f64(descriptor: i32, line_buffer: u8[], count: *u64, output: *f64) -> i32
proc io_reader_read_bool(descriptor: i32, line_buffer: u8[], count: *u64, output: *Bool) -> i32
proc io_reader_read_byte(descriptor: i32) -> i32
proc io_reader_read_char(descriptor: i32) -> i32
proc io_reader_read_key(descriptor: i32) -> i32
```

### `io/scanner`

```vitte
proc io_scan_i8(input: String, output: *i8) -> Bool
proc io_scan_i16(input: String, output: *i16) -> Bool
proc io_scan_i32(input: String, output: *i32) -> Bool
proc io_scan_i64(input: String, output: *i64) -> Bool
proc io_scan_u32(input: String, output: *u32) -> Bool
proc io_scan_u8(input: String, output: *u8) -> Bool
proc io_scan_u16(input: String, output: *u16) -> Bool
proc io_scan_u64(input: String, output: *u64) -> Bool
proc io_scan_f64(input: String, output: *f64) -> Bool
proc io_scan_f32(input: String, output: *f32) -> Bool
proc io_scan_bool(input: String, output: *Bool) -> Bool
```

### `io/seek`

```vitte
proc io_seek_start(descriptor: i32, distance: i64) -> i64
proc io_seek_current(descriptor: i32, distance: i64) -> i64
proc io_seek_end(descriptor: i32, distance: i64) -> i64
proc io_rewind(descriptor: i32) -> i64
proc io_skip(descriptor: i32, distance: i64) -> i64
```

### `io/stream`

```vitte
proc io_stream_seek(descriptor: i32, distance: i64, origin: i32) -> i64
proc io_stream_tell(descriptor: i32) -> i64
proc io_stream_flush(descriptor: i32) -> Bool
proc io_stream_close(descriptor: i32) -> Bool
```

### `io/terminal`

```vitte
proc io_terminal_is_tty(descriptor: i32) -> Bool
proc io_terminal_key_available(descriptor: i32) -> Bool
proc io_terminal_size(descriptor: i32, rows: *u64, columns: *u64) -> Bool
proc io_terminal_height(descriptor: i32, rows: *u64) -> Bool
proc io_terminal_width(descriptor: i32, columns: *u64) -> Bool
proc io_terminal_supports_ansi(descriptor: i32) -> Bool
proc io_terminal_clear(descriptor: i32) -> Bool
proc io_terminal_clear_line(descriptor: i32) -> Bool
proc io_terminal_cursor(descriptor: i32, row: u32, column: u32) -> Bool
proc io_terminal_cursor_up(descriptor: i32, count: u32) -> Bool
proc io_terminal_cursor_down(descriptor: i32, count: u32) -> Bool
proc io_terminal_cursor_left(descriptor: i32, count: u32) -> Bool
proc io_terminal_cursor_right(descriptor: i32, count: u32) -> Bool
proc io_terminal_cursor_save(descriptor: i32) -> Bool
proc io_terminal_cursor_restore(descriptor: i32) -> Bool
proc io_terminal_cursor_hide(descriptor: i32) -> Bool
proc io_terminal_cursor_show(descriptor: i32) -> Bool
proc io_terminal_color(descriptor: i32, foreground: i32, background: i32, bold: Bool) -> Bool
proc io_terminal_supports_color(descriptor: i32) -> Bool
proc io_terminal_set_foreground(descriptor: i32, color: i32) -> Bool
proc io_terminal_set_background(descriptor: i32, color: i32) -> Bool
proc io_terminal_set_rgb(descriptor: i32, red: u8, green: u8, blue: u8, background: Bool) -> Bool
proc io_terminal_bold(descriptor: i32) -> Bool
proc io_terminal_dim(descriptor: i32) -> Bool
proc io_terminal_italic(descriptor: i32) -> Bool
proc io_terminal_underline(descriptor: i32) -> Bool
proc io_terminal_reverse(descriptor: i32) -> Bool
proc io_terminal_reset_color(descriptor: i32) -> Bool
proc io_terminal_reset(descriptor: i32) -> Bool
proc io_terminal_reset_style(descriptor: i32) -> Bool
```

### `io/text`

```vitte
proc io_text_is_valid_utf8(text: u8[]) -> Bool
proc io_text_is_ascii(text: u8[]) -> Bool
proc io_text_has_utf8_bom(text: u8[]) -> Bool
```

### `io/writer`

```vitte
proc io_writer_write_bytes(descriptor: i32, source: u8[]) -> i64
proc io_writer_write_all_bytes(descriptor: i32, source: u8[]) -> i64
proc io_writer_write_string(descriptor: i32, source: String) -> i64
proc io_writer_write_byte(descriptor: i32, value: u8) -> i64
proc io_writer_write_char(descriptor: i32, value: u32) -> i64
proc io_writer_flush(descriptor: i32) -> Bool
```
