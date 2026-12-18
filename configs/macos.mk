# install locations
PREFIX = /usr/local
BINDIR = $(PREFIX)/bin

# variables used during build
PLATFORM = macos
# Defaults to Apple Silicon; use make ARCH=x86_64 on Intel macOS.
ARCH = aarch64
QBEFLAGS =
ASFLAGS =
LDLINKFLAGS =
CFLAGS = -g -std=c11 -D_XOPEN_SOURCE=700 -Iinclude \
	-Wall -Wextra -Werror -pedantic -Wno-unused-parameter
LDFLAGS =
LIBS = -lm

# commands used by the build script
CC = clang
AS = as
LD = clang
QBE = qbe

# build locations
VITTECACHE = .cache
BINOUT = .bin

# variables that will be embedded in the binary with -D definitions
DEFAULT_TARGET = $(ARCH)
VERSION = $$(./scripts/version)
