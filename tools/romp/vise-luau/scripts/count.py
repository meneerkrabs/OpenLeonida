"""Count only checks explicitly reported by successful suites."""
import re
import sys
from pathlib import Path

log = Path(sys.argv[1]).read_text()
counts = []
for pattern, runs in [
    (r"^GLUE HOST PASS: (\d+) checks$", 1),
    (r"^OPENLEONIDA BACKEND TESTS OK \((\d+) checks\)$", 2),
    (r"^HOST TESTS OK: \d+ cases, (\d+) checks$", 2),
    (r"^INTEGRATION CHECKS: (\d+)/\1$", 2),
    (r"^BINDINGS_TEST_OK\s+(\d+)$", 2),
    (r"^EXTENDED_OK\s+(\d+)$", 2),
    (r"^PASS \d+ cases, (\d+) checks$", 2),
]:
    values = re.findall(pattern, log, re.M)
    if len(values) != runs:
        sys.exit(f"Unexpected result count for {pattern}: {values}")
    counts.extend(map(int, values))
print(f"Reported checks across all runs: {sum(counts)} (excludes unnumbered suites)")
