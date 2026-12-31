// SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
// VITTEFOUNDATION PUBLIC LICENSE
// Version 1.0 — 2026
// Copyright (C) 2026 VitteFoundation
// https://vitte-lang.org/

#if !defined(_WIN32)
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <errno.h>

#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

typedef SOCKET NativeSocket;
typedef int NativeSocketLength;

#define NATIVE_INVALID_SOCKET INVALID_SOCKET
#define NATIVE_SOCKET_ERROR SOCKET_ERROR

#else

#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>

typedef int NativeSocket;
typedef socklen_t NativeSocketLength;

#define NATIVE_INVALID_SOCKET (-1)
#define NATIVE_SOCKET_ERROR (-1)

#endif

/* ============================================================
 * Configuration
 * ============================================================ */

#define SHOEBILL_SOCKET_ABI_VERSION 1
#define SHOEBILL_SOCKET_ERROR_CAPACITY 1024
#define SHOEBILL_SOCKET_HOST_CAPACITY 1025
#define SHOEBILL_SOCKET_SERVICE_CAPACITY 32
#define SHOEBILL_SOCKET_DEFAULT_BACKLOG 128
#define SHOEBILL_SOCKET_MAX_POLL 4096
#define SHOEBILL_SOCKET_DEFAULT_TIMEOUT 5000

/* ============================================================
 * Status codes
 * ============================================================ */

#define SHOEBILL_SOCKET_OK                 0
#define SHOEBILL_SOCKET_EOF                1
#define SHOEBILL_SOCKET_ERROR             -1
#define SHOEBILL_SOCKET_INVALID           -2
#define SHOEBILL_SOCKET_TIMEOUT           -3
#define SHOEBILL_SOCKET_WOULD_BLOCK       -4
#define SHOEBILL_SOCKET_INTERRUPTED       -5
#define SHOEBILL_SOCKET_CONNECTION_RESET  -6
#define SHOEBILL_SOCKET_CONNECTION_REFUSED -7
#define SHOEBILL_SOCKET_NOT_CONNECTED     -8
#define SHOEBILL_SOCKET_ADDRESS_IN_USE    -9
#define SHOEBILL_SOCKET_UNSUPPORTED       -10
#define SHOEBILL_SOCKET_NO_MEMORY         -11
#define SHOEBILL_SOCKET_DNS_ERROR         -12
#define SHOEBILL_SOCKET_NOT_INITIALIZED   -13
#define SHOEBILL_SOCKET_OVERFLOW          -14
#define SHOEBILL_SOCKET_BUSY              -15
#define SHOEBILL_SOCKET_PERMISSION        -16
#define SHOEBILL_SOCKET_UNREACHABLE       -17

/* ============================================================
 * Address families
 * ============================================================ */

#define SHOEBILL_SOCKET_FAMILY_ANY   0
#define SHOEBILL_SOCKET_FAMILY_IPV4  1
#define SHOEBILL_SOCKET_FAMILY_IPV6  2
#define SHOEBILL_SOCKET_FAMILY_UNIX  3

/* ============================================================
 * Socket types
 * ============================================================ */

#define SHOEBILL_SOCKET_TYPE_TCP 1
#define SHOEBILL_SOCKET_TYPE_UDP 2

/* ============================================================
 * Shutdown modes
 * ============================================================ */

#define SHOEBILL_SOCKET_SHUTDOWN_READ  0
#define SHOEBILL_SOCKET_SHUTDOWN_WRITE 1
#define SHOEBILL_SOCKET_SHUTDOWN_BOTH  2

/* ============================================================
 * Poll events
 * ============================================================ */

#define SHOEBILL_SOCKET_EVENT_READ    1
#define SHOEBILL_SOCKET_EVENT_WRITE   2
#define SHOEBILL_SOCKET_EVENT_ERROR   4
#define SHOEBILL_SOCKET_EVENT_HANGUP  8
#define SHOEBILL_SOCKET_EVENT_INVALID 16

/* ============================================================
 * Socket options
 * ============================================================ */

#define SHOEBILL_SOCKET_OPTION_REUSE_ADDRESS 1
#define SHOEBILL_SOCKET_OPTION_KEEPALIVE     2
#define SHOEBILL_SOCKET_OPTION_BROADCAST     3
#define SHOEBILL_SOCKET_OPTION_NODELAY       4
#define SHOEBILL_SOCKET_OPTION_RECEIVE_BUFFER 5
#define SHOEBILL_SOCKET_OPTION_SEND_BUFFER   6
#define SHOEBILL_SOCKET_OPTION_IPV6_ONLY     7

/* ============================================================
 * Data structures
 * ============================================================ */

typedef struct {
    NativeSocket native;

    int32_t family;
    int32_t type;

    bool blocking;
    bool connected;
    bool listening;
    bool bound;

    uint64_t bytes_sent;
    uint64_t bytes_received;

} ShoebillSocket;

typedef struct {
    struct sockaddr_storage storage;
    NativeSocketLength length;

} ShoebillSocketAddress;

typedef struct {
    int32_t family;
    uint32_t port;

    char host[SHOEBILL_SOCKET_HOST_CAPACITY];
    char service[SHOEBILL_SOCKET_SERVICE_CAPACITY];

} ShoebillSocketEndpoint;

typedef struct {
    ShoebillSocket *socket;

    uint32_t events;
    uint32_t returned_events;

} ShoebillSocketPollEntry;

typedef struct {
    uint64_t created;
    uint64_t closed;
    uint64_t accepted;
    uint64_t connected;

    uint64_t bytes_sent;
    uint64_t bytes_received;

    uint64_t send_calls;
    uint64_t receive_calls;

    uint64_t dns_queries;
    uint64_t poll_calls;

    uint64_t errors;
    uint64_t timeouts;

} ShoebillSocketStatistics;

typedef struct {
    int32_t status;
    uint64_t transferred;

} ShoebillSocketTransfer;

/* ============================================================
 * Global state
 *
 * Initialization, shutdown and global statistics must be
 * externally synchronized when used by multiple threads.
 * ============================================================ */

static bool socket_initialized = false;

static uint64_t socket_live_count = 0;

static ShoebillSocketStatistics socket_statistics;

#if defined(_MSC_VER)
#define SOCKET_THREAD_LOCAL __declspec(thread)
#else
#define SOCKET_THREAD_LOCAL _Thread_local
#endif

static SOCKET_THREAD_LOCAL int32_t socket_last_status;

static SOCKET_THREAD_LOCAL int32_t socket_last_native_error;

static SOCKET_THREAD_LOCAL char
    socket_last_error[SHOEBILL_SOCKET_ERROR_CAPACITY];

/* ============================================================
 * Error management
 * ============================================================ */

static int32_t socket_set_error(
    int32_t status,
    int32_t native_error,
    const char *message
)
{
    socket_last_status = status;
    socket_last_native_error = native_error;

    snprintf(
        socket_last_error,
        sizeof(socket_last_error),
        "%s",
        message != NULL ? message : ""
    );

    if (status < 0) {
        ++socket_statistics.errors;
    }

    if (status == SHOEBILL_SOCKET_TIMEOUT) {
        ++socket_statistics.timeouts;
    }

    return status;
}

static int32_t socket_success(void)
{
    return socket_set_error(
        SHOEBILL_SOCKET_OK,
        0,
        ""
    );
}

static int32_t socket_invalid(const char *message)
{
    return socket_set_error(
        SHOEBILL_SOCKET_INVALID,
        0,
        message
    );
}

static int32_t socket_unsupported(
    const char *message
)
{
    return socket_set_error(
        SHOEBILL_SOCKET_UNSUPPORTED,
        0,
        message
    );
}

static int32_t socket_native_error(void)
{
#if defined(_WIN32)
    return WSAGetLastError();
#else
    return errno;
#endif
}

static int32_t socket_translate_error(
    int32_t error
)
{
#if defined(_WIN32)

    switch (error) {
        case WSAEWOULDBLOCK:
        case WSAEINPROGRESS:
        case WSAEALREADY:
            return SHOEBILL_SOCKET_WOULD_BLOCK;

        case WSAEINTR:
            return SHOEBILL_SOCKET_INTERRUPTED;

        case WSAETIMEDOUT:
            return SHOEBILL_SOCKET_TIMEOUT;

        case WSAECONNRESET:
        case WSAECONNABORTED:
            return SHOEBILL_SOCKET_CONNECTION_RESET;

        case WSAECONNREFUSED:
            return SHOEBILL_SOCKET_CONNECTION_REFUSED;

        case WSAENOTCONN:
        case WSAESHUTDOWN:
            return SHOEBILL_SOCKET_NOT_CONNECTED;

        case WSAEADDRINUSE:
            return SHOEBILL_SOCKET_ADDRESS_IN_USE;

        case WSAEACCES:
            return SHOEBILL_SOCKET_PERMISSION;

        case WSAENETUNREACH:
        case WSAEHOSTUNREACH:
            return SHOEBILL_SOCKET_UNREACHABLE;

        case WSAEAFNOSUPPORT:
        case WSAEPROTONOSUPPORT:
        case WSAEOPNOTSUPP:
            return SHOEBILL_SOCKET_UNSUPPORTED;

        case WSAENOBUFS:
            return SHOEBILL_SOCKET_NO_MEMORY;

        default:
            return SHOEBILL_SOCKET_ERROR;
    }

#else

    switch (error) {
        case EAGAIN:
#if EAGAIN != EWOULDBLOCK
        case EWOULDBLOCK:
#endif
        case EINPROGRESS:
        case EALREADY:
            return SHOEBILL_SOCKET_WOULD_BLOCK;

        case EINTR:
            return SHOEBILL_SOCKET_INTERRUPTED;

        case ETIMEDOUT:
            return SHOEBILL_SOCKET_TIMEOUT;

        case ECONNRESET:
        case ECONNABORTED:
        case EPIPE:
            return SHOEBILL_SOCKET_CONNECTION_RESET;

        case ECONNREFUSED:
            return SHOEBILL_SOCKET_CONNECTION_REFUSED;

        case ENOTCONN:
            return SHOEBILL_SOCKET_NOT_CONNECTED;

        case EADDRINUSE:
            return SHOEBILL_SOCKET_ADDRESS_IN_USE;

        case EACCES:
        case EPERM:
            return SHOEBILL_SOCKET_PERMISSION;

        case ENETUNREACH:
        case EHOSTUNREACH:
            return SHOEBILL_SOCKET_UNREACHABLE;

        case EAFNOSUPPORT:
        case EPROTONOSUPPORT:
        case EOPNOTSUPP:
            return SHOEBILL_SOCKET_UNSUPPORTED;

        case ENOMEM:
        case ENOBUFS:
            return SHOEBILL_SOCKET_NO_MEMORY;

        default:
            return SHOEBILL_SOCKET_ERROR;
    }

#endif
}

