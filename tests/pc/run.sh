#!/usr/bin/env bash
# Tests the engine on a computer. It needs GCC, Python and Icarus Verilog.
# Any options are for test.py: ./run.sh 5000 for more random circuits.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
gcc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror -g -O1 \
    -fsanitize=address,undefined -fno-sanitize-recover \
    src/logic.c tests/pc/run.c -o build/run
python3 tests/pc/test.py build/run "$@"
