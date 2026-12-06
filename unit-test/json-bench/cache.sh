#!/usr/bin/env bash
# Linux cache sweep. Link the same support library for every configuration.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for kib in 0 64 128 256 384; do
    echo "cache KiB/thread $kib"
    "${CXX:-g++}" -std=c++11 -O2 -Iutil/include -DTARS_JSON_CACHE_KIB="$kib" \
        -c util/src/tc_json.cpp -o "$tmp/json.o"
    for probe in workload alloc; do
        "${CXX:-g++}" -std=c++11 -O2 -Iutil/include "unit-test/json-bench/$probe.cc" \
            "$tmp/json.o" build/lib/libtarsutil.a -pthread -ldl -lz -o "$tmp/$probe"
    done
    "$tmp/alloc" mixed
    "$tmp/alloc" records
    "$tmp/alloc" nested
    "$tmp/alloc" switch
    /usr/bin/time -f 'process_peak_kib %M' "$tmp/workload"
done
