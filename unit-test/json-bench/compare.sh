#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
runner=()
if [[ -n ${JSON_BENCH_CPU:-} ]]; then runner=(taskset -c "$JSON_BENCH_CPU"); fi
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/base/util/include/util" "$tmp/base/util/src"
for file in util/include/util/tc_autoptr.h util/include/util/tc_json.h util/src/tc_json.cpp; do
    git show "f3f7ad8:$file" >"$tmp/base/$file"
done
cp -r "$tmp/base" "$tmp/first"
patch -s -d "$tmp/first" -p1 <unit-test/json-bench/first.patch
cp -r "$tmp/base" "$tmp/second"
patch -s -d "$tmp/second" -p1 <unit-test/json-bench/second.patch
build() {
    local flags=(-std=c++11 -O2 -I"$2/util/include" -Iutil/include)
    "${CXX:-g++}" "${flags[@]}" -c "$2/util/src/tc_json.cpp" -o "$tmp/$1.o"
    for probe in bench alloc workload; do
        "${CXX:-g++}" "${flags[@]}" "$tmp/$1.o" "unit-test/json-bench/$probe.cc" \
            build/lib/libtarsutil.a -pthread -ldl -lz -o "$tmp/$1.$probe"
    done
    printf '%s ' "$1"
    "$tmp/$1.alloc"
    printf '%s ' "$1"
    "$tmp/$1.alloc" mixed
    printf '%s ' "$1"
    "$tmp/$1.alloc" records
    printf "%s " "$1"
    "$tmp/$1.alloc" switch
    printf "%s " "$1"
    "$tmp/$1.alloc" grouped
    "${CXX:-g++}" "${flags[@]}" unit-test/json-bench/move.cc -o "$tmp/$1.move"
    printf '%s ' "$1"
    "$tmp/$1.move"
}
cp -r "$tmp/second" "$tmp/third"
patch -s -d "$tmp/third" -p1 <unit-test/json-bench/third.patch
cp -r "$tmp/third" "$tmp/fourth"
patch -s -d "$tmp/fourth" -p1 <unit-test/json-bench/fourth.patch

cp -r "$tmp/fourth" "$tmp/fifth"
patch -s -d "$tmp/fifth" -p1 <unit-test/json-bench/fifth.patch

cp -r "$tmp/fifth" "$tmp/sixth"
patch -s -d "$tmp/sixth" -p1 <unit-test/json-bench/sixth.patch

if [[ ${1:-} == --overwrite ]]; then
    for version in sixth seventh; do
        root="$tmp/sixth"
        if [[ $version == seventh ]]; then root=.; fi
        "${CXX:-g++}" -std=c++11 -O2 -I"$root/util/include" -Iutil/include \
            "$root/util/src/tc_json.cpp" unit-test/json-bench/overwrite.cc \
            build/lib/libtarsutil.a -pthread -ldl -lz -o "$tmp/$version.overwrite"
    done
    order=(sixth seventh)
    for i in {0..7}; do
        for version in "${order[@]}"; do
            "${runner[@]}" "$tmp/$version.overwrite" >>"$tmp/$version.log"
        done
        order=("${order[1]}" "${order[0]}")
    done
    python3 - "$tmp" <<'PY'
import sys
from statistics import median

def read(version):
    rows = {}
    with open(sys.argv[1] + '/' + version + '.log') as log:
        for line in log:
            name, value = line.split()
            rows.setdefault(name, []).append(float(value))
    return rows

before, after = read('sixth'), read('seventh')
if not before or before.keys() != after.keys():
    raise SystemExit('Missing overwrite cases')
print('case | before us | after us | change')
for name in before:
    if len(before[name]) != 8 or len(after[name]) != 8:
        raise SystemExit('Missing samples: ' + name)
    a, b = median(before[name]), median(after[name])
    print(f'{name} | {a:.4f} | {b:.4f} | {(b/a-1)*100:+.1f}%')
PY
    exit
fi

versions=(base first second third fourth fifth sixth seventh)
count=${#versions[@]}
for version in "${versions[@]}"; do
    root="$tmp/$version"
    if [[ $version == seventh ]]; then root=.; fi
    build "$version" "$root"
done
for name in int double rounding nested mixed records keys plain escaped; do
    for ((i=0; i<2*count; ++i)); do
        for ((j=0; j<count; ++j)); do
            v=${versions[(i+j)%count]}
            "${runner[@]}" "$tmp/$v.bench" "$name" >>"$tmp/$v.log"
        done
    done
done
python3 - "$tmp" "${versions[@]}" <<'PY'
import subprocess
import sys
from statistics import median

def read(version):
    rows = {}
    with open(sys.argv[1] + '/' + version + '.log') as log:
        for line in log:
            name, digest, *times = line.split()
            rows.setdefault(name, []).append((digest, *map(float, times)))
    return rows

versions = sys.argv[2:]
groups = [read(v) for v in versions]
if len(groups[0]) != 9 or any(g.keys() != groups[0].keys() for g in groups):
    raise SystemExit('Missing benchmark cases')
print('case       parse / string / vector (each ' + ', '.join(versions) + ' in us)')
for name in groups[0]:
    runs = [g[name] for g in groups]
    if any(len(r) != 2 * len(versions) for r in runs) or len({x[0] for r in runs for x in r}) != 1:
        raise SystemExit('Sample count or output mismatch: ' + name)
    print(name.ljust(10), *[' / '.join(f'{median(x[k] for x in r):.1f}' for r in runs)
                            for k in (1, 2, 3)], sep=' | ')
print('workload medians (same version order)')

rows = {}
for i in range(len(versions)):
    for version in versions[i:] + versions[:i]:
        exe = sys.argv[1] + '/' + version + '.workload'
        output = subprocess.check_output([exe], universal_newlines=True)
        for line in output.splitlines():
            key, value = line.split()
            rows.setdefault(key, {}).setdefault(version, []).append(float(value))
for key, values in rows.items():
    if any(len(values[v]) != len(versions) for v in versions):
        raise SystemExit('Missing workload samples: ' + key)
    print(key, *[round(median(values[v]), 2) for v in versions])
PY
