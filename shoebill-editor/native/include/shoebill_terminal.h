// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

/*
 * Shoebill IDE
 * Native terminal interface
 *
 * File: native/include/shoebill_terminal.h
 * Standard: C17 / C++17
 *
 * Copyright (c) Vitte Foundation
 */

#ifndef SHOEBILL_TERMINAL_H
#define SHOEBILL_TERMINAL_H

#include "shoebill_abi.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <limits.h>

SHOEBILL_EXTERN_C_BEGIN

/* ============================================================
 * Version
 * ============================================================ */

#define SHOEBILL_TERMINAL_ABI_VERSION UINT32_C(1)

#define SHOEBILL_TERMINAL_VERSION_MAJOR 1
#define SHOEBILL_TERMINAL_VERSION_MINOR 0
#define SHOEBILL_TERMINAL_VERSION_PATCH 0

#define SHOEBILL_TERMINAL_VERSION "1.0.0"

/* ============================================================
 * Limits
 * ============================================================ */

#define SHOEBILL_TERMINAL_MAX_SESSIONS 64
#define SHOEBILL_TERMINAL_MAX_ARGUMENTS 256
#define SHOEBILL_TERMINAL_MAX_ENVIRONMENT 4096
#define SHOEBILL_TERMINAL_MAX_PATH 4096
#define SHOEBILL_TERMINAL_MAX_NAME 256
#define SHOEBILL_TERMINAL_MAX_TITLE 1024
#define SHOEBILL_TERMINAL_MAX_EVENTS 4096

#define SHOEBILL_TERMINAL_MAX_ROWS 65535
#define SHOEBILL_TERMINAL_MAX_COLUMNS 65535

#define SHOEBILL_TERMINAL_DEFAULT_ROWS 24
#define SHOEBILL_TERMINAL_DEFAULT_COLUMNS 80

#define SHOEBILL_TERMINAL_DEFAULT_SCROLLBACK 10000
#define SHOEBILL_TERMINAL_MAX_SCROLLBACK 1000000

#define SHOEBILL_TERMINAL_DEFAULT_BUFFER 65536
#define SHOEBILL_TERMINAL_MAX_BUFFER 16777216

#define SHOEBILL_TERMINAL_DEFAULT_TIMEOUT_MS 5000
#define SHOEBILL_TERMINAL_SHUTDOWN_TIMEOUT_MS 2000

#define SHOEBILL_TERMINAL_INVALID_SESSION INT32_C(-1)
#define SHOEBILL_TERMINAL_INVALID_PID INT64_C(-1)
#define SHOEBILL_TERMINAL_INVALID_HANDLE UINT64_C(0)

/* ============================================================
 * Default environment
 * ============================================================ */

#define SHOEBILL_TERMINAL_DEFAULT_TERM "xterm-256color"
#define SHOEBILL_TERMINAL_DEFAULT_COLORTERM "truecolor"
#define SHOEBILL_TERMINAL_PROGRAM "Shoebill"

#if defined(_WIN32)
    #define SHOEBILL_TERMINAL_DEFAULT_SHELL "cmd.exe"
    #define SHOEBILL_TERMINAL_NEWLINE "\r\n"
#else
    #define SHOEBILL_TERMINAL_DEFAULT_SHELL "/bin/sh"
    #define SHOEBILL_TERMINAL_NEWLINE "\n"
#endif

/* ============================================================
 * ABI types
 * ============================================================ */

typedef int32_t ShoebillTerminalStatus;
typedef int32_t ShoebillTerminalSessionId;
typedef int32_t ShoebillTerminalState;
typedef int32_t ShoebillTerminalBackend;
typedef int32_t ShoebillTerminalSignal;

typedef uint32_t ShoebillTerminalFlags;
typedef uint32_t ShoebillTerminalEvents;

typedef uint64_t ShoebillTerminalHandle;
typedef uint64_t ShoebillTerminalCapabilities;

typedef int64_t ShoebillTerminalProcessId;

/* ============================================================
 * Status codes
 *
 * Compatible with the existing POSIX terminal bridge.
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_OK = 0,
    SHOEBILL_TERMINAL_EOF = 1,

    SHOEBILL_TERMINAL_ERROR = -1,
    SHOEBILL_TERMINAL_INVALID = -2,
    SHOEBILL_TERMINAL_NO_MEMORY = -3,
    SHOEBILL_TERMINAL_NOT_FOUND = -4,
    SHOEBILL_TERMINAL_BUSY = -5,
    SHOEBILL_TERMINAL_TIMEOUT = -6,
    SHOEBILL_TERMINAL_WOULD_BLOCK = -7,
    SHOEBILL_TERMINAL_CLOSED = -8,
    SHOEBILL_TERMINAL_LIMIT = -9,
    SHOEBILL_TERMINAL_PERMISSION = -10,
    SHOEBILL_TERMINAL_UNSUPPORTED = -11,
    SHOEBILL_TERMINAL_OVERFLOW = -12,
    SHOEBILL_TERMINAL_INTERRUPTED = -13,

    SHOEBILL_TERMINAL_BUFFER_SMALL = -14,
    SHOEBILL_TERMINAL_NOT_INITIALIZED = -15,
    SHOEBILL_TERMINAL_INVALID_ENCODING = -16,
    SHOEBILL_TERMINAL_PROTOCOL_ERROR = -17,
    SHOEBILL_TERMINAL_CANCELLED = -18,
    SHOEBILL_TERMINAL_INVALID_STATE = -19
};

/* ============================================================
 * Session states
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_STATE_FREE = 0,
    SHOEBILL_TERMINAL_STATE_CREATED = 1,
    SHOEBILL_TERMINAL_STATE_RUNNING = 2,
    SHOEBILL_TERMINAL_STATE_EXITED = 3,
    SHOEBILL_TERMINAL_STATE_SIGNALED = 4,
    SHOEBILL_TERMINAL_STATE_FAILED = 5,

    SHOEBILL_TERMINAL_STATE_STARTING = 6,
    SHOEBILL_TERMINAL_STATE_STOPPING = 7,
    SHOEBILL_TERMINAL_STATE_SUSPENDED = 8,
    SHOEBILL_TERMINAL_STATE_CLOSED = 9
};

/* ============================================================
 * Native backends
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_BACKEND_UNKNOWN = 0,
    SHOEBILL_TERMINAL_BACKEND_POSIX_PTY = 1,
    SHOEBILL_TERMINAL_BACKEND_DARWIN_PTY = 2,
    SHOEBILL_TERMINAL_BACKEND_LINUX_PTY = 3,
    SHOEBILL_TERMINAL_BACKEND_FREEBSD_PTY = 4,
    SHOEBILL_TERMINAL_BACKEND_WINDOWS_CONPTY = 5,
    SHOEBILL_TERMINAL_BACKEND_PIPE = 6
};

/* ============================================================
 * Session flags
 * ============================================================ */

#define SHOEBILL_TERMINAL_FLAG_LOGIN          UINT32_C(1)
#define SHOEBILL_TERMINAL_FLAG_INTERACTIVE    UINT32_C(2)
#define SHOEBILL_TERMINAL_FLAG_UTF8           UINT32_C(4)

#define SHOEBILL_TERMINAL_FLAG_INHERIT_ENV    UINT32_C(8)
#define SHOEBILL_TERMINAL_FLAG_CLEAR_ENV      UINT32_C(16)
#define SHOEBILL_TERMINAL_FLAG_RAW            UINT32_C(32)
#define SHOEBILL_TERMINAL_FLAG_NO_ECHO        UINT32_C(64)
#define SHOEBILL_TERMINAL_FLAG_NONBLOCKING    UINT32_C(128)
#define SHOEBILL_TERMINAL_FLAG_TRUECOLOR      UINT32_C(256)
#define SHOEBILL_TERMINAL_FLAG_KEEP_OUTPUT    UINT32_C(512)
#define SHOEBILL_TERMINAL_FLAG_NEW_GROUP      UINT32_C(1024)
#define SHOEBILL_TERMINAL_FLAG_RESTRICT_OSC   UINT32_C(2048)

#define SHOEBILL_TERMINAL_DEFAULT_FLAGS \
    (SHOEBILL_TERMINAL_FLAG_INTERACTIVE | \
     SHOEBILL_TERMINAL_FLAG_UTF8 | \
     SHOEBILL_TERMINAL_FLAG_INHERIT_ENV | \
     SHOEBILL_TERMINAL_FLAG_NONBLOCKING | \
     SHOEBILL_TERMINAL_FLAG_TRUECOLOR | \
     SHOEBILL_TERMINAL_FLAG_RESTRICT_OSC)

/* ============================================================
 * Event masks
 * ============================================================ */

#define SHOEBILL_TERMINAL_EVENT_NONE       UINT32_C(0)
#define SHOEBILL_TERMINAL_EVENT_READABLE   UINT32_C(1)
#define SHOEBILL_TERMINAL_EVENT_WRITABLE   UINT32_C(2)
#define SHOEBILL_TERMINAL_EVENT_HANGUP     UINT32_C(4)
#define SHOEBILL_TERMINAL_EVENT_ERROR      UINT32_C(8)
#define SHOEBILL_TERMINAL_EVENT_EXITED     UINT32_C(16)

#define SHOEBILL_TERMINAL_EVENT_STARTED    UINT32_C(32)
#define SHOEBILL_TERMINAL_EVENT_RESIZED    UINT32_C(64)
#define SHOEBILL_TERMINAL_EVENT_TITLE      UINT32_C(128)
#define SHOEBILL_TERMINAL_EVENT_BELL       UINT32_C(256)
#define SHOEBILL_TERMINAL_EVENT_OVERFLOW   UINT32_C(512)
#define SHOEBILL_TERMINAL_EVENT_SUSPENDED  UINT32_C(1024)
#define SHOEBILL_TERMINAL_EVENT_RESUMED    UINT32_C(2048)
#define SHOEBILL_TERMINAL_EVENT_CLOSED     UINT32_C(4096)

#define SHOEBILL_TERMINAL_EVENT_ALL UINT32_C(8191)

/* ============================================================
 * Portable signals
 *
 * Terminal-specific identifiers, not native signal numbers.
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_SIGNAL_INTERRUPT = 1,
    SHOEBILL_TERMINAL_SIGNAL_TERMINATE = 2,
    SHOEBILL_TERMINAL_SIGNAL_KILL = 3,
    SHOEBILL_TERMINAL_SIGNAL_HANGUP = 4,
    SHOEBILL_TERMINAL_SIGNAL_QUIT = 5,
    SHOEBILL_TERMINAL_SIGNAL_STOP = 6,
    SHOEBILL_TERMINAL_SIGNAL_CONTINUE = 7,
    SHOEBILL_TERMINAL_SIGNAL_WINDOW_CHANGE = 8
};

/* ============================================================
 * Capabilities
 * ============================================================ */

#define SHOEBILL_TERMINAL_CAP_PTY              (UINT64_C(1) << 0)
#define SHOEBILL_TERMINAL_CAP_CONPTY           (UINT64_C(1) << 1)
#define SHOEBILL_TERMINAL_CAP_MULTI_SESSION    (UINT64_C(1) << 2)
#define SHOEBILL_TERMINAL_CAP_RESIZE           (UINT64_C(1) << 3)
#define SHOEBILL_TERMINAL_CAP_SIGNALS          (UINT64_C(1) << 4)
#define SHOEBILL_TERMINAL_CAP_PROCESS_GROUP    (UINT64_C(1) << 5)
#define SHOEBILL_TERMINAL_CAP_NONBLOCKING      (UINT64_C(1) << 6)
#define SHOEBILL_TERMINAL_CAP_POLL            (UINT64_C(1) << 7)
#define SHOEBILL_TERMINAL_CAP_RAW_MODE        (UINT64_C(1) << 8)
#define SHOEBILL_TERMINAL_CAP_ECHO_CONTROL    (UINT64_C(1) << 9)
#define SHOEBILL_TERMINAL_CAP_UTF8            (UINT64_C(1) << 10)
#define SHOEBILL_TERMINAL_CAP_ANSI            (UINT64_C(1) << 11)
#define SHOEBILL_TERMINAL_CAP_VT100           (UINT64_C(1) << 12)
#define SHOEBILL_TERMINAL_CAP_VT220           (UINT64_C(1) << 13)
#define SHOEBILL_TERMINAL_CAP_COLOR_16        (UINT64_C(1) << 14)
#define SHOEBILL_TERMINAL_CAP_COLOR_256       (UINT64_C(1) << 15)
#define SHOEBILL_TERMINAL_CAP_TRUECOLOR       (UINT64_C(1) << 16)
#define SHOEBILL_TERMINAL_CAP_SCROLLBACK      (UINT64_C(1) << 17)
#define SHOEBILL_TERMINAL_CAP_ALT_SCREEN      (UINT64_C(1) << 18)
#define SHOEBILL_TERMINAL_CAP_MOUSE           (UINT64_C(1) << 19)
#define SHOEBILL_TERMINAL_CAP_BRACKETED_PASTE (UINT64_C(1) << 20)
#define SHOEBILL_TERMINAL_CAP_FOCUS_EVENTS    (UINT64_C(1) << 21)
#define SHOEBILL_TERMINAL_CAP_HYPERLINKS      (UINT64_C(1) << 22)
#define SHOEBILL_TERMINAL_CAP_TITLE           (UINT64_C(1) << 23)
#define SHOEBILL_TERMINAL_CAP_BELL            (UINT64_C(1) << 24)
#define SHOEBILL_TERMINAL_CAP_CUSTOM_ENV      (UINT64_C(1) << 25)
#define SHOEBILL_TERMINAL_CAP_CUSTOM_CWD      (UINT64_C(1) << 26)
#define SHOEBILL_TERMINAL_CAP_EXIT_STATUS     (UINT64_C(1) << 27)
#define SHOEBILL_TERMINAL_CAP_STATISTICS      (UINT64_C(1) << 28)
#define SHOEBILL_TERMINAL_CAP_JOB_CONTROL     (UINT64_C(1) << 29)
#define SHOEBILL_TERMINAL_CAP_UNICODE_WIDTH   (UINT64_C(1) << 30)
#define SHOEBILL_TERMINAL_CAP_CLIPBOARD       (UINT64_C(1) << 31)
#define SHOEBILL_TERMINAL_CAP_SEARCH          (UINT64_C(1) << 32)
#define SHOEBILL_TERMINAL_CAP_SELECTION       (UINT64_C(1) << 33)
#define SHOEBILL_TERMINAL_CAP_REFLOW          (UINT64_C(1) << 34)
#define SHOEBILL_TERMINAL_CAP_SHELL_INTEGRATION (UINT64_C(1) << 35)

