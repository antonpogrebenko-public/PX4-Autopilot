#!/usr/bin/env python3
"""Unit tests for publish_firmware.py against a local stub release channel.

Run: python3 -m unittest discover -s .github/scripts -p 'test_*.py'
Standard library only.
"""

import base64
import contextlib
import hashlib
import io
import json
import os
import re
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from unittest import mock

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import publish_firmware as pf  # noqa: E402

TOKEN = "test-token"
SHA = "0123456789abcdef0123456789abcdef01234567"


class StubChannel:
    """In-memory release channel + presigned-upload target (one stage)."""

    def __init__(self):
        self.releases = {}        # version -> {"state", "decl", "objects"}
        self.requests = []        # (method, path, headers dict, body bytes)
        self.fail_complete = 0    # answer 409 to the next N completes
        self.extra_upload_headers = {"x-amz-sdk-checksum-algorithm": "SHA256"}
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), self._handler())
        self.base = f"http://127.0.0.1:{self.server.server_address[1]}"
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()

    def published(self, version):
        r = self.releases.get(version)
        return r is not None and r["state"] == "published"

    def _handler(self):
        stub = self

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def _send(self, code, obj=None):
                body = json.dumps(obj).encode() if obj is not None else b""
                self.send_response(code)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def _read(self):
                n = int(self.headers.get("Content-Length") or 0)
                body = self.rfile.read(n) if n else b""
                stub.requests.append((self.command, self.path,
                                      {k.lower(): v for k, v in self.headers.items()}, body))
                return body

            def _authed(self):
                return self.headers.get("X-Release-Token") == TOKEN

            def do_GET(self):
                self._read()
                if self.path == "/api/firmware/ariadne-lite/releases":
                    out = []
                    for v, r in stub.releases.items():
                        if r["state"] == "published":
                            d = r["decl"]
                            out.append({"version": v, "px4_version": d["px4_version"],
                                        "is_prerelease": d["is_prerelease"],
                                        "assets": [{"kind": a["kind"], "filename": a["filename"],
                                                    "sha256": a["sha256"],
                                                    "file_size_bytes": a["file_size_bytes"]}
                                                   for a in d["assets"]]})
                    return self._send(200, out)
                return self._send(404, {"detail": "not found"})

            def do_POST(self):
                body = self._read()
                if not self._authed():
                    return self._send(401, {"detail": "bad token"})
                if self.path == "/api/firmware/releases":
                    decl = json.loads(body)
                    v = decl["version"]
                    if stub.published(v):
                        return self._send(409, {"detail": f"version {v} is already published"})
                    stub.releases[v] = {"state": "pending", "decl": decl, "objects": {}}
                    uploads = []
                    for a in decl["assets"]:
                        b64 = base64.b64encode(bytes.fromhex(a["sha256"])).decode()
                        headers = {"x-amz-checksum-sha256": b64}
                        headers.update(stub.extra_upload_headers)
                        uploads.append({"filename": a["filename"],
                                        "url": f"{stub.base}/s3/{v}/{a['filename']}"
                                               f"?X-Amz-Signature=abc&X-Amz-Expires=900",
                                        "headers": headers})
                    return self._send(201, {"release_id": "r-1", "uploads": uploads})
                m = re.match(r"^/api/firmware/releases/ariadne-lite/([^/]+)/complete$", self.path)
                if m:
                    v = m.group(1)
                    r = stub.releases.get(v)
                    if r is None:
                        return self._send(404, {"detail": "unknown version"})
                    if r["state"] == "published":
                        return self._send(409, {"detail": f"version {v} is already published"})
                    if stub.fail_complete:
                        stub.fail_complete -= 1
                        return self._send(409, {"detail": "object SHA256SUMS missing"})
                    for a in r["decl"]["assets"]:
                        obj = r["objects"].get(a["filename"])
                        if obj is None or hashlib.sha256(obj).hexdigest() != a["sha256"]:
                            return self._send(409, {"detail": f"{a['filename']} mismatch"})
                    r["state"] = "published"
                    return self._send(200, {"state": "published"})
                return self._send(404, {"detail": "not found"})

            def do_PUT(self):
                body = self._read()
                m = re.match(r"^/s3/([^/]+)/([^?]+)\?", self.path)
                if not m:
                    return self._send(404)
                v, name = m.groups()
                want = self.headers.get("x-amz-checksum-sha256")
                got = base64.b64encode(hashlib.sha256(body).digest()).decode()
                if want != got:
                    return self._send(400, {"detail": "BadDigest"})
                stub.releases[v]["objects"][name] = body
                return self._send(200)

        return H


