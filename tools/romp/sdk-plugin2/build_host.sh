#!/bin/sh
set -eu
cd "$(dirname "$0")"
export TMPDIR="$PWD/build/tmp"
mkdir -p "$TMPDIR"
make -f Makefile.integration host
echo 'HOST INTEGRATION OK'
