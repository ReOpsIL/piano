#!/bin/zsh
# Real-time stress check: the worst playing, on a true audio thread, at twice the real load.
#
# Run it on an idle machine after touching voice, kernel, sympathetic, convolution or part code.
# A run fails on any missed deadline. The second pass halves every deadline by doubling the sample
# rate, which is the margin: it should get through with no more than a stray miss.
set -u
cd "${0:h}/.."
cmake --build build -j --target hk_bench >/dev/null || exit 1

fail=0
for frames in 128 256; do
    for threads in 0 2; do
        print -- "== heaviest patch, stress, ${frames} frames, ${threads} helpers"
        ./build/engine/hk_bench 48000 - layered realtime stress "threads=${threads}" "frames=${frames}" |
            grep -E 'worst callback:|missed'
        (( ${pipestatus[1]} != 0 )) && fail=1
    done
done

print -- "== margin: twice the load, 2 helpers"
./build/engine/hk_bench 96000 - layered realtime stress threads=2 | grep -E 'worst callback:|missed'

(( fail )) && { print -- "FAILED: a deadline was missed"; exit 1; }
print -- "All deadlines met."
