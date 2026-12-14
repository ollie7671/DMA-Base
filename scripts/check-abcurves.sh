#!/usr/bin/env sh
set -eu
cd "$(dirname "$0")/.."
python3 scripts/verify-abcurves.py
mkdir -p build-portable/abcurves
cc=${CC:-gcc}
cxx=${CXX:-g++}
abc=vendor/abcurves/runtime/c
model=vendor/abcurves/models/renderer_global_h80.bin
for source in abc_online abc_fixed abc_w5_stream; do
  "$cc" -std=c99 -O2 -fno-fast-math -Wall -Wextra -Wpedantic -I"$abc/include" -I"$abc/src" \
    -c "$abc/src/$source.c" -o "build-portable/abcurves/$source.o"
done
"$cc" -std=c99 -O2 -I"$abc/include" "$abc/tests/test_loader.c" build-portable/abcurves/*.o -lm -o build-portable/abcurves_loader_tests
./build-portable/abcurves_loader_tests "$model"
"$cc" -std=c99 -O2 -I"$abc/include" "$abc/tests/test_fixed_math.c" -lm -o build-portable/abcurves_math_tests
./build-portable/abcurves_math_tests
"$cxx" -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor -I"$abc/include" \
  tests/abcurves_test.cpp build-portable/abcurves/*.o -lm -o build-portable/abcurves_tests
./build-portable/abcurves_tests "$model"
"$cxx" -std=c++17 -O2 -Wall -Wextra -Wpedantic -Iinclude -Ivendor -I"$abc/include" \
  apps/abcurves_demo/main.cpp build-portable/abcurves/*.o -lm -o build-portable/abcurves_demo
./build-portable/abcurves_demo "$model" > build-portable/abcurves-report.json
