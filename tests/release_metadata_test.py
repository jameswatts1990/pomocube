import json
import sys
import pathlib
import re


ROOT = pathlib.Path(__file__).resolve().parents[1]
HEADER = (ROOT / "ESP32_S3_Pomodoro" / "FirmwareInfo.h").read_text(encoding="utf-8")
MATCH = re.search(r'POMO_FIRMWARE_VERSION\[\]\s*=\s*"([^"]+)"', HEADER)
assert MATCH, "FirmwareInfo.h does not contain POMO_FIRMWARE_VERSION"
version = MATCH.group(1)

manifest = json.loads((ROOT / "web" / "flash" / "manifest.json").read_text(encoding="utf-8"))
page = (ROOT / "web" / "flash" / "index.html").read_text(encoding="utf-8")

assert manifest["version"] == version, "Browser manifest version does not match firmware"
# Compared case-insensitively: the page says "Firmware v0.4.0" in sentence
# case and leaves the shouting to CSS text-transform.
assert f"firmware v{version}" in page.lower(), "Browser installer version does not match firmware"
# The page states the version twice - the header chip and the footer, matching
# the device site's footer - and a bump that edits one of them ships a page that
# contradicts itself. Every v-prefixed release number on the page has to be this
# one; the esp-web-tools pin is not v-prefixed and is deliberately not caught.
stated = set(re.findall(r"\bv(\d+\.\d+\.\d+)", page, re.IGNORECASE))
assert stated == {version}, f"Installer page states {sorted(stated)}, firmware is {version}"
# The Confirm Installation figure draws the dialog's own question, which names
# the release without a v ("install Pomocube 1.0.1?"). A drawn screen that names
# last release's number tells an owner checking it that they have the wrong one.
drawn = set(re.findall(r"Pomocube (\d+\.\d+\.\d+)", page))
assert drawn == {version}, f"Installer figures show {sorted(drawn)}, firmware is {version}"
assert manifest.get("new_install_prompt_erase") is True, "First installs must prompt to erase"
# The firmware speaks no Improv Serial - Wi-Fi is chosen on the cube's own AP -
# so without this the dialog waits ten seconds for a provisioning handshake that
# never comes, and the owner reads that pause as a failed install. Zero makes ESP
# Web Tools skip the wait entirely.
assert manifest.get("new_install_improv_wait_time") == 0, "The cube has no Improv Serial to wait for"
assert manifest["builds"][0]["chipFamily"] == "ESP32-S3"

# The parts the browser writes, at the offsets it writes them. These used to be
# one merged image at 0x0, and the merged image is padded to the full 16 MB:
# flashing it wrote 0xFF over NVS and the history partition on every update,
# whatever the owner ticked. So no part may reach a data partition, and the
# partition table they are checked against is the one the sketch builds with.
parts = manifest["builds"][0]["parts"]
offsets = {part["path"]: part["offset"] for part in parts}
assert offsets == {
    "firmware/bootloader.bin": 0x0,
    "firmware/partitions.bin": 0x8000,
    "firmware/boot_app0.bin": 0xE000,
    "firmware/PomoCube-esp32s3.bin": 0x10000,
}, f"Unexpected installer parts: {offsets}"

table = {}
for line in (ROOT / "ESP32_S3_Pomodoro" / "partitions.csv").read_text(encoding="utf-8").splitlines():
    line = line.split("#", 1)[0].strip()
    if not line:
        continue
    name, kind, subtype, offset, size = [field.strip() for field in line.split(",")[:5]]
    table[name] = (kind, subtype, int(offset, 0), int(size, 0))
assert table["nvs"][2] == 0x9000, "NVS must stay at 0x9000 or every stored configuration is lost on update"
assert table["app0"][2] == 0x10000, "The installer writes the app at 0x10000"
assert table["app1"][1] == "ota_1", "The second app slot keeps future over-the-air updates possible"
end = 0
for name, (_, _, offset, size) in sorted(table.items(), key=lambda item: item[1][2]):
    assert offset >= end, f"Partition {name} overlaps the one before it"
    end = offset + size
