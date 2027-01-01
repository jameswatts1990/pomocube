#!/usr/bin/env python3
"""Package the focus lock for Chrome and Edge, and for Firefox, from one source.

    python scripts/build_focus_lock.py OUTPUT_DIR

writes OUTPUT_DIR/focus-lock.zip (Chrome and Edge) and
OUTPUT_DIR/focus-lock-firefox.zip from web/focus-extension (ROADMAP_V2.md D6).
Each is zipped flat, so unzipping gives one folder with manifest.json at its
top - the folder Load unpacked asks for, and the file Firefox's Load
Temporary Add-on asks for.

The script files are the same in both. What the browsers need differently at
run time is in browser.js; what they need differently in the manifest is here,
in firefox_manifest(), and nowhere else:

- Firefox runs a Manifest V3 background as an event page listing its scripts,
  not as a service worker that imports them.
- Its settings page is options_ui; options_page is Chrome's.
- It needs an add-on id, and 128 is the first release with every API the lock
  uses (declarativeNetRequest redirects, storage.session, optional host
  permissions in Manifest V3).
- Its default Manifest V3 policy for extension pages adds
  upgrade-insecure-requests, which rewrites the lock's read of
  http://pomocube.local/focus.json to https:// - an address the cube does not
  serve - so the cube would never answer. The policy is restated without it.
  The cube is on the owner's own network and serves plain HTTP; nothing else
  the lock fetches leaves the extension. Chrome's default has no such
  directive.

Standard library only. The web-flasher workflow and build-release.ps1 both
call this; tests/release_metadata_test.py --site checks what it wrote.
"""

from __future__ import annotations

import json
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "web" / "focus-extension"
# For people, not the browser.
LEFT_OUT = {"README.md"}
FIREFOX_ID = "focus-lock@pomocube"
FIREFOX_MIN = "128.0"
# Firefox's Manifest V3 default less upgrade-insecure-requests: see above.
FIREFOX_CSP = "script-src 'self';"


def chrome_manifest() -> dict:
    return json.loads((SOURCE / "manifest.json").read_text(encoding="utf-8"))


def firefox_manifest() -> dict:
    manifest = chrome_manifest()
    worker = manifest["background"]["service_worker"]
    manifest["background"] = {"scripts": ["browser.js", "sites.js", worker]}
    manifest["options_ui"] = {"page": manifest.pop("options_page"), "open_in_tab": True}
    manifest["content_security_policy"] = {"extension_pages": FIREFOX_CSP}
    # addons.mozilla.org refuses a new add-on that does not declare what data
    # it collects, signing an unlisted one included. The lock collects none:
    # it reads the cube on the owner's own network and sends nothing on.
    manifest["browser_specific_settings"] = {
        "gecko": {
            "id": FIREFOX_ID,
            "strict_min_version": FIREFOX_MIN,
            "data_collection_permissions": {"required": ["none"]},
        }
    }
    return manifest


def package(target: Path, manifest: dict) -> None:
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(SOURCE.iterdir()):
            if path.is_dir() or path.name in LEFT_OUT:
                continue
            if path.name == "manifest.json":
                archive.writestr("manifest.json", json.dumps(manifest, indent=2) + "\n")
            else:
                archive.write(path, path.name)


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[2].strip())
        return 2
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    package(out / "focus-lock.zip", chrome_manifest())
    package(out / "focus-lock-firefox.zip", firefox_manifest())
    version = chrome_manifest()["version"]
    print("focus lock %s packaged for Chrome and Edge, and for Firefox, in %s" % (version, out))
    return 0


if __name__ == "__main__":
    sys.exit(main())
