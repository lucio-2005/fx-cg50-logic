#!/usr/bin/env bash
# Tests the engine and the module on a computer, with checks for memory errors.
# It needs GCC, make, Python, Git and Icarus Verilog. Any options are for
# test.py: ./run.sh 5000 for more random circuits.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build/pc
gcc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror -g -O1 \
    -fsanitize=address,undefined -fno-sanitize-recover \
    src/logic.c tests/pc/run.c -o build/pc/run
python3 tests/pc/test.py build/pc/run "$@"

# MicroPython with the module inside
version="$(sed -n 's/^PYTHONEXTRA = //p' Makefile)"
source="$PWD/.pythonextra/$version"
[ -d "$source" ] || make ".pythonextra/$version/py/dynruntime.mk"
build="$PWD/build/pc/python"
mkdir -p "$build"
# The features of the calculator's Python, except the ones that need its hardware
grep -E '^#define MICROPY_(PY_|CONFIG_|ENABLE_SOURCE|ENABLE_DOC|HELPER_|BUILTIN_|KBD_|MODULE_|ALLOC_PARSE|GC_ALLOC|RELATIVE_FILE)' \
    "$source/ports/sh/mpconfigport.h" |
    grep -vE 'INCLUDEFILE|SEED_INIT|PY_TIME' >"$build/new.h"
cmp -s "$build/new.h" "$build/calculator.h" || mv "$build/new.h" "$build/calculator.h"
options=(VARIANT_DIR="$PWD/tests/pc/variant" USER_C_MODULES="$PWD/tests/pc/modules"
    BUILD="$build" FROZEN_MANIFEST=
    MICROPY_PY_BTREE=0 MICROPY_PY_FFI=0 MICROPY_PY_SSL=0 MICROPY_PY_BLUETOOTH=0
    MICROPY_PY_THREAD=0 STRIP=
    CFLAGS_EXTRA="-fsanitize=address,undefined -fno-sanitize-recover=undefined -g -I$build"
    LDFLAGS_EXTRA="-fsanitize=address,undefined")
{ make -C "$source/mpy-cross" -j"$(nproc)" &&
    make -C "$source/ports/unix" -j"$(nproc)" "${options[@]}"; } >"$build/log" 2>&1 ||
    { tail -n 40 "$build/log"; exit 1; }
export MICROPYPATH="$PWD/tests/pc"
# MicroPython keeps some memory until the end
export ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0
"$build/micropython" -X heapsize=4M tests/test_logic.py
"$build/micropython" -X heapsize=4M tests/pc/test_memory.py