static int32_t socket_report_native_error(
    int32_t error
)
{
    char message[SHOEBILL_SOCKET_ERROR_CAPACITY];

#if defined(_WIN32)

    DWORD result = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM |
        FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL,
        (DWORD)error,
        0,
        message,
        (DWORD)sizeof(message),
        NULL
    );

    if (result == 0) {
        snprintf(
            message,
            sizeof(message),
            "Winsock error %d",
            error
        );
    }

#else

    const char *description = strerror(error);

    snprintf(
        message,
        sizeof(message),
        "%s",
        description != NULL
            ? description
            : "Unknown socket error"
    );

#endif

    return socket_set_error(
        socket_translate_error(error),
        error,
        message
    );
}

static int32_t socket_report_error(void)
{
    return socket_report_native_error(
        socket_native_error()
    );
}

/* ============================================================
 * Initialization
 * ============================================================ */

int32_t shoebill_socket_initialize(void)
{
    if (socket_initialized) {
        return socket_success();
    }

#if defined(_WIN32)

    WSADATA data;

    int result = WSAStartup(
        MAKEWORD(2, 2),
        &data
    );

    if (result != 0) {
        return socket_report_native_error(result);
    }

#endif

    memset(
        &socket_statistics,
        0,
        sizeof(socket_statistics)
    );

    socket_live_count = 0;
    socket_initialized = true;

    return socket_success();
}

bool shoebill_socket_is_initialized(void)
{
    return socket_initialized;
}

int32_t shoebill_socket_shutdown_library(void)
{
    if (!socket_initialized) {
        return socket_success();
    }

    if (socket_live_count != 0) {
        return socket_set_error(
            SHOEBILL_SOCKET_BUSY,
            0,
            "Socket handles are still active"
        );
    }

#if defined(_WIN32)

    if (WSACleanup() != 0) {
        return socket_report_error();
    }

#endif

    socket_initialized = false;

    return socket_success();
}

static bool socket_require_initialized(void)
{
    if (!socket_initialized) {
        socket_set_error(
            SHOEBILL_SOCKET_NOT_INITIALIZED,
            0,
            "Socket subsystem is not initialized"
        );

        return false;
    }

    return true;
}

/* ============================================================
 * Validation
 * ============================================================ */

static bool socket_handle_valid(
    const ShoebillSocket *handle
)
{
    return handle != NULL &&
           handle->native != NATIVE_INVALID_SOCKET;
}

static bool socket_port_valid(uint32_t port)
{
    return port <= 65535;
}

static bool socket_buffer_valid(
    const void *buffer,
    uint64_t length
)
{
    if (buffer == NULL && length != 0) {
        return false;
    }

    return length <= SIZE_MAX &&
           length <= INT64_MAX;
}

static bool socket_timeout_valid(
    int32_t milliseconds
)
{
    return milliseconds >= -1;
}

static int socket_native_family(
    int32_t family
)
{
    switch (family) {
        case SHOEBILL_SOCKET_FAMILY_ANY:
            return AF_UNSPEC;

        case SHOEBILL_SOCKET_FAMILY_IPV4:
            return AF_INET;

        case SHOEBILL_SOCKET_FAMILY_IPV6:
            return AF_INET6;

#if !defined(_WIN32)
        case SHOEBILL_SOCKET_FAMILY_UNIX:
            return AF_UNIX;
#endif

        default:
            return -1;
    }
}

static int32_t socket_public_family(
    int family
)
{
    switch (family) {
        case AF_INET:
            return SHOEBILL_SOCKET_FAMILY_IPV4;

        case AF_INET6:
            return SHOEBILL_SOCKET_FAMILY_IPV6;

#if !defined(_WIN32)
        case AF_UNIX:
            return SHOEBILL_SOCKET_FAMILY_UNIX;
#endif

        default:
            return SHOEBILL_SOCKET_FAMILY_ANY;
    }
}

static int socket_native_type(int32_t type)
{
    switch (type) {
        case SHOEBILL_SOCKET_TYPE_TCP:
            return SOCK_STREAM;

        case SHOEBILL_SOCKET_TYPE_UDP:
            return SOCK_DGRAM;

        default:
            return -1;
    }
}

/* ============================================================
 * Native socket lifecycle
 * ============================================================ */

static int socket_native_close(
    NativeSocket native
)
{
#if defined(_WIN32)
    return closesocket(native);
#else
    return close(native);
#endif
}

static bool socket_native_prepare(
    NativeSocket native
)
{
#if defined(_WIN32)

    if (!SetHandleInformation(
            (HANDLE)native,
            HANDLE_FLAG_INHERIT,
            0
        )) {

        socket_set_error(
            SHOEBILL_SOCKET_ERROR,
            (int32_t)GetLastError(),
            "Unable to disable socket inheritance"
        );

        return false;
    }

#else

    int flags = fcntl(native, F_GETFD);

    if (flags == -1 ||
        fcntl(
            native,
            F_SETFD,
            flags | FD_CLOEXEC
        ) == -1) {

        socket_report_error();

        return false;
    }

#ifdef SO_NOSIGPIPE

    int enabled = 1;

    if (setsockopt(
            native,
            SOL_SOCKET,
            SO_NOSIGPIPE,
            &enabled,
            sizeof(enabled)
        ) != 0) {

        socket_report_error();

        return false;
    }

#endif
#endif

    return true;
}

static ShoebillSocket *socket_wrap(
    NativeSocket native,
    int32_t family,
    int32_t type
)
{
    ShoebillSocket *handle = calloc(
        1,
        sizeof(*handle)
    );

    if (handle == NULL) {
        socket_native_close(native);

        socket_set_error(
            SHOEBILL_SOCKET_NO_MEMORY,
            0,
            "Unable to allocate socket handle"
        );

        return NULL;
    }

    handle->native = native;
    handle->family = family;
    handle->type = type;
    handle->blocking = true;

    ++socket_live_count;
    ++socket_statistics.created;

    socket_success();

    return handle;
}

/* ============================================================
 * Socket creation
 * ============================================================ */

ShoebillSocket *shoebill_socket_create(
    int32_t family,
    int32_t type
)
{
    if (!socket_require_initialized()) {
        return NULL;
    }

    int native_family =
        socket_native_family(family);

    int native_type =
        socket_native_type(type);

    if (native_family < 0 ||
        native_family == AF_UNSPEC ||
        native_type < 0) {

        socket_invalid("Invalid socket configuration");

        return NULL;
    }

    NativeSocket native = socket(
        native_family,
        native_type,
        0
    );

    if (native == NATIVE_INVALID_SOCKET) {
        socket_report_error();

        return NULL;
    }

    if (!socket_native_prepare(native)) {
        socket_native_close(native);

        return NULL;
    }

    return socket_wrap(
        native,
        family,
        type
    );
}

ShoebillSocket *shoebill_socket_tcp_ipv4(void)
{
    return shoebill_socket_create(
        SHOEBILL_SOCKET_FAMILY_IPV4,
        SHOEBILL_SOCKET_TYPE_TCP
    );
}

ShoebillSocket *shoebill_socket_tcp_ipv6(void)
{
    return shoebill_socket_create(
        SHOEBILL_SOCKET_FAMILY_IPV6,
        SHOEBILL_SOCKET_TYPE_TCP
    );
}

ShoebillSocket *shoebill_socket_udp_ipv4(void)
{
    return shoebill_socket_create(
        SHOEBILL_SOCKET_FAMILY_IPV4,
        SHOEBILL_SOCKET_TYPE_UDP
    );
}

ShoebillSocket *shoebill_socket_udp_ipv6(void)
{
    return shoebill_socket_create(
        SHOEBILL_SOCKET_FAMILY_IPV6,
        SHOEBILL_SOCKET_TYPE_UDP
    );
}

ShoebillSocket *shoebill_socket_unix(void)
{
#if defined(_WIN32)

    socket_unsupported(
        "Unix sockets are not implemented on Windows"
    );

    return NULL;

#else

    return shoebill_socket_create(
        SHOEBILL_SOCKET_FAMILY_UNIX,
        SHOEBILL_SOCKET_TYPE_TCP
    );

#endif
}

/* ============================================================
 * Socket destruction
 * ============================================================ */

int32_t shoebill_socket_close(
    ShoebillSocket *handle
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    NativeSocket native = handle->native;

    handle->native = NATIVE_INVALID_SOCKET;

    int result = socket_native_close(native);

    int32_t error = result != 0
        ? socket_native_error()
        : 0;

    free(handle);

    if (socket_live_count > 0) {
        --socket_live_count;
    }

    ++socket_statistics.closed;

    if (result != 0) {
        return socket_report_native_error(error);
    }

    return socket_success();
}

/* ============================================================
 * Socket properties
 * ============================================================ */

bool shoebill_socket_is_valid(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle);
}

bool shoebill_socket_is_connected(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle) &&
           handle->connected;
}

bool shoebill_socket_is_listening(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle) &&
           handle->listening;
}

bool shoebill_socket_is_bound(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle) &&
           handle->bound;
}

bool shoebill_socket_is_blocking(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle) &&
           handle->blocking;
}

int32_t shoebill_socket_family(
    const ShoebillSocket *handle
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    return handle->family;
}

int32_t shoebill_socket_type(
    const ShoebillSocket *handle
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    return handle->type;
}

uint64_t shoebill_socket_native_handle(
    const ShoebillSocket *handle
)
{
    if (!socket_handle_valid(handle)) {
        socket_invalid("Invalid socket handle");

        return UINT64_MAX;
    }

    return (uint64_t)handle->native;
}

/* ============================================================
 * Blocking mode
 * ============================================================ */

int32_t shoebill_socket_set_blocking(
    ShoebillSocket *handle,
    bool blocking
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

#if defined(_WIN32)

    u_long mode = blocking ? 0 : 1;

    if (ioctlsocket(
            handle->native,
            FIONBIO,
            &mode
        ) != 0) {

        return socket_report_error();
    }

#else

    int flags = fcntl(
        handle->native,
        F_GETFL,
        0
    );

    if (flags < 0) {
        return socket_report_error();
    }

    if (blocking) {
        flags &= ~O_NONBLOCK;
    } else {
        flags |= O_NONBLOCK;
    }

    if (fcntl(
            handle->native,
            F_SETFL,
            flags
        ) < 0) {

        return socket_report_error();
    }

#endif

    handle->blocking = blocking;

    return socket_success();
}

int32_t shoebill_socket_set_nonblocking(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_blocking(
        handle,
        !enabled
    );
}

/* ============================================================
 * DNS resolution
 * ============================================================ */

