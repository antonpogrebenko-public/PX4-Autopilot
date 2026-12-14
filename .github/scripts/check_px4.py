#!/usr/bin/env python3
"""Check a built .px4 file for the Ariadne Lite fork CI (stdlib only).

- image_size must not exceed image_maxsize (names the overflow if it does)
- board_id must be the expected board ID (42024 by default)
- with --expect-tag, the embedded version (the .px4 "git_identity" field and,
  if given, PX4_GIT_TAG_STR in the generated build_git_version.h) must equal
  the release tag exactly

Usage:
  check_px4.py FILE.px4 [--board-id 42024] [--expect-tag TAG] [--git-header H]
"""

import argparse
import json
import re
import sys


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("px4")
    ap.add_argument("--board-id", type=int, default=42024)
    ap.add_argument("--expect-tag")
    ap.add_argument("--git-header", help="build/<target>/src/lib/version/build_git_version.h")
    args = ap.parse_args(argv)

    with open(args.px4) as f:
        desc = json.load(f)

    size = int(desc["image_size"])
    maxsize = int(desc["image_maxsize"])
    ok = True

    print(f"board_id      {desc.get('board_id')}")
    print(f"git_identity  {desc.get('git_identity')}")
    print(f"image_size    {size}")
    print(f"image_maxsize {maxsize}")
    print(f"headroom      {maxsize - size} bytes ({100.0 * size / maxsize:.1f}% used)")

    if size > maxsize:
        print(f"::error::firmware image is {size - maxsize} bytes larger than image_maxsize "
              f"({size} > {maxsize})")
        ok = False

    if int(desc.get("board_id", -1)) != args.board_id:
        print(f"::error::board_id is {desc.get('board_id')}, expected {args.board_id}")
        ok = False

    if args.expect_tag:
        ident = desc.get("git_identity", "")
        if ident != args.expect_tag:
            print(f"::error::.px4 git_identity '{ident}' does not equal tag '{args.expect_tag}'")
            ok = False
        if args.git_header:
            with open(args.git_header) as f:
                m = re.search(r'#define\s+PX4_GIT_TAG_STR\s+"([^"]*)"', f.read())
            tag_str = m.group(1) if m else None
            print(f"PX4_GIT_TAG_STR {tag_str}")
            if tag_str != args.expect_tag:
                print(f"::error::PX4_GIT_TAG_STR '{tag_str}' does not equal tag '{args.expect_tag}'")
                ok = False

    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
