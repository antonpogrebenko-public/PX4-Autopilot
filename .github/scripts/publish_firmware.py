#!/usr/bin/env python3
"""Publish an Ariadne Lite firmware release to a th3seus release channel.

Standard library only, so no third-party code ever handles the release token.

Subcommands
-----------
tag-from-ref      print the release tag of a refs/tags/... ref; refuse other refs
notes             print the CHANGELOG.md section for a version (fails if absent)
verify            check downloaded release files against SHA256SUMS
check-playground  refuse unless the playground channel lists the version as
                  published with identical SHA-256 values (public GET, no token)
publish           verify, then declare -> PUT each file -> complete

The files are always the ones downloaded from the GitHub Release
(`gh release download`), never a job's own build output, so every publish
and every retry sends the same bytes.

Environment (publish): FIRMWARE_RELEASE_TOKEN (absent or empty -> "skipped",
exit 0) and FIRMWARE_API_URL (the stage's API base URL).

Request shape and value rules: change `firmware-release-channel`, design D4.
"""

import argparse
import hashlib
import http.client
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request

BOARD = "ariadne-lite"
TOKEN_HEADER = "X-Release-Token"

TAG_RE = re.compile(r"^v(?P<px4>\d+\.\d+\.\d+)-(?P<version>\d+\.\d+\.\d+(?:-rc\d+)?)$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+(-rc\d+)?$")
PX4_VERSION_RE = re.compile(r"^v\d+\.\d+\.\d+$")
GIT_SHA_RE = re.compile(r"^[0-9a-f]{40}$")


class PublishError(Exception):
    """A failure that ends the job with a message."""


# --------------------------------------------------------------------------
# Pure helpers


def parse_tag(tag):
    """Return (px4_version, version, is_prerelease) for a release tag."""
    m = TAG_RE.match(tag or "")
    if not m:
        raise PublishError(
            f"tag '{tag}' is not a release tag v<px4>-<vendor>[-rcN] (e.g. v1.16.1-1.0.0)")
    version = m.group("version")
    return "v" + m.group("px4"), version, "-rc" in version


def asset_names(version):
    return {
        "firmware": f"{BOARD}-{version}.px4",
        "bootloader": f"{BOARD}-bootloader-{version}.bin",
        "checksums": "SHA256SUMS",
    }


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def parse_sha256sums(text):
    sums = {}
    for line in text.splitlines():
        line = line.strip()
        if not line:
            continue
        m = re.match(r"^([0-9a-fA-F]{64})\s+\*?(\S+)$", line)
        if not m:
            raise PublishError(f"malformed SHA256SUMS line: {line!r}")
        sums[m.group(2)] = m.group(1).lower()
    return sums


def changelog_section(text, version):
    """Return the Keep-a-Changelog section body for `version`.

    A prerelease (1.0.0-rc1) uses its own section when present, otherwise the
    section of the version it is a candidate for (1.0.0).
    """
    candidates = [version]
    if "-rc" in version:
        candidates.append(version.split("-rc")[0])
    for v in candidates:
        m = re.search(r"^## \[" + re.escape(v) + r"\][^\n]*\n(.*?)(?=^## \[|\Z)", text,
                      re.MULTILINE | re.DOTALL)
        if m:
            body = m.group(1)
            # drop trailing link reference definitions ([1.0.0]: https://...)
            body = re.sub(r"^\[[^\]]+\]:\s*\S+\s*$", "", body, flags=re.MULTILINE)
            return body.strip()
    raise PublishError(f"CHANGELOG.md has no section for version {version}")


def verify_files(directory, version):
    """Check the three release files against SHA256SUMS; return asset list."""
    names = asset_names(version)
    paths = {kind: os.path.join(directory, name) for kind, name in names.items()}
    for kind, path in paths.items():
        if not os.path.isfile(path):
            raise PublishError(f"missing release file {os.path.basename(path)} ({kind})")

    with open(paths["checksums"]) as f:
        sums = parse_sha256sums(f.read())
    expected = {names["firmware"], names["bootloader"]}
    if set(sums) != expected:
        raise PublishError(
            f"SHA256SUMS must list exactly {sorted(expected)}, it lists {sorted(sums)}")

    assets = []
    for kind in ("firmware", "bootloader", "checksums"):
        path = paths[kind]
        digest = sha256_file(path)
        if kind != "checksums" and sums[names[kind]] != digest:
            raise PublishError(
                f"{names[kind]}: SHA-256 {digest} does not match SHA256SUMS ({sums[names[kind]]})")
        assets.append({
            "kind": kind,
            "filename": names[kind],
            "sha256": digest,
            "file_size_bytes": os.path.getsize(path),
        })
    return assets, paths


