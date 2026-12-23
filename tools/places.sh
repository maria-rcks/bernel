#!/bin/sh
# Refuses two fields at the same place, among the globals (V_...) and in a processor's block (C_...). Who adds one
# picks a free number, two people may pick the same, and git merges that without a word. It knows no sizes, only where
# fields begin.
cd "$(dirname "$0")/.."
sed -nE 's/^(pub )?const ([CV]_[A-Z0-9_]+): u64 = (V_IO \+ )?([0-9_]+)( .*)?$/\2 \3\4/p' kernel/*.blood io/*.blood metal/*.blood | awk '
  # These are no places: limits and sizes that happen to begin alike.
  $1 ~ /(MAX|SIZE)$/ { next }
  { at = $NF; gsub("_", "", at); if (NF > 2) at += 7168; key = substr($1, 1, 1) " " at }
  key in seen { print "two fields at one place, " at ": " seen[key] " and " $1; bad = 1 }
  { seen[key] = $1 }
  END { exit bad }'
