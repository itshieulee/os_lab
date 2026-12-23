#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "$0")"
for n in 1 10 10001; do
    expected=$((n*(n+1)/2))
    [[ $(./sum_serial "$n" | head -n1) == "sum=$expected" ]]
    for p in 1 2 4; do
        ((p<=n)) || continue
        for version in multi-thread fork; do
            [[ $(./sum_"$version" "$p" "$n" | head -n1) == "sum=$expected" ]]
        done
    done
done
if ./sum_serial 0 >/dev/null 2>&1; then exit 1; fi
if ./sum_fork 11 10 >/dev/null 2>&1; then exit 1; fi
actual=$(./ratings data/sample1.tsv data/sample2.tsv)
expected=$(printf 'file,movie,count,average\n1,1,2,4.000000\n1,2,1,4.000000\n2,1,1,2.000000\n2,2,2,4.000000')
[[ "$actual" == "$expected" ]]
file=$(mktemp ./mmap-check.XXXXXX)
rm -- "$file"
trap 'rm -f -- "$file"' EXIT
./mmap_demo "$file"
[[ $(head -c 16 "$file") == 'reply from child' ]]
echo 'PASS: summation, invalid inputs, sample ratings and mmap'