/* ============================================================
 * Terminal modes
 * ============================================================ */

#define SHOEBILL_TERMINAL_MODE_CANONICAL       (UINT64_C(1) << 0)
#define SHOEBILL_TERMINAL_MODE_ECHO            (UINT64_C(1) << 1)
#define SHOEBILL_TERMINAL_MODE_SIGNALS         (UINT64_C(1) << 2)
#define SHOEBILL_TERMINAL_MODE_RAW             (UINT64_C(1) << 3)
#define SHOEBILL_TERMINAL_MODE_UTF8            (UINT64_C(1) << 4)
#define SHOEBILL_TERMINAL_MODE_INSERT          (UINT64_C(1) << 5)
#define SHOEBILL_TERMINAL_MODE_ORIGIN          (UINT64_C(1) << 6)
#define SHOEBILL_TERMINAL_MODE_AUTOWRAP        (UINT64_C(1) << 7)
#define SHOEBILL_TERMINAL_MODE_CURSOR_VISIBLE  (UINT64_C(1) << 8)
#define SHOEBILL_TERMINAL_MODE_CURSOR_BLINK    (UINT64_C(1) << 9)
#define SHOEBILL_TERMINAL_MODE_APPLICATION_KEY (UINT64_C(1) << 10)
#define SHOEBILL_TERMINAL_MODE_APPLICATION_PAD (UINT64_C(1) << 11)
#define SHOEBILL_TERMINAL_MODE_ALT_SCREEN      (UINT64_C(1) << 12)
#define SHOEBILL_TERMINAL_MODE_BRACKETED_PASTE (UINT64_C(1) << 13)
#define SHOEBILL_TERMINAL_MODE_FOCUS_REPORT    (UINT64_C(1) << 14)
#define SHOEBILL_TERMINAL_MODE_MOUSE_REPORT    (UINT64_C(1) << 15)
#define SHOEBILL_TERMINAL_MODE_REVERSE_VIDEO   (UINT64_C(1) << 16)

/* ============================================================
 * Control characters
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_NUL = 0x00,
    SHOEBILL_TERMINAL_SOH = 0x01,
    SHOEBILL_TERMINAL_STX = 0x02,
    SHOEBILL_TERMINAL_ETX = 0x03,
    SHOEBILL_TERMINAL_EOT = 0x04,
    SHOEBILL_TERMINAL_ENQ = 0x05,
    SHOEBILL_TERMINAL_ACK = 0x06,
    SHOEBILL_TERMINAL_BEL = 0x07,
    SHOEBILL_TERMINAL_BS = 0x08,
    SHOEBILL_TERMINAL_HT = 0x09,
    SHOEBILL_TERMINAL_LF = 0x0A,
    SHOEBILL_TERMINAL_VT = 0x0B,
    SHOEBILL_TERMINAL_FF = 0x0C,
    SHOEBILL_TERMINAL_CR = 0x0D,
    SHOEBILL_TERMINAL_SO = 0x0E,
    SHOEBILL_TERMINAL_SI = 0x0F,
    SHOEBILL_TERMINAL_DLE = 0x10,
    SHOEBILL_TERMINAL_DC1 = 0x11,
    SHOEBILL_TERMINAL_DC2 = 0x12,
    SHOEBILL_TERMINAL_DC3 = 0x13,
    SHOEBILL_TERMINAL_DC4 = 0x14,
    SHOEBILL_TERMINAL_NAK = 0x15,
    SHOEBILL_TERMINAL_SYN = 0x16,
    SHOEBILL_TERMINAL_ETB = 0x17,
    SHOEBILL_TERMINAL_CAN = 0x18,
    SHOEBILL_TERMINAL_EM = 0x19,
    SHOEBILL_TERMINAL_SUB = 0x1A,
    SHOEBILL_TERMINAL_ESC = 0x1B,
    SHOEBILL_TERMINAL_FS = 0x1C,
    SHOEBILL_TERMINAL_GS = 0x1D,
    SHOEBILL_TERMINAL_RS = 0x1E,
    SHOEBILL_TERMINAL_US = 0x1F,
    SHOEBILL_TERMINAL_DEL = 0x7F
};

/* ============================================================
 * ANSI escape sequences
 * ============================================================ */

#define SHOEBILL_ANSI_ESC "\x1b"
#define SHOEBILL_ANSI_CSI "\x1b["
#define SHOEBILL_ANSI_OSC "\x1b]"
#define SHOEBILL_ANSI_DCS "\x1bP"
#define SHOEBILL_ANSI_ST  "\x1b\\"

#define SHOEBILL_ANSI_RESET          "\x1b[0m"
#define SHOEBILL_ANSI_BOLD           "\x1b[1m"
#define SHOEBILL_ANSI_DIM            "\x1b[2m"
#define SHOEBILL_ANSI_ITALIC         "\x1b[3m"
#define SHOEBILL_ANSI_UNDERLINE      "\x1b[4m"
#define SHOEBILL_ANSI_BLINK          "\x1b[5m"
#define SHOEBILL_ANSI_REVERSE        "\x1b[7m"
#define SHOEBILL_ANSI_HIDDEN         "\x1b[8m"
#define SHOEBILL_ANSI_STRIKE         "\x1b[9m"

#define SHOEBILL_ANSI_RESET_BOLD     "\x1b[22m"
#define SHOEBILL_ANSI_RESET_ITALIC   "\x1b[23m"
#define SHOEBILL_ANSI_RESET_UNDERLINE "\x1b[24m"
#define SHOEBILL_ANSI_RESET_BLINK    "\x1b[25m"
#define SHOEBILL_ANSI_RESET_REVERSE  "\x1b[27m"
#define SHOEBILL_ANSI_RESET_HIDDEN   "\x1b[28m"
#define SHOEBILL_ANSI_RESET_STRIKE   "\x1b[29m"

#define SHOEBILL_ANSI_CLEAR_SCREEN   "\x1b[2J"
#define SHOEBILL_ANSI_CLEAR_HISTORY  "\x1b[3J"
#define SHOEBILL_ANSI_CLEAR_LINE     "\x1b[2K"
#define SHOEBILL_ANSI_CLEAR_TO_END   "\x1b[0K"
#define SHOEBILL_ANSI_CLEAR_TO_START "\x1b[1K"

#define SHOEBILL_ANSI_CURSOR_HOME    "\x1b[H"
#define SHOEBILL_ANSI_CURSOR_UP      "\x1b[A"
#define SHOEBILL_ANSI_CURSOR_DOWN    "\x1b[B"
#define SHOEBILL_ANSI_CURSOR_RIGHT   "\x1b[C"
#define SHOEBILL_ANSI_CURSOR_LEFT    "\x1b[D"

#define SHOEBILL_ANSI_CURSOR_SAVE    "\x1b[s"
#define SHOEBILL_ANSI_CURSOR_RESTORE "\x1b[u"

#define SHOEBILL_ANSI_CURSOR_HIDE    "\x1b[?25l"
#define SHOEBILL_ANSI_CURSOR_SHOW    "\x1b[?25h"

#define SHOEBILL_ANSI_ALT_SCREEN_ON  "\x1b[?1049h"
#define SHOEBILL_ANSI_ALT_SCREEN_OFF "\x1b[?1049l"

#define SHOEBILL_ANSI_PASTE_ON       "\x1b[?2004h"
#define SHOEBILL_ANSI_PASTE_OFF      "\x1b[?2004l"

#define SHOEBILL_ANSI_PASTE_BEGIN    "\x1b[200~"
#define SHOEBILL_ANSI_PASTE_END      "\x1b[201~"

#define SHOEBILL_ANSI_FOCUS_IN       "\x1b[I"
#define SHOEBILL_ANSI_FOCUS_OUT      "\x1b[O"

#define SHOEBILL_ANSI_MOUSE_ON       "\x1b[?1000h"
#define SHOEBILL_ANSI_MOUSE_OFF      "\x1b[?1000l"

#define SHOEBILL_ANSI_MOUSE_SGR_ON   "\x1b[?1006h"
#define SHOEBILL_ANSI_MOUSE_SGR_OFF  "\x1b[?1006l"

#define SHOEBILL_ANSI_DEVICE_STATUS  "\x1b[5n"
#define SHOEBILL_ANSI_CURSOR_REPORT  "\x1b[6n"

#define SHOEBILL_ANSI_TERMINAL_RESET "\x1b" "c"

/* ============================================================
 * Colors
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_COLOR_BLACK = 0,
    SHOEBILL_TERMINAL_COLOR_RED = 1,
    SHOEBILL_TERMINAL_COLOR_GREEN = 2,
    SHOEBILL_TERMINAL_COLOR_YELLOW = 3,
    SHOEBILL_TERMINAL_COLOR_BLUE = 4,
    SHOEBILL_TERMINAL_COLOR_MAGENTA = 5,
    SHOEBILL_TERMINAL_COLOR_CYAN = 6,
    SHOEBILL_TERMINAL_COLOR_WHITE = 7,

    SHOEBILL_TERMINAL_COLOR_BRIGHT_BLACK = 8,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_RED = 9,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_GREEN = 10,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_YELLOW = 11,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_BLUE = 12,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_MAGENTA = 13,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_CYAN = 14,
    SHOEBILL_TERMINAL_COLOR_BRIGHT_WHITE = 15,

    SHOEBILL_TERMINAL_COLOR_DEFAULT = 256
};

enum {
    SHOEBILL_TERMINAL_COLOR_MODE_DEFAULT = 0,
    SHOEBILL_TERMINAL_COLOR_MODE_INDEXED = 1,
    SHOEBILL_TERMINAL_COLOR_MODE_RGB = 2
};

/* ============================================================
 * Cell attributes
 * ============================================================ */

#define SHOEBILL_TERMINAL_ATTR_NONE        UINT32_C(0)
#define SHOEBILL_TERMINAL_ATTR_BOLD        UINT32_C(1)
#define SHOEBILL_TERMINAL_ATTR_DIM         UINT32_C(2)
#define SHOEBILL_TERMINAL_ATTR_ITALIC      UINT32_C(4)
#define SHOEBILL_TERMINAL_ATTR_UNDERLINE   UINT32_C(8)
#define SHOEBILL_TERMINAL_ATTR_BLINK       UINT32_C(16)
#define SHOEBILL_TERMINAL_ATTR_REVERSE     UINT32_C(32)
#define SHOEBILL_TERMINAL_ATTR_HIDDEN      UINT32_C(64)
#define SHOEBILL_TERMINAL_ATTR_STRIKE      UINT32_C(128)
#define SHOEBILL_TERMINAL_ATTR_OVERLINE    UINT32_C(256)
#define SHOEBILL_TERMINAL_ATTR_DOUBLE_LINE UINT32_C(512)
#define SHOEBILL_TERMINAL_ATTR_PROTECTED   UINT32_C(1024)
#define SHOEBILL_TERMINAL_ATTR_WIDE        UINT32_C(2048)
#define SHOEBILL_TERMINAL_ATTR_CONTINUATION UINT32_C(4096)

/* ============================================================
 * Cursor shapes
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_CURSOR_BLOCK = 0,
    SHOEBILL_TERMINAL_CURSOR_UNDERLINE = 1,
    SHOEBILL_TERMINAL_CURSOR_BAR = 2
};

/* ============================================================
 * Keyboard modifiers
 * ============================================================ */

