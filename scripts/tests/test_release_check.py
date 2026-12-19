# SPDX-License-Identifier: Apache-2.0
"""Unit tests of scripts/release_check.py (python3 -m unittest discover -s scripts/tests)."""

import pathlib
import subprocess
import sys
import tempfile
import textwrap
import unittest

SCRIPT = pathlib.Path(__file__).resolve().parents[1] / "release_check.py"

HEAD = """\
# Changelog

All notable changes to this project are documented here.

## [Unreleased]

### Added

- Something not released yet.

"""


def version_file(major, minor, patch, extra=""):
    return (f"VERSION_MAJOR = {major}\nVERSION_MINOR = {minor}\nPATCHLEVEL = {patch}\n"
            f"VERSION_TWEAK = 0\nEXTRAVERSION = {extra}\n")


class ReleaseCheck(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def write(self, version, changelog):
        (self.root / "VERSION").write_text(version)
        (self.root / "CHANGELOG.md").write_text(changelog)

    def run_check(self, tag, *extra):
        return subprocess.run([sys.executable, str(SCRIPT), tag, "--root", str(self.root), *extra],
                              capture_output=True, text=True)

    def test_ok(self):
        self.write(version_file(0, 1, 0), HEAD + textwrap.dedent("""\
            ## [0.1.0] - 2026-12-20

            ### Added

            - First release.
            """))
        r = self.run_check("v0.1.0")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("0.1.0", r.stdout)

    def test_prerelease_with_extraversion(self):
        self.write(version_file(0, 0, 1, "rc.1"), HEAD + textwrap.dedent("""\
            ## [0.0.1-rc.1] - 2026-12-20

            - Dry run of the release job.
            """))
        r = self.run_check("v0.0.1-rc.1")
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_prerelease_tag_without_extraversion_fails(self):
        self.write(version_file(0, 0, 1), HEAD + "## [0.0.1-rc.1] - 2026-12-20\n\n- x\n")
        r = self.run_check("v0.0.1-rc.1")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("VERSION says 0.0.1", r.stderr)

    def test_tag_version_mismatch(self):
        self.write(version_file(0, 2, 0), HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n")
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("VERSION says 0.2.0", r.stderr)
        self.assertIn("v0.1.0", r.stderr)

    def test_missing_heading(self):
        self.write(version_file(0, 1, 1), HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n")
        r = self.run_check("v0.1.1")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("no '## [0.1.1] - YYYY-MM-DD' heading", r.stderr)

    def test_heading_without_date(self):
        self.write(version_file(0, 1, 0), HEAD + "## [0.1.0]\n\n- x\n")
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("no '## [0.1.0] - YYYY-MM-DD' heading", r.stderr)

    def test_heading_with_impossible_date(self):
        self.write(version_file(0, 1, 0), HEAD + "## [0.1.0] - 2026-13-40\n\n- x\n")
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("2026-13-40", r.stderr)

    def test_empty_section(self):
        self.write(version_file(0, 1, 0), HEAD + textwrap.dedent("""\
            ## [0.1.0] - 2026-12-20


            ## [0.0.1] - 2026-12-01

            - Older.
            """))
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("section of 0.1.0 is empty", r.stderr)

    def test_malformed_tags(self):
        self.write(version_file(0, 1, 0), HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n")
        for tag in ("0.1.0", "v0.1", "v01.1.0", "v0.1.0-", "v0.1.0-rc..1", "v0.1.0-01",
                    "v0.1.0+build.5", "v0.1.0-rc_1", "release-0.1.0", "v0.1.0\n",
                    "v1.0.0-1.01"):
            with self.subTest(tag=tag):
                r = self.run_check(tag)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn("not vMAJOR.MINOR.PATCH[-pre]", r.stderr)

    def test_unreleased_only(self):
        self.write(version_file(0, 1, 0), HEAD)
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("no '## [0.1.0] - YYYY-MM-DD' heading", r.stderr)

    def test_notes_stop_at_next_heading(self):
        self.write(version_file(0, 2, 0), HEAD + textwrap.dedent("""\
            ## [0.2.0] - 2026-12-20

            ### Added

            - New thing.

            ### Fixed

            - Old bug.

            ## [0.1.0] - 2026-12-01

            - Must not appear.

            [0.2.0]: https://example.invalid/compare/v0.1.0...v0.2.0
            """))
        notes = self.root / "out" / "notes.md"
        notes.parent.mkdir()
        r = self.run_check("v0.2.0", "--notes", str(notes))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(notes.read_text(),
                         "### Added\n\n- New thing.\n\n### Fixed\n\n- Old bug.\n")

    def test_notes_of_last_section_stop_at_link_definitions(self):
        self.write(version_file(0, 1, 0), HEAD + textwrap.dedent("""\
            ## [0.1.0] - 2026-12-01

            - Only entry.

            [unreleased]: https://example.invalid/compare/v0.1.0...HEAD
            [0.1.0]: https://example.invalid/releases/tag/v0.1.0
            """))
        notes = self.root / "notes.md"
        r = self.run_check("v0.1.0", "--notes", str(notes))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(notes.read_text(), "- Only entry.\n")

    def test_notes_not_written_on_failure(self):
        self.write(version_file(0, 2, 0), HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n")
        notes = self.root / "notes.md"
        r = self.run_check("v0.1.0", "--notes", str(notes))
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(notes.exists())

    def test_semver_prerelease_forms_accepted(self):
        # Examples from the SemVer 2.0.0 spec (item 9) and its grammar.
        for extra in ("alpha-1.0a", "0a", "x.7.z.92"):
            with self.subTest(extra=extra):
                self.write(version_file(1, 0, 0, extra),
                           HEAD + f"## [1.0.0-{extra}] - 2026-12-20\n\n- x\n")
                r = self.run_check(f"v1.0.0-{extra}")
                self.assertEqual(r.returncode, 0, r.stderr)

    def test_extraversion_rc1_vs_tag_rc_dot_1(self):
        self.write(version_file(0, 1, 0, "rc1"), HEAD + "## [0.1.0-rc.1] - 2026-12-20\n\n- x\n")
        r = self.run_check("v0.1.0-rc.1")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("VERSION says 0.1.0-rc1, tag is v0.1.0-rc.1", r.stderr)

    def test_malformed_version_lines(self):
        changelog = HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n"
        for bad in ("VERSION_MINOR = 1 # minor", "PATCHLEVEL: 0", "EXTRAVERSION = rc 1",
                    "VERSION_MAJOR == 0"):
            with self.subTest(line=bad):
                good = version_file(0, 1, 0).splitlines()
                key = bad.split()[0].rstrip(":")
                lines = [bad if ln.startswith(key + " ") else ln for ln in good]
                self.write("\n".join(lines) + "\n", changelog)
                r = self.run_check("v0.1.0")
                self.assertNotEqual(r.returncode, 0)
                self.assertIn(f"malformed line '{bad}'", r.stderr)

    def test_section_without_bullet(self):
        self.write(version_file(0, 1, 0), HEAD + textwrap.dedent("""\
            ## [0.1.0] - 2026-12-20

            ### Added

            ## [0.0.1] - 2026-12-01

            - Older.
            """))
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("section of 0.1.0 has no '- ' entry", r.stderr)

    def test_duplicate_heading(self):
        self.write(version_file(0, 1, 0), HEAD + textwrap.dedent("""\
            ## [0.1.0] - 2026-12-20

            - New.

            ## [0.1.0] - 2026-12-01

            - Old copy.
            """))
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("2 headings for 0.1.0", r.stderr)

    def test_missing_version_field(self):
        self.write("VERSION_MAJOR = 0\nVERSION_MINOR = 1\n", HEAD + "## [0.1.0] - 2026-12-20\n\n- x\n")
        r = self.run_check("v0.1.0")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("PATCHLEVEL", r.stderr)


if __name__ == "__main__":
    unittest.main()
