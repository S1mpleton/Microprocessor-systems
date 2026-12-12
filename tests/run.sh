#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 ]]; then
    printf 'Запустите bash tests/run.sh /path/to/simavr\n' >&2
    exit 2
fi

simavr_source=$(cd "$1" && pwd)
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
build_dir="$repo/build-tests"
host_compiler=${CC_FOR_BUILD:-cc}
simavr_lib="$simavr_source/simavr/obj-$("$host_compiler" -dumpmachine)/libsimavr.a"

if [[ ! -f "$simavr_lib" ]]; then
    printf 'Сначала соберите simavr командой make -C "%s/simavr".\n' "$simavr_source" >&2
    exit 2
fi

ulimit -c 0
cmake -S "$repo" -B "$build_dir" -DLAB_CPU_HZ=1000000 -DLAB8_TEAM=2 \
    -DLAB10_CPU_HZ=8000000 -DLAB10_VARIANT=2 -DLAB10_GROUP=8
cmake --build "$build_dir" --parallel

"$host_compiler" -std=c99 -Wall -Wextra -Werror "$repo/tests/snake.c" -o "$build_dir/test_snake"
"$build_dir/test_snake"

elf_flags=$(pkg-config --libs libelf)
read -r -a elf_libs <<< "$elf_flags"
"$host_compiler" -std=gnu99 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
    -I"$simavr_source/simavr/sim" -I"$simavr_source/examples/parts" "$repo/tests/simulate.c" \
    "$simavr_source/examples/parts/hd44780.c" "$simavr_lib" "${elf_libs[@]}" -lm \
    -o "$build_dir/test_simulate"

run_simulation() {
    local log="$build_dir/$1.log"
    shift
    if "$build_dir/test_simulate" "$@" > "$log" 2>&1; then
        awk '/^PASS / { print; passed = 1 } END { exit !passed }' "$log"
    else
        local status=$?
        tail -40 "$log" >&2
        return "$status"
    fi
}

timer_targets=(lab8_fast lab8_phase lab8_normal lab8_ctc)
cmake --build "$build_dir" --parallel --target "${timer_targets[@]}"
node "$repo/tests/timer0.mjs" "$build_dir" 2 "$build_dir/oscillograms"
for team in 1 3 4 5; do
    team_dir="$build_dir/team-$team"
    cmake -S "$repo" -B "$team_dir" -DLAB_CPU_HZ=1000000 -DLAB8_TEAM="$team"
    cmake --build "$team_dir" --parallel --target "${timer_targets[@]}"
    node "$repo/tests/timer0.mjs" "$team_dir" "$team"
done

for target in lab9 lab11; do
    run_simulation "$target" "$target" "$build_dir/$target.elf"
done
run_simulation lab10-2 lab10 "$build_dir/lab10.elf" 2 8 8000000
run_simulation lab10-comparator lab10 "$build_dir/lab10_comparator.elf" 1 8 8000000
cmp "$build_dir/lab10.hex" "$build_dir/lab10_interrupt.hex"

for variant in 1 3 4 5; do
    variant_dir="$build_dir/variant-$variant"
    cmake -S "$repo" -B "$variant_dir" -DLAB10_VARIANT="$variant" \
        -DLAB10_GROUP=5 -DLAB10_CPU_HZ=1000000
    cmake --build "$variant_dir" --target lab10
    run_simulation "lab10-$variant" lab10 "$variant_dir/lab10.elf" "$variant" 5 1000000
done
