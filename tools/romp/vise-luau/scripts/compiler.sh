#!/bin/sh
set -eu
cmake -S luau -B build/compiler -DCMAKE_BUILD_TYPE=Release -DLUAU_BUILD_TESTS=OFF -DLUAU_BUILD_CLI=ON -DLUAU_EXTERN_C=ON
cmake --build build/compiler --target Luau.Compile.CLI --parallel 8
