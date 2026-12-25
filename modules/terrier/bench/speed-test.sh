#!/bin/sh
# Measures the scenes that have a limit on the low-end machine. Takes about two minutes. See docs/specs/terrier.md §4.
cd "$(dirname "$0")" || exit 1
./mutt_bench --project project --low-end 2>&1 | tee result.txt
