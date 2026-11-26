#!/bin/sh
# usage: edje_cc_expect_error.sh <message> <edje_cc command...> <edc> <edj>
# Passes only when edje_cc exits with an error and prints <message>, so a
# crash does not count as an expected failure.

message="$1"
shift

output=$("$@" 2>&1)
status=$?
echo "$output"

[ "$status" -ne 0 ] || exit 1
case "$output" in
   *"$message"*) exit 0 ;;
esac
exit 1