#define SHOEBILL_TERMINAL_MOD_SHIFT UINT32_C(1)
#define SHOEBILL_TERMINAL_MOD_ALT   UINT32_C(2)
#define SHOEBILL_TERMINAL_MOD_CTRL  UINT32_C(4)
#define SHOEBILL_TERMINAL_MOD_SUPER UINT32_C(8)

/* ============================================================
 * Keyboard identifiers
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_KEY_UNKNOWN = 0,
    SHOEBILL_TERMINAL_KEY_ENTER = 1,
    SHOEBILL_TERMINAL_KEY_TAB = 2,
    SHOEBILL_TERMINAL_KEY_BACKSPACE = 3,
    SHOEBILL_TERMINAL_KEY_ESCAPE = 4,
    SHOEBILL_TERMINAL_KEY_UP = 5,
    SHOEBILL_TERMINAL_KEY_DOWN = 6,
    SHOEBILL_TERMINAL_KEY_LEFT = 7,
    SHOEBILL_TERMINAL_KEY_RIGHT = 8,
    SHOEBILL_TERMINAL_KEY_HOME = 9,
    SHOEBILL_TERMINAL_KEY_END = 10,
    SHOEBILL_TERMINAL_KEY_INSERT = 11,
    SHOEBILL_TERMINAL_KEY_DELETE = 12,
    SHOEBILL_TERMINAL_KEY_PAGE_UP = 13,
    SHOEBILL_TERMINAL_KEY_PAGE_DOWN = 14,

    SHOEBILL_TERMINAL_KEY_F1 = 15,
    SHOEBILL_TERMINAL_KEY_F2 = 16,
    SHOEBILL_TERMINAL_KEY_F3 = 17,
    SHOEBILL_TERMINAL_KEY_F4 = 18,
    SHOEBILL_TERMINAL_KEY_F5 = 19,
    SHOEBILL_TERMINAL_KEY_F6 = 20,
    SHOEBILL_TERMINAL_KEY_F7 = 21,
    SHOEBILL_TERMINAL_KEY_F8 = 22,
    SHOEBILL_TERMINAL_KEY_F9 = 23,
    SHOEBILL_TERMINAL_KEY_F10 = 24,
    SHOEBILL_TERMINAL_KEY_F11 = 25,
    SHOEBILL_TERMINAL_KEY_F12 = 26,

    SHOEBILL_TERMINAL_KEY_TEXT = 27,
    SHOEBILL_TERMINAL_KEY_PASTE = 28
};

/* ============================================================
 * Mouse modes
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_MOUSE_DISABLED = 0,
    SHOEBILL_TERMINAL_MOUSE_X10 = 1,
    SHOEBILL_TERMINAL_MOUSE_NORMAL = 2,
    SHOEBILL_TERMINAL_MOUSE_BUTTON = 3,
    SHOEBILL_TERMINAL_MOUSE_ANY = 4
};

enum {
    SHOEBILL_TERMINAL_MOUSE_ENCODING_DEFAULT = 0,
    SHOEBILL_TERMINAL_MOUSE_ENCODING_UTF8 = 1,
    SHOEBILL_TERMINAL_MOUSE_ENCODING_SGR = 2,
    SHOEBILL_TERMINAL_MOUSE_ENCODING_URXVT = 3
};

enum {
    SHOEBILL_TERMINAL_MOUSE_LEFT = 0,
    SHOEBILL_TERMINAL_MOUSE_MIDDLE = 1,
    SHOEBILL_TERMINAL_MOUSE_RIGHT = 2,
    SHOEBILL_TERMINAL_MOUSE_RELEASE = 3,
    SHOEBILL_TERMINAL_MOUSE_WHEEL_UP = 64,
    SHOEBILL_TERMINAL_MOUSE_WHEEL_DOWN = 65
};

/* ============================================================
 * ANSI parser states
 * ============================================================ */

enum {
    SHOEBILL_TERMINAL_PARSER_GROUND = 0,
    SHOEBILL_TERMINAL_PARSER_ESCAPE = 1,
    SHOEBILL_TERMINAL_PARSER_ESCAPE_INTERMEDIATE = 2,
    SHOEBILL_TERMINAL_PARSER_CSI_ENTRY = 3,
    SHOEBILL_TERMINAL_PARSER_CSI_PARAM = 4,
    SHOEBILL_TERMINAL_PARSER_CSI_INTERMEDIATE = 5,
    SHOEBILL_TERMINAL_PARSER_CSI_IGNORE = 6,
    SHOEBILL_TERMINAL_PARSER_OSC_STRING = 7,
    SHOEBILL_TERMINAL_PARSER_DCS_ENTRY = 8,
    SHOEBILL_TERMINAL_PARSER_DCS_PARAM = 9,
    SHOEBILL_TERMINAL_PARSER_DCS_PASSTHROUGH = 10,
    SHOEBILL_TERMINAL_PARSER_DCS_IGNORE = 11,
    SHOEBILL_TERMINAL_PARSER_SOS_PM_APC = 12
};

#define SHOEBILL_TERMINAL_MAX_CSI_PARAMETERS 32
#define SHOEBILL_TERMINAL_MAX_INTERMEDIATES 8
#define SHOEBILL_TERMINAL_MAX_OSC_BYTES 65536
#define SHOEBILL_TERMINAL_MAX_DCS_BYTES 65536

/* ============================================================
 * OSC security policy
 * ============================================================ */

#define SHOEBILL_TERMINAL_OSC_ALLOW_TITLE      UINT32_C(1)
#define SHOEBILL_TERMINAL_OSC_ALLOW_HYPERLINK  UINT32_C(2)
#define SHOEBILL_TERMINAL_OSC_ALLOW_DIRECTORY  UINT32_C(4)
#define SHOEBILL_TERMINAL_OSC_ALLOW_PALETTE    UINT32_C(8)
#define SHOEBILL_TERMINAL_OSC_ALLOW_CLIPBOARD  UINT32_C(16)
#define SHOEBILL_TERMINAL_OSC_ALLOW_NOTIFY     UINT32_C(32)

#define SHOEBILL_TERMINAL_OSC_DEFAULT_POLICY \
    (SHOEBILL_TERMINAL_OSC_ALLOW_TITLE | \
     SHOEBILL_TERMINAL_OSC_ALLOW_HYPERLINK)

/* ============================================================
 * Terminal dimensions
 * ============================================================ */

typedef struct ShoebillTerminalSize {
    uint32_t rows;
    uint32_t columns;

    uint32_t pixel_width;
    uint32_t pixel_height;

} ShoebillTerminalSize;

/* ============================================================
 * Position
 *
 * Coordinates are zero-based.
 * ============================================================ */

typedef struct ShoebillTerminalPosition {
    uint32_t row;
    uint32_t column;
} ShoebillTerminalPosition;

/* ============================================================
 * Rectangle
 * ============================================================ */

typedef struct ShoebillTerminalRectangle {
    uint32_t row;
    uint32_t column;

    uint32_t rows;
    uint32_t columns;

} ShoebillTerminalRectangle;

/* ============================================================
 * Color
 *
 * RGB values are packed as 0xRRGGBBAA.
 * ============================================================ */

typedef struct ShoebillTerminalColor {
    uint32_t mode;
    uint32_t value;
} ShoebillTerminalColor;

/* ============================================================
 * Cell style
 * ============================================================ */

typedef struct ShoebillTerminalStyle {
    ShoebillTerminalColor foreground;
    ShoebillTerminalColor background;
    ShoebillTerminalColor underline;

    uint32_t attributes;
    uint32_t hyperlink_id;

} ShoebillTerminalStyle;

/* ============================================================
 * Terminal cell
 *
 * Combining marks and grapheme clusters may be stored in an
 * external Unicode table by the terminal emulator.
 * ============================================================ */

typedef struct ShoebillTerminalCell {
    uint32_t codepoint;
    uint32_t grapheme_id;

    ShoebillTerminalStyle style;

    uint8_t width;
    uint8_t combining_count;

    uint8_t reserved[6];

} ShoebillTerminalCell;

/* ============================================================
 * Cursor
 * ============================================================ */

typedef struct ShoebillTerminalCursor {
    uint32_t row;
    uint32_t column;

    uint32_t saved_row;
    uint32_t saved_column;

    int32_t shape;

    uint8_t visible;
    uint8_t blinking;
    uint8_t pending_wrap;
    uint8_t reserved;

    ShoebillTerminalStyle style;

} ShoebillTerminalCursor;

/* ============================================================
 * Scroll region
 * ============================================================ */

typedef struct ShoebillTerminalScrollRegion {
    uint32_t top;
    uint32_t bottom;

    uint32_t left;
    uint32_t right;

} ShoebillTerminalScrollRegion;

/* ============================================================
 * Selection
 * ============================================================ */

typedef struct ShoebillTerminalSelection {
    int64_t start_line;
    int64_t end_line;

    uint32_t start_column;
    uint32_t end_column;

    uint8_t active;
    uint8_t rectangular;
    uint8_t reversed;

    uint8_t reserved[5];

} ShoebillTerminalSelection;

/* ============================================================
 * Keyboard event
 * ============================================================ */

typedef struct ShoebillTerminalKeyEvent {
    int32_t key;

    uint32_t modifiers;
    uint32_t codepoint;

    uint8_t pressed;
    uint8_t repeated;

    uint8_t reserved[2];

    ShoebillStringView text;

} ShoebillTerminalKeyEvent;

/* ============================================================
 * Mouse event
 * ============================================================ */

typedef struct ShoebillTerminalMouseEvent {
    uint32_t row;
    uint32_t column;

    uint32_t modifiers;

    int32_t button;

    uint8_t pressed;
    uint8_t released;
    uint8_t motion;

    uint8_t reserved;

} ShoebillTerminalMouseEvent;

/* ============================================================
 * Environment entry
 * ============================================================ */

typedef struct ShoebillTerminalEnvironment {
    ShoebillStringView name;
    ShoebillStringView value;
} ShoebillTerminalEnvironment;

/* ============================================================
 * Session options
 * ============================================================ */

typedef struct ShoebillTerminalOptions {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillStringView executable;
    ShoebillStringView working_directory;
    ShoebillStringView name;
    ShoebillStringView terminal_type;

    const ShoebillStringView *arguments;
    uint32_t argument_count;

    const ShoebillTerminalEnvironment *environment;
    uint32_t environment_count;

    ShoebillTerminalSize size;

    uint32_t flags;
    uint32_t event_mask;

    uint32_t scrollback_lines;
    uint32_t input_buffer_size;
    uint32_t output_buffer_size;

    uint32_t osc_policy;

    int64_t startup_timeout_ms;
    int64_t shutdown_timeout_ms;

    uint64_t reserved[8];

} ShoebillTerminalOptions;

/* ============================================================
 * Session information
 * ============================================================ */

typedef struct ShoebillTerminalInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t session_id;
    int32_t state;
    int32_t backend;

    int32_t exit_code;
    int32_t native_signal;
    int32_t native_error;

    int64_t process_id;
    int64_t process_group_id;
    int64_t foreground_process_group_id;

    ShoebillTerminalSize size;

    uint32_t flags;
    uint32_t pending_events;

    uint64_t capabilities;
    uint64_t modes;

    uint64_t bytes_read;
    uint64_t bytes_written;

    int64_t created_ns;
    int64_t started_ns;
    int64_t exited_ns;
    int64_t last_activity_ns;

    uint8_t running;
    uint8_t readable;
    uint8_t writable;
    uint8_t exited;
    uint8_t signaled;
    uint8_t suspended;

    uint8_t reserved[2];

    char name[SHOEBILL_TERMINAL_MAX_NAME];
    char title[SHOEBILL_TERMINAL_MAX_TITLE];
    char executable[SHOEBILL_TERMINAL_MAX_PATH];
    char working_directory[SHOEBILL_TERMINAL_MAX_PATH];

    uint64_t reserved_fields[8];

} ShoebillTerminalInformation;

/* ============================================================
 * Session result
 * ============================================================ */

typedef struct ShoebillTerminalResult {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t session_id;
    int32_t status;
    int32_t exit_code;
    int32_t native_signal;

    int64_t process_id;
    int64_t duration_ns;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint8_t exited;
    uint8_t signaled;
    uint8_t timed_out;
    uint8_t cancelled;

    uint8_t reserved[4];

} ShoebillTerminalResult;

/* ============================================================
 * Terminal event
 * ============================================================ */

typedef struct ShoebillTerminalEvent {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t session_id;
    int32_t status;

    uint32_t events;
    uint32_t reserved;

    uint64_t sequence;

    int64_t timestamp_ns;

    int32_t exit_code;
    int32_t native_signal;
    int32_t native_error;

    uint32_t data_length;

    ShoebillTerminalSize size;

} ShoebillTerminalEvent;

/* ============================================================
 * Poll descriptor
 * ============================================================ */

typedef struct ShoebillTerminalPollEntry {
    int32_t session_id;

    uint32_t requested_events;
    uint32_t returned_events;

    int32_t status;

} ShoebillTerminalPollEntry;

/* ============================================================
 * Screen information
 *
 * Managed by the terminal emulator, not necessarily by the
 * native PTY backend.
 * ============================================================ */

