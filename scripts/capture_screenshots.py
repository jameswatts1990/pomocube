#!/usr/bin/env python3
"""Regenerates the README screenshots in docs/images/ from the real pages.

The images had drifted from the firmware without anyone noticing: the wordmark
still read "Pomo", the dashboard carried an eyebrow DESIGN.md 2d had removed,
and History wore the arrow icon 2e replaced with a bar chart. A screenshot is
the first thing a prospective owner judges the product by, and nothing in CI
can tell an old picture from a new one, so they are rebuilt from the pages
themselves rather than touched up by hand.

Three sources, because the pages live in three places:

  * The installer is a static file in web/flash/. It is served from a local
    http://127.0.0.1 server (Web Serial needs a secure context, and localhost
    counts as one) and captured with no cube at all.
  * The focus lock is the extension in web/focus-extension/, loaded unpacked
    into Playwright's own Chromium. A stand-in cube on 127.0.0.1 answers its
    /focus.json with a work timer running, so the lock is pictured holding
    sites back. No cube is needed for this either.
  * Everything else is served by the cube. There is no host build of the web
    app - the Connectivity pages need the board's WebServer, Wi-Fi and stores - so
    these are captured from a real cube on the network, signed in with its PIN.

Usage:

    python scripts/capture_screenshots.py                     # installer and focus lock
    python scripts/capture_screenshots.py --cube http://pomocube.local --pin 123456
    python scripts/capture_screenshots.py --cube http://192.168.1.40 --only dashboard,history

The PIN can come from POMO_PIN instead of the command line. Signing in takes
one of the cube's four browser slots; the script signs out again at the end.

For pictures worth publishing, prepare the cube first: give the four sides
their example names (Writing, Email, Reading, Admin), have a week or so of
history on it, and leave a work timer running so the dashboard and phone shots
show the live panel. The setup wizard (web-setup.png) is only served before
setup is finished, so it is captured only with --setup, from a cube that has
just been installed with Erase device ticked.

Needs Python Playwright (pip install playwright). It uses an installed
Chromium where one is found - set CHROMIUM to its path to choose - and
Playwright's own browser otherwise (python -m playwright install chromium).
The focus lock always uses Playwright's full Chromium, unless CHROMIUM names
one: the headless shell loads no extensions.
"""

import argparse
import functools
import http.server
import json
import os
import shutil
import socketserver
import sys
import tempfile
import threading
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "images"
FLASH = ROOT / "web" / "flash"
LOCK = ROOT / "web" / "focus-extension"

# Widths in CSS pixels, at device scale factor 2, so each file is twice these.
# They are the widths the README's existing images were taken at: 1100 is wide
# enough for the two-column dashboard and Help grids, 390 is a common phone.
DESKTOP = {"width": 1100, "height": 900}
PHONE = {"width": 390, "height": 844}
INSTALLER = {"width": 640, "height": 900}
SETUP = {"width": 820, "height": 800}
# The lock's settings open in a tab; above 1000 px they take two columns, the
# steps beside the Now panel. The popup is drawn 340 px wide (popup.html).
# The settings window is taller than the picture, so the sticky Save bar sits
# below the part captured rather than across the group cards.
LOCK_SETTINGS = {"width": 1100, "height": 1600}
LOCK_POPUP = {"width": 340, "height": 200}
LOCK_PAUSE = {"width": 900, "height": 640}
SCALE = 2

CUBE_SHOTS = ("dashboard", "dashboard-phone", "history", "help-gestures", "help-screens")
ALL_SHOTS = ("installer", "focus-lock") + CUBE_SHOTS + ("setup",)

# What the stand-in cube tells the lock: side 1, Writing, a Pomodoro with
# eighteen minutes and a bit to go - the README's own example.
LOCK_ANSWER = {"focus": True, "active": True, "timing": True, "paused": False, "break": False,
               "phase": "running", "endsInSec": 1100, "activity": "Writing", "side": 1}