assert end <= 16 * 1024 * 1024, "The partition table runs past the 16 MB flash"
data = [(offset, offset + size) for kind, _, offset, size in table.values() if kind == "data"
        and offset > 0xE000 + 0x2000 - 1]
for path, offset in offsets.items():
    if path.endswith("PomoCube-esp32s3.bin"):
        limit = table["app0"][2] + table["app0"][3]
        for start, stop in data:
            assert not (offset < stop and limit > start), f"{path} could reach a data partition"
nvs_start, nvs_stop = table["nvs"][2], table["nvs"][2] + table["nvs"][3]
assert offsets["firmware/partitions.bin"] + 0x1000 <= nvs_start, "The partition table part overlaps NVS"
assert offsets["firmware/boot_app0.bin"] >= nvs_stop, "boot_app0 overlaps NVS"

# The image's name lives in two places that never see each other: the manifest
# the browser reads, and the workflow step that copies the build output into the
# published site. Renaming one leaves a page that installs a 404 - and a 404 is
# served as HTML, so the failure surfaces as an unintelligible flashing error
# rather than as a missing file.
flasher = (ROOT / ".github" / "workflows" / "web-flasher.yml").read_text(encoding="utf-8")
for path in offsets:
    assert f"site/{path}" in flasher, f"The flasher workflow does not publish {path}"
assert "merged.bin" not in flasher, "The installer must not publish the padded merged image"

# With --site, the assembled site is checked too: an app image that outgrew its
# slot would be written straight over the second slot and the history after it.
if "--site" in sys.argv:
    site = pathlib.Path(sys.argv[sys.argv.index("--site") + 1])
    for path in offsets:
        assert (site / path).is_file(), f"{path} is missing from the assembled site"
    for path in ("esp-web-tools/install-button.js", "esp-web-tools/LICENSE"):
        assert (site / path).is_file(), f"{path} is missing from the assembled site"
    import zipfile
    import json
    lock = json.loads((ROOT / "web" / "focus-extension" / "manifest.json").read_text(encoding="utf-8"))
    for name in ("focus-lock.zip", "focus-lock-firefox.zip"):
        with zipfile.ZipFile(site / name) as archive:
            assert "manifest.json" in archive.namelist(), (
                f"{name} must hold manifest.json at its top, or the browser "
                "refuses the folder it unzips to")
            packed = json.loads(archive.read("manifest.json"))
            assert packed["version"] == lock["version"], f"{name} is not focus lock {lock['version']}"
            assert "README.md" not in archive.namelist(), f"{name} carries the README"
            # Every script either manifest names must be in the zip beside it.
            scripts = packed["background"].get("scripts") or [packed["background"].get("service_worker")]
            for script in scripts:
                assert script in archive.namelist(), f"{name} is missing {script}"
    with zipfile.ZipFile(site / "focus-lock-firefox.zip") as archive:
        firefox = json.loads(archive.read("manifest.json"))
    assert "service_worker" not in firefox["background"], "Firefox runs the background as an event page"
    assert firefox["browser_specific_settings"]["gecko"]["id"], "Firefox needs the add-on's id"
    assert firefox["browser_specific_settings"]["gecko"].get("data_collection_permissions") == {
        "required": ["none"]}, "Firefox's add-ons site needs the lock to say it collects nothing"
    assert "options_page" not in firefox and firefox["options_ui"]["page"] == "options.html"
    # Firefox's default would upgrade the read of http://pomocube.local to https.
    assert "upgrade-insecure-requests" not in firefox["content_security_policy"]["extension_pages"]
    app_size = (site / "firmware/PomoCube-esp32s3.bin").stat().st_size
    assert app_size <= table["app0"][3], "The app image is larger than its slot"
    assert (site / "firmware/partitions.bin").stat().st_size <= 0x1000