typedef struct ShoebillTerminalScreenInformation {
    uint32_t struct_size;
    uint32_t abi_version;

    ShoebillTerminalSize size;
    ShoebillTerminalCursor cursor;
    ShoebillTerminalScrollRegion scroll_region;

    uint64_t modes;

    uint64_t scrollback_count;
    uint64_t scrollback_capacity;
    uint64_t viewport_offset;

    uint64_t generation;

    uint32_t dirty_rows;

    uint8_t alternate_screen;
    uint8_t full_redraw;

    uint8_t reserved[6];

} ShoebillTerminalScreenInformation;

/* ============================================================
 * Search result
 * ============================================================ */

typedef struct ShoebillTerminalSearchResult {
    int64_t line;

    uint32_t start_column;
    uint32_t end_column;

    uint64_t byte_offset;
    uint64_t byte_length;

} ShoebillTerminalSearchResult;

#define SHOEBILL_TERMINAL_SEARCH_CASE_SENSITIVE UINT32_C(1)
#define SHOEBILL_TERMINAL_SEARCH_WHOLE_WORD     UINT32_C(2)
#define SHOEBILL_TERMINAL_SEARCH_REVERSE        UINT32_C(4)
#define SHOEBILL_TERMINAL_SEARCH_WRAP           UINT32_C(8)
#define SHOEBILL_TERMINAL_SEARCH_REGEX          UINT32_C(16)

/* ============================================================
 * Statistics
 * ============================================================ */

typedef struct ShoebillTerminalStatistics {
    uint32_t struct_size;
    uint32_t abi_version;

    uint64_t sessions_created;
    uint64_t sessions_started;
    uint64_t sessions_closed;
    uint64_t sessions_failed;

    uint64_t active_sessions;
    uint64_t peak_sessions;

    uint64_t read_operations;
    uint64_t write_operations;

    uint64_t bytes_read;
    uint64_t bytes_written;

    uint64_t partial_reads;
    uint64_t partial_writes;

    uint64_t resize_operations;
    uint64_t signals_sent;

    uint64_t poll_operations;
    uint64_t poll_timeouts;

    uint64_t events_generated;
    uint64_t events_dropped;

    uint64_t buffer_overflows;
    uint64_t errors;

    int64_t initialized_ns;

    uint64_t reserved[8];

} ShoebillTerminalStatistics;

/* ============================================================
 * Error information
 * ============================================================ */

typedef struct ShoebillTerminalError {
    uint32_t struct_size;
    uint32_t abi_version;

    int32_t status;
    int32_t native_error;
    int32_t session_id;

    uint32_t reserved;

    int64_t timestamp_ns;

    char operation[128];
    char message[1024];

} ShoebillTerminalError;

/* ============================================================
 * Opaque emulator objects
 * ============================================================ */

typedef struct ShoebillTerminalEmulator
    ShoebillTerminalEmulator;

typedef struct ShoebillTerminalScreen
    ShoebillTerminalScreen;

typedef struct ShoebillTerminalParser
    ShoebillTerminalParser;

typedef struct ShoebillTerminalScrollback
    ShoebillTerminalScrollback;

/* ============================================================
 * Historical terminal ABI
 *
 * These six functions preserve the original Vitte bindings.
 * ============================================================ */

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_terminal_init(void);

SHOEBILL_API void SHOEBILL_CALL
shoebill_terminal_shutdown(void);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_terminal_write(
    const uint8_t *data,
    int32_t length
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_terminal_read(
    uint8_t *buffer,
    int32_t capacity
);

SHOEBILL_API int32_t SHOEBILL_CALL
shoebill_terminal_resize(
    int32_t rows,
    int32_t columns
);

SHOEBILL_API bool SHOEBILL_CALL
shoebill_terminal_running(void);

/* ============================================================
 * Native terminal API
 *
 * Canonical interface implemented by backend adapters.
 *
 * Unsupported optional functions must be NULL.
 * Capabilities describe implemented runtime functionality.
 * ============================================================ */

typedef struct ShoebillTerminalApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    /* Lifecycle */

    int32_t (SHOEBILL_CALL *initialize)(
        void *context
    );

    int32_t (SHOEBILL_CALL *shutdown)(
        void *context
    );

    bool (SHOEBILL_CALL *initialized)(
        void *context
    );

    uint64_t (SHOEBILL_CALL *capabilities)(
        void *context
    );

    int32_t (SHOEBILL_CALL *backend)(
        void *context
    );

    /* Session lifecycle */

    int32_t (SHOEBILL_CALL *session_create)(
        void *context,
        const ShoebillTerminalOptions *options,
        int32_t *session_id
    );

    int32_t (SHOEBILL_CALL *session_start)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_close)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_destroy)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_restart)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_count)(
        void *context
    );

    bool (SHOEBILL_CALL *session_exists)(
        void *context,
        int32_t session_id
    );

    bool (SHOEBILL_CALL *session_running)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_state)(
        void *context,
        int32_t session_id
    );

    /* Session I/O */

    int64_t (SHOEBILL_CALL *session_read)(
        void *context,
        int32_t session_id,
        uint8_t *output,
        uint64_t capacity
    );

    int64_t (SHOEBILL_CALL *session_write)(
        void *context,
        int32_t session_id,
        const uint8_t *data,
        uint64_t length
    );

    int32_t (SHOEBILL_CALL *session_flush)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_drain)(
        void *context,
        int32_t session_id,
        int64_t timeout_ms
    );

    int64_t (SHOEBILL_CALL *session_available)(
        void *context,
        int32_t session_id
    );

    /* Dimensions */

    int32_t (SHOEBILL_CALL *session_resize)(
        void *context,
        int32_t session_id,
        const ShoebillTerminalSize *size
    );

    int32_t (SHOEBILL_CALL *session_size)(
        void *context,
        int32_t session_id,
        ShoebillTerminalSize *output
    );

    /* Process management */

    int64_t (SHOEBILL_CALL *session_pid)(
        void *context,
        int32_t session_id
    );

    int64_t (SHOEBILL_CALL *session_process_group)(
        void *context,
        int32_t session_id
    );

    int64_t (SHOEBILL_CALL *session_foreground_group)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_signal)(
        void *context,
        int32_t session_id,
        int32_t signal
    );

    int32_t (SHOEBILL_CALL *session_interrupt)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_terminate)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_kill)(
        void *context,
        int32_t session_id
    );

    int32_t (SHOEBILL_CALL *session_wait)(
        void *context,
        int32_t session_id,
        int64_t timeout_ms,
        ShoebillTerminalResult *output
    );

    /* Native terminal modes */

    int32_t (SHOEBILL_CALL *session_set_raw)(
        void *context,
        int32_t session_id,
        bool enabled
    );

    int32_t (SHOEBILL_CALL *session_set_echo)(
        void *context,
        int32_t session_id,
        bool enabled
    );

    int32_t (SHOEBILL_CALL *session_set_blocking)(
        void *context,
        int32_t session_id,
        bool enabled
    );

    int32_t (SHOEBILL_CALL *session_get_modes)(
        void *context,
        int32_t session_id,
        uint64_t *output
    );

    /* Events */

    int32_t (SHOEBILL_CALL *session_poll)(
        void *context,
        int32_t session_id,
        uint32_t requested_events,
        int64_t timeout_ms,
        uint32_t *returned_events
    );

    int32_t (SHOEBILL_CALL *poll_many)(
        void *context,
        ShoebillTerminalPollEntry *entries,
        uint32_t count,
        int64_t timeout_ms
    );

    int32_t (SHOEBILL_CALL *next_event)(
        void *context,
        ShoebillTerminalEvent *output
    );

    int32_t (SHOEBILL_CALL *pending_events)(
        void *context
    );

    int32_t (SHOEBILL_CALL *clear_events)(
        void *context
    );

    /* Metadata */

    int32_t (SHOEBILL_CALL *session_information)(
        void *context,
        int32_t session_id,
        ShoebillTerminalInformation *output
    );

    int32_t (SHOEBILL_CALL *session_set_name)(
        void *context,
        int32_t session_id,
        ShoebillStringView name
    );

    int32_t (SHOEBILL_CALL *session_set_title)(
        void *context,
        int32_t session_id,
        ShoebillStringView title
    );

    int32_t (SHOEBILL_CALL *session_working_directory)(
        void *context,
        int32_t session_id,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *default_shell)(
        void *context,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    /* Statistics */

    int32_t (SHOEBILL_CALL *statistics)(
        void *context,
        ShoebillTerminalStatistics *output
    );

    int32_t (SHOEBILL_CALL *reset_statistics)(
        void *context
    );

    int32_t (SHOEBILL_CALL *last_error)(
        void *context,
        ShoebillTerminalError *output
    );

    uint64_t reserved[32];

} ShoebillTerminalApi;

/* ============================================================
 * Terminal emulator API
 *
 * Separate from the native PTY transport.
 * May be implemented in Vitte or C.
 * ============================================================ */

typedef struct ShoebillTerminalEmulatorApi {
    uint32_t struct_size;
    uint32_t abi_version;

    void *context;

    ShoebillTerminalEmulator *
        (SHOEBILL_CALL *create)(
            void *context,
            const ShoebillTerminalSize *size,
            uint32_t scrollback_lines
        );

    void (SHOEBILL_CALL *destroy)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *reset)(
        ShoebillTerminalEmulator *emulator
    );

    int64_t (SHOEBILL_CALL *feed)(
        ShoebillTerminalEmulator *emulator,
        const uint8_t *data,
        uint64_t length
    );

    int32_t (SHOEBILL_CALL *resize)(
        ShoebillTerminalEmulator *emulator,
        const ShoebillTerminalSize *size
    );

    int32_t (SHOEBILL_CALL *information)(
        ShoebillTerminalEmulator *emulator,
        ShoebillTerminalScreenInformation *output
    );

    int32_t (SHOEBILL_CALL *cell)(
        ShoebillTerminalEmulator *emulator,
        uint32_t row,
        uint32_t column,
        ShoebillTerminalCell *output
    );

    int64_t (SHOEBILL_CALL *read_cells)(
        ShoebillTerminalEmulator *emulator,
        const ShoebillTerminalRectangle *rectangle,
        ShoebillTerminalCell *output,
        uint64_t capacity
    );

    int32_t (SHOEBILL_CALL *cursor)(
        ShoebillTerminalEmulator *emulator,
        ShoebillTerminalCursor *output
    );

    int32_t (SHOEBILL_CALL *clear_screen)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *clear_scrollback)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *scroll)(
        ShoebillTerminalEmulator *emulator,
        int64_t lines
    );

    int32_t (SHOEBILL_CALL *scroll_to_bottom)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *scroll_to_top)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *set_selection)(
        ShoebillTerminalEmulator *emulator,
        const ShoebillTerminalSelection *selection
    );

    int32_t (SHOEBILL_CALL *clear_selection)(
        ShoebillTerminalEmulator *emulator
    );

    int32_t (SHOEBILL_CALL *selection_text)(
        ShoebillTerminalEmulator *emulator,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int64_t (SHOEBILL_CALL *search)(
        ShoebillTerminalEmulator *emulator,
        ShoebillStringView pattern,
        uint32_t flags,
        ShoebillTerminalSearchResult *output,
        uint64_t capacity
    );

    int32_t (SHOEBILL_CALL *encode_key)(
        ShoebillTerminalEmulator *emulator,
        const ShoebillTerminalKeyEvent *event,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *encode_mouse)(
        ShoebillTerminalEmulator *emulator,
        const ShoebillTerminalMouseEvent *event,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *encode_paste)(
        ShoebillTerminalEmulator *emulator,
        ShoebillStringView text,
        uint8_t *output,
        uint64_t capacity,
        uint64_t *length
    );

    int32_t (SHOEBILL_CALL *set_osc_policy)(
        ShoebillTerminalEmulator *emulator,
        uint32_t policy
    );

    int32_t (SHOEBILL_CALL *set_palette_color)(
        ShoebillTerminalEmulator *emulator,
        uint32_t index,
        uint32_t rgba
    );

    int32_t (SHOEBILL_CALL *set_default_colors)(
        ShoebillTerminalEmulator *emulator,
        uint32_t foreground,
        uint32_t background
    );

    int32_t (SHOEBILL_CALL *acknowledge_redraw)(
        ShoebillTerminalEmulator *emulator,
        uint64_t generation
    );

    uint64_t reserved[32];

} ShoebillTerminalEmulatorApi;

/* ============================================================
 * Backend factories
 * ============================================================ */

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_posix_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_darwin_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_linux_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_freebsd_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalApi * SHOEBILL_CALL
shoebill_windows_terminal_get_api(
    uint32_t requested_abi
);

SHOEBILL_API const ShoebillTerminalEmulatorApi * SHOEBILL_CALL
shoebill_terminal_emulator_get_api(
    uint32_t requested_abi
);

/* ============================================================
 * ABI helpers
 * ============================================================ */

#define SHOEBILL_TERMINAL_STRUCT_INIT(object) \
    do { \
        memset(&(object), 0, sizeof(object)); \
        (object).struct_size = \
            (uint32_t)sizeof(object); \
        (object).abi_version = \
            SHOEBILL_TERMINAL_ABI_VERSION; \
    } while (0)

