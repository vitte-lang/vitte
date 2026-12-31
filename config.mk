# install locations
PREFIX = /usr/local
BINDIR = $(PREFIX)/bin

# variables used during build
PLATFORM = linux
ARCH = x86_64
ASFLAGS =
LDLINKFLAGS = --gc-sections -z noexecstack
CFLAGS = -g -std=c11 -D_XOPEN_SOURCE=700 -Iinclude \
	-Wall -Wextra -Werror -pedantic
LDFLAGS =
LIBS = -lm

# commands used by the build script
CC = cc
CXX = c++
AS = as
LD = ld
LLVM_DIR ?=
CMAKE_PREFIX_PATH ?=
LLVM_MIN_VERSION ?= 23.1.8
LLVM_VERSION ?=
LLVM_CONFIG ?= $(shell python3 scripts/llvm_toolchain.py --select --llvm-dir "$(LLVM_DIR)" --cmake-prefix-path "$(CMAKE_PREFIX_PATH)" --llvm-version "$(LLVM_VERSION)")
LLVM_LINK_MODE ?= shared
LLVM_JIT ?= auto

# build locations
VITTECACHE = .cache
BINOUT = .bin

# variables that will be embedded in the binary with -D definitions
DEFAULT_TARGET = $(shell $(LLVM_CONFIG) --host-target 2>/dev/null | sed 's/-.*//' | sed 's/^arm64$$/aarch64/')
VERSION ?= $(shell ./scripts/version)
