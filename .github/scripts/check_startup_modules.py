#!/usr/bin/env python3
"""Check that the board builds every module the vehicle startup scripts start
(Ariadne Lite fork CI, stdlib only).

PX4's ROMFS puts rc.<vehicle>_apps scripts (rc.mc_apps, rc.fw_apps, ...) in
the image for the vehicle types a board builds. Each one starts modules by
name, some under a parameter condition. A module missing from the board
config is not caught by the build: "<module> start" just fails at boot, and
whatever depends on it goes quiet (1.0.0 shipped without airspeed_selector,
so no airspeed reached the estimator, the controllers or QGroundControl).

Reads the built ROMFS init.d (build/<target>/etc/init.d) and the resolved
board config (build/<target>/boardconfig), and fails for every module that is
started but whose CONFIG_MODULES_<NAME> is not set.

Usage:
  check_startup_modules.py --boardconfig build/T/boardconfig --init-dir build/T/etc/init.d
"""

import argparse
import glob
import os
import re
import sys

START_RE = re.compile(r"^\s*([a-z0-9_]+)\s+start\b")


def started_modules(init_dir):
    """Map module name -> list of rc.*_apps scripts that start it."""
    started = {}
    for path in sorted(glob.glob(os.path.join(init_dir, "rc.*_apps"))):
        name = os.path.basename(path)
        with open(path) as f:
            for line in f:
                if line.lstrip().startswith("#"):
                    continue
                m = START_RE.match(line)
                if m:
                    scripts = started.setdefault(m.group(1), [])
                    if name not in scripts:
                        scripts.append(name)
    return started


def enabled_symbols(boardconfig):
    with open(boardconfig) as f:
        return {m.group(1) for m in re.finditer(r"^(CONFIG_\w+)=y\s*$", f.read(), re.M)}


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--boardconfig", required=True)
    ap.add_argument("--init-dir", required=True)
    args = ap.parse_args(argv)

    started = started_modules(args.init_dir)
    if not started:
        print(f"::error::no rc.*_apps script starting any module found in {args.init_dir}")
        return 1

    enabled = enabled_symbols(args.boardconfig)
    missing = []
    for module in sorted(started):
        symbol = f"CONFIG_MODULES_{module.upper()}"
        scripts = ", ".join(started[module])
        if symbol in enabled:
            print(f"ok       {module:34} {scripts}")
        else:
            missing.append(module)
            print(f"::error::{module} is started by {scripts} but {symbol} is not set in the board config")

    if missing:
        return 1
    print(f"all {len(started)} modules started by the vehicle startup scripts are built")
    return 0


if __name__ == "__main__":
    sys.exit(main())
