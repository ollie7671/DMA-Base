#!/usr/bin/env sh
set -eu
cd "$(dirname "$0")/.."
mkdir -p build-portable
cxx=${CXX:-g++}
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -pthread -Iinclude -Ivendor tests/core_test.cpp -o build-portable/baseline_tests
./build-portable/baseline_tests profiles/demo.json
"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -pthread -Iinclude -Ivendor apps/demo/main.cpp -o build-portable/baseline_demo
./build-portable/baseline_demo profiles/demo.json > build-portable/demo-report.json

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -pthread -Iinclude -Ivendor tests/settings_test.cpp -o build-portable/settings_tests
./build-portable/settings_tests

"$cxx" -std=c++17 -Wall -Wextra -Wpedantic -pthread -Iinclude -Ivendor tests/diagnostics_test.cpp -o build-portable/diagnostics_tests
./build-portable/diagnostics_tests
