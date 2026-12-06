#!/usr/bin/env bash
# Run from tarscpp. The snapshot contains tc_json.cpp and util/tc_json.h.
set -euo pipefail
base=${1:--}
cpu=${2:-0}
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
if [[ $base == - ]]; then
    base=$dir/base
    mkdir -p "$base/util"
    cp util/src/tc_json.cpp "$base/"
    cp util/include/util/tc_json.h "$base/util/"
    patch -s -p0 -d "$base" < unit-test/json-bench/review-before.patch
fi
for version in before after; do
    src=util/src/tc_json.cpp
    inc=util/include
    if [[ $version == before ]]; then
        src=$base/tc_json.cpp
        inc=$base
    fi
    "${CXX:-g++}" -std=c++11 -O2 -I"$inc" -Iutil/include "$src" \
        unit-test/json-bench/review.cc build/lib/libtarsutil.a -pthread -ldl -o "$dir/$version"
done
echo 'version workload us allocations requested_bytes peak_rss_KiB capacity'
for round in 1 2 3; do
    order=(before after)
    if [[ $round == 2 ]]; then order=(after before); fi
    for workload in switch decimal exp mixed object reuse tight shrink; do
        for version in "${order[@]}"; do
            result=$(taskset -c "$cpu" "$dir/$version" "$workload")
            echo "$version $result"
        done
    done
done