def make_release(directory, version, fw=b"PX4FWv1 firmware bytes", bl=b"\x00bootloader"):
    names = pf.asset_names(version)
    with open(os.path.join(directory, names["firmware"]), "wb") as f:
        f.write(fw)
    with open(os.path.join(directory, names["bootloader"]), "wb") as f:
        f.write(bl)
    with open(os.path.join(directory, "SHA256SUMS"), "w") as f:
        for n, data in ((names["firmware"], fw), (names["bootloader"], bl)):
            f.write(f"{hashlib.sha256(data).hexdigest()}  {n}\n")
    return names


def run(argv, env=None):
    out, err = io.StringIO(), io.StringIO()
    with mock.patch.dict(os.environ, env or {}, clear=False):
        if env is not None and "FIRMWARE_RELEASE_TOKEN" not in env:
            os.environ.pop("FIRMWARE_RELEASE_TOKEN", None)
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = pf.main(argv)
    return code, out.getvalue(), err.getvalue()


class Base(unittest.TestCase):
    def setUp(self):
        self.stub = StubChannel()
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = self.tmp.name
        self.notes = os.path.join(self.dir, "notes.md")
        with open(self.notes, "w") as f:
            f.write("### Added\n- First release.\n")

    def tearDown(self):
        self.stub.close()
        self.tmp.cleanup()

    def env(self, token=TOKEN):
        e = {"FIRMWARE_API_URL": self.stub.base}
        if token is not None:
            e["FIRMWARE_RELEASE_TOKEN"] = token
        return e

    def publish(self, tag, token=TOKEN):
        sub = os.path.join(self.dir, "rel")
        return run(["publish", "--dir", sub, "--tag", tag, "--git-sha", SHA,
                    "--notes-file", self.notes], self.env(token))

    def release_dir(self, version, **kw):
        sub = os.path.join(self.dir, "rel")
        os.makedirs(sub, exist_ok=True)
        return make_release(sub, version, **kw)

    def declarations(self):
        return [json.loads(b) for (m, p, h, b) in self.stub.requests
                if m == "POST" and p == "/api/firmware/releases"]


