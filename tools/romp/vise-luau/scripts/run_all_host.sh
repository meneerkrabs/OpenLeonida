#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
bash scripts/suites.sh 2>&1 | tee build/host.log
python3 scripts/count.py build/host.log