def build_declaration(tag, git_sha, release_notes, assets):
    px4_version, version, is_prerelease = parse_tag(tag)
    if not GIT_SHA_RE.match(git_sha or ""):
        raise PublishError(f"git_sha '{git_sha}' is not a full 40-character lowercase SHA")
    assert VERSION_RE.match(version) and PX4_VERSION_RE.match(px4_version)
    kinds = [a["kind"] for a in assets]
    if sorted(kinds) != ["bootloader", "checksums", "firmware"]:
        raise PublishError(f"need exactly one asset per kind, got {kinds}")
    return {
        "board": BOARD,
        "version": version,
        "px4_version": px4_version,
        "git_sha": git_sha,
        "release_notes": release_notes,
        "is_prerelease": is_prerelease,
        "assets": assets,
    }


# --------------------------------------------------------------------------
# HTTP


def _api_message(body):
    try:
        data = json.loads(body)
    except (ValueError, TypeError):
        return body.decode("utf-8", "replace") if isinstance(body, bytes) else str(body)
    if isinstance(data, dict):
        for key in ("detail", "message", "error"):
            if key in data:
                return json.dumps(data[key]) if not isinstance(data[key], str) else data[key]
    return json.dumps(data)


def api_json(method, url, token=None, payload=None):
    """Send a JSON request to the API; return (status, parsed body)."""
    data = None
    headers = {"Accept": "application/json"}
    if payload is not None:
        data = json.dumps(payload).encode()
        headers["Content-Type"] = "application/json"
    if token is not None:
        headers[TOKEN_HEADER] = token
    req = urllib.request.Request(url, data=data, method=method, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=60) as resp:
            body = resp.read()
            return resp.status, (json.loads(body) if body else None)
    except urllib.error.HTTPError as e:
        body = e.read()
        msg = _api_message(body)
        hint = ""
        if e.code == 409:
            hint = " (409: the version is already published, or an uploaded file does not match)"
        raise PublishError(f"{method} {url} failed with HTTP {e.code}{hint}: {msg}") from None
    except urllib.error.URLError as e:
        raise PublishError(f"{method} {url} failed: {e.reason}") from None


def put_file(url, headers, path):
    """PUT a file to a presigned URL sending exactly `headers`.

    Only Host and Content-Length are added, because HTTP/1.1 and S3 require
    them; any other header would break the presigned signature.
    """
    parts = urllib.parse.urlsplit(url)
    conn_cls = http.client.HTTPSConnection if parts.scheme == "https" else http.client.HTTPConnection
    conn = conn_cls(parts.netloc, timeout=120)
    target = parts.path or "/"
    if parts.query:
        target += "?" + parts.query
    with open(path, "rb") as f:
        body = f.read()
    lower = {k.lower() for k in headers}
    conn.putrequest("PUT", target, skip_host=True, skip_accept_encoding=True)
    if "host" not in lower:
        conn.putheader("Host", parts.netloc)
    for k, v in headers.items():
        conn.putheader(k, v)
    if "content-length" not in lower:
        conn.putheader("Content-Length", str(len(body)))
    conn.endheaders(body)
    resp = conn.getresponse()
    resp_body = resp.read()
    conn.close()
    if not 200 <= resp.status < 300:
        raise PublishError(
            f"PUT {os.path.basename(path)} failed with HTTP {resp.status}: "
            f"{resp_body.decode('utf-8', 'replace')[:500]}")


# --------------------------------------------------------------------------
# Commands


def tag_from_ref(ref):
    """Return the release tag named by a GitHub ref; refuse branches and others."""
    if not (ref or "").startswith("refs/tags/"):
        raise PublishError(f"'{ref}' is not a tag ref; run this from a release tag "
                           "(\"Use workflow from: <tag>\")")
    tag = ref[len("refs/tags/"):]
    parse_tag(tag)
    return tag


def cmd_tag_from_ref(args):
    print(tag_from_ref(args.ref))
    return 0