static struct addrinfo *socket_resolve(
    const char *host,
    uint32_t port,
    int32_t family,
    int32_t type,
    bool passive
)
{
    if (!socket_require_initialized()) {
        return NULL;
    }

    if (!socket_port_valid(port)) {
        socket_invalid("Invalid network port");

        return NULL;
    }

    int native_family =
        socket_native_family(family);

    int native_type =
        socket_native_type(type);

    if (native_family < 0 ||
        native_type < 0 ||
        family == SHOEBILL_SOCKET_FAMILY_UNIX) {

        socket_invalid("Invalid DNS configuration");

        return NULL;
    }

    char service[16];

    snprintf(
        service,
        sizeof(service),
        "%u",
        (unsigned int)port
    );

    struct addrinfo hints;

    memset(&hints, 0, sizeof(hints));

    hints.ai_family = native_family;
    hints.ai_socktype = native_type;
    hints.ai_flags = AI_NUMERICSERV;

    if (passive) {
        hints.ai_flags |= AI_PASSIVE;
    }

    struct addrinfo *result = NULL;

    ++socket_statistics.dns_queries;

    int status = getaddrinfo(
        host,
        service,
        &hints,
        &result
    );

    if (status != 0) {

#if defined(_WIN32)

        const char *message = gai_strerrorA(status);

#else

        const char *message = gai_strerror(status);

#endif

        socket_set_error(
            SHOEBILL_SOCKET_DNS_ERROR,
            status,
            message
        );

        return NULL;
    }

    socket_success();

    return result;
}

int32_t shoebill_socket_resolve_host(
    const char *host,
    int32_t family,
    uint8_t *destination,
    uint64_t capacity
)
{
    if (host == NULL ||
        host[0] == '\0' ||
        destination == NULL ||
        capacity == 0 ||
        capacity > SIZE_MAX) {

        return socket_invalid("Invalid DNS request");
    }

    struct addrinfo *result = socket_resolve(
        host,
        0,
        family,
        SHOEBILL_SOCKET_TYPE_TCP,
        false
    );

    if (result == NULL) {
        return socket_last_status;
    }

    char address[SHOEBILL_SOCKET_HOST_CAPACITY];

    int status = getnameinfo(
        result->ai_addr,
        (NativeSocketLength)result->ai_addrlen,
        address,
        sizeof(address),
        NULL,
        0,
        NI_NUMERICHOST
    );

    freeaddrinfo(result);

    if (status != 0) {
        return socket_set_error(
            SHOEBILL_SOCKET_DNS_ERROR,
            status,
            "Unable to convert resolved address"
        );
    }

    size_t length = strlen(address);

    if (capacity <= length) {
        return socket_set_error(
            SHOEBILL_SOCKET_OVERFLOW,
            0,
            "DNS output buffer is too small"
        );
    }

    memcpy(destination, address, length + 1);

    return socket_success();
}

/* ============================================================
 * IP address validation
 * ============================================================ */

bool shoebill_socket_is_ipv4(
    const char *address
)
{
    if (address == NULL) {
        return false;
    }

    struct in_addr result;

    return inet_pton(
        AF_INET,
        address,
        &result
    ) == 1;
}

bool shoebill_socket_is_ipv6(
    const char *address
)
{
    if (address == NULL) {
        return false;
    }

    struct in6_addr result;

    return inet_pton(
        AF_INET6,
        address,
        &result
    ) == 1;
}

bool shoebill_socket_is_ip(
    const char *address
)
{
    return shoebill_socket_is_ipv4(address) ||
           shoebill_socket_is_ipv6(address);
}

/* ============================================================
 * Socket options
 * ============================================================ */

static bool socket_option_native(
    int32_t option,
    int *level,
    int *name
)
{
    switch (option) {
        case SHOEBILL_SOCKET_OPTION_REUSE_ADDRESS:
            *level = SOL_SOCKET;
            *name = SO_REUSEADDR;
            return true;

        case SHOEBILL_SOCKET_OPTION_KEEPALIVE:
            *level = SOL_SOCKET;
            *name = SO_KEEPALIVE;
            return true;

        case SHOEBILL_SOCKET_OPTION_BROADCAST:
            *level = SOL_SOCKET;
            *name = SO_BROADCAST;
            return true;

        case SHOEBILL_SOCKET_OPTION_NODELAY:
            *level = IPPROTO_TCP;
            *name = TCP_NODELAY;
            return true;

        case SHOEBILL_SOCKET_OPTION_RECEIVE_BUFFER:
            *level = SOL_SOCKET;
            *name = SO_RCVBUF;
            return true;

        case SHOEBILL_SOCKET_OPTION_SEND_BUFFER:
            *level = SOL_SOCKET;
            *name = SO_SNDBUF;
            return true;

        case SHOEBILL_SOCKET_OPTION_IPV6_ONLY:
            *level = IPPROTO_IPV6;
            *name = IPV6_V6ONLY;
            return true;

        default:
            return false;
    }
}

int32_t shoebill_socket_set_option(
    ShoebillSocket *handle,
    int32_t option,
    int32_t value
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    int level;
    int name;

    if (!socket_option_native(
            option,
            &level,
            &name
        )) {

        return socket_invalid("Unknown socket option");
    }

    int native_value = value;

    if (setsockopt(
            handle->native,
            level,
            name,
            (const char *)&native_value,
            sizeof(native_value)
        ) != 0) {

        return socket_report_error();
    }

    return socket_success();
}

int32_t shoebill_socket_get_option(
    ShoebillSocket *handle,
    int32_t option,
    int32_t *output
)
{
    if (!socket_handle_valid(handle) ||
        output == NULL) {

        return socket_invalid("Invalid option request");
    }

    int level;
    int name;

    if (!socket_option_native(
            option,
            &level,
            &name
        )) {

        return socket_invalid("Unknown socket option");
    }

    int value = 0;

    NativeSocketLength length =
        sizeof(value);

    if (getsockopt(
            handle->native,
            level,
            name,
            (char *)&value,
            &length
        ) != 0) {

        return socket_report_error();
    }

    *output = value;

    return socket_success();
}

int32_t shoebill_socket_set_reuse_address(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_REUSE_ADDRESS,
        enabled ? 1 : 0
    );
}

int32_t shoebill_socket_set_keepalive(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_KEEPALIVE,
        enabled ? 1 : 0
    );
}

int32_t shoebill_socket_set_nodelay(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_NODELAY,
        enabled ? 1 : 0
    );
}

int32_t shoebill_socket_set_broadcast(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_BROADCAST,
        enabled ? 1 : 0
    );
}

int32_t shoebill_socket_set_ipv6_only(
    ShoebillSocket *handle,
    bool enabled
)
{
    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_IPV6_ONLY,
        enabled ? 1 : 0
    );
}

int32_t shoebill_socket_set_receive_buffer(
    ShoebillSocket *handle,
    int32_t capacity
)
{
    if (capacity <= 0) {
        return socket_invalid("Invalid buffer capacity");
    }

    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_RECEIVE_BUFFER,
        capacity
    );
}

int32_t shoebill_socket_set_send_buffer(
    ShoebillSocket *handle,
    int32_t capacity
)
{
    if (capacity <= 0) {
        return socket_invalid("Invalid buffer capacity");
    }

    return shoebill_socket_set_option(
        handle,
        SHOEBILL_SOCKET_OPTION_SEND_BUFFER,
        capacity
    );
}

/* ============================================================
 * Socket timeouts
 * ============================================================ */

static int32_t socket_set_timeout(
    ShoebillSocket *handle,
    int option,
    int32_t milliseconds
)
{
    if (!socket_handle_valid(handle) ||
        milliseconds < 0) {

        return socket_invalid("Invalid socket timeout");
    }

#if defined(_WIN32)

    DWORD value = (DWORD)milliseconds;

#else

    struct timeval value;

    value.tv_sec = milliseconds / 1000;
    value.tv_usec = (milliseconds % 1000) * 1000;

#endif

    if (setsockopt(
            handle->native,
            SOL_SOCKET,
            option,
            (const char *)&value,
            sizeof(value)
        ) != 0) {

        return socket_report_error();
    }

    return socket_success();
}

int32_t shoebill_socket_set_receive_timeout(
    ShoebillSocket *handle,
    int32_t milliseconds
)
{
    return socket_set_timeout(
        handle,
        SO_RCVTIMEO,
        milliseconds
    );
}

int32_t shoebill_socket_set_send_timeout(
    ShoebillSocket *handle,
    int32_t milliseconds
)
{
    return socket_set_timeout(
        handle,
        SO_SNDTIMEO,
        milliseconds
    );
}

int32_t shoebill_socket_set_linger(
    ShoebillSocket *handle,
    bool enabled,
    uint32_t seconds
)
{
    if (!socket_handle_valid(handle) ||
        seconds > 65535) {

        return socket_invalid("Invalid linger option");
    }

    struct linger value;

    value.l_onoff = enabled ? 1 : 0;
    value.l_linger = (unsigned short)seconds;

    if (setsockopt(
            handle->native,
            SOL_SOCKET,
            SO_LINGER,
            (const char *)&value,
            sizeof(value)
        ) != 0) {

        return socket_report_error();
    }

    return socket_success();
}

/* ============================================================
 * Polling
 * ============================================================ */

static short socket_native_poll_events(
    uint32_t events
)
{
    short result = 0;

    if (events & SHOEBILL_SOCKET_EVENT_READ) {
        result |= POLLIN;
    }

    if (events & SHOEBILL_SOCKET_EVENT_WRITE) {
        result |= POLLOUT;
    }

    return result;
}

static uint32_t socket_public_poll_events(
    short events
)
{
    uint32_t result = 0;

    if (events & POLLIN) {
        result |= SHOEBILL_SOCKET_EVENT_READ;
    }

    if (events & POLLOUT) {
        result |= SHOEBILL_SOCKET_EVENT_WRITE;
    }

    if (events & POLLERR) {
        result |= SHOEBILL_SOCKET_EVENT_ERROR;
    }

    if (events & POLLHUP) {
        result |= SHOEBILL_SOCKET_EVENT_HANGUP;
    }

    if (events & POLLNVAL) {
        result |= SHOEBILL_SOCKET_EVENT_INVALID;
    }

    return result;
}