def find_chromium():
    explicit = os.environ.get("CHROMIUM")
    if explicit:
        return explicit
    for candidate in ("/opt/pw-browsers/chromium/chrome-linux/chrome",
                      "/opt/pw-browsers/chromium"):
        path = Path(candidate)
        if path.is_file() and os.access(path, os.X_OK):
            return str(path)
    for name in ("chromium", "chromium-browser", "google-chrome"):
        found = shutil.which(name)
        if found:
            return found
    return None


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def serve_flash():
    """A throwaway local server for web/flash/, on a free port."""
    handler = functools.partial(QuietHandler, directory=str(FLASH))
    server = socketserver.TCPServer(("127.0.0.1", 0), handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    return server, "http://127.0.0.1:%d/" % server.server_address[1]


def proxy_settings(cube):
    """Chromium ignores HTTPS_PROXY, so pass it on where one is set.

    Nothing the captures load should leave the machine - the installer's
    flashing code is served beside it - so this only keeps a stray request
    behaving as it would in the owner's browser. The local server and the cube
    are always reached directly: a cube is on the owner's own network, and a
    proxy would not find it.
    """
    server = os.environ.get("HTTPS_PROXY") or os.environ.get("https_proxy")
    if not server:
        return None
    bypass = ["127.0.0.1", "localhost", "*.local"]
    if cube:
        bypass.append(urllib.parse.urlparse(cube).hostname)
    return {"server": server, "bypass": ",".join(bypass)}


def settle(page):
    # The pages are static once delivered, apart from the live panel's poll
    # and the installer's script module. Fonts are the system stack, so once the
    # network is quiet what is on screen is what an owner would see.
    page.wait_for_load_state("networkidle")
    page.wait_for_timeout(400)


def section_clip(page, heading, grid_selector):
    """The box from an h2 to the end of the grid that follows it."""
    box = page.evaluate(
        """([heading, gridSelector]) => {
             const h = [...document.querySelectorAll('h2')]
               .find(e => e.textContent.trim() === heading);
             if (!h) return null;
             let grid = h.nextElementSibling;
             while (grid && !grid.matches(gridSelector)) grid = grid.nextElementSibling;
             if (!grid) return null;
             const a = h.getBoundingClientRect(), b = grid.getBoundingClientRect();
             const main = document.querySelector('main').getBoundingClientRect();
             const pad = 24;
             return {x: Math.max(0, main.left - pad), y: a.top + scrollY - pad,
                     width: main.width + 2 * pad, height: b.bottom - a.top + 2 * pad};
           }""",
        [heading, grid_selector])
    if box is None:
        raise RuntimeError("Help has no '%s' section followed by %s" % (heading, grid_selector))
    return box


def capture_installer(browser, written):
    # The page loads its flashing code from beside itself, as on the
    # published site; put the pinned copy there if it is not already.
    if not (FLASH / "esp-web-tools" / "install-button.js").is_file():
        sys.path.insert(0, str(ROOT / "scripts"))
        import fetch_esp_web_tools
        fetch_esp_web_tools.fetch(FLASH)
    server, url = serve_flash()
    try:
        context = browser.new_context(viewport=INSTALLER, device_scale_factor=SCALE)
        page = context.new_page()
        page.goto(url)
        settle(page)
        # The custom element is a script module. Give it its own few seconds;
        # if it never arrives the page shows its stalled note, which is not
        # what the README should picture.
        try:
            page.wait_for_function("!!customElements.get('esp-web-install-button')",
                                   timeout=8000)
        except Exception as error:
            print("  warning: the installer's button script did not load"
                  " (%s); the capture shows the page without it" % error.__class__.__name__,
                  file=sys.stderr)
        page.wait_for_timeout(300)
        # The hero, the choice between a new cube and an update, and the
        # Install card down to its button. The figures below it are the
        # page's own business; the README only has to show where to start.
        bottom = page.evaluate(
            "document.querySelector('esp-web-install-button').closest('li')"
            ".getBoundingClientRect().bottom + scrollY + 10")
        path = OUT / "installer.png"
        page.screenshot(path=str(path), full_page=True,
                        clip={"x": 0, "y": 0, "width": INSTALLER["width"], "height": bottom})
        written.append(path)
        context.close()
    finally:
        server.shutdown()


def serve_stand_in_cube():
    """A cube that only answers the focus link, always with LOCK_ANSWER."""
    body = json.dumps(LOCK_ANSWER).encode()

    class Cube(QuietHandler):
        def do_GET(self):
            focus = self.path.startswith("/focus.json")
            self.send_response(200)
            self.send_header("Content-Type", "application/json" if focus else "text/html")
            self.end_headers()
            self.wfile.write(body if focus else b"<p>cube</p>")

    server = socketserver.TCPServer(("127.0.0.1", 0), Cube)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, "http://127.0.0.1:%d" % server.server_address[1]


def capture_focus_lock(playwright, written):
    """The lock's settings, its toolbar popup and the pause page, holding sites back."""
    server, stand_in = serve_stand_in_cube()
    # The link reads as an owner's does: pomocube.local, which this browser
    # alone resolves to the stand-in.
    port = stand_in.rsplit(":", 1)[1]
    with tempfile.TemporaryDirectory() as tmp:
        # Host access granted up front, as the owner grants it at Save.
        ext = Path(tmp) / "ext"
        shutil.copytree(LOCK, ext)
        manifest = json.loads((ext / "manifest.json").read_text(encoding="utf-8"))
        manifest["host_permissions"] = manifest.get("optional_host_permissions", [])
        (ext / "manifest.json").write_text(json.dumps(manifest), encoding="utf-8")

        options = {"headless": True, "viewport": LOCK_SETTINGS, "device_scale_factor": SCALE,
                   "args": ["--disable-extensions-except=%s" % ext, "--load-extension=%s" % ext,
                            "--host-resolver-rules=MAP pomocube.local:80 127.0.0.1:%s" % port]}
        if os.environ.get("CHROMIUM"):
            options["executable_path"] = os.environ["CHROMIUM"]
        else:
            options["channel"] = "chromium"
        context = playwright.chromium.launch_persistent_context(str(Path(tmp) / "profile"),
                                                                **options)
        try:
            worker = context.service_workers[0] if context.service_workers \
                else context.wait_for_event("serviceworker")
            base = worker.url.rsplit("/", 1)[0]
            # The starter lists as a new install has them, the link pasted and
            # checked. Two polls: one already in flight read the store before
            # the write.
            worker.evaluate(
                """async (link) => {
                     await ensureSettingsLayout();
                     await api.storage.local.set({ layout: SETTINGS_LAYOUT, link });
                     await pollOnce();
                     await pollOnce();
                   }""",
                "http://pomocube.local/focus.json?token=5d1e8a0c47b9f236")
            # The tab the install opened by itself is not the one pictured.
            for page in context.pages:
                if page.url.startswith(base):
                    page.close()

            page = context.new_page()
            page.goto(base + "/options.html")
            settle(page)
            # Down to the first two rows of group cards, with their logos.
            bottom = page.evaluate(
                "[...document.querySelectorAll('#groupsMain .group')].slice(0, 4)"
                ".reduce((b, e) => Math.max(b, e.getBoundingClientRect().bottom), 0) + 6")
            path = OUT / "focus-lock-settings.png"
            page.screenshot(path=str(path),
                            clip={"x": 0, "y": 0, "width": LOCK_SETTINGS["width"], "height": bottom})
            written.append(path)

            page.set_viewport_size(LOCK_POPUP)
            page.goto(base + "/popup.html")
            settle(page)
            path = OUT / "focus-lock-popup.png"
            page.screenshot(path=str(path), full_page=True)
            written.append(path)

            page.set_viewport_size(LOCK_PAUSE)
            page.goto(base + "/blocked.html?site=youtube.com")
            settle(page)
            path = OUT / "focus-lock-paused.png"
            page.screenshot(path=str(path))
            written.append(path)
        finally:
            context.close()
            server.shutdown()


def sign_in(context, cube, pin):
    page = context.new_page()
    page.goto(cube + "/login")
    page.fill("input[name=pin]", pin)
    with page.expect_navigation():
        page.press("input[name=pin]", "Enter")
    if "/login" in page.url:
        raise RuntimeError("The cube refused the PIN. Check it on the glass under Device PIN.")
    return page


def sign_out(page, cube):
    try:
        page.goto(cube + "/status")
        page.locator("form[action='/logout'] button").click()
    except Exception:
        print("  warning: could not sign out; remove this browser on Device if it lingers",
              file=sys.stderr)


def capture_cube(browser, cube, pin, wanted, include_setup, written):
    context = browser.new_context(viewport=DESKTOP, device_scale_factor=SCALE)
    page = sign_in(context, cube, pin)

    if include_setup and "setup" in wanted:
        setup = context.new_page()
        setup.set_viewport_size(SETUP)
        setup.goto(cube + "/setup?step=1")
        settle(setup)
        if "/setup" not in setup.url:
            print("  skipped web-setup.png: this cube has finished setup, so the wizard"
                  " is not served", file=sys.stderr)
        else:
            path = OUT / "web-setup.png"
            setup.screenshot(path=str(path))
            written.append(path)
        setup.close()

    if "dashboard" in wanted:
        page.goto(cube + "/")
        settle(page)
        path = OUT / "web-dashboard.png"
        page.screenshot(path=str(path), full_page=True)
        written.append(path)

    if "history" in wanted:
        page.goto(cube + "/history")
        settle(page)
        path = OUT / "web-history.png"
        page.screenshot(path=str(path), full_page=True)
        written.append(path)

    if "help-gestures" in wanted or "help-screens" in wanted:
        page.goto(cube + "/help")
        settle(page)
        if "help-gestures" in wanted:
            path = OUT / "web-help-gestures.png"
            page.screenshot(path=str(path), full_page=True,
                            clip=section_clip(page, "Gestures", ".help-grid"))
            written.append(path)
        if "help-screens" in wanted:
            path = OUT / "web-help-screens.png"
            page.screenshot(path=str(path), full_page=True,
                            clip=section_clip(page, "The screens", ".screen-grid"))
            written.append(path)

    if "dashboard-phone" in wanted:
        # The same session cookie, a phone-sized window: only the first screen,
        # which is what the README's narrow image shows.
        phone = context.new_page()
        phone.set_viewport_size(PHONE)
        phone.goto(cube + "/")
        settle(phone)
        path = OUT / "web-dashboard-phone.png"
        phone.screenshot(path=str(path))
        written.append(path)
        phone.close()

    sign_out(page, cube)
    context.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--cube", help="the cube's address, e.g. http://pomocube.local")
    parser.add_argument("--pin", default=os.environ.get("POMO_PIN"),
                        help="the cube's six-digit PIN (or set POMO_PIN)")
    parser.add_argument("--only", help="comma-separated subset of: " + ", ".join(ALL_SHOTS))
    parser.add_argument("--setup", action="store_true",
                        help="also capture the wizard, from a cube that has not finished setup")
    args = parser.parse_args()

    wanted = set(ALL_SHOTS)
    if args.only:
        wanted = {name.strip() for name in args.only.split(",") if name.strip()}
        unknown = wanted - set(ALL_SHOTS)
        if unknown:
            parser.error("unknown shot(s): " + ", ".join(sorted(unknown)))
    if args.setup:
        wanted.add("setup")

    cube = args.cube.rstrip("/") if args.cube else None
    if cube and not cube.startswith(("http://", "https://")):
        cube = "http://" + cube
    if cube and not args.pin:
        parser.error("--cube needs the PIN: pass --pin or set POMO_PIN")

    try:
        from playwright.sync_api import Error as PlaywrightError, sync_playwright
    except ImportError:
        print("Python Playwright is not installed: pip install playwright", file=sys.stderr)
        return 2

    OUT.mkdir(parents=True, exist_ok=True)
    written = []
    with sync_playwright() as p:
        options = {}
        executable = find_chromium()
        if executable:
            options["executable_path"] = executable
        proxy = proxy_settings(cube)
        if proxy:
            options["proxy"] = proxy
        browser = p.chromium.launch(**options)
        try:
            if "installer" in wanted:
                capture_installer(browser, written)
            if "focus-lock" in wanted:
                capture_focus_lock(p, written)
            if cube and wanted & (set(CUBE_SHOTS) | {"setup"}):
                capture_cube(browser, cube, args.pin, wanted, args.setup, written)
        except RuntimeError as error:
            print("error: %s" % error, file=sys.stderr)
            return 1
        except PlaywrightError as error:
            # Almost always an address that does not answer: a cube asleep, on
            # another network, or behind client isolation (USER_GUIDE).
            print("error: could not reach %s: %s" % (cube, str(error).splitlines()[0]),
                  file=sys.stderr)
            return 1
        finally:
            browser.close()

    for path in written:
        print("wrote", path.relative_to(ROOT))
    missing = [name for name in CUBE_SHOTS if name in wanted] if not cube else []
    if missing:
        print("not captured without --cube: " + ", ".join(missing))
    return 0


if __name__ == "__main__":
    sys.exit(main())
