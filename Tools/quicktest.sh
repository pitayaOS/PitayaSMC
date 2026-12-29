#!/bin/bash
# Copyright 2026 Alex Garcia
# SPDX-License-Identifier: Apache-2.0
# quicktest.sh: the unit tests without Xcode's build system, in a few seconds; then once more with the sanitizers for memory and undefined behaviour.
# quicktest.sh planted: one mistake at a time in a copy of the source; the tests have to notice each.
set -euo pipefail; cd "$(dirname "$0")/.."; frameworks="$(xcrun --show-sdk-platform-path)/Developer/Library/Frameworks"; work="$(mktemp -d "${TMPDIR:-/tmp}/pitaya.XXXXXX")"; trap 'rm -rf "$work"' EXIT
run() { # <folder of the source> [flags...]: the tests' last line, exit code as theirs
    local from="$1"; shift; mkdir -p "$work/T.xctest/Contents/MacOS"
    printf '<?xml version="1.0"?><plist version="1.0"><dict><key>CFBundleExecutable</key><string>T</string><key>CFBundleIdentifier</key><string>T</string><key>CFBundlePackageType</key><string>BNDL</string></dict></plist>' > "$work/T.xctest/Contents/Info.plist"
    xcrun clang++ -std=gnu++20 -O1 -Wall -Wextra -Wconversion -Werror -fobjc-arc -bundle -F"$frameworks" -framework XCTest -framework Foundation -Wl,-rpath,"$frameworks" "$@" -o "$work/T.xctest/Contents/MacOS/T" "$from"/Tests/*.mm || return 2
    perl -e 'alarm 120; $ENV{DYLD_INSERT_LIBRARIES} = $ENV{INSERT} if $ENV{INSERT}; exec @ARGV' "$(xcrun -f xctest)" "$work/T.xctest" > "$work/said.txt" 2>&1
}
if [ "${1:-}" = planted ]; then
    missed=0
    run . || { echo "planted: FAILED: the tests do not pass as they are"; exit 1; } # else every mistake would seem to be noticed
    plant() { # <file> <what is there> <what is there instead>
        rm -rf "$work/copy"; mkdir "$work/copy"; cp -R PitayaSMC Tests "$work/copy/"
        python3 -I - "$work/copy/PitayaSMC/$1" "$2" "$3" <<'P' || { echo "FAILED: no such place: $2"; missed=1; return; }
import sys
p, a, b = sys.argv[1:]; s = open(p).read()
if s.count(a) != 1: sys.exit(1)
open(p, "w").write(s.replace(a, b))
P
        local c=0; run "$work/copy" -w || c=$?
        case $c in 0) echo "FAILED: nobody saw: $2 -> $3"; missed=1;; 2) echo "FAILED: does not compile: $3"; missed=1;; *) echo "seen: $2 -> $3";; esac
    }
    plant Answers.hpp "result = kPastTheEnd;" "result = kNoSuchKey;"
    plant Answers.hpp "if (index < kKeysCount)" "if (static_cast<int32_t>(index) < static_cast<int32_t>(kKeysCount))"
    plant Answers.hpp "memset(answer, 0, size);" "memset(answer, 0, Place::small);"
    plant Answers.hpp "size != key->size" "size < key->size"
    plant Answers.hpp "&& data <= 1" ""
    plant Answers.hpp "key->what == What::quiet && size" "size"
    plant Answers.hpp "size == key->size && data" "data"
    plant Answers.hpp "rest == bottom && (digits & 1) != 0" "rest == bottom"
    plant Answers.hpp "8 * (size - 1 - i)" "8 * i"
    plant Answers.hpp "return kNotReadable;" "return kNoSuchKey;"
    plant Answers.hpp "kMayRead | kMayWrite" "kMayRead"
    plant Readings.hpp "value != 0 && value <= kHottest" "value <= kHottest"
    plant Readings.hpp "published.rotation.value <= kFastest" "published.rotation.value < kFastest"
    plant Readings.hpp "published.fans.value <= UINT8_MAX" "true"
    plant Readings.hpp " || published.fault.value == kStrangeTemperature" ""
    plant Readings.hpp "published.fault.value == kStrangeRotation" "false"
    plant Readings.hpp "if (!temperature.good) {" "{"
    plant Readings.hpp "if (!fans.good && pitaya::fans(driver).good) {" "if (pitaya::fans(driver).good) {"
    [ $missed = 0 ] && echo "planted: ok, all seen" || { echo "planted: FAILED"; exit 1; }
    exit 0
fi
run . || { grep -E "error|warning" "$work/said.txt" | head -20; echo "quicktest: FAILED"; exit 1; }
grep -E "Executed" "$work/said.txt" | tail -1
export INSERT="$(xcrun clang -print-file-name=libclang_rt.asan_osx_dynamic.dylib)"
run . -fsanitize=address,undefined -fno-sanitize-recover=all || { grep -E "ERROR|runtime error|error:" "$work/said.txt" | head; echo "quicktest: FAILED with the sanitizers"; exit 1; }
echo "quicktest: ok"