int32_t shoebill_socket_poll(
    ShoebillSocketPollEntry *entries,
    uint32_t count,
    int32_t timeout
)
{
    if (!socket_require_initialized()) {
        return socket_last_status;
    }

    if (entries == NULL ||
        count == 0 ||
        count > SHOEBILL_SOCKET_MAX_POLL ||
        !socket_timeout_valid(timeout)) {

        return socket_invalid("Invalid poll request");
    }

#if defined(_WIN32)

    WSAPOLLFD *native = calloc(
        count,
        sizeof(*native)
    );

#else

    struct pollfd *native = calloc(
        count,
        sizeof(*native)
    );

#endif

    if (native == NULL) {
        return socket_set_error(
            SHOEBILL_SOCKET_NO_MEMORY,
            0,
            "Unable to allocate poll descriptors"
        );
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        entries[index].returned_events = 0;

        if (!socket_handle_valid(
                entries[index].socket
            )) {

            free(native);

            return socket_invalid(
                "Invalid socket in poll request"
            );
        }

        native[index].fd =
            entries[index].socket->native;

        native[index].events =
            socket_native_poll_events(
                entries[index].events
            );
    }

    ++socket_statistics.poll_calls;

#if defined(_WIN32)

    int result = WSAPoll(
        native,
        count,
        timeout
    );

#else

    int result = poll(
        native,
        (nfds_t)count,
        timeout
    );

#endif

    if (result < 0) {
        int32_t error = socket_native_error();

        free(native);

        return socket_report_native_error(error);
    }

    for (uint32_t index = 0;
         index < count;
         ++index) {

        entries[index].returned_events =
            socket_public_poll_events(
                native[index].revents
            );
    }

    free(native);

    socket_success();

    return result;
}

int32_t shoebill_socket_wait(
    ShoebillSocket *handle,
    uint32_t events,
    int32_t timeout
)
{
    ShoebillSocketPollEntry entry;

    entry.socket = handle;
    entry.events = events;
    entry.returned_events = 0;

    int32_t result = shoebill_socket_poll(
        &entry,
        1,
        timeout
    );

    if (result < 0) {
        return result;
    }

    if (result == 0) {
        return socket_set_error(
            SHOEBILL_SOCKET_TIMEOUT,
            0,
            "Socket wait timed out"
        );
    }

    return (int32_t)entry.returned_events;
}

int32_t shoebill_socket_wait_readable(
    ShoebillSocket *handle,
    int32_t timeout
)
{
    return shoebill_socket_wait(
        handle,
        SHOEBILL_SOCKET_EVENT_READ,
        timeout
    );
}

int32_t shoebill_socket_wait_writable(
    ShoebillSocket *handle,
    int32_t timeout
)
{
    return shoebill_socket_wait(
        handle,
        SHOEBILL_SOCKET_EVENT_WRITE,
        timeout
    );
}

/* ============================================================
 * Pending socket error
 * ============================================================ */

int32_t shoebill_socket_pending_error(
    ShoebillSocket *handle,
    int32_t *output
)
{
    if (!socket_handle_valid(handle) ||
        output == NULL) {

        return socket_invalid(
            "Invalid pending error request"
        );
    }

    int value = 0;

    NativeSocketLength length =
        sizeof(value);

    if (getsockopt(
            handle->native,
            SOL_SOCKET,
            SO_ERROR,
            (char *)&value,
            &length
        ) != 0) {

        return socket_report_error();
    }

    *output = value;

    return socket_success();
}

/* ============================================================
 * Connection
 * ============================================================ */

static int32_t socket_connect_address(
    ShoebillSocket *handle,
    const struct sockaddr *address,
    NativeSocketLength length
)
{
    if (connect(
            handle->native,
            address,
            length
        ) != 0) {

        return socket_report_error();
    }

    handle->connected = true;
    handle->bound = true;

    ++socket_statistics.connected;

    return socket_success();
}

int32_t shoebill_socket_connect(
    ShoebillSocket *handle,
    const char *host,
    uint32_t port
)
{
    if (!socket_handle_valid(handle) ||
        host == NULL ||
        host[0] == '\0' ||
        port == 0 ||
        !socket_port_valid(port)) {

        return socket_invalid("Invalid connection request");
    }

    if (handle->connected || handle->listening) {
        return socket_invalid(
            "Socket is already connected or listening"
        );
    }

    struct addrinfo *result = socket_resolve(
        host,
        port,
        handle->family,
        handle->type,
        false
    );

    if (result == NULL) {
        return socket_last_status;
    }

    int32_t status = socket_connect_address(
        handle,
        result->ai_addr,
        (NativeSocketLength)result->ai_addrlen
    );

    freeaddrinfo(result);

    return status;
}

int32_t shoebill_socket_finish_connect(
    ShoebillSocket *handle,
    int32_t timeout
)
{
    if (!socket_handle_valid(handle) ||
        !socket_timeout_valid(timeout)) {

        return socket_invalid("Invalid connection request");
    }

    if (handle->connected) {
        return socket_success();
    }

    int32_t events =
        shoebill_socket_wait_writable(
            handle,
            timeout
        );

    if (events < 0) {
        return events;
    }

    int32_t error = 0;

    int32_t status =
        shoebill_socket_pending_error(
            handle,
            &error
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    if (error != 0) {
        return socket_report_native_error(error);
    }

    struct sockaddr_storage peer;

    NativeSocketLength length =
        sizeof(peer);

    if (getpeername(
            handle->native,
            (struct sockaddr *)&peer,
            &length
        ) != 0) {

        return socket_report_error();
    }

    handle->connected = true;
    handle->bound = true;

    ++socket_statistics.connected;

    return socket_success();
}

int32_t shoebill_socket_connect_timeout(
    ShoebillSocket *handle,
    const char *host,
    uint32_t port,
    int32_t timeout
)
{
    if (!socket_handle_valid(handle) ||
        !socket_timeout_valid(timeout)) {

        return socket_invalid("Invalid connection timeout");
    }

    bool previous_mode = handle->blocking;

    int32_t status =
        shoebill_socket_set_blocking(
            handle,
            false
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    status = shoebill_socket_connect(
        handle,
        host,
        port
    );

    if (status == SHOEBILL_SOCKET_WOULD_BLOCK) {
        status = shoebill_socket_finish_connect(
            handle,
            timeout
        );
    }

    int32_t saved_native =
        socket_last_native_error;

    char saved_message[
        SHOEBILL_SOCKET_ERROR_CAPACITY
    ];

    memcpy(
        saved_message,
        socket_last_error,
        sizeof(saved_message)
    );

    int32_t restore =
        shoebill_socket_set_blocking(
            handle,
            previous_mode
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return socket_set_error(
            status,
            saved_native,
            saved_message
        );
    }

    return restore;
}

/* ============================================================
 * TCP client convenience
 *
 * Tries resolved IPv4 and IPv6 addresses with separate sockets.
 * Timeout applies to each connection attempt, not DNS lookup.
 * ============================================================ */

ShoebillSocket *shoebill_socket_tcp_client(
    const char *host,
    uint32_t port,
    int32_t timeout
)
{
    if (host == NULL ||
        host[0] == '\0' ||
        port == 0 ||
        !socket_port_valid(port) ||
        !socket_timeout_valid(timeout)) {

        socket_invalid("Invalid TCP client request");

        return NULL;
    }

    struct addrinfo *addresses = socket_resolve(
        host,
        port,
        SHOEBILL_SOCKET_FAMILY_ANY,
        SHOEBILL_SOCKET_TYPE_TCP,
        false
    );

    if (addresses == NULL) {
        return NULL;
    }

    int32_t last_status =
        SHOEBILL_SOCKET_ERROR;

    int32_t last_native = 0;

    char last_message[
        SHOEBILL_SOCKET_ERROR_CAPACITY
    ] = "Unable to connect";

    for (struct addrinfo *entry = addresses;
         entry != NULL;
         entry = entry->ai_next) {

        int32_t family =
            socket_public_family(entry->ai_family);

        if (family == SHOEBILL_SOCKET_FAMILY_ANY) {
            continue;
        }

        ShoebillSocket *handle =
            shoebill_socket_create(
                family,
                SHOEBILL_SOCKET_TYPE_TCP
            );

        if (handle == NULL) {
            last_status = socket_last_status;
            last_native = socket_last_native_error;

            memcpy(
                last_message,
                socket_last_error,
                sizeof(last_message)
            );

            continue;
        }

        int32_t status =
            shoebill_socket_set_blocking(
                handle,
                false
            );

        if (status == SHOEBILL_SOCKET_OK) {
            status = socket_connect_address(
                handle,
                entry->ai_addr,
                (NativeSocketLength)entry->ai_addrlen
            );
        }

        if (status == SHOEBILL_SOCKET_WOULD_BLOCK) {
            status = shoebill_socket_finish_connect(
                handle,
                timeout
            );
        }

        if (status == SHOEBILL_SOCKET_OK) {
            status = shoebill_socket_set_blocking(
                handle,
                true
            );
        }

        if (status == SHOEBILL_SOCKET_OK) {
            freeaddrinfo(addresses);

            socket_success();

            return handle;
        }

        last_status = status;
        last_native = socket_last_native_error;

        memcpy(
            last_message,
            socket_last_error,
            sizeof(last_message)
        );

        shoebill_socket_close(handle);
    }

    freeaddrinfo(addresses);

    socket_set_error(
        last_status,
        last_native,
        last_message
    );

    return NULL;
}

/* ============================================================
 * Bind
 * ============================================================ */

int32_t shoebill_socket_bind(
    ShoebillSocket *handle,
    const char *host,
    uint32_t port
)
{
    if (!socket_handle_valid(handle) ||
        !socket_port_valid(port)) {

        return socket_invalid("Invalid bind request");
    }

    struct addrinfo *result = socket_resolve(
        host,
        port,
        handle->family,
        handle->type,
        true
    );

    if (result == NULL) {
        return socket_last_status;
    }

    int status = bind(
        handle->native,
        result->ai_addr,
        (NativeSocketLength)result->ai_addrlen
    );

    int32_t error = status != 0
        ? socket_native_error()
        : 0;

    freeaddrinfo(result);

    if (status != 0) {
        return socket_report_native_error(error);
    }

    handle->bound = true;

    return socket_success();
}

int32_t shoebill_socket_bind_loopback(
    ShoebillSocket *handle,
    uint32_t port
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    if (handle->family ==
        SHOEBILL_SOCKET_FAMILY_IPV4) {

        return shoebill_socket_bind(
            handle,
            "127.0.0.1",
            port
        );
    }

    if (handle->family ==
        SHOEBILL_SOCKET_FAMILY_IPV6) {

        return shoebill_socket_bind(
            handle,
            "::1",
            port
        );
    }

    return socket_invalid("Invalid loopback family");
}

int32_t shoebill_socket_bind_any(
    ShoebillSocket *handle,
    uint32_t port
)
{
    return shoebill_socket_bind(
        handle,
        NULL,
        port
    );
}

/* ============================================================
 * Listen
 * ============================================================ */

int32_t shoebill_socket_listen(
    ShoebillSocket *handle,
    int32_t backlog
)
{
    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_TCP ||
        backlog <= 0) {

        return socket_invalid("Invalid listen request");
    }

    if (listen(
            handle->native,
            backlog
        ) != 0) {

        return socket_report_error();
    }

    handle->listening = true;
    handle->bound = true;

    return socket_success();
}

ShoebillSocket *shoebill_socket_tcp_server(
    uint32_t port,
    int32_t family,
    bool loopback_only
)
{
    ShoebillSocket *handle =
        shoebill_socket_create(
            family,
            SHOEBILL_SOCKET_TYPE_TCP
        );

    if (handle == NULL) {
        return NULL;
    }

    int32_t status = SHOEBILL_SOCKET_OK;

#if !defined(_WIN32)

    status = shoebill_socket_set_reuse_address(
        handle,
        true
    );

#endif

    if (status == SHOEBILL_SOCKET_OK) {
        status = loopback_only
            ? shoebill_socket_bind_loopback(
                handle,
                port
            )
            : shoebill_socket_bind_any(
                handle,
                port
            );
    }

    if (status == SHOEBILL_SOCKET_OK) {
        status = shoebill_socket_listen(
            handle,
            SHOEBILL_SOCKET_DEFAULT_BACKLOG
        );
    }

    if (status != SHOEBILL_SOCKET_OK) {
        int32_t native = socket_last_native_error;

        char message[
            SHOEBILL_SOCKET_ERROR_CAPACITY
        ];

        memcpy(
            message,
            socket_last_error,
            sizeof(message)
        );

        shoebill_socket_close(handle);

        socket_set_error(
            status,
            native,
            message
        );

        return NULL;
    }

    return handle;
}

/* ============================================================
 * Accept
 * ============================================================ */

ShoebillSocket *shoebill_socket_accept(
    ShoebillSocket *server
)
{
    if (!socket_handle_valid(server) ||
        !server->listening) {

        socket_invalid("Invalid listening socket");

        return NULL;
    }

    struct sockaddr_storage address;

    NativeSocketLength length =
        sizeof(address);

    NativeSocket native = accept(
        server->native,
        (struct sockaddr *)&address,
        &length
    );

    if (native == NATIVE_INVALID_SOCKET) {
        socket_report_error();

        return NULL;
    }

    if (!socket_native_prepare(native)) {
        socket_native_close(native);

        return NULL;
    }

    ShoebillSocket *client = socket_wrap(
        native,
        socket_public_family(address.ss_family),
        SHOEBILL_SOCKET_TYPE_TCP
    );

    if (client == NULL) {
        return NULL;
    }

    int32_t status =
        shoebill_socket_set_blocking(
            client,
            server->blocking
        );

    if (status != SHOEBILL_SOCKET_OK) {
        int32_t error = socket_last_native_error;

        char message[
            SHOEBILL_SOCKET_ERROR_CAPACITY
        ];

        memcpy(
            message,
            socket_last_error,
            sizeof(message)
        );

        shoebill_socket_close(client);

        socket_set_error(
            status,
            error,
            message
        );

        return NULL;
    }

    client->connected = true;
    client->bound = true;

    ++socket_statistics.accepted;

    return client;
}

/* ============================================================
 * Send
 * ============================================================ */

static int socket_send_flags(void)
{
#ifdef MSG_NOSIGNAL
    return MSG_NOSIGNAL;
#else
    return 0;
#endif
}

int64_t shoebill_socket_send(
    ShoebillSocket *handle,
    const uint8_t *buffer,
    uint64_t length
)
{
    if (!socket_handle_valid(handle) ||
        !socket_buffer_valid(buffer, length)) {

        return socket_invalid("Invalid send request");
    }

    if (length == 0) {
        socket_success();

        return 0;
    }

    int chunk = length > INT_MAX
        ? INT_MAX
        : (int)length;

    ++socket_statistics.send_calls;

#if defined(_WIN32)

    int result = send(
        handle->native,
        (const char *)buffer,
        chunk,
        0
    );

#else

    ssize_t result = send(
        handle->native,
        buffer,
        (size_t)chunk,
        socket_send_flags()
    );

#endif

    if (result < 0) {
        return socket_report_error();
    }

    handle->bytes_sent += (uint64_t)result;

    socket_statistics.bytes_sent +=
        (uint64_t)result;

    socket_success();

    return (int64_t)result;
}

int32_t shoebill_socket_send_all(
    ShoebillSocket *handle,
    const uint8_t *buffer,
    uint64_t length,
    uint64_t *transferred
)
{
    if (transferred == NULL) {
        return socket_invalid("Missing transfer output");
    }

    *transferred = 0;

    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_TCP ||
        !socket_buffer_valid(buffer, length)) {

        return socket_invalid("Invalid stream transfer");
    }

    while (*transferred < length) {
        int64_t result = shoebill_socket_send(
            handle,
            buffer + (size_t)*transferred,
            length - *transferred
        );

        if (result == SHOEBILL_SOCKET_INTERRUPTED) {
            continue;
        }

        if (result < 0) {
            return (int32_t)result;
        }

        if (result == 0) {
            return socket_set_error(
                SHOEBILL_SOCKET_ERROR,
                0,
                "Socket send made no progress"
            );
        }

        *transferred += (uint64_t)result;
    }

    return socket_success();
}

