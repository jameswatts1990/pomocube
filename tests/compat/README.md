# Files firmware 2.1.1 wrote

2.1.1 is the first public release, and every later build reads what it left
behind (`docs/PRODUCT_GUIDELINES.md`, *Every format from 2.1.1 on is read*).
These are those files, written by the `v2.1.1` tag's own code and kept so the
tests can hold every later build to them:

| File | What it is on the cube | Read by |
| --- | --- | --- |
| `settings.bin` | The settings record in NVS (`pomocube`/`config`), schema 22 | `tests/core_logic/compat_test.cpp` |
| `settings-backup.json` | Device's **Download settings** file | `compat_test.cpp` |
| `update-record.bin` | What 2.1.1 leaves in NVS (`pomo-ota`/`record`) before it restarts into an update | `compat_test.cpp` |
| `marks` | The marks ledger, `/marks` on LittleFS | `compat_test.cpp` |
| `exported` | The export mark, `/exported` on LittleFS | `compat_test.cpp` |
| `history/` | The history store on LittleFS: three sealed segments and the active `/history.jsonl`, with every record kind, zones across both clock changes, an unconfirmed timer and every amendment | `tests/history_amendment_test.cpp` |
| `history-export.json` | History's **Export your history** file for that store | `history_amendment_test.cpp` |
| `focus-lock-0.8.1.json` | What focus lock 0.8.1 saves in the browser's `storage.local`, in the shape its settings page writes | `tests/focus_lock_test.js` |

The settings, backup, update record, marks, export mark and history come from
a one-off program built against the `v2.1.1` tag's `CoreLogic.h` and its host
test helpers, writing records field for field as 2.1.1's `HistoryStore`,
`ConfigStore` and `UpdateGuard` do. The settings layout was checked field by
field against the ESP32-S3 compiler, so `settings.bin` is byte for byte what
the board stores, padding aside.

**Never regenerate or edit these files**, and never change what the tests
expect of them. A change that makes one fail is a change that would lose an
owner's data on their first start after updating: fix the change, with a
migration step if the format moved (`docs/DEVELOPMENT.md`, Changing the layout
from here).
