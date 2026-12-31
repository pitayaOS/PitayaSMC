#!/bin/bash
# Copyright 2026 Alex Garcia
# SPDX-License-Identifier: Apache-2.0
# build.sh: builds the kext with Xcode, outside the IDE, into build/xcode/Build/Products/<configuration>
# build.sh test: runs the unit tests
# After a build the class is compared with Apple's in every Kernel Debug Kit that is installed and named in `kits` below. A macOS with another table must not get this kext.
# CONFIGURATION=Debug for a debug build. Shared, our own tools with a queue for builds, is not public; without it the build starts at once.
cd "$(dirname "$0")/.." && mkdir -p build || exit 1
case "${1:-build}" in build) scheme=PitayaSMC; what=(-configuration "${CONFIGURATION:-Release}" build);; test) scheme=PitayaSMCTests; what=(-destination platform=macOS test);; *) sed -n 4,6p "$0"; exit 2;; esac
queue=(../RaspberryPiDrivers/Shared/queued.sh build); [ -x "${queue[0]}" ] || queue=(env)
log="build/${1:-build}.log"; r=0
"${queue[@]}" xcodebuild -project PitayaSMC.xcodeproj -scheme "$scheme" -derivedDataPath build/xcode "${what[@]}" > "$log" 2>&1 || r=$?
grep -E '(error|warning): |^error|(BUILD|TEST) (SUCC|FAIL)|instructions, none|^Test Case.*failed|Executed ' "$log" | sort -u | cut -c1-300
[ $r = 0 ] && [ "$scheme" = PitayaSMC ] || exit $r
kits=(26.5_25F71 26.7.5_25G450 27.3.1_26C91); compared=0
for kit in "${kits[@]}"; do
    apple="/Library/Developer/KDKs/KDK_$kit.kdk/System/Library/Extensions/AppleSMC.kext/Contents/MacOS/AppleSMC"
    [ -f "$apple" ] || { echo "warning: no Kernel Debug Kit for $kit: not compared with it"; continue; }
    said="$(python3 -I Tools/check-slots.py "$apple" "build/xcode/Build/Products/${CONFIGURATION:-Release}/PitayaSMC.kext/Contents/MacOS/PitayaSMC" 9PitayaSMC)" || r=1; echo "$kit: $said"
    compared=$((compared + 1))
done
# Apple's start() waits for its hardware for ever. Only a call of it needs this symbol.
if nm -u "build/xcode/Build/Products/${CONFIGURATION:-Release}/PitayaSMC.kext/Contents/MacOS/PitayaSMC" | grep -q '__ZTV8AppleSMC$'; then echo "error: something of AppleSMC's is called in place of AppleSMCFamily's"; r=1; fi
[ $compared -gt 0 ] || { echo "error: no kit to compare with: this kext must not be used"; r=1; }
[ $r = 0 ] || rm -rf build/xcode/Build/Products/"${CONFIGURATION:-Release}"/PitayaSMC.kext # so that nobody takes it
exit $r
