#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Check that a release tag, VERSION and CHANGELOG.md agree; optionally write the release notes.

    scripts/release_check.py vX.Y.Z[-pre] [--notes FILE] [--root DIR]

- the tag is vMAJOR.MINOR.PATCH[-pre] (SemVer 2.0.0, no build metadata: Zephyr's VERSION
  cannot carry it);
- VERSION (VERSION_MAJOR, VERSION_MINOR, PATCHLEVEL, EXTRAVERSION) gives the same version;
- CHANGELOG.md has a '## [X.Y.Z[-pre]] - YYYY-MM-DD' heading whose section is not empty.

The section runs to the next '## [' heading (or the link definitions at the end). With --notes
it is written to FILE, without leading or trailing blank lines. The section needs at least
one '- ' entry, and the version may have only one heading. Exit 1 with a message on stderr
on any mismatch; FILE is then not written.
"""

import argparse
import datetime
import pathlib
import re
import sys

_NUM = r"(?:0|[1-9][0-9]*)"
_PRE_ID = r"(?:0|[1-9][0-9]*|[0-9]*[A-Za-z-][0-9A-Za-z-]*)"
TAG_RE = re.compile(rf"^v({_NUM})\.({_NUM})\.({_NUM})(?:-({_PRE_ID}(?:\.{_PRE_ID})*))?$")
VERSION_KEYS = ("VERSION_MAJOR", "VERSION_MINOR", "PATCHLEVEL", "VERSION_TWEAK", "EXTRAVERSION")
LINK_DEF_RE = re.compile(r"^\[[^\]]+\]:\s")


class ReleaseError(Exception):
    pass


def version_from_tag(tag):
    if not TAG_RE.fullmatch(tag):
        raise ReleaseError(f"tag {tag!r} is not vMAJOR.MINOR.PATCH[-pre] (SemVer 2.0.0)")
    return tag[1:]


def version_from_file(path):
    fields = {}
    for line in path.read_text().splitlines():
        key = next((k for k in VERSION_KEYS if re.match(rf"^\s*{k}(?![A-Z0-9_])", line)), None)
        if key is None:
            continue
        m = re.fullmatch(rf"\s*{key}[ \t]*=[ \t]*([^\s=]*)[ \t]*", line)
        if not m:
            raise ReleaseError(f"{path}: malformed line '{line}' (expected '{key} = <value>')")
        fields[key] = m.group(1)
    for key in ("VERSION_MAJOR", "VERSION_MINOR", "PATCHLEVEL"):
        if not re.fullmatch(_NUM, fields.get(key, "")):
            raise ReleaseError(f"{path}: {key} missing or not a number")
    version = f"{fields['VERSION_MAJOR']}.{fields['VERSION_MINOR']}.{fields['PATCHLEVEL']}"
    if fields.get("EXTRAVERSION"):
        version += "-" + fields["EXTRAVERSION"]
    return version


def changelog_section(path, version):
    lines = path.read_text().splitlines()
    prefix = f"## [{version}]"
    starts = [i for i, line in enumerate(lines) if line.startswith(prefix)]
    if len(starts) > 1:
        raise ReleaseError(f"{path}: {len(starts)} headings for {version} (lines "
                           + ", ".join(str(i + 1) for i in starts) + ")")
    heading = re.compile(rf"## \[{re.escape(version)}\] - (\S+)\s*")
    m = heading.fullmatch(lines[starts[0]]) if starts else None
    if not m:
        raise ReleaseError(f"{path}: no '## [{version}] - YYYY-MM-DD' heading "
                           "(move [Unreleased] under the version before tagging)")
    date = m.group(1)
    try:
        if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", date):
            raise ValueError
        datetime.date.fromisoformat(date)
    except ValueError:
        raise ReleaseError(f"{path}: heading of {version} has date '{date}', "
                           "not a valid YYYY-MM-DD") from None
    body = []
    for line in lines[starts[0] + 1:]:
        if line.startswith("## [") or LINK_DEF_RE.match(line):
            break
        body.append(line)
    text = "\n".join(body).strip("\n")
    if not text.strip():
        raise ReleaseError(f"{path}: section of {version} is empty")
    if not any(line.lstrip().startswith("- ") for line in body):
        raise ReleaseError(f"{path}: section of {version} has no '- ' entry")
    return text + "\n"


def check(tag, root):
    version = version_from_tag(tag)
    in_file = version_from_file(root / "VERSION")
    if in_file != version:
        raise ReleaseError(f"VERSION says {in_file}, tag is {tag}")
    return version, changelog_section(root / "CHANGELOG.md", version)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("tag", help="release tag, e.g. v0.1.0 or v0.1.0-rc.1")
    p.add_argument("--notes", type=pathlib.Path, help="write the CHANGELOG section here")
    p.add_argument("--root", type=pathlib.Path,
                   default=pathlib.Path(__file__).resolve().parents[1],
                   help="repo root with VERSION and CHANGELOG.md (default: this repo)")
    args = p.parse_args(argv)
    try:
        version, notes = check(args.tag, args.root)
    except (ReleaseError, OSError) as e:
        print(f"release_check: {e}", file=sys.stderr)
        return 1
    if args.notes:
        args.notes.write_text(notes)
    print(f"release_check: {args.tag} OK (VERSION {version}, CHANGELOG section "
          f"{len(notes.splitlines())} lines)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