#define SHOEBILL_TERMINAL_API_HAS(api, field) \
    ((api) != NULL && \
     (api)->struct_size >= \
         offsetof(ShoebillTerminalApi, field) + \
         sizeof((api)->field) && \
     (api)->field != NULL)

#define SHOEBILL_TERMINAL_EMULATOR_HAS(api, field) \
    ((api) != NULL && \
     (api)->struct_size >= \
         offsetof(ShoebillTerminalEmulatorApi, field) + \
         sizeof((api)->field) && \
     (api)->field != NULL)

/* ============================================================
 * Status helpers
 * ============================================================ */

static inline bool
shoebill_terminal_status_ok(int32_t status)
{
    return status == SHOEBILL_TERMINAL_OK;
}

static inline bool
shoebill_terminal_status_failed(int32_t status)
{
    return status < 0;
}

static inline bool
shoebill_terminal_status_eof(int32_t status)
{
    return status == SHOEBILL_TERMINAL_EOF;
}

static inline bool
shoebill_terminal_status_retryable(int32_t status)
{
    return status == SHOEBILL_TERMINAL_WOULD_BLOCK ||
           status == SHOEBILL_TERMINAL_INTERRUPTED ||
           status == SHOEBILL_TERMINAL_TIMEOUT ||
           status == SHOEBILL_TERMINAL_BUSY;
}

/* ============================================================
 * Session helpers
 * ============================================================ */

static inline bool
shoebill_terminal_session_id_valid(int32_t session_id)
{
    return session_id >= 0;
}

static inline bool
shoebill_terminal_state_running(int32_t state)
{
    return state == SHOEBILL_TERMINAL_STATE_RUNNING;
}

static inline bool
shoebill_terminal_state_active(int32_t state)
{
    return state == SHOEBILL_TERMINAL_STATE_STARTING ||
           state == SHOEBILL_TERMINAL_STATE_RUNNING ||
           state == SHOEBILL_TERMINAL_STATE_STOPPING ||
           state == SHOEBILL_TERMINAL_STATE_SUSPENDED;
}

static inline bool
shoebill_terminal_state_finished(int32_t state)
{
    return state == SHOEBILL_TERMINAL_STATE_EXITED ||
           state == SHOEBILL_TERMINAL_STATE_SIGNALED ||
           state == SHOEBILL_TERMINAL_STATE_FAILED ||
           state == SHOEBILL_TERMINAL_STATE_CLOSED;
}

static inline bool
shoebill_terminal_result_success(
    const ShoebillTerminalResult *result
)
{
    return result &&
           result->status == SHOEBILL_TERMINAL_OK &&
           result->exited &&
           !result->signaled &&
           !result->timed_out &&
           !result->cancelled &&
           result->exit_code == 0;
}

/* ============================================================
 * Capability helpers
 * ============================================================ */

static inline bool
shoebill_terminal_has_capability(
    uint64_t capabilities,
    uint64_t required
)
{
    return (capabilities & required) == required;
}

static inline bool
shoebill_terminal_has_mode(
    uint64_t modes,
    uint64_t required
)
{
    return (modes & required) == required;
}

static inline bool
shoebill_terminal_has_event(
    uint32_t events,
    uint32_t required
)
{
    return (events & required) == required;
}

static inline bool
shoebill_terminal_has_flag(
    uint32_t flags,
    uint32_t required
)
{
    return (flags & required) == required;
}

/* ============================================================
 * Size helpers
 * ============================================================ */

static inline ShoebillTerminalSize
shoebill_terminal_size_default(void)
{
    ShoebillTerminalSize size;

    size.rows = SHOEBILL_TERMINAL_DEFAULT_ROWS;
    size.columns = SHOEBILL_TERMINAL_DEFAULT_COLUMNS;

    size.pixel_width = 0;
    size.pixel_height = 0;

    return size;
}

static inline bool
shoebill_terminal_size_valid(
    const ShoebillTerminalSize *size
)
{
    return size &&
           size->rows > 0 &&
           size->columns > 0 &&
           size->rows <= SHOEBILL_TERMINAL_MAX_ROWS &&
           size->columns <= SHOEBILL_TERMINAL_MAX_COLUMNS;
}

static inline bool
shoebill_terminal_size_equal(
    const ShoebillTerminalSize *a,
    const ShoebillTerminalSize *b
)
{
    return a &&
           b &&
           a->rows == b->rows &&
           a->columns == b->columns &&
           a->pixel_width == b->pixel_width &&
           a->pixel_height == b->pixel_height;
}

static inline uint64_t
shoebill_terminal_cell_count(
    const ShoebillTerminalSize *size
)
{
    if (!shoebill_terminal_size_valid(size)) {
        return 0;
    }

    return (uint64_t)size->rows *
           (uint64_t)size->columns;
}

static inline bool
shoebill_terminal_screen_bytes(
    const ShoebillTerminalSize *size,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_terminal_size_valid(size)) {
        return false;
    }

    uint64_t count =
        shoebill_terminal_cell_count(size);

    if (count > UINT64_MAX /
                sizeof(ShoebillTerminalCell)) {
        return false;
    }

    uint64_t bytes =
        count * sizeof(ShoebillTerminalCell);

    if (bytes > SIZE_MAX) {
        return false;
    }

    *output = bytes;

    return true;
}

/* ============================================================
 * Position helpers
 * ============================================================ */

static inline bool
shoebill_terminal_position_valid(
    const ShoebillTerminalSize *size,
    uint32_t row,
    uint32_t column
)
{
    return shoebill_terminal_size_valid(size) &&
           row < size->rows &&
           column < size->columns;
}

static inline bool
shoebill_terminal_position_index(
    const ShoebillTerminalSize *size,
    uint32_t row,
    uint32_t column,
    uint64_t *output
)
{
    if (!output ||
        !shoebill_terminal_position_valid(
            size,
            row,
            column
        )) {
        return false;
    }

    *output =
        (uint64_t)row * size->columns +
        column;

    return true;
}

static inline bool
shoebill_terminal_rectangle_valid(
    const ShoebillTerminalSize *size,
    const ShoebillTerminalRectangle *rectangle
)
{
    if (!rectangle ||
        !shoebill_terminal_size_valid(size)) {
        return false;
    }

    if (rectangle->rows == 0 ||
        rectangle->columns == 0 ||
        rectangle->row >= size->rows ||
        rectangle->column >= size->columns) {
        return false;
    }

    return rectangle->rows <=
               size->rows - rectangle->row &&
           rectangle->columns <=
               size->columns - rectangle->column;
}

/* ============================================================
 * Color helpers
 * ============================================================ */

static inline uint32_t
shoebill_terminal_rgba(
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t alpha
)
{
    return ((uint32_t)red << 24) |
           ((uint32_t)green << 16) |
           ((uint32_t)blue << 8) |
           (uint32_t)alpha;
}

static inline uint8_t
shoebill_terminal_color_red(uint32_t rgba)
{
    return (uint8_t)(rgba >> 24);
}

static inline uint8_t
shoebill_terminal_color_green(uint32_t rgba)
{
    return (uint8_t)(rgba >> 16);
}

static inline uint8_t
shoebill_terminal_color_blue(uint32_t rgba)
{
    return (uint8_t)(rgba >> 8);
}

static inline uint8_t
shoebill_terminal_color_alpha(uint32_t rgba)
{
    return (uint8_t)rgba;
}

static inline ShoebillTerminalColor
shoebill_terminal_color_default(void)
{
    ShoebillTerminalColor color;

    color.mode =
        SHOEBILL_TERMINAL_COLOR_MODE_DEFAULT;

    color.value = 0;

    return color;
}

static inline ShoebillTerminalColor
shoebill_terminal_color_indexed(uint8_t index)
{
    ShoebillTerminalColor color;

    color.mode =
        SHOEBILL_TERMINAL_COLOR_MODE_INDEXED;

    color.value = index;

    return color;
}

static inline ShoebillTerminalColor
shoebill_terminal_color_rgb(
    uint8_t red,
    uint8_t green,
    uint8_t blue
)
{
    ShoebillTerminalColor color;

    color.mode =
        SHOEBILL_TERMINAL_COLOR_MODE_RGB;

    color.value =
        shoebill_terminal_rgba(
            red,
            green,
            blue,
            255
        );

    return color;
}

static inline bool
shoebill_terminal_color_valid(
    ShoebillTerminalColor color
)
{
    switch (color.mode) {
        case SHOEBILL_TERMINAL_COLOR_MODE_DEFAULT:
            return true;

        case SHOEBILL_TERMINAL_COLOR_MODE_INDEXED:
            return color.value <= 255;

        case SHOEBILL_TERMINAL_COLOR_MODE_RGB:
            return true;

        default:
            return false;
    }
}

/* ============================================================
 * Xterm 256-color palette
 *
 * The first sixteen colors may be overridden by user themes.
 * ============================================================ */

static inline uint32_t
shoebill_terminal_palette_color(uint8_t index)
{
    static const uint32_t basic[16] = {
        UINT32_C(0x000000FF),
        UINT32_C(0x800000FF),
        UINT32_C(0x008000FF),
        UINT32_C(0x808000FF),
        UINT32_C(0x000080FF),
        UINT32_C(0x800080FF),
        UINT32_C(0x008080FF),
        UINT32_C(0xC0C0C0FF),

        UINT32_C(0x808080FF),
        UINT32_C(0xFF0000FF),
        UINT32_C(0x00FF00FF),
        UINT32_C(0xFFFF00FF),
        UINT32_C(0x0000FFFF),
        UINT32_C(0xFF00FFFF),
        UINT32_C(0x00FFFFFF),
        UINT32_C(0xFFFFFFFF)
    };

    static const uint8_t levels[6] = {
        0, 95, 135, 175, 215, 255
    };

    if (index < 16) {
        return basic[index];
    }

    if (index < 232) {
        uint32_t value = index - 16;

        uint8_t red = levels[value / 36];
        uint8_t green = levels[(value / 6) % 6];
        uint8_t blue = levels[value % 6];

        return shoebill_terminal_rgba(
            red,
            green,
            blue,
            255
        );
    }

    uint8_t gray =
        (uint8_t)(8 + (index - 232) * 10);

    return shoebill_terminal_rgba(
        gray,
        gray,
        gray,
        255
    );
}

/* ============================================================
 * Style helpers
 * ============================================================ */

static inline ShoebillTerminalStyle
shoebill_terminal_style_default(void)
{
    ShoebillTerminalStyle style;

    memset(&style, 0, sizeof(style));

    style.foreground =
        shoebill_terminal_color_default();

    style.background =
        shoebill_terminal_color_default();

    style.underline =
        shoebill_terminal_color_default();

    return style;
}

static inline bool
shoebill_terminal_style_has_attribute(
    const ShoebillTerminalStyle *style,
    uint32_t attribute
)
{
    return style &&
           (style->attributes & attribute) ==
               attribute;
}

static inline void
shoebill_terminal_style_set_attribute(
    ShoebillTerminalStyle *style,
    uint32_t attribute,
    bool enabled
)
{
    if (!style) {
        return;
    }

    if (enabled) {
        style->attributes |= attribute;
    } else {
        style->attributes &= ~attribute;
    }
}

static inline bool
shoebill_terminal_style_equal(
    const ShoebillTerminalStyle *a,
    const ShoebillTerminalStyle *b
)
{
    return a &&
           b &&
           a->foreground.mode == b->foreground.mode &&
           a->foreground.value == b->foreground.value &&
           a->background.mode == b->background.mode &&
           a->background.value == b->background.value &&
           a->underline.mode == b->underline.mode &&
           a->underline.value == b->underline.value &&
           a->attributes == b->attributes &&
           a->hyperlink_id == b->hyperlink_id;
}

/* ============================================================
 * Cell helpers
 * ============================================================ */

static inline ShoebillTerminalCell
shoebill_terminal_cell_empty(void)
{
    ShoebillTerminalCell cell;

    memset(&cell, 0, sizeof(cell));

    cell.codepoint = UINT32_C(32);
    cell.width = 1;

    cell.style =
        shoebill_terminal_style_default();

    return cell;
}

static inline bool
shoebill_terminal_cell_is_wide(
    const ShoebillTerminalCell *cell
)
{
    return cell && cell->width == 2;
}

static inline bool
shoebill_terminal_cell_is_continuation(
    const ShoebillTerminalCell *cell
)
{
    return cell &&
           (cell->style.attributes &
            SHOEBILL_TERMINAL_ATTR_CONTINUATION) != 0;
}

static inline bool
shoebill_terminal_cell_is_blank(
    const ShoebillTerminalCell *cell
)
{
    return cell &&
           cell->codepoint == 32 &&
           cell->grapheme_id == 0 &&
           cell->combining_count == 0 &&
           cell->width == 1;
}

/* ============================================================
 * Unicode helpers
 * ============================================================ */

static inline bool
shoebill_terminal_unicode_valid(uint32_t codepoint)
{
    return codepoint <= UINT32_C(0x10FFFF) &&
           !(codepoint >= UINT32_C(0xD800) &&
             codepoint <= UINT32_C(0xDFFF));
}