class TestPublish(Base):
    def test_happy_path_stable(self):
        names = self.release_dir("1.0.0")
        code, out, err = self.publish("v1.16.1-1.0.0")
        self.assertEqual(code, 0, err)
        self.assertTrue(self.stub.published("1.0.0"))
        self.assertIn("published ariadne-lite 1.0.0", out)
        methods = [(m, p.split("?")[0]) for (m, p, h, b) in self.stub.requests]
        self.assertEqual(methods, [
            ("POST", "/api/firmware/releases"),
            ("PUT", f"/s3/1.0.0/{names['firmware']}"),
            ("PUT", f"/s3/1.0.0/{names['bootloader']}"),
            ("PUT", "/s3/1.0.0/SHA256SUMS"),
            ("POST", "/api/firmware/releases/ariadne-lite/1.0.0/complete"),
        ])

    def _check_d4(self, decl, version, prerelease):
        self.assertEqual(set(decl), {"board", "version", "px4_version", "git_sha",
                                     "release_notes", "is_prerelease", "assets"})
        self.assertEqual(decl["board"], "ariadne-lite")
        self.assertEqual(decl["version"], version)
        self.assertRegex(decl["version"], r"^\d+\.\d+\.\d+(-rc\d+)?$")
        self.assertIs(decl["is_prerelease"], prerelease)
        self.assertEqual(decl["is_prerelease"], "-rc" in decl["version"])
        self.assertEqual(decl["px4_version"], "v1.16.1")
        self.assertRegex(decl["px4_version"], r"^v\d+\.\d+\.\d+$")
        self.assertRegex(decl["git_sha"], r"^[0-9a-f]{40}$")
        self.assertEqual(decl["release_notes"], "### Added\n- First release.")
        kinds = sorted(a["kind"] for a in decl["assets"])
        self.assertEqual(kinds, ["bootloader", "checksums", "firmware"])
        by_kind = {a["kind"]: a for a in decl["assets"]}
        self.assertEqual(by_kind["firmware"]["filename"], f"ariadne-lite-{version}.px4")
        self.assertEqual(by_kind["bootloader"]["filename"], f"ariadne-lite-bootloader-{version}.bin")
        self.assertEqual(by_kind["checksums"]["filename"], "SHA256SUMS")
        for a in decl["assets"]:
            self.assertEqual(set(a), {"kind", "filename", "sha256", "file_size_bytes"})
            path = os.path.join(self.dir, "rel", a["filename"])
            self.assertEqual(a["sha256"], pf.sha256_file(path))
            self.assertEqual(a["file_size_bytes"], os.path.getsize(path))

    def test_declaration_body_stable(self):
        self.release_dir("1.0.0")
        self.assertEqual(self.publish("v1.16.1-1.0.0")[0], 0)
        self._check_d4(self.declarations()[0], "1.0.0", False)

    def test_declaration_body_rc(self):
        self.release_dir("1.0.0-rc1")
        code, out, err = self.publish("v1.16.1-1.0.0-rc1")
        self.assertEqual(code, 0, err)
        self._check_d4(self.declarations()[0], "1.0.0-rc1", True)
        self.assertTrue(self.stub.published("1.0.0-rc1"))

    def test_put_sends_returned_headers_verbatim_and_nothing_else(self):
        self.stub.extra_upload_headers = {"x-amz-sdk-checksum-algorithm": "SHA256",
                                          "X-Amz-Meta-Board": "ariadne-lite"}
        self.release_dir("1.0.0")
        self.assertEqual(self.publish("v1.16.1-1.0.0")[0], 0)
        puts = [(p, h) for (m, p, h, b) in self.stub.requests if m == "PUT"]
        self.assertEqual(len(puts), 3)
        for path, headers in puts:
            name = path.split("?")[0].rsplit("/", 1)[1]
            asset = [a for a in self.declarations()[0]["assets"] if a["filename"] == name][0]
            expected = {
                "x-amz-checksum-sha256": base64.b64encode(bytes.fromhex(asset["sha256"])).decode(),
                "x-amz-sdk-checksum-algorithm": "SHA256",
                "x-amz-meta-board": "ariadne-lite",
            }
            transport = {"host", "content-length"}
            self.assertEqual(set(headers), set(expected) | transport, headers)
            for k, v in expected.items():
                self.assertEqual(headers[k], v)
            self.assertNotIn("x-release-token", headers)
            self.assertNotIn("content-type", headers)
            self.assertNotIn("user-agent", headers)
            self.assertNotIn("accept-encoding", headers)
            self.assertIn("X-Amz-Signature=abc", path)

    def test_409_on_declare_fails(self):
        self.release_dir("1.0.0")
        self.assertEqual(self.publish("v1.16.1-1.0.0")[0], 0)
        before = json.dumps(self.stub.releases["1.0.0"]["decl"], sort_keys=True)
        code, out, err = self.publish("v1.16.1-1.0.0")
        self.assertEqual(code, 1)
        self.assertIn("HTTP 409", err)
        self.assertIn("already published", err)
        self.assertEqual(json.dumps(self.stub.releases["1.0.0"]["decl"], sort_keys=True), before)

    def test_409_on_complete_fails(self):
        self.release_dir("1.0.0")
        self.stub.fail_complete = 1
        code, out, err = self.publish("v1.16.1-1.0.0")
        self.assertEqual(code, 1)
        self.assertIn("HTTP 409", err)
        self.assertIn("SHA256SUMS missing", err)
        self.assertFalse(self.stub.published("1.0.0"))

    def test_retry_after_failed_complete_resends_same_bytes(self):
        self.release_dir("1.0.0-rc1")
        self.stub.fail_complete = 1
        self.assertEqual(self.publish("v1.16.1-1.0.0-rc1")[0], 1)
        first = [(p, b) for (m, p, h, b) in self.stub.requests if m == "PUT"]
        self.stub.requests.clear()
        code, out, err = self.publish("v1.16.1-1.0.0-rc1")
        self.assertEqual(code, 0, err)
        second = [(p, b) for (m, p, h, b) in self.stub.requests if m == "PUT"]
        self.assertEqual(first, second)
        self.assertTrue(self.stub.published("1.0.0-rc1"))

    def test_missing_token_skips(self):
        self.release_dir("1.0.0")
        for token in (None, ""):
            code, out, err = self.publish("v1.16.1-1.0.0", token=token)
            self.assertEqual(code, 0, err)
            self.assertIn("skipped", out)
        self.assertEqual(self.stub.requests, [])

    def test_tampered_asset_sends_nothing(self):
        names = self.release_dir("1.0.0")
        with open(os.path.join(self.dir, "rel", names["firmware"]), "ab") as f:
            f.write(b"tampered")
        code, out, err = self.publish("v1.16.1-1.0.0")
        self.assertEqual(code, 1)
        self.assertIn("does not match SHA256SUMS", err)
        self.assertEqual(self.stub.requests, [])

    def test_bad_tag_and_sha_refused(self):
        self.release_dir("1.0.0")
        self.assertEqual(self.publish("v1.16.1")[0], 1)
        self.assertEqual(self.publish("ariadne-lite-v1.0.0")[0], 1)
        code, out, err = run(["publish", "--dir", os.path.join(self.dir, "rel"),
                              "--tag", "v1.16.1-1.0.0", "--git-sha", "abc123"], self.env())
        self.assertEqual(code, 1)
        self.assertIn("40-character", err)
        self.assertEqual(self.stub.requests, [])