def cmd_notes(args):
    with open(args.changelog) as f:
        print(changelog_section(f.read(), args.version))
    return 0


def cmd_verify(args):
    _, version, _ = parse_tag(args.tag)
    assets, _ = verify_files(args.dir, version)
    for a in assets:
        print(f"OK {a['filename']} {a['sha256']} {a['file_size_bytes']}")
    return 0


def _releases_from_listing(data):
    if isinstance(data, dict):
        data = data.get("releases", data.get("items", []))
    if not isinstance(data, list):
        raise PublishError("unexpected playground listing shape")
    return data


def cmd_check_playground(args):
    _, version, _ = parse_tag(args.tag)
    assets, _ = verify_files(args.dir, version)
    base = args.listing_url.rstrip("/")
    url = f"{base}/api/firmware/{BOARD}/releases"
    _, data = api_json("GET", url)
    match = [r for r in _releases_from_listing(data) if r.get("version") == version]
    if not match:
        raise PublishError(f"playground does not list {BOARD} {version} as published ({url})")
    listed = {a.get("filename"): (a.get("sha256") or "").lower()
              for a in match[0].get("assets", [])}
    for a in assets:
        got = listed.get(a["filename"])
        if got != a["sha256"]:
            raise PublishError(
                f"playground {a['filename']}: SHA-256 {got or 'missing'} differs from the "
                f"GitHub Release ({a['sha256']})")
    print(f"playground lists {BOARD} {version} with identical SHA-256 for all "
          f"{len(assets)} files")
    return 0


def cmd_publish(args):
    token = os.environ.get("FIRMWARE_RELEASE_TOKEN", "")
    if not token:
        print("skipped: FIRMWARE_RELEASE_TOKEN is not set, nothing published")
        return 0
    api = (args.api_url or os.environ.get("FIRMWARE_API_URL", "")).rstrip("/")
    if not api:
        raise PublishError("FIRMWARE_API_URL is not set")

    px4_version, version, is_prerelease = parse_tag(args.tag)
    assets, paths = verify_files(args.dir, version)
    notes = ""
    if args.notes_file:
        with open(args.notes_file) as f:
            notes = f.read().strip()
    declaration = build_declaration(args.tag, args.git_sha, notes, assets)

    print(f"declaring {BOARD} {version} (PX4 {px4_version}, prerelease={is_prerelease}) at {api}")
    _, resp = api_json("POST", f"{api}/api/firmware/releases", token=token, payload=declaration)
    uploads = {u["filename"]: u for u in (resp or {}).get("uploads", [])}
    by_name = {a["filename"]: a for a in assets}
    if set(uploads) != set(by_name):
        raise PublishError(
            f"declare returned uploads for {sorted(uploads)}, expected {sorted(by_name)}")

    for kind in ("firmware", "bootloader", "checksums"):
        name = asset_names(version)[kind]
        up = uploads[name]
        put_file(up["url"], dict(up.get("headers") or {}), paths[kind])
        print(f"uploaded {name}")

    api_json("POST", f"{api}/api/firmware/releases/{BOARD}/{version}/complete", token=token)
    print(f"published {BOARD} {version}")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("tag-from-ref")
    p.add_argument("--ref", default=os.environ.get("GITHUB_REF", ""))
    p.set_defaults(func=cmd_tag_from_ref)

    p = sub.add_parser("notes")
    p.add_argument("--changelog", required=True)
    p.add_argument("--version", required=True)
    p.set_defaults(func=cmd_notes)

    p = sub.add_parser("verify")
    p.add_argument("--dir", required=True)
    p.add_argument("--tag", required=True)
    p.set_defaults(func=cmd_verify)

    p = sub.add_parser("check-playground")
    p.add_argument("--dir", required=True)
    p.add_argument("--tag", required=True)
    p.add_argument("--listing-url", required=True, help="playground API base URL")
    p.set_defaults(func=cmd_check_playground)

    p = sub.add_parser("publish")
    p.add_argument("--dir", required=True)
    p.add_argument("--tag", required=True)
    p.add_argument("--git-sha", required=True)
    p.add_argument("--notes-file")
    p.add_argument("--api-url", help="defaults to FIRMWARE_API_URL")
    p.set_defaults(func=cmd_publish)

    args = ap.parse_args(argv)
    try:
        return args.func(args)
    except PublishError as e:
        print(f"::error::{e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
