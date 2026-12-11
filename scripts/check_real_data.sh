#!/usr/bin/env bash
# Run what CI runs, against a real NASDAQ ITCH 5.0 file.
#
#   scripts/check_real_data.sh FILE [options]
#
#   --start T, --end T   replay/slice window, HH:MM[:SS]          (default 09:30 to 09:35)
#   --presets "P ..."    presets to run                           (default "release asan tsan", as CI)
#   --full               give every preset the whole file instead of a slice (slow under sanitizers)
#   --docker             also run inside the Linux dev container with GCC and Clang, like CI
#                        (FILE must be inside the repository, e.g. under data/)
#
# For each preset this configures with -Werror, builds everything, and runs the full ctest suite
# (the same tests CI runs) with MARKETTICK_ITCH_FILE set, so the real-data tests run too instead of
# skipping. The release preset reads the whole file; asan and tsan read a slice of the window
# (whole messages, plus the day's S/R preamble), because sanitizers make a full-day scan slow.
#
# The file must be decompressed (gunzip -k). Builds go to build/realdata-<compiler>-<preset>/ so
# they don't disturb your normal build directories.
set -euo pipefail

usage() { sed -n '2,19p' "$0"; exit "${1:-2}"; }

[ $# -ge 1 ] || usage
case "$1" in -h|--help) usage 0 ;; esac
file="$1"; shift
start="09:30"; end="09:35"; presets="release asan tsan"; full=0; docker=0
while [ $# -gt 0 ]; do
    case "$1" in
        --start) start="$2"; shift 2 ;;
        --end) end="$2"; shift 2 ;;
        --presets) presets="$2"; shift 2 ;;
        --full) full=1; shift ;;
        --docker) docker=1; shift ;;
        -h|--help) usage 0 ;;
        *) echo "unknown option: $1" >&2; usage ;;
    esac
done

[ -f "$file" ] || { echo "no such file: $file" >&2; exit 1; }
case "$file" in *.gz) echo "decompress first: gunzip -k $file" >&2; exit 1 ;; esac

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$repo_root"
abs_file="$(cd "$(dirname "$file")" && pwd)/$(basename "$file")"

# ---------------------------------------------------------------------------------------- docker
if [ "$docker" = 1 ]; then
    case "$abs_file" in
        "$repo_root"/*) rel_file="${abs_file#"$repo_root"/}" ;;
        *) echo "--docker needs FILE inside the repository (e.g. data/)" >&2; exit 1 ;;
    esac
    status=0
    for cc in gcc clang; do
        echo
        echo "################ Linux container: $cc ################"
        if [ "$cc" = gcc ]; then cxx=g++; else cxx=clang++; fi
        scripts/dev-shell.sh env CC="$cc" CXX="$cxx" MARKETTICK_COMPILER_TAG="linux-$cc" \
            scripts/check_real_data.sh "$rel_file" --start "$start" --end "$end" \
            --presets "$presets" $([ "$full" = 1 ] && echo --full) || status=1
    done
    exit "$status"
fi

# ----------------------------------------------------------------------------------------- local
compiler="${MARKETTICK_COMPILER_TAG:-$(basename "${CXX:-c++}")}"
work="build/realdata-$compiler"
mkdir -p "$work"
summary=""

elapsed() { echo "$(( $(date +%s) - $1 ))s"; }

configure_build() {  # preset build_dir
    cmake --preset "$1" -B "$2" -DMARKETTICK_WERROR=ON >/dev/null
    cmake --build "$2"
}

# Release first: it also builds the itch-tool used to cut the slice.
echo "==> [$compiler] building release tools"
t=$(date +%s)
configure_build release "$work-release"
echo "    $(elapsed "$t")"

slice="$work/slice-${start//:/}-${end//:/}.itch"
if [ "$full" = 0 ]; then
    echo "==> cutting slice $start-$end -> $slice"
    "$work-release/itch-tool" slice "$abs_file" "$slice" --start "$start" --end "$end"
fi

echo "==> itch-tool info (whole file)"
"$work-release/itch-tool" info "$abs_file" | sed 's/^/    /'

status=0
for preset in $presets; do
    dir="$work-$preset"
    input="$abs_file"; what="whole file"
    if [ "$preset" != release ] && [ "$full" = 0 ]; then input="$repo_root/$slice"; what="slice"; fi

    echo
    echo "==> [$compiler/$preset] configure + build (-Werror)"
    t=$(date +%s)
    if [ "$preset" != release ]; then configure_build "$preset" "$dir"; fi

    echo "==> [$compiler/$preset] ctest, real data = $what"
    runner=()
    # TSan can't cope with high ASLR entropy on newer Linux kernels (CI lowers it with sysctl);
    # disabling randomization for the test process does the same without root.
    if [ "$preset" = tsan ] && [ "$(uname -s)" = Linux ] && command -v setarch >/dev/null; then
        runner=(setarch "$(uname -m)" -R)
    fi
    if MARKETTICK_ITCH_FILE="$input" MARKETTICK_ITCH_START="$start" MARKETTICK_ITCH_END="$end" \
        ${runner[@]+"${runner[@]}"} ctest --test-dir "$dir" --output-on-failure; then
        result="PASS"
    else
        result="FAIL"; status=1
    fi
    summary="$summary$(printf '  %-8s %-6s %-10s %s' "$preset" "$result" "$what" "$(elapsed "$t")")\n"
done

echo
echo "==> summary [$compiler] ($abs_file, window $start-$end)"
printf "  %-8s %-6s %-10s %s\n" preset result real-data time
printf "%b" "$summary"
exit "$status"
