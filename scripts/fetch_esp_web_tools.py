"""Puts ESP Web Tools beside the installer page, checked against a pinned hash.

    python scripts/fetch_esp_web_tools.py <site-dir>

The installer page loads the flashing code from its own site rather than from
a CDN. A CDN copy is a file nobody checks each time an owner opens the page: if
it changed, the page would write whatever it now held onto the owner's cube,
and if it went away the page would stop working. So the web-flasher workflow
runs this at build time. It downloads one exact release of the npm package,
refuses it unless its SHA-512 matches the one pinned below - the same value npm
publishes as the release's dist.integrity - and copies the package's browser
build (dist/web: install-button.js and the chunks it imports by relative path)
and its licence into <site-dir>/esp-web-tools/.

The page names the version too (its comment, and the dialog wording its
figures copy), and tests/release_metadata_test.py holds the three together.
A bump changes VERSION and INTEGRITY here, with the integrity taken from
`npm view esp-web-tools@<version> dist.integrity`, and re-checks the figures.

For a local preview of web/flash/, run it with web/flash as the site-dir; the
folder it writes there is ignored by git.
"""

import base64
import hashlib
import io
import pathlib
import re
import sys
import tarfile
import urllib.request

VERSION = "10.4.0"
INTEGRITY = "sha512-3pwkeFFm5Fj7UQo8SJNYK5RXrtNCpq6X9QoI6bMT4GBZWgrJqjn0YvM9ihG74BtMoSFYXfmDtkehuxe50PTMPQ=="
TARBALL = f"https://registry.npmjs.org/esp-web-tools/-/esp-web-tools-{VERSION}.tgz"
FOLDER = "esp-web-tools"
# Every file of the browser build is a flat ES module with a plain name.
MODULE_NAME = re.compile(r"^[A-Za-z0-9_-]+\.js$")
RELATIVE_IMPORT = re.compile(r"""(?:import\(|from)\s*["']\./([^"']+)["']""")


def integrity_of(data):
    return "sha512-" + base64.b64encode(hashlib.sha512(data).digest()).decode("ascii")


def fetch(site_dir, tarball=None):
    """Writes <site_dir>/esp-web-tools/ and returns the number of modules."""
    if tarball is None:
        with urllib.request.urlopen(TARBALL, timeout=60) as response:
            data = response.read()
    else:
        data = pathlib.Path(tarball).read_bytes()
    found = integrity_of(data)
    if found != INTEGRITY:
        raise SystemExit(f"esp-web-tools {VERSION} does not match its pinned hash "
                         f"(got {found}); nothing was written")

    out = pathlib.Path(site_dir) / FOLDER
    out.mkdir(parents=True, exist_ok=True)
    for stale in out.glob("*"):
        stale.unlink()
    modules = {}
    licence = None
    with tarfile.open(fileobj=io.BytesIO(data), mode="r:gz") as archive:
        for member in archive.getmembers():
            if member.name == "package/LICENSE" and member.isfile():
                licence = archive.extractfile(member).read()
            if not member.name.startswith("package/dist/web/"):
                continue
            name = member.name[len("package/dist/web/"):]
            # Only plain files with plain names, straight into one folder: a
            # name with a path in it is never written anywhere.
            if not member.isfile() or not MODULE_NAME.match(name):
                raise SystemExit(f"esp-web-tools {VERSION}: unexpected {member.name}")
            modules[name] = archive.extractfile(member).read()
    if "install-button.js" not in modules or licence is None:
        raise SystemExit(f"esp-web-tools {VERSION}: install-button.js or LICENSE missing")
    # Every module the build imports must be in the folder, or the button
    # loads and its dialog fails at the moment an owner presses it.
    for name, source in modules.items():
        for wanted in RELATIVE_IMPORT.findall(source.decode("utf-8")):
            if wanted not in modules:
                raise SystemExit(f"esp-web-tools {VERSION}: {name} imports ./{wanted}, "
                                 "which the package does not hold")
    for name, source in modules.items():
        (out / name).write_bytes(source)
    # Apache-2.0 asks for its licence to travel with the code.
    (out / "LICENSE").write_bytes(licence)
    return len(modules)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3):
        raise SystemExit(__doc__.strip().splitlines()[2].strip())
    count = fetch(sys.argv[1], sys.argv[2] if len(sys.argv) == 3 else None)
    print(f"esp-web-tools {VERSION}: {count} modules and the licence in "
          f"{pathlib.Path(sys.argv[1]) / FOLDER}")
