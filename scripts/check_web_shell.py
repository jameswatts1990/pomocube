#!/usr/bin/env python3
"""Guards on how the on-device site assembles and serves a page.

Every failure this file rejects was silent on hardware. The cube reports
nothing, the serial log stays clean, and the owner is served a page that is
merely missing most of itself - which is exactly what happened: the stylesheet
was inlined into every response, the two largest pages needed a contiguous
allocation the heap could not always meet, and Arduino's String operator+
invalidates the whole accumulated temporary when a reallocation fails. Settings
and Help arrived containing their footer timestamp and nothing else.

So this checks the shape of the fix rather than the symptom:

  1. The stylesheet is a single flash literal with balanced braces, and it is
     served from its own cached route rather than pasted into each page.
  2. Nothing assembles a page with a String operator+ chain. The whole document
     goes out through sendPage(), in pieces, with += everywhere else.
  3. pageHead() reserves at least the shell it then builds, the tab bar's
     drawn marks included. The reserve that drifted 3 KB short of the sheet
     is what made every page realloc on a fragmented heap in the first place,
     and nothing noticed for months.
  4. The stylesheet URL carries the firmware version, so an immutable cache
     entry can never outlive the sheet it holds.
  5. Every page offers the browser's clock, the sign-in page included, and
     /clock answers without a session. That is what lets a phone on the setup
     network set a cube that lost its clock with its battery (A15): the only
     page such a phone can open there before the PIN is the sign-in page, and
     nothing on hardware says when the offer has quietly gone missing.
  6. No rule in the sheet styles a bare nav. The tab bar's rules name
     .topbar nav, because Help's jump list is a <nav> too and wore the whole
     bar - ink ground, shadow, field and links forced side by side - when
     they did not.
  7. History editing (B11): /history/exclude, /restore, /trim and /note are
     POST routes that ask for a session and answer with a 303 back to the
     page, and the functions that build the editable session list, the
     amendment redirect and its notice use += throughout - the session list is
     the largest fragment the history page carries, and the one an operator+
     chain would empty.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Connectivity is split across one file per page or route family; the checks
# below read them as one, so a function is found whichever file it lives in.
SOURCES = sorted((ROOT / "ESP32_S3_Pomodoro").glob("Connectivity*.cpp"))
# Where the tab bar's drawn marks live; they are part of every page's shell.
PAGES = ROOT / "ESP32_S3_Pomodoro" / "ConnectivityPages.h"
HISTORY = ROOT / "ESP32_S3_Pomodoro" / "HistoryStore.cpp"

# Calls that return a String, so a + beside one is a String operator+.
STRING_CALLS = ("String(", "escapeHtml(", "htmlEscape(", "durationLabel(",
                "localTimeLabel(", "jsonStringField(", "noteFor(", "clockValue(")

BACKSLASH = chr(92)


def literal_text(lines):
    """The concatenated content of the C string literals on these lines."""
    out = []
    for line in lines:
        i, in_string, escaped = 0, False, False
        while i < len(line):
            char = line[i]
            if in_string:
                if escaped:
                    escaped = False
                    out.append(char)
                elif char == BACKSLASH:
                    escaped = True
                elif char == '"':
                    in_string = False
                else:
                    out.append(char)
            else:
                if char == '"':
                    in_string = True
                elif char == "/" and line[i + 1:i + 2] == "/":
                    break
            i += 1
    return "".join(out)


def code_only(lines):
    """The code on these lines with comments dropped and every string literal
    reduced to an empty one, so a '+' inside copy is not read as an operator."""
    out = []
    for line in lines:
        i, text, in_string, escaped = 0, [], False, False
        while i < len(line):
            char = line[i]
            if in_string:
                if escaped:
                    escaped = False
                elif char == BACKSLASH:
                    escaped = True
                elif char == '"':
                    in_string = False
                    text.append('"')
            elif char == '"':
                in_string = True
                text.append('"')
            elif char == "'" and line[i + 2:i + 3] == "'":
                text.append("' '")  # a char literal such as '+'
                i += 2
            elif char == "/" and line[i + 1:i + 2] == "/":
                break
            else:
                text.append(char)
            i += 1
        out.append("".join(text))
    return "\n".join(out)


def operator_plus_chains(lines):
    """Statements in these lines that join Strings with a binary +."""
    found = []
    for statement in re.split(r"[;{}]", code_only(lines)):
        if not re.search(r"(?<![+])\+(?![+=])", statement):
            continue
        if '""' in statement or any(call in statement for call in STRING_CALLS):
            found.append(" ".join(statement.split())[:70])
    return found


def function_body(lines, signature):
    """The lines of a top-level function, from its signature to its closing brace."""
    for index, line in enumerate(lines):
        if line.startswith(signature):
            for end in range(index, len(lines)):
                if lines[end] == "}":
                    return lines[index:end + 1]
            break
    return None


def main():
    lines = "\n".join(path.read_text(encoding="utf-8")
                      for path in SOURCES).split("\n")
    failures = []

    # ---------------------------------------------------------------- the sheet
    start = next((i for i, l in enumerate(lines)
                  if l.startswith("static const char STYLESHEET[] =")), None)
    if start is None:
        print("FAIL: no STYLESHEET literal in ConnectivityShell.cpp")
        return 1
    end = next(i for i in range(start + 1, len(lines)) if lines[i].strip() == ";")
    sheet = literal_text(lines[start + 1:end])

    if not sheet:
        failures.append("the STYLESHEET literal is empty")
    if sheet.count("{") != sheet.count("}"):
        failures.append(
            "the stylesheet has %d '{' against %d '}' - a truncated rule takes "
            "every rule after it down with it" % (sheet.count("{"), sheet.count("}")))
    if "<style" in sheet or "</style" in sheet:
        failures.append("the stylesheet contains a <style> tag; it is served as CSS")
    # The tab bar is not the only <nav>: Help's jump list is one too. Rules
    # written against a bare nav drew that list as a second ink bar, its links
    # in ink on ink in the light theme, and nothing anywhere reported it.
    for block in re.finditer(r"([^{}]+)\{", sheet):
        for selector in block.group(1).split(","):
            selector = selector.strip()
            if (re.search(r"(^|[\s>+~(])nav\b", selector)
                    and not selector.startswith(".topbar nav")):
                failures.append(
                    "the sheet styles a bare nav (%s); the tab bar's rules name "
                    ".topbar nav, or Help's jump list wears them too" % selector)

    # ------------------------------------------------------- how pages are sent
    source = "\n".join(lines)

    # A page is head + body + foot, sent as three writes. Any operator+ chain
    # feeding a response is the failure mode this file exists to prevent: on a
    # failed reallocation the temporary does not truncate, it empties.
    for match in re.finditer(r'server_\.send\(\s*\d+\s*,\s*"text/html"\s*,\s*([^;]*);',
                             source, re.S):
        argument = match.group(1).strip()
        if argument.startswith('""'):
            continue  # sendPage() opening a streamed response
        if "+" in argument:
            failures.append(
                "a text/html response is built with String operator+: %s"
                % " ".join(argument.split())[:70])

    if "sendPage(" not in source:
        failures.append("sendPage() is gone; pages are being assembled whole again")

    # ---------------------------------------------------------- the shell's own
    head = function_body(lines, "String Connectivity::pageHead(")
    nav = function_body(lines, "String Connectivity::navigation(")
    if head is None or nav is None:
        failures.append("pageHead() or navigation() not found")
        shell = ""
    else:
        # The nav is appended to the same String inside pageHead(), so it is
        # part of what the reserve has to cover. Measuring the head alone is how
        # the old reserve came to sit 3 KB under what it was reserving for.
        shell = literal_text(head) + literal_text(nav)
        # The tabs' marks are SVGs in ConnectivityPages.h that the nav appends,
        # so their bytes are part of the shell even though they sit outside the
        # function - most of it, in fact. This used to look for the gear as a
        # static in the .cpp files, as it was declared before it moved to the
        # header, found nothing, and measured the shell without any mark; one
        # that cannot be found now fails rather than counting as nothing.
        pages = PAGES.read_text(encoding="utf-8").splitlines()
        for name in sorted(set(re.findall(r"\bNAV_[A-Z]+\b", code_only(nav)))):
            at = next((i for i, l in enumerate(pages)
                       if l.startswith("inline const char %s[] =" % name)), None)
            if at is None:
                failures.append("the nav appends %s, which is not defined in "
                                "ConnectivityPages.h; its bytes go unmeasured" % name)
                continue
            end = next(i for i in range(at, len(pages))
                       if code_only([pages[i]]).rstrip().endswith(";"))
            shell += literal_text(pages[at:end + 1])
        reserve = re.search(r"html\.reserve\((\d+)\)", "\n".join(head))
        if not reserve:
            failures.append("pageHead() no longer reserves before assembling")
        elif int(reserve.group(1)) < len(shell):
            failures.append(
                "pageHead() reserves %s bytes for a shell of %d - every page "
                "will reallocate" % (reserve.group(1), len(shell)))
        if "STYLESHEET" in "\n".join(head):
            failures.append("pageHead() inlines the stylesheet again")
        if "/style.css?v=" not in shell:
            failures.append(
                "the stylesheet link carries no version; an immutable cache "
                "entry would outlive the sheet it holds")

    # ------------------------------------------------------- the browser clock
    if head is not None and "fetch('/clock'" not in literal_text(head):
        failures.append(
            "pageHead() no longer offers the browser's clock; a cube on its "
            "setup network after a flat battery has no other way to the time")
    login = function_body(lines, "void Connectivity::requireLogin(")
    if login is None or "sendPage(" not in "\n".join(login):
        failures.append(
            "the sign-in page is not sent through sendPage(), so it does not "
            "carry the clock offer the setup network depends on")
    clock = function_body(lines, "void Connectivity::handleClock(")
    if clock is None:
        failures.append("handleClock() not found")
    else:
        clock_text = "\n".join(clock)
        if "authenticated(" in clock_text:
            failures.append(
                "/clock asks for a session; the setup network's sign-in page "
                "could no longer set the time")
        if "browserClockVerdict(" not in clock_text:
            failures.append(
                "/clock no longer goes through browserClockVerdict(), the rule "
                "that a time server's clock is never moved by a browser")
    if 'server_.on("/clock", HTTP_POST' not in source:
        failures.append("/clock is not routed")

    # ------------------------------------------------------------- the route
    if 'server_.on("/style.css"' not in source:
        failures.append("/style.css is not routed")
    if "If-None-Match" not in source:
        failures.append(
            "If-None-Match is not collected, so the sheet can never answer 304")

    # ----------------------------------------------- the home-screen manifest
    # The manifest and its icons are fixed for a firmware, so they are served
    # like the sheet: versioned in the page head, immutable, answered 304. A
    # head that names them unversioned would keep an old icon on a phone
    # through every update.
    for route, handler in (("/app.webmanifest", "handleWebManifest()"),
                           ("/icon-180.png", "handleAppIcon(180)"),
                           ("/icon-192.png", "handleAppIcon(192)"),
                           ("/icon-512.png", "handleAppIcon(512)")):
        if 'server_.on("%s", HTTP_GET, [this]() { %s; });' % (route, handler) not in source:
            failures.append("%s is not routed to %s" % (route, handler))
    if head is not None:
        head_text = literal_text(head)
        for href in ("/app.webmanifest?v=", "/icon-180.png?v="):
            if href not in head_text:
                failures.append("the page head does not name %s with its version" % href)
    for name in ("void Connectivity::handleWebManifest(", "void Connectivity::handleAppIcon("):
        body = function_body(lines, name)
        if body is None or "versionedNotModified()" not in "\n".join(body):
            failures.append("%s) does not answer through versionedNotModified()" % name[5:])
            continue
        for chain in operator_plus_chains(body):
            failures.append("%s) builds with String operator+: %s" % (name[5:], chain))
    cached = function_body(lines, "bool Connectivity::versionedNotModified(")
    if cached is None or "immutable" not in literal_text(cached) or "304" not in "\n".join(cached):
        failures.append("versionedNotModified() no longer answers 304 or marks the reply immutable")
    icons = (ROOT / "ESP32_S3_Pomodoro" / "AppIcons.h").read_text(encoding="utf-8")
    for size in (180, 192, 512):
        found = re.search(r"APP_ICON_%d\[\] PROGMEM = \{([^}]*)\}" % size, icons)
        if not found:
            failures.append("AppIcons.h has no %d px icon" % size)
            continue
        data = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-fA-F]{2})", found.group(1)))
        if data[:8] != b"\x89PNG\r\n\x1a\n" or data[12:16] != b"IHDR":
            failures.append("APP_ICON_%d is not a PNG" % size)
        elif (int.from_bytes(data[16:20], "big"), int.from_bytes(data[20:24], "big")) != (size, size):
            failures.append("APP_ICON_%d is not %d px square" % (size, size))

    # ------------------------------------------ the signed-in browser's powers
    # Pause, Resume and End session on Today, and the settings backup, act for
    # the signed-in browser. Each asks for the session before anything else, so
    # the session cookie's SameSite rule is what stops another site's form.
    for name in ("void Connectivity::handleLiveControl(",
                 "void Connectivity::handleSettingsBackup(",
                 "void Connectivity::handleSettingsRestoreDone("):
        body = function_body(lines, name)
        if body is None:
            failures.append("%s) not found" % name[5:])
            continue
        code = [l.strip() for l in body[1:] if l.strip() and not l.strip().startswith("//")]
        signed_in = next((i for i, l in enumerate(code) if "authenticated()" in l), None)
        acts = next((i for i, l in enumerate(code)
                     if "answerRemoteCommand(" in l or "writeSettingsBackup(" in l
                     or "readSettingsBackup(" in l), None)
        if signed_in is None or acts is None or signed_in > acts:
            failures.append("%s) acts before it asks for a session" % name[5:])
        for chain in operator_plus_chains(body):
            failures.append("%s) builds with String operator+: %s" % (name[5:], chain))
    upload = function_body(lines, "void Connectivity::handleSettingsRestoreUpload(")
    if upload is None or "authenticated(false)" not in "\n".join(upload) \
            or "SETTINGS_BACKUP_MAX_BYTES" not in "\n".join(upload):
        failures.append("the restore upload no longer checks the session and its bound "
                        "before keeping what arrives")
    backup = function_body(lines, "void Connectivity::handleSettingsBackup(")
    if backup is not None and "CONTENT_LENGTH_UNKNOWN" not in "\n".join(backup):
        failures.append("the settings backup is assembled whole instead of streamed")

    # ------------------------------------------------------ history editing
    history_lines = HISTORY.read_text(encoding="utf-8").split("\n")
    routes = {
        "/history/exclude": "handleHistoryExclude",
        "/history/restore": "handleHistoryRestore",
        "/history/trim": "handleHistoryTrim",
        "/history/note": "handleHistoryNote",
    }
    for route, handler in routes.items():
        if 'server_.on("%s", HTTP_POST, [this]() { %s(); });' % (route, handler) not in source:
            failures.append("%s is not routed as a POST to %s()" % (route, handler))
        body = function_body(lines, "void Connectivity::%s(" % handler)
        if body is None:
            failures.append("%s() not found" % handler)
            continue
        text = code_only(body)
        first = next((l.strip() for l in body[1:] if l.strip()), "")
        if not first.startswith("if (!authenticated()) return requireLogin();"):
            failures.append("%s() does not ask for a session before anything else" % handler)
        if "amendRedirect(" not in text:
            failures.append("%s() does not answer through amendRedirect()" % handler)
        if "amendPlace(" not in text:
            failures.append("%s() does not read its place through amendPlace()" % handler)
    redirect = function_body(lines, "void Connectivity::amendRedirect(")
    if redirect is None or "server_.send(303)" not in "\n".join(redirect):
        failures.append("amendRedirect() does not answer with a 303 to the history page")
    built = {
        "Connectivity::amendPlace": function_body(lines, "bool Connectivity::amendPlace("),
        "Connectivity::amendRedirect": redirect,
        "Connectivity::amendNotice": function_body(lines, "String Connectivity::amendNotice("),
        "HistoryStore::sessionsHtml": function_body(history_lines,
                                                    "String HistoryStore::sessionsHtml("),
    }
    for handler in routes.values():
        built["Connectivity::" + handler] = function_body(lines, "void Connectivity::%s(" % handler)
    for name, body in built.items():
        if body is None:
            failures.append("%s() not found" % name)
            continue
        for chain in operator_plus_chains(body):
            failures.append("%s() builds with String operator+: %s" % (name, chain))
    sessions = built["HistoryStore::sessionsHtml"]
    if sessions is not None:
        sessions_text = "\n".join(sessions)
        if "escapeHtml(note)" not in sessions_text:
            failures.append("sessionsHtml() puts a session note on the page unescaped")
        for route in routes:
            if route.split("/")[-1] not in literal_text(sessions):
                failures.append("sessionsHtml() offers no form for %s" % route)
    history_page = function_body(lines, "void Connectivity::handleHistory(")
    if history_page is None or "sessionsHtml(0, 20, false, timeLocale(), true," not in "\n".join(history_page):
        failures.append("the history page no longer asks for the editable session list")

    if failures:
        for failure in failures:
            print("FAIL: %s" % failure)
        return 1

    print("stylesheet %d bytes in flash, %d rules, served from /style.css"
          % (len(sheet), sheet.count("{")))
    print("page shell %d bytes including the nav, streamed around the body"
          % len(shell))
    print("every page offers the browser's clock, the setup network's sign-in page included")
    print("history editing: %d POST routes, each signed in, answered with a 303, "
          "built with +=" % len(routes))
    print("the home-screen manifest and three icons served versioned and immutable")
    print("live controls and the settings backup ask for a session first; the backup streams")
    print("the web shell holds together")
    return 0


if __name__ == "__main__":
    sys.exit(main())