static inline bool
shoebill_terminal_unicode_control(uint32_t codepoint)
{
    return codepoint < 32 ||
           (codepoint >= 127 && codepoint <= 159);
}

static inline bool
shoebill_terminal_utf8_continuation(uint8_t byte)
{
    return (byte & UINT8_C(0xC0)) ==
           UINT8_C(0x80);
}

static inline uint32_t
shoebill_terminal_utf8_length(uint32_t codepoint)
{
    if (!shoebill_terminal_unicode_valid(codepoint)) {
        return 0;
    }

    if (codepoint <= UINT32_C(0x7F)) {
        return 1;
    }

    if (codepoint <= UINT32_C(0x7FF)) {
        return 2;
    }

    if (codepoint <= UINT32_C(0xFFFF)) {
        return 3;
    }

    return 4;
}

static inline uint32_t
shoebill_terminal_utf8_encode(
    uint32_t codepoint,
    uint8_t output[4]
)
{
    if (!output) {
        return 0;
    }

    uint32_t length =
        shoebill_terminal_utf8_length(codepoint);

    switch (length) {
        case 1:
            output[0] = (uint8_t)codepoint;
            break;

        case 2:
            output[0] =
                (uint8_t)(0xC0 | (codepoint >> 6));

            output[1] =
                (uint8_t)(0x80 | (codepoint & 0x3F));
            break;

        case 3:
            output[0] =
                (uint8_t)(0xE0 | (codepoint >> 12));

            output[1] =
                (uint8_t)(0x80 |
                    ((codepoint >> 6) & 0x3F));

            output[2] =
                (uint8_t)(0x80 |
                    (codepoint & 0x3F));
            break;

        case 4:
            output[0] =
                (uint8_t)(0xF0 | (codepoint >> 18));

            output[1] =
                (uint8_t)(0x80 |
                    ((codepoint >> 12) & 0x3F));

            output[2] =
                (uint8_t)(0x80 |
                    ((codepoint >> 6) & 0x3F));

            output[3] =
                (uint8_t)(0x80 |
                    (codepoint & 0x3F));
            break;

        default:
            return 0;
    }

    return length;
}

/*
 * Decode exactly one Unicode scalar.
 *
 * Return:
 *   positive: bytes consumed
 *   zero: incomplete sequence
 *   negative: invalid sequence or arguments
 */

static inline int32_t
shoebill_terminal_utf8_decode(
    const uint8_t *data,
    uint64_t length,
    uint32_t *output
)
{
    if (!output || (!data && length != 0)) {
        return SHOEBILL_TERMINAL_INVALID;
    }

    if (length == 0) {
        return 0;
    }

    uint8_t first = data[0];

    uint32_t codepoint;
    uint32_t required;
    uint32_t minimum;

    if (first <= 0x7F) {
        *output = first;
        return 1;
    }

    if (first >= 0xC2 && first <= 0xDF) {
        required = 2;
        minimum = 0x80;
        codepoint = first & 0x1F;
    } else if (first >= 0xE0 && first <= 0xEF) {
        required = 3;
        minimum = 0x800;
        codepoint = first & 0x0F;
    } else if (first >= 0xF0 && first <= 0xF4) {
        required = 4;
        minimum = 0x10000;
        codepoint = first & 0x07;
    } else {
        return SHOEBILL_TERMINAL_INVALID_ENCODING;
    }

    for (uint32_t i = 1; i < required; ++i) {
        if (i >= length) {
            return 0;
        }

        uint8_t byte = data[i];

        if (!shoebill_terminal_utf8_continuation(byte)) {
            return SHOEBILL_TERMINAL_INVALID_ENCODING;
        }

        if (i == 1) {
            if ((first == 0xE0 && byte < 0xA0) ||
                (first == 0xED && byte > 0x9F) ||
                (first == 0xF0 && byte < 0x90) ||
                (first == 0xF4 && byte > 0x8F)) {
                return SHOEBILL_TERMINAL_INVALID_ENCODING;
            }
        }

        codepoint =
            (codepoint << 6) |
            (byte & 0x3F);
    }

    if (codepoint < minimum ||
        !shoebill_terminal_unicode_valid(codepoint)) {
        return SHOEBILL_TERMINAL_INVALID_ENCODING;
    }

    *output = codepoint;

    return (int32_t)required;
}

static inline bool
shoebill_terminal_utf8_valid(
    const uint8_t *data,
    uint64_t length
)
{
    if ((!data && length != 0) ||
        length > SIZE_MAX) {
        return false;
    }

    uint64_t position = 0;

    while (position < length) {
        uint32_t codepoint;

        int32_t consumed =
            shoebill_terminal_utf8_decode(
                data + position,
                length - position,
                &codepoint
            );

        if (consumed <= 0) {
            return false;
        }

        position += (uint64_t)consumed;
    }

    return true;
}

/* ============================================================
 * ANSI byte classification
 * ============================================================ */

static inline bool
shoebill_terminal_ansi_parameter(uint8_t byte)
{
    return byte >= 0x30 && byte <= 0x3F;
}

static inline bool
shoebill_terminal_ansi_intermediate(uint8_t byte)
{
    return byte >= 0x20 && byte <= 0x2F;
}

static inline bool
shoebill_terminal_ansi_final(uint8_t byte)
{
    return byte >= 0x40 && byte <= 0x7E;
}

static inline bool
shoebill_terminal_ansi_control(uint8_t byte)
{
    return byte < 0x20 || byte == 0x7F;
}

/* ============================================================
 * Keyboard sequence helpers
 *
 * Basic unmodified VT/xterm sequences.
 * Modified keys are encoded by the emulator.
 * ============================================================ */

static inline const char *
shoebill_terminal_key_sequence(
    int32_t key,
    bool application_cursor
)
{
    switch (key) {
        case SHOEBILL_TERMINAL_KEY_ENTER:
            return "\r";

        case SHOEBILL_TERMINAL_KEY_TAB:
            return "\t";

        case SHOEBILL_TERMINAL_KEY_BACKSPACE:
            return "\x7f";

        case SHOEBILL_TERMINAL_KEY_ESCAPE:
            return "\x1b";

        case SHOEBILL_TERMINAL_KEY_UP:
            return application_cursor ?
                "\x1bOA" : "\x1b[A";

        case SHOEBILL_TERMINAL_KEY_DOWN:
            return application_cursor ?
                "\x1bOB" : "\x1b[B";

        case SHOEBILL_TERMINAL_KEY_RIGHT:
            return application_cursor ?
                "\x1bOC" : "\x1b[C";

        case SHOEBILL_TERMINAL_KEY_LEFT:
            return application_cursor ?
                "\x1bOD" : "\x1b[D";

        case SHOEBILL_TERMINAL_KEY_HOME:
            return application_cursor ?
                "\x1bOH" : "\x1b[H";

        case SHOEBILL_TERMINAL_KEY_END:
            return application_cursor ?
                "\x1bOF" : "\x1b[F";

        case SHOEBILL_TERMINAL_KEY_INSERT:
            return "\x1b[2~";

        case SHOEBILL_TERMINAL_KEY_DELETE:
            return "\x1b[3~";

        case SHOEBILL_TERMINAL_KEY_PAGE_UP:
            return "\x1b[5~";

        case SHOEBILL_TERMINAL_KEY_PAGE_DOWN:
            return "\x1b[6~";

        case SHOEBILL_TERMINAL_KEY_F1:
            return "\x1bOP";

        case SHOEBILL_TERMINAL_KEY_F2:
            return "\x1bOQ";

        case SHOEBILL_TERMINAL_KEY_F3:
            return "\x1bOR";

        case SHOEBILL_TERMINAL_KEY_F4:
            return "\x1bOS";

        case SHOEBILL_TERMINAL_KEY_F5:
            return "\x1b[15~";

        case SHOEBILL_TERMINAL_KEY_F6:
            return "\x1b[17~";

        case SHOEBILL_TERMINAL_KEY_F7:
            return "\x1b[18~";

        case SHOEBILL_TERMINAL_KEY_F8:
            return "\x1b[19~";

        case SHOEBILL_TERMINAL_KEY_F9:
            return "\x1b[20~";

        case SHOEBILL_TERMINAL_KEY_F10:
            return "\x1b[21~";

        case SHOEBILL_TERMINAL_KEY_F11:
            return "\x1b[23~";

        case SHOEBILL_TERMINAL_KEY_F12:
            return "\x1b[24~";

        default:
            return NULL;
    }
}

static inline uint32_t
shoebill_terminal_xterm_modifier(
    uint32_t modifiers
)
{
    uint32_t result = 1;

    if (modifiers & SHOEBILL_TERMINAL_MOD_SHIFT) {
        result += 1;
    }

    if (modifiers & SHOEBILL_TERMINAL_MOD_ALT) {
        result += 2;
    }

    if (modifiers & SHOEBILL_TERMINAL_MOD_CTRL) {
        result += 4;
    }

    return result;
}

static inline bool
shoebill_terminal_control_key(
    uint32_t codepoint,
    uint8_t *output
)
{
    if (!output) {
        return false;
    }

    if (codepoint >= 'a' && codepoint <= 'z') {
        codepoint -= 'a' - 'A';
    }

    if (codepoint >= '@' && codepoint <= '_') {
        *output = (uint8_t)(codepoint & 0x1F);
        return true;
    }

    if (codepoint == ' ') {
        *output = 0;
        return true;
    }

    if (codepoint == '?') {
        *output = 127;
        return true;
    }

    return false;
}

/* ============================================================
 * Cursor helpers
 * ============================================================ */

static inline ShoebillTerminalCursor
shoebill_terminal_cursor_default(void)
{
    ShoebillTerminalCursor cursor;

    memset(&cursor, 0, sizeof(cursor));

    cursor.shape =
        SHOEBILL_TERMINAL_CURSOR_BLOCK;

    cursor.visible = 1;
    cursor.blinking = 1;

    cursor.style =
        shoebill_terminal_style_default();

    return cursor;
}

static inline bool
shoebill_terminal_cursor_valid(
    const ShoebillTerminalCursor *cursor,
    const ShoebillTerminalSize *size
)
{
    return cursor &&
           shoebill_terminal_position_valid(
               size,
               cursor->row,
               cursor->column
           ) &&
           cursor->shape >=
               SHOEBILL_TERMINAL_CURSOR_BLOCK &&
           cursor->shape <=
               SHOEBILL_TERMINAL_CURSOR_BAR;
}

static inline void
shoebill_terminal_cursor_clamp(
    ShoebillTerminalCursor *cursor,
    const ShoebillTerminalSize *size
)
{
    if (!cursor ||
        !shoebill_terminal_size_valid(size)) {
        return;
    }

    if (cursor->row >= size->rows) {
        cursor->row = size->rows - 1;
    }

    if (cursor->column >= size->columns) {
        cursor->column = size->columns - 1;
    }

    if (cursor->saved_row >= size->rows) {
        cursor->saved_row = size->rows - 1;
    }

    if (cursor->saved_column >= size->columns) {
        cursor->saved_column = size->columns - 1;
    }
}

/* ============================================================
 * Scroll region helpers
 * ============================================================ */

static inline bool
shoebill_terminal_scroll_region_valid(
    const ShoebillTerminalScrollRegion *region,
    const ShoebillTerminalSize *size
)
{
    return region &&
           shoebill_terminal_size_valid(size) &&
           region->top <= region->bottom &&
           region->left <= region->right &&
           region->bottom < size->rows &&
           region->right < size->columns;
}

static inline uint32_t
shoebill_terminal_scroll_region_height(
    const ShoebillTerminalScrollRegion *region
)
{
    if (!region ||
        region->bottom < region->top) {
        return 0;
    }

    uint64_t height =
        (uint64_t)region->bottom -
        region->top + 1;

    return height <= UINT32_MAX ?
        (uint32_t)height : 0;
}

static inline bool
shoebill_terminal_scroll_region_reset(
    ShoebillTerminalScrollRegion *region,
    const ShoebillTerminalSize *size
)
{
    if (!region ||
        !shoebill_terminal_size_valid(size)) {
        return false;
    }

    region->top = 0;
    region->left = 0;

    region->bottom = size->rows - 1;
    region->right = size->columns - 1;

    return true;
}

/* ============================================================
 * Selection helpers
 * ============================================================ */

static inline void
shoebill_terminal_selection_clear(
    ShoebillTerminalSelection *selection
)
{
    if (selection) {
        memset(selection, 0, sizeof(*selection));
    }
}

static inline void
shoebill_terminal_selection_normalize(
    ShoebillTerminalSelection *selection
)
{
    if (!selection || !selection->active) {
        return;
    }

    bool reverse =
        selection->start_line > selection->end_line ||
        (selection->start_line == selection->end_line &&
         selection->start_column >
             selection->end_column);

    if (reverse) {
        int64_t line = selection->start_line;
        uint32_t column = selection->start_column;

        selection->start_line = selection->end_line;
        selection->start_column = selection->end_column;

        selection->end_line = line;
        selection->end_column = column;

        selection->reversed =
            selection->reversed ? 0 : 1;
    }

    if (selection->rectangular &&
        selection->start_column >
            selection->end_column) {
        uint32_t column = selection->start_column;

        selection->start_column = selection->end_column;
        selection->end_column = column;
    }
}