int32_t shoebill_socket_send_byte(
    ShoebillSocket *handle,
    uint8_t value
)
{
    int64_t result = shoebill_socket_send(
        handle,
        &value,
        1
    );

    if (result < 0) {
        return (int32_t)result;
    }

    return result == 1
        ? socket_success()
        : socket_set_error(
            SHOEBILL_SOCKET_ERROR,
            0,
            "Incomplete byte transmission"
        );
}

int32_t shoebill_socket_send_string(
    ShoebillSocket *handle,
    const char *text,
    uint64_t *transferred
)
{
    if (text == NULL) {
        return socket_invalid("Invalid string");
    }

    return shoebill_socket_send_all(
        handle,
        (const uint8_t *)text,
        strlen(text),
        transferred
    );
}

/* ============================================================
 * Receive
 * ============================================================ */

static int64_t socket_receive_internal(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity,
    int flags
)
{
    if (!socket_handle_valid(handle) ||
        !socket_buffer_valid(buffer, capacity)) {

        return socket_invalid("Invalid receive request");
    }

    if (capacity == 0) {
        socket_success();

        return 0;
    }

    int chunk = capacity > INT_MAX
        ? INT_MAX
        : (int)capacity;

    ++socket_statistics.receive_calls;

#if defined(_WIN32)

    int result = recv(
        handle->native,
        (char *)buffer,
        chunk,
        flags
    );

#else

    ssize_t result = recv(
        handle->native,
        buffer,
        (size_t)chunk,
        flags
    );

#endif

    if (result < 0) {
        return socket_report_error();
    }

    if ((flags & MSG_PEEK) == 0) {
        handle->bytes_received +=
            (uint64_t)result;

        socket_statistics.bytes_received +=
            (uint64_t)result;
    }

    if (result == 0 &&
        handle->type == SHOEBILL_SOCKET_TYPE_TCP) {

        socket_set_error(
            SHOEBILL_SOCKET_EOF,
            0,
            "Peer closed its sending stream"
        );

        return 0;
    }

    socket_success();

    return (int64_t)result;
}

int64_t shoebill_socket_receive(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity
)
{
    return socket_receive_internal(
        handle,
        buffer,
        capacity,
        0
    );
}

int64_t shoebill_socket_peek(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity
)
{
    return socket_receive_internal(
        handle,
        buffer,
        capacity,
        MSG_PEEK
    );
}

int32_t shoebill_socket_receive_exact(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t length,
    uint64_t *transferred
)
{
    if (transferred == NULL) {
        return socket_invalid("Missing transfer output");
    }

    *transferred = 0;

    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_TCP ||
        !socket_buffer_valid(buffer, length)) {

        return socket_invalid("Invalid stream transfer");
    }

    while (*transferred < length) {
        int64_t result =
            shoebill_socket_receive(
                handle,
                buffer + (size_t)*transferred,
                length - *transferred
            );

        if (result == SHOEBILL_SOCKET_INTERRUPTED) {
            continue;
        }

        if (result < 0) {
            return (int32_t)result;
        }

        if (result == 0) {
            return SHOEBILL_SOCKET_EOF;
        }

        *transferred += (uint64_t)result;
    }

    return socket_success();
}

int32_t shoebill_socket_receive_byte(
    ShoebillSocket *handle,
    uint8_t *output
)
{
    if (output == NULL ||
        !socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_TCP) {

        return socket_invalid("Invalid byte request");
    }

    int64_t result = shoebill_socket_receive(
        handle,
        output,
        1
    );

    if (result < 0) {
        return (int32_t)result;
    }

    return result == 0
        ? SHOEBILL_SOCKET_EOF
        : socket_success();
}

/* ============================================================
 * Receive until delimiter
 *
 * The delimiter is included in the output.
 * ============================================================ */

int32_t shoebill_socket_receive_until(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity,
    uint8_t delimiter,
    uint64_t *transferred
)
{
    if (transferred == NULL) {
        return socket_invalid("Missing transfer output");
    }

    *transferred = 0;

    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_TCP ||
        !socket_buffer_valid(buffer, capacity)) {

        return socket_invalid("Invalid delimiter request");
    }

    while (*transferred < capacity) {
        uint8_t value = 0;

        int32_t status =
            shoebill_socket_receive_byte(
                handle,
                &value
            );

        if (status == SHOEBILL_SOCKET_INTERRUPTED) {
            continue;
        }

        if (status != SHOEBILL_SOCKET_OK) {
            return status;
        }

        buffer[(size_t)*transferred] = value;

        ++*transferred;

        if (value == delimiter) {
            return socket_success();
        }
    }

    return socket_set_error(
        SHOEBILL_SOCKET_OVERFLOW,
        0,
        "Delimiter was not found within buffer capacity"
    );
}

int32_t shoebill_socket_receive_line(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity,
    uint64_t *transferred
)
{
    return shoebill_socket_receive_until(
        handle,
        buffer,
        capacity,
        '\n',
        transferred
    );
}

/* ============================================================
 * Address formatting
 * ============================================================ */

static int32_t socket_format_endpoint(
    const struct sockaddr *address,
    NativeSocketLength length,
    ShoebillSocketEndpoint *output
)
{
    if (address == NULL || output == NULL) {
        return socket_invalid("Invalid endpoint");
    }

    memset(output, 0, sizeof(*output));

    output->family =
        socket_public_family(address->sa_family);

#if !defined(_WIN32)

    if (address->sa_family == AF_UNIX) {
        const struct sockaddr_un *unix_address =
            (const struct sockaddr_un *)address;

        size_t offset =
            offsetof(struct sockaddr_un, sun_path);

        if ((size_t)length > offset) {
            size_t available =
                (size_t)length - offset;

            if (available >
                sizeof(unix_address->sun_path)) {

                available =
                    sizeof(unix_address->sun_path);
            }

            memcpy(
                output->host,
                unix_address->sun_path,
                available
            );

            output->host[available] = '\0';
        }

        return socket_success();
    }

#endif

    int status = getnameinfo(
        address,
        length,
        output->host,
        sizeof(output->host),
        output->service,
        sizeof(output->service),
        NI_NUMERICHOST | NI_NUMERICSERV
    );

    if (status != 0) {
        return socket_set_error(
            SHOEBILL_SOCKET_DNS_ERROR,
            status,
            "Unable to format network endpoint"
        );
    }

    output->port = (uint32_t)strtoul(
        output->service,
        NULL,
        10
    );

    return socket_success();
}

