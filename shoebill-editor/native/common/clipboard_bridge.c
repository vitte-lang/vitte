extern proc shoebill_clipboard_init() -> i32
extern proc shoebill_clipboard_shutdown()

extern proc shoebill_clipboard_is_initialized() -> Bool
extern proc shoebill_clipboard_is_available() -> Bool

extern proc shoebill_clipboard_has_text() -> Bool
extern proc shoebill_clipboard_is_empty() -> Bool

extern proc shoebill_clipboard_length() -> i64

extern proc shoebill_clipboard_read(
    destination: *u8,
    capacity: u64
) -> i64

extern proc shoebill_clipboard_write(
    text: *const u8,
    length: u64
) -> i32

extern proc shoebill_clipboard_write_private(
    text: *const u8,
    length: u64
) -> i32

extern proc shoebill_clipboard_clear() -> i32

extern proc shoebill_clipboard_append(
    text: *const u8,
    length: u64
) -> i32

extern proc shoebill_clipboard_prepend(
    text: *const u8,
    length: u64
) -> i32

extern proc shoebill_clipboard_primary_has_text() -> Bool
extern proc shoebill_clipboard_primary_length() -> i64

extern proc shoebill_clipboard_primary_read(
    destination: *u8,
    capacity: u64
) -> i64

extern proc shoebill_clipboard_primary_write(
    text: *const u8,
    length: u64
) -> i32

extern proc shoebill_clipboard_primary_clear() -> i32

extern proc shoebill_clipboard_history_enable(enabled: Bool)
extern proc shoebill_clipboard_history_enabled() -> Bool
extern proc shoebill_clipboard_history_count() -> u32
extern proc shoebill_clipboard_history_capacity() -> u32
extern proc shoebill_clipboard_history_clear()

extern proc shoebill_clipboard_history_length(
    position: u32
) -> i64

extern proc shoebill_clipboard_history_read(
    position: u32,
    destination: *u8,
    capacity: u64
) -> i64

extern proc shoebill_clipboard_history_restore(
    position: u32
) -> i32

extern proc shoebill_clipboard_history_remove(
    position: u32
) -> i32

extern proc shoebill_clipboard_history_capture() -> i32
extern proc shoebill_clipboard_generation() -> u64

extern proc shoebill_clipboard_changed_since(
    generation: u64
) -> Bool

extern proc shoebill_clipboard_last_status() -> i32

extern proc shoebill_clipboard_copy_last_error(
    destination: *u8,
    capacity: u64
) -> i64

extern proc shoebill_clipboard_self_test() -> i32