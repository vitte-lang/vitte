#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only AND LicenseRef-VFPL-1.0
# VITTEFOUNDATION PUBLIC LICENSE
# Version 1.0 — 2026
# Copyright (C) 2026 VitteFoundation
# https://vitte-lang.org/

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)
TARGET=${1:-"$REPO_ROOT/package/collections"}
mkdir -p "$TARGET"

for directory in internal tests examples benchmarks dist; do
    mkdir -p "$TARGET/$directory"
done

create_if_missing() {
    relative=$1
    destination="$TARGET/$relative"
    if [ -e "$destination" ]; then
        return
    fi
    mkdir -p "$(dirname -- "$destination")"
    case "$relative" in
        vitte.toml)
            cat > "$destination" <<'MANIFEST'
schema-version = 1

[package]
name = "collections"
version = "0.1.0"
type = "lib"
description = "Generic collection types and algorithms for Vitte."
authors = ["VitteFoundation"]
license = "GPL-3.0-only"
module-root = "."
minimum-vitte-version = "1.0_12.2026"

[dependencies]
core = "^1.0.0"
MANIFEST
            ;;
        README.md)
            cat > "$destination" <<'README'
# Vitte Collections

Initial package scaffold for collection types and algorithms.
The module files are placeholders and still need implementations and tests.

The package is intended to build on `core` types and iterator contracts.
README
            ;;
        CHANGELOG.txt)
            printf 'Unreleased\n\n- Created the collections package scaffold.\n' > "$destination"
            ;;
        documentation.txt)
            printf 'Collections package API documentation will be added with the implementations.\n' > "$destination"
            ;;
        *.vitl)
            module=$(basename "$relative" .vitl)
            printf '# Vitte standard library\n# Package: collections\n# Module: %s\n' "$module" > "$destination"
            ;;
        *.vit)
            printf '# Collections test scaffold\n' > "$destination"
            ;;
        *)
            : > "$destination"
            ;;
    esac
}

for file in \
    README.md CHANGELOG.txt documentation.txt vitte.toml collections.vitl \
    traits.vitl hash.vitl compare.vitl capacity.vitl errors.vitl \
    vector.vitl linked_list.vitl deque.vitl ring_buffer.vitl stack.vitl \
    queue.vitl heap.vitl priority_queue.vitl hash_map.vitl hash_set.vitl \
    ordered_map.vitl ordered_set.vitl multi_map.vitl multi_set.vitl \
    bitset.vitl algorithms.vitl search.vitl sorting.vitl \
    internal/hash_table.vitl internal/bucket_array.vitl internal/growth.vitl \
    internal/node.vitl \
    tests/vector.vit tests/linked_list.vit tests/deque.vit \
    tests/ring_buffer.vit tests/stack_queue.vit tests/heap.vit \
    tests/hash_map.vit tests/hash_set.vit tests/ordered_map.vit \
    tests/ordered_set.vit tests/algorithms.vit tests/iterator_contracts.vit \
    tests/allocation_failures.vit tests/regressions.vit \
    examples/vector.vit examples/map.vit examples/set.vit examples/queue.vit \
    examples/algorithms.vit \
    benchmarks/vector.vit benchmarks/hash_map.vit benchmarks/ordered_map.vit \
    benchmarks/sorting.vit dist/.gitkeep
do
    create_if_missing "$file"
done

if [ -f "$REPO_ROOT/package/core/COPYING" ] && [ ! -e "$TARGET/COPYING" ]; then
    cp "$REPO_ROOT/package/core/COPYING" "$TARGET/COPYING"
fi

printf 'Collections scaffold ready at %s\n' "$TARGET"