/* ============================================================
 * Local and remote endpoints
 * ============================================================ */

int32_t shoebill_socket_local_endpoint(
    ShoebillSocket *handle,
    ShoebillSocketEndpoint *output
)
{
    if (!socket_handle_valid(handle) ||
        output == NULL) {

        return socket_invalid("Invalid local endpoint");
    }

    struct sockaddr_storage address;

    NativeSocketLength length =
        sizeof(address);

    if (getsockname(
            handle->native,
            (struct sockaddr *)&address,
            &length
        ) != 0) {

        return socket_report_error();
    }

    return socket_format_endpoint(
        (struct sockaddr *)&address,
        length,
        output
    );
}

int32_t shoebill_socket_remote_endpoint(
    ShoebillSocket *handle,
    ShoebillSocketEndpoint *output
)
{
    if (!socket_handle_valid(handle) ||
        output == NULL) {

        return socket_invalid("Invalid remote endpoint");
    }

    struct sockaddr_storage address;

    NativeSocketLength length =
        sizeof(address);

    if (getpeername(
            handle->native,
            (struct sockaddr *)&address,
            &length
        ) != 0) {

        return socket_report_error();
    }

    return socket_format_endpoint(
        (struct sockaddr *)&address,
        length,
        output
    );
}

int32_t shoebill_socket_local_port(
    ShoebillSocket *handle
)
{
    ShoebillSocketEndpoint endpoint;

    int32_t status =
        shoebill_socket_local_endpoint(
            handle,
            &endpoint
        );

    return status == SHOEBILL_SOCKET_OK
        ? (int32_t)endpoint.port
        : status;
}

int32_t shoebill_socket_remote_port(
    ShoebillSocket *handle
)
{
    ShoebillSocketEndpoint endpoint;

    int32_t status =
        shoebill_socket_remote_endpoint(
            handle,
            &endpoint
        );

    return status == SHOEBILL_SOCKET_OK
        ? (int32_t)endpoint.port
        : status;
}

/* ============================================================
 * UDP transmission
 * ============================================================ */

int64_t shoebill_socket_send_to(
    ShoebillSocket *handle,
    const char *host,
    uint32_t port,
    const uint8_t *buffer,
    uint64_t length
)
{
    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_UDP ||
        host == NULL ||
        port == 0 ||
        !socket_port_valid(port) ||
        !socket_buffer_valid(buffer, length) ||
        length > INT_MAX) {

        return socket_invalid("Invalid UDP send request");
    }

    struct addrinfo *address = socket_resolve(
        host,
        port,
        handle->family,
        SHOEBILL_SOCKET_TYPE_UDP,
        false
    );

    if (address == NULL) {
        return socket_last_status;
    }

    static const uint8_t empty = 0;

    if (buffer == NULL) {
        buffer = &empty;
    }

    ++socket_statistics.send_calls;

#if defined(_WIN32)

    int result = sendto(
        handle->native,
        (const char *)buffer,
        (int)length,
        0,
        address->ai_addr,
        (NativeSocketLength)address->ai_addrlen
    );

#else

    ssize_t result = sendto(
        handle->native,
        buffer,
        (size_t)length,
        socket_send_flags(),
        address->ai_addr,
        (NativeSocketLength)address->ai_addrlen
    );

#endif

    int32_t error = result < 0
        ? socket_native_error()
        : 0;

    freeaddrinfo(address);

    if (result < 0) {
        return socket_report_native_error(error);
    }

    handle->bound = true;

    handle->bytes_sent += (uint64_t)result;

    socket_statistics.bytes_sent +=
        (uint64_t)result;

    socket_success();

    return (int64_t)result;
}

int64_t shoebill_socket_receive_from(
    ShoebillSocket *handle,
    uint8_t *buffer,
    uint64_t capacity,
    ShoebillSocketEndpoint *sender
)
{
    if (!socket_handle_valid(handle) ||
        handle->type != SHOEBILL_SOCKET_TYPE_UDP ||
        !socket_buffer_valid(buffer, capacity) ||
        capacity == 0 ||
        capacity > INT_MAX) {

        return socket_invalid(
            "Invalid UDP receive request"
        );
    }

    struct sockaddr_storage address;

    NativeSocketLength length =
        sizeof(address);

    ++socket_statistics.receive_calls;

#if defined(_WIN32)

    int result = recvfrom(
        handle->native,
        (char *)buffer,
        (int)capacity,
        0,
        (struct sockaddr *)&address,
        &length
    );

#else

    ssize_t result = recvfrom(
        handle->native,
        buffer,
        (size_t)capacity,
        0,
        (struct sockaddr *)&address,
        &length
    );

#endif

    if (result < 0) {
        return socket_report_error();
    }

    handle->bytes_received +=
        (uint64_t)result;

    socket_statistics.bytes_received +=
        (uint64_t)result;

    if (sender != NULL) {
        int32_t status = socket_format_endpoint(
            (struct sockaddr *)&address,
            length,
            sender
        );

        if (status != SHOEBILL_SOCKET_OK) {
            return status;
        }
    }

    socket_success();

    return (int64_t)result;
}

/* ============================================================
 * Unix domain sockets
 * ============================================================ */

#if !defined(_WIN32)

static bool socket_unix_address(
    const char *path,
    struct sockaddr_un *address,
    NativeSocketLength *length
)
{
    if (path == NULL ||
        path[0] == '\0' ||
        address == NULL ||
        length == NULL) {

        socket_invalid("Invalid Unix socket path");

        return false;
    }

    size_t path_length = strlen(path);

    if (path_length >= sizeof(address->sun_path)) {
        socket_set_error(
            SHOEBILL_SOCKET_OVERFLOW,
            0,
            "Unix socket path is too long"
        );

        return false;
    }

    memset(address, 0, sizeof(*address));

    address->sun_family = AF_UNIX;

    memcpy(
        address->sun_path,
        path,
        path_length + 1
    );

    *length = (NativeSocketLength)(
        offsetof(struct sockaddr_un, sun_path) +
        path_length + 1
    );

#if defined(__APPLE__) || defined(__FreeBSD__)
    address->sun_len = (uint8_t)*length;
#endif

    return true;
}

#endif

int32_t shoebill_socket_unix_bind(
    ShoebillSocket *handle,
    const char *path
)
{
#if defined(_WIN32)

    (void)handle;
    (void)path;

    return socket_unsupported(
        "Unix sockets are not implemented on Windows"
    );

#else

    if (!socket_handle_valid(handle) ||
        handle->family != SHOEBILL_SOCKET_FAMILY_UNIX) {

        return socket_invalid("Invalid Unix socket");
    }

    struct sockaddr_un address;
    NativeSocketLength length;

    if (!socket_unix_address(
            path,
            &address,
            &length
        )) {

        return socket_last_status;
    }

    if (bind(
            handle->native,
            (struct sockaddr *)&address,
            length
        ) != 0) {

        return socket_report_error();
    }

    handle->bound = true;

    return socket_success();

#endif
}

int32_t shoebill_socket_unix_connect(
    ShoebillSocket *handle,
    const char *path
)
{
#if defined(_WIN32)

    (void)handle;
    (void)path;

    return socket_unsupported(
        "Unix sockets are not implemented on Windows"
    );

#else

    if (!socket_handle_valid(handle) ||
        handle->family != SHOEBILL_SOCKET_FAMILY_UNIX) {

        return socket_invalid("Invalid Unix socket");
    }

    struct sockaddr_un address;
    NativeSocketLength length;

    if (!socket_unix_address(
            path,
            &address,
            &length
        )) {

        return socket_last_status;
    }

    return socket_connect_address(
        handle,
        (struct sockaddr *)&address,
        length
    );

#endif
}

/* ============================================================
 * Local socket pair
 * ============================================================ */

int32_t shoebill_socket_pair(
    ShoebillSocket **first,
    ShoebillSocket **second
)
{
    if (first == NULL ||
        second == NULL ||
        first == second) {

        return socket_invalid("Invalid socket pair output");
    }

    *first = NULL;
    *second = NULL;

    if (!socket_require_initialized()) {
        return socket_last_status;
    }

#if defined(_WIN32)

    return socket_unsupported(
        "Native socketpair is unavailable on Windows"
    );

#else

    int descriptors[2];

    if (socketpair(
            AF_UNIX,
            SOCK_STREAM,
            0,
            descriptors
        ) != 0) {

        return socket_report_error();
    }

    if (!socket_native_prepare(descriptors[0]) ||
        !socket_native_prepare(descriptors[1])) {

        socket_native_close(descriptors[0]);
        socket_native_close(descriptors[1]);

        return socket_last_status;
    }

    *first = socket_wrap(
        descriptors[0],
        SHOEBILL_SOCKET_FAMILY_UNIX,
        SHOEBILL_SOCKET_TYPE_TCP
    );

    if (*first == NULL) {
        socket_native_close(descriptors[1]);

        return socket_last_status;
    }

    *second = socket_wrap(
        descriptors[1],
        SHOEBILL_SOCKET_FAMILY_UNIX,
        SHOEBILL_SOCKET_TYPE_TCP
    );

    if (*second == NULL) {
        shoebill_socket_close(*first);

        *first = NULL;

        return socket_set_error(
            SHOEBILL_SOCKET_NO_MEMORY,
            0,
            "Unable to allocate socket pair"
        );
    }

    (*first)->connected = true;
    (*second)->connected = true;

    (*first)->bound = true;
    (*second)->bound = true;

    return socket_success();

#endif
}

/* ============================================================
 * Shutdown
 * ============================================================ */

int32_t shoebill_socket_shutdown(
    ShoebillSocket *handle,
    int32_t mode
)
{
    if (!socket_handle_valid(handle)) {
        return socket_invalid("Invalid socket handle");
    }

    int native_mode;

    switch (mode) {
        case SHOEBILL_SOCKET_SHUTDOWN_READ:

#if defined(_WIN32)
            native_mode = SD_RECEIVE;
#else
            native_mode = SHUT_RD;
#endif

            break;

        case SHOEBILL_SOCKET_SHUTDOWN_WRITE:

#if defined(_WIN32)
            native_mode = SD_SEND;
#else
            native_mode = SHUT_WR;
#endif

            break;

        case SHOEBILL_SOCKET_SHUTDOWN_BOTH:

#if defined(_WIN32)
            native_mode = SD_BOTH;
#else
            native_mode = SHUT_RDWR;
#endif

            break;

        default:
            return socket_invalid("Invalid shutdown mode");
    }

    if (shutdown(
            handle->native,
            native_mode
        ) != 0) {

        return socket_report_error();
    }

    if (mode == SHOEBILL_SOCKET_SHUTDOWN_BOTH) {
        handle->connected = false;
    }

    return socket_success();
}

