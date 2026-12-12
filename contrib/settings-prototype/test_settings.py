# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests for the iptsd settings prototype. Run with: python3 -m unittest -v"""

import os
import subprocess
import sys
import tempfile
import unittest

import iptsd_settings_common as common

HERE = os.path.dirname(os.path.abspath(__file__))
HELPER = os.path.join(HERE, "iptsd-settings-helper")

SAMPLE = """\
[Config]
# InvertX = false

[Touchscreen]
##
## Ignore all touchscreen inputs if a palm was registered.
##
# DisableOnPalm = true
# DisableOnPalmHoldoff = 300
# DisableOnStylus = false
# DisableOnStylusHoldoff = 200

[Touchpad]
# DisableOnPalm = false
"""


class Etc(tempfile.TemporaryDirectory):
    def __init__(self, conf=SAMPLE):
        super().__init__()
        with open(os.path.join(self.name, "iptsd.conf"), "w") as f:
            f.write(conf)

    def __enter__(self):
        super().__enter__()
        return self


def helper(etc, *args):
    return subprocess.run(
        [sys.executable, HELPER, "--no-restart", "--etc", etc, *args],
        capture_output=True,
        text=True,
    )


class ParseTests(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(
            common.parse_assignment("Touchscreen.DisableOnPalm=TRUE"),
            ("Touchscreen", "DisableOnPalm", "true"),
        )
        self.assertEqual(
            common.parse_assignment("Touchscreen.DisableOnStylusHoldoff=0200"),
            ("Touchscreen", "DisableOnStylusHoldoff", "200"),
        )

    def test_invalid(self):
        for arg in [
            "Touchscreen.Nope=1",
            "Touchpad.DisableOnPalm=true",
            "Touchscreen.DisableOnPalm=maybe",
            "Touchscreen.DisableOnPalmHoldoff=-1",
            "Touchscreen.DisableOnPalmHoldoff=2001",
            "Touchscreen.DisableOnPalmHoldoff=1e3",
            "Touchscreen.DisableOnPalm",
            "Touchscreen.DisableOnPalm=true\n[Evil]",
        ]:
            with self.assertRaises(ValueError, msg=arg):
                common.parse_assignment(arg)


class ReadTests(unittest.TestCase):
    def test_defaults_come_from_sample_config(self):
        with Etc() as d:
            eff = common.read_effective(d.name)
        self.assertEqual(eff[("Touchscreen", "DisableOnPalm")], ("true", "default"))
        self.assertEqual(eff[("Touchscreen", "DisableOnStylusHoldoff")], ("200", "default"))

    def test_fallback_without_files(self):
        with tempfile.TemporaryDirectory() as d:
            eff = common.read_effective(d)
        self.assertEqual(eff[("Touchscreen", "DisableOnPalm")], ("false", "default"))
        self.assertEqual(eff[("Touchscreen", "DisableOnPalmHoldoff")], ("0", "default"))

    def test_config_and_dropin_override_in_order(self):
        with Etc(SAMPLE + "\n[Touchscreen]\nDisableOnStylus = true\n") as d:
            os.makedirs(os.path.join(d.name, "iptsd.d"))
            with open(os.path.join(d.name, "iptsd.d", "50-user.conf"), "w") as f:
                f.write("[Touchscreen]\nDisableOnStylus = false\nDisableOnPalm = false\n")
            with open(os.path.join(d.name, "iptsd.d", common.DROPIN_NAME), "w") as f:
                f.write("[Touchscreen]\nDisableOnPalm = true\n")
            eff = common.read_effective(d.name)
        self.assertEqual(eff[("Touchscreen", "DisableOnStylus")], ("false", "config"))
        self.assertEqual(eff[("Touchscreen", "DisableOnPalm")], ("true", "app"))


class HelperTests(unittest.TestCase):
    def test_write_and_read_back(self):
        with Etc() as d:
            r = helper(
                d.name,
                "Touchscreen.DisableOnPalm=false",
                "Touchscreen.DisableOnStylus=true",
                "Touchscreen.DisableOnStylusHoldoff=250",
            )
            self.assertEqual(r.returncode, 0, r.stderr)
            eff = common.read_effective(d.name)
            self.assertEqual(eff[("Touchscreen", "DisableOnPalm")], ("false", "app"))
            self.assertEqual(eff[("Touchscreen", "DisableOnStylus")], ("true", "app"))
            self.assertEqual(eff[("Touchscreen", "DisableOnStylusHoldoff")], ("250", "app"))
            self.assertEqual(eff[("Touchscreen", "DisableOnPalmHoldoff")], ("300", "default"))

            mode = os.stat(os.path.join(d.name, "iptsd.d", common.DROPIN_NAME)).st_mode & 0o777
            self.assertEqual(mode, 0o644)

    def test_rejects_invalid_and_writes_nothing(self):
        with Etc() as d:
            r = helper(d.name, "Touchscreen.DisableOnPalm=true", "Touchscreen.Bad=1")
            self.assertEqual(r.returncode, 2)
            self.assertFalse(os.path.exists(os.path.join(d.name, "iptsd.d", common.DROPIN_NAME)))

    def test_reset(self):
        with Etc() as d:
            helper(d.name, "Touchscreen.DisableOnPalm=false")
            r = helper(d.name, "--reset")
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertFalse(os.path.exists(os.path.join(d.name, "iptsd.d", common.DROPIN_NAME)))
            self.assertEqual(
                common.read_effective(d.name)[("Touchscreen", "DisableOnPalm")],
                ("true", "default"),
            )

    def test_reset_and_assignments_conflict(self):
        with Etc() as d:
            self.assertNotEqual(helper(d.name, "--reset", "Touchscreen.DisableOnPalm=true").returncode, 0)
            self.assertNotEqual(helper(d.name).returncode, 0)


if __name__ == "__main__":
    unittest.main()
