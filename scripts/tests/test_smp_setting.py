# SPDX-License-Identifier: Apache-2.0
"""Tests for scripts/smp_setting.py: the settings name a KEY is written under."""
import pathlib
import sys
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))

from smp_setting import setting_name  # noqa: E402


class SettingName(unittest.TestCase):
    def test_bare_key_is_an_app_field(self):
        self.assertEqual(setting_name("port"), "app/port")

    def test_node_field_keeps_its_tree(self):
        self.assertEqual(setting_name("node/roam_rssi"), "node/roam_rssi")
        self.assertEqual(setting_name("app/port"), "app/port")

    def test_other_tree_or_empty_key_is_refused(self):
        for key in ("wifi/x", "node/", "/port"):
            with self.subTest(key=key), self.assertRaises(SystemExit):
                setting_name(key)


if __name__ == "__main__":
    unittest.main()