int32_t shoebill_socket_shutdown_read(
    ShoebillSocket *handle
)
{
    return shoebill_socket_shutdown(
        handle,
        SHOEBILL_SOCKET_SHUTDOWN_READ
    );
}

int32_t shoebill_socket_shutdown_write(
    ShoebillSocket *handle
)
{
    return shoebill_socket_shutdown(
        handle,
        SHOEBILL_SOCKET_SHUTDOWN_WRITE
    );
}

int32_t shoebill_socket_shutdown_both(
    ShoebillSocket *handle
)
{
    return shoebill_socket_shutdown(
        handle,
        SHOEBILL_SOCKET_SHUTDOWN_BOTH
    );
}

/* ============================================================
 * Network byte order
 * ============================================================ */

uint16_t shoebill_socket_host_to_network_u16(
    uint16_t value
)
{
    return htons(value);
}

uint32_t shoebill_socket_host_to_network_u32(
    uint32_t value
)
{
    return htonl(value);
}

uint16_t shoebill_socket_network_to_host_u16(
    uint16_t value
)
{
    return ntohs(value);
}

uint32_t shoebill_socket_network_to_host_u32(
    uint32_t value
)
{
    return ntohl(value);
}

void shoebill_socket_encode_u64(
    uint64_t value,
    uint8_t output[8]
)
{
    if (output == NULL) {
        return;
    }

    for (uint32_t index = 0;
         index < 8;
         ++index) {

        output[index] = (uint8_t)(
            value >> ((7 - index) * 8)
        );
    }
}

uint64_t shoebill_socket_decode_u64(
    const uint8_t input[8]
)
{
    if (input == NULL) {
        return 0;
    }

    uint64_t value = 0;

    for (uint32_t index = 0;
         index < 8;
         ++index) {

        value = (value << 8) | input[index];
    }

    return value;
}

/* ============================================================
 * Binary stream transmission
 * ============================================================ */

int32_t shoebill_socket_send_u16(
    ShoebillSocket *handle,
    uint16_t value
)
{
    uint8_t buffer[2];

    buffer[0] = (uint8_t)(value >> 8);
    buffer[1] = (uint8_t)value;

    uint64_t transferred;

    return shoebill_socket_send_all(
        handle,
        buffer,
        sizeof(buffer),
        &transferred
    );
}

int32_t shoebill_socket_send_u32(
    ShoebillSocket *handle,
    uint32_t value
)
{
    uint8_t buffer[4];

    buffer[0] = (uint8_t)(value >> 24);
    buffer[1] = (uint8_t)(value >> 16);
    buffer[2] = (uint8_t)(value >> 8);
    buffer[3] = (uint8_t)value;

    uint64_t transferred;

    return shoebill_socket_send_all(
        handle,
        buffer,
        sizeof(buffer),
        &transferred
    );
}

int32_t shoebill_socket_send_u64(
    ShoebillSocket *handle,
    uint64_t value
)
{
    uint8_t buffer[8];

    shoebill_socket_encode_u64(
        value,
        buffer
    );

    uint64_t transferred;

    return shoebill_socket_send_all(
        handle,
        buffer,
        sizeof(buffer),
        &transferred
    );
}

