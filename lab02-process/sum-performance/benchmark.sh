#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C
cd -- "$(dirname -- "$0")"

make clean
make CC=gcc CFLAGS='-std=c11 -O2 -Wall -Wextra -Wpedantic'
uname -a >&2
lscpu >&2
gcc --version >&2
printf '%s\n' 'Flags: -std=c11 -O2 -Wall -Wextra -Wpedantic (+ -pthread for Pthreads)' >&2

workers=(1 2 4)
if (( $(nproc) >= 8 )); then workers+=(8); fi
tmp=$(mktemp ./results.XXXXXX)
trap 'rm -f -- "$tmp"' EXIT
printf 'version,n,workers,run,sum,time_seconds\n' > "$tmp"

measure() {
    local version=$1 n=$2 p=$3 run=$4 output expected
    local -a args=("$p" "$n") lines
    if [[ $version == serial ]]; then args=("$n"); fi
    output=$( "./sum_$version" "${args[@]}" )
    mapfile -t lines <<< "$output"
    expected=$(( n * (n + 1) / 2 ))
    if [[ ${lines[0]} != "sum=$expected" || ! ${lines[1]:-} =~ ^time_seconds=[0-9]+\.[0-9]+$ ]]; then
        printf 'Invalid output from %s (n=%s, p=%s): %s\n' "$version" "$n" "$p" "$output" >&2
        return 1
    fi
    printf '%s,%s,%s,%s,%s,%s\n' "$version" "$n" "$p" "$run" "$expected" "${lines[1]#time_seconds=}" >> "$tmp"
}

for n in 10001 100000003 500000003; do
    for run in 1 2 3 4 5; do
        measure serial "$n" 1 "$run"
        for p in "${workers[@]}"; do
            measure multi-thread "$n" "$p" "$run"
            measure fork "$n" "$p" "$run"
        done
    done
done
mv -- "$tmp" results.csv
