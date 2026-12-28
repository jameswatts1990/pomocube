#!/usr/bin/env python3
"""Guards on the partition table and on how much of an app slot the firmware uses.

The ESP32 core takes its partition *table* from the sketch's partitions.csv but
its "Sketch too big" *limit* from the IDE's Partition Scheme menu. The two are
never compared. With the menu left on Default, a firmware that fits its 3 MB
slot comfortably is refused at 1.2 MB, and the error says nothing about the
menu. With a table edited to shrink the slots, the opposite happens: the build
passes against Huge APP's 3 MB, and the image is written over whatever follows
a slot that is smaller than that.

So this checks:

  1. The table is well formed: no overlaps, app slots 64 KB aligned, two equal
     OTA slots, everything inside the 16 MB flash.
  2. The app slot equals huge_app's upload.maximum_size, which is the limit
     every build is told to use. With --boards it reads that limit from the
     installed core's boards.txt instead of trusting the copy below.
  3. With --bin, the compiled image stays under BUDGET of the slot, so growth
     is noticed in CI long before an owner's build is refused.
"""

import argparse
import csv
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TABLE = ROOT / "ESP32_S3_Pomodoro" / "partitions.csv"

FLASH_SIZE = 16 * 1024 * 1024
# esp32s3.menu.PartitionScheme.huge_app.upload.maximum_size in ESP32 core
# 3.3.11. --boards confirms it against the core CI actually installs.
HUGE_APP_LIMIT = 3145728
APP_ALIGN = 0x10000
# Fraction of the slot the image may use before CI fails. Leaves room for a
# release's growth to be noticed and dealt with rather than met at the limit.
BUDGET = 0.85


def read_table(path):
    rows = []
    with path.open(newline="") as handle:
        lines = [line for line in handle
                 if line.strip() and not line.lstrip().startswith("#")]
    for fields in csv.reader(lines):
        fields = [field.strip() for field in fields]
        name, kind, subtype, offset, size = fields[:5]
        rows.append({
            "name": name,
            "type": kind,
            "subtype": subtype,
            "offset": int(offset, 0),
            "size": int(size, 0),
        })
    return rows


def huge_app_limit(boards):
    pattern = re.compile(
        r"^esp32s3\.menu\.PartitionScheme\.huge_app\.upload\.maximum_size=(\d+)",
        re.MULTILINE)
    match = pattern.search(boards.read_text(encoding="utf-8", errors="replace"))
    return int(match.group(1)) if match else None


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--boards", type=Path,
                        help="boards.txt of the installed ESP32 core")
    parser.add_argument("--bin", type=Path,
                        help="compiled app image, e.g. build/ESP32_S3_Pomodoro.ino.bin")
    args = parser.parse_args()

    failures = []
    rows = read_table(TABLE)

    # ------------------------------------------------------------- the table
    ordered = sorted(rows, key=lambda row: row["offset"])
    for before, after in zip(ordered, ordered[1:]):
        if before["offset"] + before["size"] > after["offset"]:
            failures.append("%s overlaps %s" % (before["name"], after["name"]))
    last = ordered[-1]
    if last["offset"] + last["size"] > FLASH_SIZE:
        failures.append("%s ends at 0x%x, past the 16 MB flash"
                        % (last["name"], last["offset"] + last["size"]))

    apps = [row for row in rows if row["type"] == "app"]
    for app in apps:
        if app["offset"] % APP_ALIGN:
            failures.append("%s at 0x%x is not 64 KB aligned"
                            % (app["name"], app["offset"]))
    if len(apps) != 2 or apps[0]["size"] != apps[1]["size"]:
        failures.append("expected two equal OTA app slots, found %s"
                        % ", ".join("%s 0x%x" % (a["name"], a["size"]) for a in apps))
    slot = min(app["size"] for app in apps) if apps else 0

    # ------------------------------------------------- the limit builds use
    limit = HUGE_APP_LIMIT
    if args.boards:
        found = huge_app_limit(args.boards)
        if found is None:
            failures.append("no huge_app maximum_size for esp32s3 in %s" % args.boards)
        else:
            if found != HUGE_APP_LIMIT:
                failures.append(
                    "the core's huge_app limit is %d, not the %d this script "
                    "expects; update HUGE_APP_LIMIT and check the table"
                    % (found, HUGE_APP_LIMIT))
            limit = found
    if slot != limit:
        failures.append(
            "app slot is %d bytes but builds are checked against huge_app's %d; "
            "the size check would %s" % (
                slot, limit,
                "pass images that overrun the slot" if slot < limit
                else "refuse images that fit"))

    # ------------------------------------------------------------- the image
    if args.bin:
        used = args.bin.stat().st_size
        share = used / slot if slot else 1
        print("image %d bytes, %.0f%% of the %d byte app slot (budget %.0f%%)"
              % (used, share * 100, slot, BUDGET * 100))
        if share > BUDGET:
            failures.append(
                "image is %.0f%% of its slot, over the %.0f%% budget"
                % (share * 100, BUDGET * 100))

    if failures:
        for failure in failures:
            print("FAIL: %s" % failure)
        return 1

    print("partition table holds together: two %d byte app slots, "
          "matching the huge_app limit" % slot)
    return 0


if __name__ == "__main__":
    sys.exit(main())