int32_t shoebill_socket_receive_u16(
    ShoebillSocket *handle,
    uint16_t *output
)
{
    if (output == NULL) {
        return socket_invalid("Missing integer output");
    }

    uint8_t buffer[2];
    uint64_t transferred;

    int32_t status =
        shoebill_socket_receive_exact(
            handle,
            buffer,
            sizeof(buffer),
            &transferred
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    *output =
        ((uint16_t)buffer[0] << 8) |
        (uint16_t)buffer[1];

    return socket_success();
}

int32_t shoebill_socket_receive_u32(
    ShoebillSocket *handle,
    uint32_t *output
)
{
    if (output == NULL) {
        return socket_invalid("Missing integer output");
    }

    uint8_t buffer[4];
    uint64_t transferred;

    int32_t status =
        shoebill_socket_receive_exact(
            handle,
            buffer,
            sizeof(buffer),
            &transferred
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    *output =
        ((uint32_t)buffer[0] << 24) |
        ((uint32_t)buffer[1] << 16) |
        ((uint32_t)buffer[2] << 8) |
        (uint32_t)buffer[3];

    return socket_success();
}

int32_t shoebill_socket_receive_u64(
    ShoebillSocket *handle,
    uint64_t *output
)
{
    if (output == NULL) {
        return socket_invalid("Missing integer output");
    }

    uint8_t buffer[8];
    uint64_t transferred;

    int32_t status =
        shoebill_socket_receive_exact(
            handle,
            buffer,
            sizeof(buffer),
            &transferred
        );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    *output = shoebill_socket_decode_u64(buffer);

    return socket_success();
}

/* ============================================================
 * Hostname
 * ============================================================ */

int32_t shoebill_socket_hostname(
    uint8_t *destination,
    uint64_t capacity
)
{
    if (!socket_require_initialized()) {
        return socket_last_status;
    }

    if (destination == NULL ||
        capacity == 0 ||
        capacity > INT_MAX) {

        return socket_invalid("Invalid hostname buffer");
    }

    char hostname[1024];

    memset(hostname, 0, sizeof(hostname));

    if (gethostname(
            hostname,
            sizeof(hostname) - 1
        ) != 0) {

        return socket_report_error();
    }

    hostname[sizeof(hostname) - 1] = '\0';

    size_t length = strlen(hostname);

    if (capacity <= length) {
        return socket_set_error(
            SHOEBILL_SOCKET_OVERFLOW,
            0,
            "Hostname buffer is too small"
        );
    }

    memcpy(
        destination,
        hostname,
        length + 1
    );

    return socket_success();
}

/* ============================================================
 * Statistics
 * ============================================================ */

uint64_t shoebill_socket_bytes_sent(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle)
        ? handle->bytes_sent
        : 0;
}

uint64_t shoebill_socket_bytes_received(
    const ShoebillSocket *handle
)
{
    return socket_handle_valid(handle)
        ? handle->bytes_received
        : 0;
}

uint64_t shoebill_socket_live_count(void)
{
    return socket_live_count;
}

int32_t shoebill_socket_statistics(
    ShoebillSocketStatistics *output
)
{
    if (output == NULL) {
        return socket_invalid("Missing statistics output");
    }

    *output = socket_statistics;

    return socket_success();
}

void shoebill_socket_statistics_reset(void)
{
    memset(
        &socket_statistics,
        0,
        sizeof(socket_statistics)
    );
}

uint64_t shoebill_socket_total_sent(void)
{
    return socket_statistics.bytes_sent;
}

uint64_t shoebill_socket_total_received(void)
{
    return socket_statistics.bytes_received;
}

uint64_t shoebill_socket_total_connections(void)
{
    return socket_statistics.connected;
}

uint64_t shoebill_socket_total_accepted(void)
{
    return socket_statistics.accepted;
}

uint64_t shoebill_socket_total_errors(void)
{
    return socket_statistics.errors;
}

uint64_t shoebill_socket_total_timeouts(void)
{
    return socket_statistics.timeouts;
}

/* ============================================================
 * Error access
 * ============================================================ */

int32_t shoebill_socket_last_status(void)
{
    return socket_last_status;
}

int32_t shoebill_socket_last_native_error(void)
{
    return socket_last_native_error;
}

const char *shoebill_socket_last_error(void)
{
    return socket_last_error;
}

int64_t shoebill_socket_copy_last_error(
    uint8_t *destination,
    uint64_t capacity
)
{
    size_t length = strlen(socket_last_error);

    if (destination == NULL && capacity == 0) {
        return (int64_t)length;
    }

    if (destination == NULL) {
        return SHOEBILL_SOCKET_INVALID;
    }

    if (capacity <= length) {
        return SHOEBILL_SOCKET_OVERFLOW;
    }

    memcpy(
        destination,
        socket_last_error,
        length + 1
    );

    return (int64_t)length;
}

void shoebill_socket_clear_error(void)
{
    socket_success();
}

const char *shoebill_socket_status_name(
    int32_t status
)
{
    switch (status) {
        case SHOEBILL_SOCKET_OK:
            return "OK";

        case SHOEBILL_SOCKET_EOF:
            return "EOF";

        case SHOEBILL_SOCKET_ERROR:
            return "ERROR";

        case SHOEBILL_SOCKET_INVALID:
            return "INVALID";

        case SHOEBILL_SOCKET_TIMEOUT:
            return "TIMEOUT";

        case SHOEBILL_SOCKET_WOULD_BLOCK:
            return "WOULD_BLOCK";

        case SHOEBILL_SOCKET_INTERRUPTED:
            return "INTERRUPTED";

        case SHOEBILL_SOCKET_CONNECTION_RESET:
            return "CONNECTION_RESET";

        case SHOEBILL_SOCKET_CONNECTION_REFUSED:
            return "CONNECTION_REFUSED";

        case SHOEBILL_SOCKET_NOT_CONNECTED:
            return "NOT_CONNECTED";

        case SHOEBILL_SOCKET_ADDRESS_IN_USE:
            return "ADDRESS_IN_USE";

        case SHOEBILL_SOCKET_UNSUPPORTED:
            return "UNSUPPORTED";

        case SHOEBILL_SOCKET_NO_MEMORY:
            return "NO_MEMORY";

        case SHOEBILL_SOCKET_DNS_ERROR:
            return "DNS_ERROR";

        case SHOEBILL_SOCKET_NOT_INITIALIZED:
            return "NOT_INITIALIZED";

        case SHOEBILL_SOCKET_OVERFLOW:
            return "OVERFLOW";

        case SHOEBILL_SOCKET_BUSY:
            return "BUSY";

        case SHOEBILL_SOCKET_PERMISSION:
            return "PERMISSION";

        case SHOEBILL_SOCKET_UNREACHABLE:
            return "UNREACHABLE";

        default:
            return "UNKNOWN";
    }
}

/* ============================================================
 * Platform capabilities
 * ============================================================ */

const char *shoebill_socket_backend(void)
{
#if defined(_WIN32)
    return "Winsock2";
#elif defined(__APPLE__)
    return "Darwin BSD sockets";
#elif defined(__linux__)
    return "Linux POSIX sockets";
#elif defined(__FreeBSD__)
    return "FreeBSD sockets";
#elif defined(__sun)
    return "Solaris sockets";
#else
    return "POSIX sockets";
#endif
}

bool shoebill_socket_supports_unix(void)
{
#if defined(_WIN32)
    return false;
#else
    return true;
#endif
}

bool shoebill_socket_supports_ipv6(void)
{
    if (!socket_initialized) {
        return false;
    }

    NativeSocket native = socket(
        AF_INET6,
        SOCK_STREAM,
        0
    );

    if (native == NATIVE_INVALID_SOCKET) {
        return false;
    }

    socket_native_close(native);

    return true;
}

bool shoebill_socket_supports_poll(void)
{
    return true;
}

bool shoebill_socket_supports_tls(void)
{
    return false;
}

/* ============================================================
 * ABI information
 * ============================================================ */

uint32_t shoebill_socket_abi_version(void)
{
    return SHOEBILL_SOCKET_ABI_VERSION;
}

uint64_t shoebill_socket_endpoint_size(void)
{
    return sizeof(ShoebillSocketEndpoint);
}

uint64_t shoebill_socket_poll_entry_size(void)
{
    return sizeof(ShoebillSocketPollEntry);
}

uint64_t shoebill_socket_statistics_size(void)
{
    return sizeof(ShoebillSocketStatistics);
}

uint64_t shoebill_socket_transfer_size(void)
{
    return sizeof(ShoebillSocketTransfer);
}

uint32_t shoebill_socket_max_poll(void)
{
    return SHOEBILL_SOCKET_MAX_POLL;
}

uint32_t shoebill_socket_default_timeout(void)
{
    return SHOEBILL_SOCKET_DEFAULT_TIMEOUT;
}

/* ============================================================
 * Unit tests
 * ============================================================ */

static bool socket_test_ports(void)
{
    return socket_port_valid(0) &&
           socket_port_valid(80) &&
           socket_port_valid(443) &&
           socket_port_valid(65535) &&
           !socket_port_valid(65536);
}

static bool socket_test_ipv4(void)
{
    return shoebill_socket_is_ipv4("127.0.0.1") &&
           shoebill_socket_is_ipv4("192.168.1.1") &&
           !shoebill_socket_is_ipv4("256.0.0.1") &&
           !shoebill_socket_is_ipv4("::1");
}

static bool socket_test_ipv6(void)
{
    return shoebill_socket_is_ipv6("::1") &&
           shoebill_socket_is_ipv6("2001:db8::1") &&
           !shoebill_socket_is_ipv6("127.0.0.1");
}

static bool socket_test_family(void)
{
    return socket_native_family(
               SHOEBILL_SOCKET_FAMILY_IPV4
           ) == AF_INET &&
           socket_native_family(
               SHOEBILL_SOCKET_FAMILY_IPV6
           ) == AF_INET6;
}

static bool socket_test_type(void)
{
    return socket_native_type(
               SHOEBILL_SOCKET_TYPE_TCP
           ) == SOCK_STREAM &&
           socket_native_type(
               SHOEBILL_SOCKET_TYPE_UDP
           ) == SOCK_DGRAM;
}

static bool socket_test_u16(void)
{
    uint16_t value = UINT16_C(0x1234);

    return shoebill_socket_network_to_host_u16(
        shoebill_socket_host_to_network_u16(value)
    ) == value;
}

static bool socket_test_u32(void)
{
    uint32_t value = UINT32_C(0x12345678);

    return shoebill_socket_network_to_host_u32(
        shoebill_socket_host_to_network_u32(value)
    ) == value;
}

static bool socket_test_u64(void)
{
    uint64_t value =
        UINT64_C(0x0123456789ABCDEF);

    uint8_t buffer[8];

    shoebill_socket_encode_u64(
        value,
        buffer
    );

    return buffer[0] == 0x01 &&
           buffer[7] == 0xEF &&
           shoebill_socket_decode_u64(buffer) ==
               value;
}

static bool socket_test_poll_events(void)
{
    uint32_t events =
        SHOEBILL_SOCKET_EVENT_READ |
        SHOEBILL_SOCKET_EVENT_WRITE;

    return socket_public_poll_events(
        socket_native_poll_events(events)
    ) == events;
}

static bool socket_test_timeout(void)
{
    return socket_timeout_valid(-1) &&
           socket_timeout_valid(0) &&
           socket_timeout_valid(5000) &&
           !socket_timeout_valid(-2);
}

static bool socket_test_buffer(void)
{
    uint8_t buffer[8];

    return socket_buffer_valid(buffer, 8) &&
           socket_buffer_valid(NULL, 0) &&
           !socket_buffer_valid(NULL, 1);
}

static bool socket_test_status(void)
{
    return strcmp(
               shoebill_socket_status_name(
                   SHOEBILL_SOCKET_OK
               ),
               "OK"
           ) == 0 &&
           strcmp(
               shoebill_socket_status_name(
                   SHOEBILL_SOCKET_TIMEOUT
               ),
               "TIMEOUT"
           ) == 0;
}

int32_t shoebill_socket_self_test(void)
{
    if (!socket_require_initialized()) {
        return socket_last_status;
    }

    int32_t failures = 0;

    failures += !socket_test_ports();
    failures += !socket_test_ipv4();
    failures += !socket_test_ipv6();
    failures += !socket_test_family();
    failures += !socket_test_type();
    failures += !socket_test_u16();
    failures += !socket_test_u32();
    failures += !socket_test_u64();
    failures += !socket_test_poll_events();
    failures += !socket_test_timeout();
    failures += !socket_test_buffer();
    failures += !socket_test_status();

    socket_success();

    return failures;
}

uint32_t shoebill_socket_self_test_count(void)
{
    return 12;
}

/* ============================================================
 * TCP loopback integration test
 * ============================================================ */

int32_t shoebill_socket_test_tcp_loopback(void)
{
    if (!socket_require_initialized()) {
        return socket_last_status;
    }

    int32_t failures = 0;

    ShoebillSocket *server =
        shoebill_socket_tcp_server(
            0,
            SHOEBILL_SOCKET_FAMILY_IPV4,
            true
        );

    if (server == NULL) {
        return socket_last_status;
    }

    int32_t port =
        shoebill_socket_local_port(server);

    if (port <= 0) {
        shoebill_socket_close(server);

        return SHOEBILL_SOCKET_ERROR;
    }

    ShoebillSocket *client =
        shoebill_socket_tcp_client(
            "127.0.0.1",
            (uint32_t)port,
            2000
        );

    if (client == NULL) {
        shoebill_socket_close(server);

        return SHOEBILL_SOCKET_ERROR;
    }

    ShoebillSocket *peer =
        shoebill_socket_accept(server);

    if (peer == NULL) {
        shoebill_socket_close(client);
        shoebill_socket_close(server);

        return SHOEBILL_SOCKET_ERROR;
    }

    if (shoebill_socket_set_receive_timeout(
            peer,
            2000
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    if (shoebill_socket_set_send_timeout(
            client,
            2000
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    static const uint8_t message[] =
        "Shoebill TCP integration";

    uint8_t received[sizeof(message)];

    uint64_t transferred = 0;

    if (shoebill_socket_send_all(
            client,
            message,
            sizeof(message),
            &transferred
        ) != SHOEBILL_SOCKET_OK ||
        transferred != sizeof(message)) {

        ++failures;
        goto cleanup;
    }

    if (shoebill_socket_receive_exact(
            peer,
            received,
            sizeof(received),
            &transferred
        ) != SHOEBILL_SOCKET_OK ||
        transferred != sizeof(received)) {

        ++failures;
        goto cleanup;
    }

    if (memcmp(
            message,
            received,
            sizeof(message)
        ) != 0) {

        ++failures;
    }

    if (shoebill_socket_send_u64(
            client,
            UINT64_C(0x123456789ABCDEF0)
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    uint64_t value = 0;

    if (shoebill_socket_receive_u64(
            peer,
            &value
        ) != SHOEBILL_SOCKET_OK ||
        value != UINT64_C(0x123456789ABCDEF0)) {

        ++failures;
    }

cleanup:

    shoebill_socket_close(peer);
    shoebill_socket_close(client);
    shoebill_socket_close(server);

    return failures;
}

/* ============================================================
 * UDP loopback integration test
 * ============================================================ */

int32_t shoebill_socket_test_udp_loopback(void)
{
    if (!socket_require_initialized()) {
        return socket_last_status;
    }

    ShoebillSocket *receiver =
        shoebill_socket_udp_ipv4();

    if (receiver == NULL) {
        return socket_last_status;
    }

    ShoebillSocket *sender =
        shoebill_socket_udp_ipv4();

    if (sender == NULL) {
        shoebill_socket_close(receiver);

        return SHOEBILL_SOCKET_ERROR;
    }

    int32_t failures = 0;

    if (shoebill_socket_bind_loopback(
            receiver,
            0
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    int32_t port =
        shoebill_socket_local_port(receiver);

    if (port <= 0) {
        ++failures;
        goto cleanup;
    }

    if (shoebill_socket_set_receive_timeout(
            receiver,
            2000
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    static const uint8_t message[] =
        "Shoebill UDP integration";

    uint8_t received[sizeof(message)];

    if (shoebill_socket_send_to(
            sender,
            "127.0.0.1",
            (uint32_t)port,
            message,
            sizeof(message)
        ) != (int64_t)sizeof(message)) {

        ++failures;
        goto cleanup;
    }

    ShoebillSocketEndpoint endpoint;

    int64_t length =
        shoebill_socket_receive_from(
            receiver,
            received,
            sizeof(received),
            &endpoint
        );

    if (length != (int64_t)sizeof(message)) {
        ++failures;
        goto cleanup;
    }

    if (memcmp(
            message,
            received,
            sizeof(message)
        ) != 0) {

        ++failures;
    }

cleanup:

    shoebill_socket_close(sender);
    shoebill_socket_close(receiver);

    return failures;
}

/* ============================================================
 * Socket pair integration test
 * ============================================================ */

int32_t shoebill_socket_test_pair(void)
{
#if defined(_WIN32)

    return SHOEBILL_SOCKET_UNSUPPORTED;

#else

    ShoebillSocket *first = NULL;
    ShoebillSocket *second = NULL;

    int32_t status = shoebill_socket_pair(
        &first,
        &second
    );

    if (status != SHOEBILL_SOCKET_OK) {
        return status;
    }

    int32_t failures = 0;

    if (shoebill_socket_set_receive_timeout(
            second,
            2000
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    if (shoebill_socket_send_byte(
            first,
            42
        ) != SHOEBILL_SOCKET_OK) {

        ++failures;
        goto cleanup;
    }

    uint8_t value = 0;

    if (shoebill_socket_receive_byte(
            second,
            &value
        ) != SHOEBILL_SOCKET_OK ||
        value != 42) {

        ++failures;
    }

cleanup:

    shoebill_socket_close(first);
    shoebill_socket_close(second);

    return failures;

#endif
}