static inline bool
shoebill_terminal_selection_contains(
    const ShoebillTerminalSelection *selection,
    int64_t line,
    uint32_t column
)
{
    if (!selection || !selection->active) {
        return false;
    }

    ShoebillTerminalSelection normalized =
        *selection;

    shoebill_terminal_selection_normalize(
        &normalized
    );

    if (line < normalized.start_line ||
        line > normalized.end_line) {
        return false;
    }

    if (normalized.rectangular) {
        return column >= normalized.start_column &&
               column <= normalized.end_column;
    }

    if (line == normalized.start_line &&
        column < normalized.start_column) {
        return false;
    }

    if (line == normalized.end_line &&
        column > normalized.end_column) {
        return false;
    }

    return true;
}

/* ============================================================
 * String validation
 * ============================================================ */

static inline bool
shoebill_terminal_string_valid(
    ShoebillStringView value
)
{
    return value.length <= SIZE_MAX &&
           (value.length == 0 || value.data != NULL);
}

static inline bool
shoebill_terminal_string_contains_nul(
    ShoebillStringView value
)
{
    if (!shoebill_terminal_string_valid(value)) {
        return true;
    }

    return value.length != 0 &&
           memchr(
               value.data,
               0,
               (size_t)value.length
           ) != NULL;
}

static inline bool
shoebill_terminal_path_valid(
    ShoebillStringView value
)
{
    return shoebill_terminal_string_valid(value) &&
           value.length > 0 &&
           value.length < SHOEBILL_TERMINAL_MAX_PATH &&
           !shoebill_terminal_string_contains_nul(value);
}

static inline bool
shoebill_terminal_environment_name_valid(
    ShoebillStringView name
)
{
    return shoebill_terminal_string_valid(name) &&
           name.length > 0 &&
           name.length <= 65535 &&
           !shoebill_terminal_string_contains_nul(name) &&
           memchr(
               name.data,
               '=',
               (size_t)name.length
           ) == NULL;
}

static inline bool
shoebill_terminal_environment_value_valid(
    ShoebillStringView value
)
{
    return shoebill_terminal_string_valid(value) &&
           value.length <= 65535 &&
           !shoebill_terminal_string_contains_nul(value);
}

/* ============================================================
 * String copy
 *
 * Capacity includes the terminating NUL.
 * Returned length excludes the terminating NUL.
 * NULL and zero capacity perform a size query.
 * ============================================================ */

static inline int32_t
shoebill_terminal_copy_string(
    ShoebillStringView source,
    uint8_t *output,
    uint64_t capacity,
    uint64_t *length
)
{
    if (!length ||
        !shoebill_terminal_string_valid(source) ||
        shoebill_terminal_string_contains_nul(source)) {
        return SHOEBILL_TERMINAL_INVALID;
    }

    *length = source.length;

    if (!output && capacity == 0) {
        return SHOEBILL_TERMINAL_OK;
    }

    if (!output || capacity > SIZE_MAX) {
        return SHOEBILL_TERMINAL_INVALID;
    }

    if (capacity <= source.length) {
        if (capacity > 0) {
            output[0] = 0;
        }

        return SHOEBILL_TERMINAL_BUFFER_SMALL;
    }

    if (source.length != 0) {
        memmove(
            output,
            source.data,
            (size_t)source.length
        );
    }

    output[source.length] = 0;

    return SHOEBILL_TERMINAL_OK;
}

/* ============================================================
 * Options initialization
 * ============================================================ */

static inline void
shoebill_terminal_options_init(
    ShoebillTerminalOptions *options
)
{
    if (!options) {
        return;
    }

    SHOEBILL_TERMINAL_STRUCT_INIT(*options);

    options->size =
        shoebill_terminal_size_default();

    options->flags =
        SHOEBILL_TERMINAL_DEFAULT_FLAGS;

    options->event_mask =
        SHOEBILL_TERMINAL_EVENT_ALL;

    options->scrollback_lines =
        SHOEBILL_TERMINAL_DEFAULT_SCROLLBACK;

    options->input_buffer_size =
        SHOEBILL_TERMINAL_DEFAULT_BUFFER;

    options->output_buffer_size =
        SHOEBILL_TERMINAL_DEFAULT_BUFFER;

    options->osc_policy =
        SHOEBILL_TERMINAL_OSC_DEFAULT_POLICY;

    options->startup_timeout_ms =
        SHOEBILL_TERMINAL_DEFAULT_TIMEOUT_MS;

    options->shutdown_timeout_ms =
        SHOEBILL_TERMINAL_SHUTDOWN_TIMEOUT_MS;
}

/* ============================================================
 * Information initialization
 * ============================================================ */

static inline void
shoebill_terminal_information_init(
    ShoebillTerminalInformation *information
)
{
    if (!information) {
        return;
    }

    SHOEBILL_TERMINAL_STRUCT_INIT(*information);

    information->session_id =
        SHOEBILL_TERMINAL_INVALID_SESSION;

    information->process_id =
        SHOEBILL_TERMINAL_INVALID_PID;

    information->process_group_id =
        SHOEBILL_TERMINAL_INVALID_PID;

    information->foreground_process_group_id =
        SHOEBILL_TERMINAL_INVALID_PID;

    information->state =
        SHOEBILL_TERMINAL_STATE_FREE;

    information->backend =
        SHOEBILL_TERMINAL_BACKEND_UNKNOWN;

    information->created_ns = -1;
    information->started_ns = -1;
    information->exited_ns = -1;
    information->last_activity_ns = -1;
}

static inline void
shoebill_terminal_result_init(
    ShoebillTerminalResult *result
)
{
    if (!result) {
        return;
    }

    SHOEBILL_TERMINAL_STRUCT_INIT(*result);

    result->session_id =
        SHOEBILL_TERMINAL_INVALID_SESSION;

    result->process_id =
        SHOEBILL_TERMINAL_INVALID_PID;

    result->duration_ns = -1;
}

static inline void
shoebill_terminal_event_init(
    ShoebillTerminalEvent *event
)
{
    if (!event) {
        return;
    }

    SHOEBILL_TERMINAL_STRUCT_INIT(*event);

    event->session_id =
        SHOEBILL_TERMINAL_INVALID_SESSION;

    event->timestamp_ns = -1;
}

/* ============================================================
 * Options validation
 * ============================================================ */

static inline bool
shoebill_terminal_flags_valid(uint32_t flags)
{
    const uint32_t allowed =
        SHOEBILL_TERMINAL_FLAG_LOGIN |
        SHOEBILL_TERMINAL_FLAG_INTERACTIVE |
        SHOEBILL_TERMINAL_FLAG_UTF8 |
        SHOEBILL_TERMINAL_FLAG_INHERIT_ENV |
        SHOEBILL_TERMINAL_FLAG_CLEAR_ENV |
        SHOEBILL_TERMINAL_FLAG_RAW |
        SHOEBILL_TERMINAL_FLAG_NO_ECHO |
        SHOEBILL_TERMINAL_FLAG_NONBLOCKING |
        SHOEBILL_TERMINAL_FLAG_TRUECOLOR |
        SHOEBILL_TERMINAL_FLAG_KEEP_OUTPUT |
        SHOEBILL_TERMINAL_FLAG_NEW_GROUP |
        SHOEBILL_TERMINAL_FLAG_RESTRICT_OSC;

    if ((flags & ~allowed) != 0) {
        return false;
    }

    if ((flags & SHOEBILL_TERMINAL_FLAG_INHERIT_ENV) &&
        (flags & SHOEBILL_TERMINAL_FLAG_CLEAR_ENV)) {
        return false;
    }

    return true;
}

static inline bool
shoebill_terminal_signal_valid(int32_t signal)
{
    return signal >=
               SHOEBILL_TERMINAL_SIGNAL_INTERRUPT &&
           signal <=
               SHOEBILL_TERMINAL_SIGNAL_WINDOW_CHANGE;
}

static inline bool
shoebill_terminal_event_mask_valid(uint32_t mask)
{
    return (mask & ~SHOEBILL_TERMINAL_EVENT_ALL) == 0;
}

static inline bool
shoebill_terminal_osc_policy_valid(uint32_t policy)
{
    const uint32_t allowed =
        SHOEBILL_TERMINAL_OSC_ALLOW_TITLE |
        SHOEBILL_TERMINAL_OSC_ALLOW_HYPERLINK |
        SHOEBILL_TERMINAL_OSC_ALLOW_DIRECTORY |
        SHOEBILL_TERMINAL_OSC_ALLOW_PALETTE |
        SHOEBILL_TERMINAL_OSC_ALLOW_CLIPBOARD |
        SHOEBILL_TERMINAL_OSC_ALLOW_NOTIFY;

    return (policy & ~allowed) == 0;
}

static inline bool
shoebill_terminal_options_valid(
    const ShoebillTerminalOptions *options
)
{
    if (!options ||
        options->struct_size < sizeof(*options) ||
        options->abi_version !=
            SHOEBILL_TERMINAL_ABI_VERSION) {
        return false;
    }

    if (!shoebill_terminal_size_valid(
            &options->size
        ) ||
        !shoebill_terminal_flags_valid(
            options->flags
        ) ||
        !shoebill_terminal_event_mask_valid(
            options->event_mask
        ) ||
        !shoebill_terminal_osc_policy_valid(
            options->osc_policy
        )) {
        return false;
    }

    if (options->executable.length != 0 &&
        !shoebill_terminal_path_valid(
            options->executable
        )) {
        return false;
    }

    if (options->working_directory.length != 0 &&
        !shoebill_terminal_path_valid(
            options->working_directory
        )) {
        return false;
    }

    if (!shoebill_terminal_string_valid(
            options->name
        ) ||
        options->name.length >=
            SHOEBILL_TERMINAL_MAX_NAME ||
        shoebill_terminal_string_contains_nul(
            options->name
        )) {
        return false;
    }

    if (!shoebill_terminal_string_valid(
            options->terminal_type
        ) ||
        options->terminal_type.length > 255 ||
        shoebill_terminal_string_contains_nul(
            options->terminal_type
        )) {
        return false;
    }

    if (options->argument_count >
            SHOEBILL_TERMINAL_MAX_ARGUMENTS ||
        options->environment_count >
            SHOEBILL_TERMINAL_MAX_ENVIRONMENT) {
        return false;
    }

    if (options->argument_count != 0 &&
        !options->arguments) {
        return false;
    }

    if (options->environment_count != 0 &&
        !options->environment) {
        return false;
    }

    if (options->scrollback_lines >
            SHOEBILL_TERMINAL_MAX_SCROLLBACK ||
        options->input_buffer_size == 0 ||
        options->output_buffer_size == 0 ||
        options->input_buffer_size >
            SHOEBILL_TERMINAL_MAX_BUFFER ||
        options->output_buffer_size >
            SHOEBILL_TERMINAL_MAX_BUFFER) {
        return false;
    }

    if (options->startup_timeout_ms < -1 ||
        options->shutdown_timeout_ms < -1) {
        return false;
    }

    for (uint32_t i = 0;
         i < options->argument_count;
         ++i) {
        if (!shoebill_terminal_string_valid(
                options->arguments[i]
            ) ||
            shoebill_terminal_string_contains_nul(
                options->arguments[i]
            )) {
            return false;
        }
    }

    for (uint32_t i = 0;
         i < options->environment_count;
         ++i) {
        if (!shoebill_terminal_environment_name_valid(
                options->environment[i].name
            ) ||
            !shoebill_terminal_environment_value_valid(
                options->environment[i].value
            )) {
            return false;
        }
    }

    return true;
}

/* ============================================================
 * Status names
 * ============================================================ */

