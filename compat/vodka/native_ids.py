"""Build the loopback allow-list. Never emit addresses, names or RVAs."""
import csv
from pathlib import Path

TABLE = Path(__file__).resolve().parents[2] / "tools/romp/sdk-native-table/data/native_table.tsv"


def mapped_ids():
    previous = 0
    with TABLE.open(encoding="utf-8", newline="") as source:
        for row in csv.DictReader(source, delimiter="\t"):
            number = int(row["joaat-hash"], 16)
            if not previous < number < 1 << 64:
                raise ValueError(f"Not a unique, ascending 64-bit hash: {number}")
            previous = number
            if row["ps5_handler"] and int(row["ps5_handler"], 16) > 0:
                yield number


if __name__ == "__main__":
    print('#include "internal.h"')
    print("const uint64_t vw_mapped_ids[] = {")
    for number in mapped_ids():
        print(f"    UINT64_C(0x{number:016X}),")
    print("};")
    print("const size_t vw_mapped_count = sizeof vw_mapped_ids / sizeof *vw_mapped_ids;")
