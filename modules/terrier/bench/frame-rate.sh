#!/bin/sh
# Checks vertical sync and the frame rate limit in a real window. Takes about a minute. See docs/specs/terrier.md §4.
cd "$(dirname "$0")" || exit 1
./mutt_bench frame_rate --project project 2>&1 | tee frame-rate.txt
