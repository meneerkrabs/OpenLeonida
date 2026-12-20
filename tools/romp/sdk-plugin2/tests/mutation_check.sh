#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
export TMPDIR="$PWD/build/tmp"
mkdir -p "$TMPDIR" build/mut
make -s -f Makefile.integration check-table integration-only multi-only ps5-linkcheck
python3 tests/mutations.py
