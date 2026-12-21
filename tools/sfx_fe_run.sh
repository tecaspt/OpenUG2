#!/bin/sh
# Probe separately so a failure in the test itself is never treated as a skip.
output=$("$1" 2>&1)
status=$?
if [ "$status" -ne 0 ]; then
    case "$output" in
        *'AddressSanitizer: CHECK failed: sanitizer_allocator_primary64.h:'*'(0x500000000000, 0xfffffffffffffff4)'*)
            echo 'sfx-fe-test: SKIP (AddressSanitizer allocator unavailable; use make sfx-fe-test-noasan)'
            exit 77 ;;
        *) printf '%s\n' "$output" >&2; exit "$status" ;;
    esac
fi
if [ -z "$OPENUG2_DATA" ]; then
    echo 'sfx-fe-test: SKIP (OPENUG2_DATA not set)'
    exit 77
fi
exec "$2" "$OPENUG2_DATA"