class TestHelpers(unittest.TestCase):
    def test_parse_tag(self):
        self.assertEqual(pf.parse_tag("v1.16.1-1.0.0"), ("v1.16.1", "1.0.0", False))
        self.assertEqual(pf.parse_tag("v1.16.1-1.0.0-rc2"), ("v1.16.1", "1.0.0-rc2", True))
        for bad in ("v1.16.1", "1.16.1-1.0.0", "v1.16.1-1.0", "v1.16.1-1.0.0-beta1",
                    "v1.16.1-1.0.0rc1", "v1.16.1-1.0.0-rc"):
            with self.assertRaises(pf.PublishError):
                pf.parse_tag(bad)

    def test_tag_from_ref(self):
        self.assertEqual(pf.tag_from_ref("refs/tags/v1.16.1-1.0.0-rc1"), "v1.16.1-1.0.0-rc1")
        for bad in ("refs/heads/th3seus/v1.16", "refs/pull/1/merge", "refs/tags/v1.16.1", ""):
            with self.assertRaises(pf.PublishError):
                pf.tag_from_ref(bad)

    def test_changelog_section(self):
        text = ("# Changelog\n\n## [Unreleased]\n\n## [1.0.0] - 2027-01-01\n\n### Added\n- A\n\n"
                "## [0.9.0] - 2026-12-01\n- old\n\n[1.0.0]: https://example.com/1.0.0\n")
        self.assertEqual(pf.changelog_section(text, "1.0.0"), "### Added\n- A")
        self.assertEqual(pf.changelog_section(text, "1.0.0-rc1"), "### Added\n- A")
        self.assertEqual(pf.changelog_section(text, "0.9.0"), "- old")
        with self.assertRaises(pf.PublishError):
            pf.changelog_section(text, "1.1.0")


class TestCheckPlayground(Base):
    """The promote.yml gate: playground must list identical SHA-256 values."""

    def check(self, tag):
        return run(["check-playground", "--dir", os.path.join(self.dir, "rel"), "--tag", tag,
                    "--listing-url", self.stub.base])

    def test_identical_listing_passes(self):
        self.release_dir("1.0.0-rc1")
        self.assertEqual(self.publish("v1.16.1-1.0.0-rc1")[0], 0)
        code, out, err = self.check("v1.16.1-1.0.0-rc1")
        self.assertEqual(code, 0, err)

    def test_absent_version_refused(self):
        self.release_dir("1.0.0")
        code, out, err = self.check("v1.16.1-1.0.0")
        self.assertEqual(code, 1)
        self.assertIn("does not list", err)

    def test_pending_version_refused(self):
        self.release_dir("1.0.0")
        self.stub.fail_complete = 1
        self.publish("v1.16.1-1.0.0")
        self.assertEqual(self.check("v1.16.1-1.0.0")[0], 1)

    def test_differing_sha_refused(self):
        self.release_dir("1.0.0", fw=b"published bytes")
        self.assertEqual(self.publish("v1.16.1-1.0.0")[0], 0)
        self.release_dir("1.0.0", fw=b"different bytes")
        code, out, err = self.check("v1.16.1-1.0.0")
        self.assertEqual(code, 1)
        self.assertIn("differs", err)


if __name__ == "__main__":
    unittest.main()
