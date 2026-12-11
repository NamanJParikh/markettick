#!/usr/bin/env bash
# Run the real-data checks against a NASDAQ ITCH 5.0 file, built with AddressSanitizer and
# UndefinedBehaviorSanitizer so any out-of-bounds read on real data fails loudly.
#
#   scripts/check_real_data.sh data/07302019.NASDAQ_ITCH50 [START] [END]
#
# START/END (HH:MM[:SS], default 09:30 and 09:31) set the window used for slice and replay checks.
# The file must be decompressed (gunzip -k). Takes a few minutes on a full day.
set -euo pipefail

if [ $# -lt 1 ]; then sed -n '2,9p' "$0"; exit 2; fi
file="$1"
start="${2:-09:30}"
end="${3:-09:31}"
[ -f "$file" ] || { echo "no such file: $file" >&2; exit 1; }
case "$file" in *.gz) echo "decompress first: gunzip -k $file" >&2; exit 1 ;; esac

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"
abs_file="$(cd "$(dirname "$file")" && pwd)/$(basename "$file")"

preset="${PRESET:-asan}"
echo "==> building ($preset preset)"
cmake --preset "$preset" >/dev/null
cmake --build --preset "$preset" --target test_real_data itch-tool

echo "==> itch-tool info"
"build/$preset/itch-tool" info "$abs_file"

echo "==> real-data tests (window $start - $end)"
MARKETTICK_ITCH_FILE="$abs_file" MARKETTICK_ITCH_START="$start" MARKETTICK_ITCH_END="$end" \
    "build/$preset/tests/test_real_data" --gtest_color=yes

echo "==> all real-data checks passed"
