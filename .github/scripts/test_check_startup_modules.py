#!/usr/bin/env python3
"""Unit tests for check_startup_modules.py.

Run: python3 -m unittest discover -s .github/scripts -p 'test_*.py'
Standard library only.
"""

import contextlib
import io
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import check_startup_modules as csm  # noqa: E402

FW_APPS = """#!/bin/sh
# Standard apps for fixed wing
control_allocator start
fw_rate_control start
airspeed_selector start
#old_module start
if param greater -s FW_AT_APPLY 0
then
\tfw_autotune_attitude_control start
fi
land_detector start fixedwing
"""

MC_APPS = """#!/bin/sh
mc_rate_control start
mc_hover_thrust_estimator start
"""


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.init_dir = os.path.join(self.tmp.name, "init.d")
        os.mkdir(self.init_dir)

    def write(self, name, text):
        path = os.path.join(self.tmp.name, name) if name == "boardconfig" else os.path.join(self.init_dir, name)
        with open(path, "w") as f:
            f.write(text)
        return path

    def run_check(self, boardconfig):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = csm.main(["--boardconfig", self.write("boardconfig", boardconfig), "--init-dir", self.init_dir])
        return rc, out.getvalue()


class TestStartedModules(Base):
    def test_lists_started_modules_including_conditional_ones_and_skips_comments(self):
        self.write("rc.fw_apps", FW_APPS)
        started = csm.started_modules(self.init_dir)
        self.assertEqual(
            sorted(started),
            ["airspeed_selector", "control_allocator", "fw_autotune_attitude_control",
             "fw_rate_control", "land_detector"],
        )
        self.assertEqual(started["airspeed_selector"], ["rc.fw_apps"])

    def test_only_reads_vehicle_apps_scripts(self):
        self.write("rc.sensors", "ms4525do start -X\n")
        self.write("rc.mc_apps", MC_APPS)
        self.assertEqual(sorted(csm.started_modules(self.init_dir)), ["mc_hover_thrust_estimator", "mc_rate_control"])


class TestMain(Base):
    def test_passes_when_every_started_module_is_built(self):
        self.write("rc.mc_apps", MC_APPS)
        rc, out = self.run_check(
            "CONFIG_MODULES_MC_RATE_CONTROL=y\nCONFIG_MODULES_MC_HOVER_THRUST_ESTIMATOR=y\n")
        self.assertEqual(rc, 0, out)
        self.assertIn("2 modules", out)

    def test_fails_and_names_a_started_module_that_is_not_built(self):
        self.write("rc.fw_apps", FW_APPS)
        rc, out = self.run_check(
            "CONFIG_MODULES_CONTROL_ALLOCATOR=y\n"
            "CONFIG_MODULES_FW_RATE_CONTROL=y\n"
            "# CONFIG_MODULES_AIRSPEED_SELECTOR is not set\n"
            "CONFIG_MODULES_FW_AUTOTUNE_ATTITUDE_CONTROL=y\n"
            "CONFIG_MODULES_LAND_DETECTOR=y\n")
        self.assertEqual(rc, 1)
        self.assertIn("::error::airspeed_selector", out)
        self.assertIn("CONFIG_MODULES_AIRSPEED_SELECTOR", out)
        self.assertIn("rc.fw_apps", out)
        self.assertNotIn("::error::fw_rate_control", out)

    def test_fails_when_no_vehicle_apps_script_is_found(self):
        rc, out = self.run_check("CONFIG_MODULES_COMMANDER=y\n")
        self.assertEqual(rc, 1)
        self.assertIn("no rc.*_apps", out)


if __name__ == "__main__":
    unittest.main()