static inline const char *
shoebill_terminal_status_name(int32_t status)
{
    switch (status) {
        case SHOEBILL_TERMINAL_OK:
            return "OK";

        case SHOEBILL_TERMINAL_EOF:
            return "EOF";

        case SHOEBILL_TERMINAL_ERROR:
            return "ERROR";

        case SHOEBILL_TERMINAL_INVALID:
            return "INVALID";

        case SHOEBILL_TERMINAL_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_TERMINAL_NOT_FOUND:
            return "NOT_FOUND";

        case SHOEBILL_TERMINAL_BUSY:
            return "BUSY";

        case SHOEBILL_TERMINAL_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_TERMINAL_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_TERMINAL_CLOSED:
            return "CLOSED";

        case SHOEBILL_TERMINAL_LIMIT:
            return "LIMIT";

        case SHOEBILL_TERMINAL_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_TERMINAL_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_TERMINAL_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_TERMINAL_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_TERMINAL_BUFFER_SMALL:
            return "BUFFER_SMALL";

        case SHOEBILL_TERMINAL_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_TERMINAL_INVALID_ENCODING:
            return "INVALID_ENCODING";

        case SHOEBILL_TERMINAL_PROTOCOL_ERROR:
            return "PROTOCOL_ERROR";

        case SHOEBILL_TERMINAL_CANCELLED:
            return "CANCELLED";

        case SHOEBILL_TERMINAL_INVALID_STATE:
            return "INVALID_STATE";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * State names
 * ============================================================ */

static inline const char *
shoebill_terminal_state_name(int32_t state)
{
    switch (state) {
        case SHOEBILL_TERMINAL_STATE_FREE:
            return "free";

        case SHOEBILL_TERMINAL_STATE_CREATED:
            return "created";

        case SHOEBILL_TERMINAL_STATE_RUNNING:
            return "running";

        case SHOEBILL_TERMINAL_STATE_EXITED:
            return "exited";

        case SHOEBILL_TERMINAL_STATE_SIGNALED:
            return "signaled";

        case SHOEBILL_TERMINAL_STATE_FAILED:
            return "failed";

        case SHOEBILL_TERMINAL_STATE_STARTING:
            return "starting";

        case SHOEBILL_TERMINAL_STATE_STOPPING:
            return "stopping";

        case SHOEBILL_TERMINAL_STATE_SUSPENDED:
            return "suspended";

        case SHOEBILL_TERMINAL_STATE_CLOSED:
            return "closed";

        default:
            return "unknown";
    }
}

/* ============================================================
 * Backend names
 * ============================================================ */

static inline const char *
shoebill_terminal_backend_name(int32_t backend)
{
    switch (backend) {
        case SHOEBILL_TERMINAL_BACKEND_POSIX_PTY:
            return "POSIX PTY";

        case SHOEBILL_TERMINAL_BACKEND_DARWIN_PTY:
            return "Darwin PTY";

        case SHOEBILL_TERMINAL_BACKEND_LINUX_PTY:
            return "Linux PTY";

        case SHOEBILL_TERMINAL_BACKEND_FREEBSD_PTY:
            return "FreeBSD PTY";

        case SHOEBILL_TERMINAL_BACKEND_WINDOWS_CONPTY:
            return "Windows ConPTY";

        case SHOEBILL_TERMINAL_BACKEND_PIPE:
            return "Pipe";

        default:
            return "Unknown";
    }
}

/* ============================================================
 * Signal names
 * ============================================================ */

static inline const char *
shoebill_terminal_signal_name(int32_t signal)
{
    switch (signal) {
        case SHOEBILL_TERMINAL_SIGNAL_INTERRUPT:
            return "interrupt";

        case SHOEBILL_TERMINAL_SIGNAL_TERMINATE:
            return "terminate";

        case SHOEBILL_TERMINAL_SIGNAL_KILL:
            return "kill";

        case SHOEBILL_TERMINAL_SIGNAL_HANGUP:
            return "hangup";

        case SHOEBILL_TERMINAL_SIGNAL_QUIT:
            return "quit";

        case SHOEBILL_TERMINAL_SIGNAL_STOP:
            return "stop";

        case SHOEBILL_TERMINAL_SIGNAL_CONTINUE:
            return "continue";

        case SHOEBILL_TERMINAL_SIGNAL_WINDOW_CHANGE:
            return "window_change";

        default:
            return "unknown";
    }
}

/* ============================================================
 * API validation
 * ============================================================ */

static inline bool
shoebill_terminal_api_valid(
    const ShoebillTerminalApi *api
)
{
    if (!api ||
        api->struct_size <
            offsetof(ShoebillTerminalApi, context) ||
        api->abi_version !=
            SHOEBILL_TERMINAL_ABI_VERSION) {
        return false;
    }

    return SHOEBILL_TERMINAL_API_HAS(
               api, initialize
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, shutdown
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, capabilities
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_create
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_start
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_destroy
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_read
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_write
           ) &&
           SHOEBILL_TERMINAL_API_HAS(
               api, session_resize
           );
}

static inline bool
shoebill_terminal_emulator_api_valid(
    const ShoebillTerminalEmulatorApi *api
)
{
    if (!api ||
        api->struct_size <
            offsetof(ShoebillTerminalEmulatorApi, context) ||
        api->abi_version !=
            SHOEBILL_TERMINAL_ABI_VERSION) {
        return false;
    }

    return SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, create
           ) &&
           SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, destroy
           ) &&
           SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, feed
           ) &&
           SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, resize
           ) &&
           SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, information
           ) &&
           SHOEBILL_TERMINAL_EMULATOR_HAS(
               api, cell
           );
}

/* ============================================================
 * Header self-tests
 *
 * Return the number of failed assertions.
 * No PTY or graphical environment is required.
 * ============================================================ */

static inline uint32_t
shoebill_terminal_header_self_test(void)
{
    uint32_t failures = 0;

#define SB_TERMINAL_TEST(condition) \
    do { \
        if (!(condition)) { \
            ++failures; \
        } \
    } while (0)

    SB_TERMINAL_TEST(
        shoebill_terminal_status_ok(0)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_status_failed(-1)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_status_eof(1)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_status_retryable(
            SHOEBILL_TERMINAL_WOULD_BLOCK
        )
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_session_id_valid(-1)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_session_id_valid(1)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_state_running(
            SHOEBILL_TERMINAL_STATE_RUNNING
        )
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_state_finished(
            SHOEBILL_TERMINAL_STATE_EXITED
        )
    );

    ShoebillTerminalSize size =
        shoebill_terminal_size_default();

    SB_TERMINAL_TEST(size.rows == 24);
    SB_TERMINAL_TEST(size.columns == 80);

    SB_TERMINAL_TEST(
        shoebill_terminal_size_valid(&size)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_cell_count(&size) == 1920
    );

    uint64_t index = 0;

    SB_TERMINAL_TEST(
        shoebill_terminal_position_index(
            &size, 1, 5, &index
        )
    );

    SB_TERMINAL_TEST(index == 85);

    SB_TERMINAL_TEST(
        !shoebill_terminal_position_valid(
            &size, 24, 0
        )
    );

    uint64_t screen_bytes = 0;

    SB_TERMINAL_TEST(
        shoebill_terminal_screen_bytes(
            &size,
            &screen_bytes
        )
    );

    SB_TERMINAL_TEST(
        screen_bytes ==
            1920 * sizeof(ShoebillTerminalCell)
    );

    uint32_t rgba =
        shoebill_terminal_rgba(10, 20, 30, 255);

    SB_TERMINAL_TEST(
        shoebill_terminal_color_red(rgba) == 10
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_color_green(rgba) == 20
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_color_blue(rgba) == 30
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_color_alpha(rgba) == 255
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_palette_color(16) ==
            UINT32_C(0x000000FF)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_palette_color(231) ==
            UINT32_C(0xFFFFFFFF)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_palette_color(232) ==
            UINT32_C(0x080808FF)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_palette_color(255) ==
            UINT32_C(0xEEEEEEFF)
    );

    ShoebillTerminalStyle style =
        shoebill_terminal_style_default();

    shoebill_terminal_style_set_attribute(
        &style,
        SHOEBILL_TERMINAL_ATTR_BOLD,
        true
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_style_has_attribute(
            &style,
            SHOEBILL_TERMINAL_ATTR_BOLD
        )
    );

    shoebill_terminal_style_set_attribute(
        &style,
        SHOEBILL_TERMINAL_ATTR_BOLD,
        false
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_style_has_attribute(
            &style,
            SHOEBILL_TERMINAL_ATTR_BOLD
        )
    );

    ShoebillTerminalCell cell =
        shoebill_terminal_cell_empty();

    SB_TERMINAL_TEST(
        shoebill_terminal_cell_is_blank(&cell)
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_cell_is_wide(&cell)
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_unicode_valid(0x10FFFF)
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_unicode_valid(0x110000)
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_unicode_valid(0xD800)
    );

    uint8_t encoded[4];

    SB_TERMINAL_TEST(
        shoebill_terminal_utf8_encode(
            0x20AC,
            encoded
        ) == 3
    );

    SB_TERMINAL_TEST(encoded[0] == 0xE2);
    SB_TERMINAL_TEST(encoded[1] == 0x82);
    SB_TERMINAL_TEST(encoded[2] == 0xAC);

    uint32_t codepoint = 0;

    SB_TERMINAL_TEST(
        shoebill_terminal_utf8_decode(
            encoded,
            3,
            &codepoint
        ) == 3
    );

    SB_TERMINAL_TEST(codepoint == 0x20AC);

    SB_TERMINAL_TEST(
        shoebill_terminal_utf8_valid(
            encoded,
            3
        )
    );

    const uint8_t invalid_utf8[] = {
        0xC0, 0x80
    };

    SB_TERMINAL_TEST(
        !shoebill_terminal_utf8_valid(
            invalid_utf8,
            sizeof(invalid_utf8)
        )
    );

    const uint8_t surrogate[] = {
        0xED, 0xA0, 0x80
    };

    SB_TERMINAL_TEST(
        !shoebill_terminal_utf8_valid(
            surrogate,
            sizeof(surrogate)
        )
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_ansi_parameter('1')
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_ansi_intermediate(' ')
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_ansi_final('m')
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_ansi_control(0x1B)
    );

    SB_TERMINAL_TEST(
        strcmp(
            shoebill_terminal_key_sequence(
                SHOEBILL_TERMINAL_KEY_UP,
                false
            ),
            "\x1b[A"
        ) == 0
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_xterm_modifier(
            SHOEBILL_TERMINAL_MOD_CTRL |
            SHOEBILL_TERMINAL_MOD_SHIFT
        ) == 6
    );

    uint8_t control = 0;

    SB_TERMINAL_TEST(
        shoebill_terminal_control_key(
            'c',
            &control
        )
    );

    SB_TERMINAL_TEST(control == 3);

    ShoebillTerminalCursor cursor =
        shoebill_terminal_cursor_default();

    SB_TERMINAL_TEST(cursor.visible == 1);

    cursor.row = 100;
    cursor.column = 100;

    shoebill_terminal_cursor_clamp(
        &cursor,
        &size
    );

    SB_TERMINAL_TEST(cursor.row == 23);
    SB_TERMINAL_TEST(cursor.column == 79);

    ShoebillTerminalScrollRegion region;

    SB_TERMINAL_TEST(
        shoebill_terminal_scroll_region_reset(
            &region,
            &size
        )
    );

    SB_TERMINAL_TEST(
        shoebill_terminal_scroll_region_height(
            &region
        ) == 24
    );

    ShoebillTerminalSelection selection;

    memset(&selection, 0, sizeof(selection));

    selection.active = 1;
    selection.start_line = 10;
    selection.end_line = 5;
    selection.start_column = 20;
    selection.end_column = 2;

    shoebill_terminal_selection_normalize(
        &selection
    );

    SB_TERMINAL_TEST(selection.start_line == 5);
    SB_TERMINAL_TEST(selection.end_line == 10);

    SB_TERMINAL_TEST(
        shoebill_terminal_selection_contains(
            &selection,
            7,
            15
        )
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_selection_contains(
            &selection,
            11,
            0
        )
    );

    ShoebillTerminalOptions options;

    shoebill_terminal_options_init(&options);

    SB_TERMINAL_TEST(
        shoebill_terminal_options_valid(&options)
    );

    SB_TERMINAL_TEST(
        options.scrollback_lines == 10000
    );

    SB_TERMINAL_TEST(
        (options.osc_policy &
         SHOEBILL_TERMINAL_OSC_ALLOW_CLIPBOARD) == 0
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_flags_valid(
            SHOEBILL_TERMINAL_FLAG_INHERIT_ENV |
            SHOEBILL_TERMINAL_FLAG_CLEAR_ENV
        )
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_api_valid(NULL)
    );

    SB_TERMINAL_TEST(
        !shoebill_terminal_emulator_api_valid(NULL)
    );

#undef SB_TERMINAL_TEST

    return failures;
}

/* ============================================================
 * ABI assertions
 * ============================================================ */

SHOEBILL_STATIC_ASSERT(
    CHAR_BIT == 8,
    "Terminal requires eight-bit bytes"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalStatus) == 4,
    "Invalid terminal status ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalSessionId) == 4,
    "Invalid terminal session ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalProcessId) == 8,
    "Invalid terminal process ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalCapabilities) == 8,
    "Invalid terminal capability ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalSize) == 16,
    "Invalid terminal size ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalColor) == 8,
    "Invalid terminal color ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalStyle) == 32,
    "Invalid terminal style ABI"
);

SHOEBILL_STATIC_ASSERT(
    sizeof(ShoebillTerminalCell) == 48,
    "Invalid terminal cell ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillTerminalApi, struct_size) == 0,
    "Invalid terminal API layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillTerminalApi, abi_version) == 4,
    "Invalid terminal API version layout"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillTerminalOptions, abi_version) == 4,
    "Invalid terminal options ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillTerminalEvent, abi_version) == 4,
    "Invalid terminal event ABI"
);

SHOEBILL_STATIC_ASSERT(
    offsetof(ShoebillTerminalEmulatorApi, abi_version) == 4,
    "Invalid terminal emulator ABI"
);

SHOEBILL_EXTERN_C_END

#endif /* SHOEBILL_TERMINAL_H */
