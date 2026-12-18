#!/bin/sh
# Tests am PC (Linux, gcc). Optional: Ordner für Bildschirmfotos.
set -e
cd "$(dirname "$0")/.."
gcc -std=gnu11 -O2 -g -Wall -Wextra -Werror -DGFX_DEBUG -fsanitize=address,undefined -Icomponents/kst/include -Icomponents/app -Itest \
    components/kst/src/*.c components/app/*.c test/test_app.c -o /tmp/kst_test
/tmp/kst_test "$@"