# Same failure, one file along: the workflow copies a fixed list of files into
# the site, so a page that grew a stylesheet or an image would deploy without it.
assert "web/flash/index.html web/flash/manifest.json" in flasher, (
    "The flasher workflow copies a fixed file list; keep the installer a single self-contained page"
)

# The flashing code is served beside the page, never from a CDN, where nobody
# checks the file each time an owner opens the page. The page loads it by
# relative path; the workflow puts it there through the script that refuses it
# unless it matches a pinned hash; and the page - whose figures copy that
# version's dialog - names the version the script pins.
assert 'src="esp-web-tools/install-button.js"' in page, (
    "The installer must load ESP Web Tools from its own site")
assert not re.search(r"<script[^>]*\ssrc=[\"']?(https?:)?//", page), (
    "The installer loads a script from another site")
assert "python scripts/fetch_esp_web_tools.py site" in flasher, (
    "The flasher workflow does not put ESP Web Tools beside the page")
fetcher = (ROOT / "scripts" / "fetch_esp_web_tools.py").read_text(encoding="utf-8")
pinned = re.search(r'^VERSION = "([0-9.]+)"$', fetcher, re.M)
assert pinned and re.search(r'^INTEGRITY = "sha512-[A-Za-z0-9+/]{86}=="$', fetcher, re.M), (
    "fetch_esp_web_tools.py must pin one version and its SHA-512")
assert f"esp-web-tools {pinned.group(1)}" in page, (
    f"The installer names another ESP Web Tools than the {pinned.group(1)} its build fetches")

# The card in the box carries the installer's address on paper. It is published
# beside the installer so it can be printed from there, and it must name the
# address the README gives - a card pointing at a stale address is a box with
# no way in.
assert "web/flash/card.html" in flasher, "The flasher workflow does not publish the box card"
readme = (ROOT / "README.md").read_text(encoding="utf-8")
installer = re.search(r"\*\*`https://([^`]+?)/?`\*\*", readme)
assert installer, "README no longer states the installer address in bold"
# <wbr> marks where the printed address may break; it is not part of it.
card = (ROOT / "web" / "flash" / "card.html").read_text(encoding="utf-8").replace("<wbr>", "")
assert installer.group(1) in card, "The box card does not carry the README's installer address"

# The cube's /focus page sends owners to the zipped focus lock on the installer
# site. The page is in flash and the zip is built by the workflow; nothing else
# connects the two, and a stale link is a download that 404s on the device.
assert "python scripts/build_focus_lock.py site" in flasher, (
    "The flasher workflow does not publish the focus lock")
for name in ("focus-lock.zip", "focus-lock-firefox.zip"):
    assert name in (ROOT / "scripts" / "build_focus_lock.py").read_text(encoding="utf-8")
guide = (ROOT / "ESP32_S3_Pomodoro" / "FocusGuide.h").read_text(encoding="utf-8")
assert "https://%s/focus-lock.zip" % installer.group(1).rstrip("/") in guide, (
    "The focus guide's download link does not point at the installer site's focus-lock.zip")
assert "https://%s/focus-lock-firefox.zip" % installer.group(1).rstrip("/") in guide, (
    "The focus guide's Firefox link does not point at the installer site's focus-lock-firefox.zip")

# The Focus link page draws the browser's extension card with the lock's
# version on it, so an owner can see whether the lock they loaded is current.
# Only the manifest moves that number otherwise.
lock_version = json.loads((ROOT / "web" / "focus-extension" / "manifest.json")
                          .read_text(encoding="utf-8"))["version"]
drawn = re.search(r"font-size='12' fill='#5f6368'>(\d+\.\d+\.\d+)</text>", guide)
assert drawn, "The focus guide no longer draws the lock's version"
assert drawn.group(1) == lock_version, (
    f"The focus guide draws focus lock {drawn.group(1)}, the manifest says {lock_version}")

print(f"Release metadata is consistent for firmware v{version}.")
