#!/usr/bin/env python3
"""The changelog's part of a release.

changelog.py notes            print what is under [Unreleased]
changelog.py release 1.2.3    move it under a heading for that version, dated today
"""
import datetime
import pathlib
import re
import sys

PATH = pathlib.Path(__file__).resolve().parent.parent / "CHANGELOG.md"
HEADING = "## [Unreleased]\n"

text = PATH.read_text(encoding="utf-8")
if text.count(HEADING) != 1:
    sys.exit("changelog: CHANGELOG.md needs one '## [Unreleased]' heading")
before, after = text.split(HEADING)
following = re.search(r"^## \[", after, re.M)
end = following.start() if following else len(after)
notes, older = after[:end].strip(), after[end:]
if not re.search(r"^- ", notes, re.M):
    sys.exit("changelog: nothing is listed under [Unreleased]")

if sys.argv[1:] == ["notes"]:
    print(notes)
elif len(sys.argv) == 3 and sys.argv[1] == "release":
    heading = f"## [{sys.argv[2]}] - {datetime.date.today().isoformat()}"
    PATH.write_text(f"{before}{HEADING}\n{heading}\n\n{notes}\n" + (f"\n{older}" if older else ""), encoding="utf-8")
else:
    sys.exit(__doc__)
