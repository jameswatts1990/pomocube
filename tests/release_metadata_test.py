import json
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
assert manifest.get("new_install_prompt_erase") is True, "First installs must prompt to erase"
# The firmware speaks no Improv Serial - Wi-Fi is chosen on the cube's own AP -
# so without this the dialog waits ten seconds for a provisioning handshake that
# never comes, and the owner reads that pause as a failed install. Zero makes ESP
# Web Tools skip the wait entirely.
assert manifest.get("new_install_improv_wait_time") == 0, "The cube has no Improv Serial to wait for"
assert manifest["builds"][0]["chipFamily"] == "ESP32-S3"
assert manifest["builds"][0]["parts"][0]["offset"] == 0

# The image's name lives in two places that never see each other: the manifest
# the browser reads, and the workflow step that copies the build output into the
# published site. Renaming one leaves a page that installs a 404 - and a 404 is
# served as HTML, so the failure surfaces as an unintelligible flashing error
# rather than as a missing file.
binary = manifest["builds"][0]["parts"][0]["path"]
assert binary == "firmware/PomoCube-esp32s3.bin", "Unexpected firmware path in the browser manifest"
flasher = (ROOT / ".github" / "workflows" / "web-flasher.yml").read_text(encoding="utf-8")
assert f"site/{binary}" in flasher, "The flasher workflow does not publish the image the manifest asks for"

# Same failure, one file along: the workflow copies a fixed list of files into
# the site, so a page that grew a stylesheet or an image would deploy without it.
assert "web/flash/index.html web/flash/manifest.json" in flasher, (
    "The flasher workflow copies a fixed file list; keep the installer a single self-contained page"
)

print(f"Release metadata is consistent for firmware v{version}.")

