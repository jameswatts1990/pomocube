#!/usr/bin/env python3
"""Regenerates the README screenshots in docs/images/ from the real pages.

The images had drifted from the firmware without anyone noticing: the wordmark
still read "Pomo", the dashboard carried an eyebrow DESIGN.md 2d had removed,
and History wore the arrow icon 2e replaced with a bar chart. A screenshot is
the first thing a prospective owner judges the product by, and nothing in CI
can tell an old picture from a new one, so they are rebuilt from the pages
themselves rather than touched up by hand.

Two sources, because the pages live in two places:

  * The installer is a static file in web/flash/. It is served from a local
    http://127.0.0.1 server (Web Serial needs a secure context, and localhost
    counts as one) and captured with no cube at all.
  * Everything else is served by the cube. There is no host build of the web
    app - the Connectivity pages need the board's WebServer, Wi-Fi and stores - so
    these are captured from a real cube on the network, signed in with its PIN.

Usage:

    python scripts/capture_screenshots.py                     # installer only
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
"""

import argparse
import functools
import http.server
import os
import shutil
import socketserver
import sys
import threading
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "images"
FLASH = ROOT / "web" / "flash"

# Widths in CSS pixels, at device scale factor 2, so each file is twice these.
# They are the widths the README's existing images were taken at: 1100 is wide
# enough for the two-column dashboard and Help grids, 390 is a common phone.
DESKTOP = {"width": 1100, "height": 900}
PHONE = {"width": 390, "height": 844}
INSTALLER = {"width": 640, "height": 900}
SETUP = {"width": 820, "height": 800}
SCALE = 2

CUBE_SHOTS = ("dashboard", "dashboard-phone", "history", "help-gestures", "help-screens")
ALL_SHOTS = ("installer",) + CUBE_SHOTS + ("setup",)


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

    Only the installer's CDN script leaves the machine. The local server and
    the cube are always reached directly: a cube is on the owner's own network,
    and a proxy would not find it.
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
    # and the installer's CDN element. Fonts are the system stack, so once the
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
    server, url = serve_flash()
    try:
        context = browser.new_context(viewport=INSTALLER, device_scale_factor=SCALE)
        page = context.new_page()
        page.goto(url)
        settle(page)
        # The custom element comes from unpkg. Give it its own few seconds; if
        # it never arrives the page shows its stalled note, which is not what
        # the README should picture.
        try:
            page.wait_for_function("!!customElements.get('esp-web-install-button')",
                                   timeout=8000)
        except Exception as error:
            print("  warning: the installer's button script did not load from unpkg.com"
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
