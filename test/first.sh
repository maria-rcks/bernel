#!/bin/sh -e
# The first program can be a script.
echo "script $0 with $1 and $2, shell $$"
[ "$(date +%Y)" -ge 2026 ] && echo "the year is known"
hostname told && hostname
# Linux stops at once when the first program ends, with the last lines still on their way.
sleep 0.3
