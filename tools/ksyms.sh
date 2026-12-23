#!/bin/sh
# Writes the function table a backtrace reads: how many, then (offset from k_text, offset of the name)
# sorted by address, then the names. The table follows all code, so adding it moves no function.
base=$(llvm-nm "$1" | awk '$3 == "k_text" { print $1 }')
llvm-nm -n "$1" | awk -v base="$base" '
  BEGIN { n = 0 }
  $2 ~ /^[tT]$/ && $3 !~ /^(k_text|k_text_end|k_vectors)$/ {
    name = $3
    if (name ~ /^blood\$/) { sub(/^blood\$[^.$]*\$?/, "", name); sub(/\$[0-9a-f]+(\..*)?$/, "", name); sub(/^\./, "", name) }
    at[n] = $1; names[n++] = name
  }
  END {
    print ".section .ksyms, \"a\"\n.balign 8\n.quad " n
    for (i = 0; i < n; i++) print ".long 0x" at[i] " - 0x" base ", n" i " - k_names"
    print "k_names:"
    for (i = 0; i < n; i++) print "n" i ": .asciz \"" names[i] "\""
  }'
