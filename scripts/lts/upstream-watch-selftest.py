#!/usr/bin/env python3
"""Offline self-test of upstream-watch.py: real git on throwaway repositories, a fake gh."""
import base64
import contextlib
import importlib.util
import io
import os
import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("watch", pathlib.Path(__file__).with_name("upstream-watch.py"))
watch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(watch)

DAY = 86400
START = 1_700_000_000
GHSA_ID = "GHSA-2345-6789-cfgh"


class FakeGh:
    def __init__(self):
        self.advisories = {}
        self.releases = [{"tag_name": "v26"}]
        self.issues = []
        self.created = []
        self.fail = None

    def __call__(self, args, stdin=None):
        if args[:2] == ["issue", "create"]:
            self.created.append((args[args.index("--title") + 1], stdin))
            return "https://example.invalid/1\n"
        assert args[:2] == ["api", "--paginate"], args
        path = args[2]
        if self.fail and self.fail in path:
            raise watch.WatchError("API down")
        if "security-advisories" in path:
            items = self.advisories.get(path.split("/")[2], [])
        elif "/releases" in path:
            items = self.releases
        else:
            items = self.issues
        return "".join(base64.b64encode(watch.json.dumps(i).encode()).decode() + "\n" for i in items)


def issue(marker, state="closed", login=watch.BOT, **extra):
    return {"state": state, "user": {"login": login}, "body": f"{marker}\r\ntext\r\n", **extra}


class WatchTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        os.environ.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
        for name in ("DRY_RUN", "GITHUB_STEP_SUMMARY"):
            os.environ.pop(name, None)
        self.up = os.path.join(self.tmp.name, "up")
        self.ours = os.path.join(self.tmp.name, "ours")
        self.git(self.tmp.name, "init", "-q", "-b", "master", "up")
        self.commit(self.up, START)
        self.git(self.up, "tag", "v6.2.0")
        self.git(self.tmp.name, "clone", "-q", "up", "ours")
        self.pin('$Tag = "v26"\r\n')
        self.gh = FakeGh()
        original = watch.gh
        watch.gh = self.gh
        self.addCleanup(setattr, watch, "gh", original)

    def git(self, cwd, *args, date=START):
        env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@example.invalid",
                   GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@example.invalid",
                   GIT_AUTHOR_DATE=f"{date} +0000", GIT_COMMITTER_DATE=f"{date} +0000")
        return subprocess.run(["git", *args], cwd=cwd, env=env, check=True, capture_output=True, text=True).stdout

    def commit(self, repo, date):
        self.git(repo, "commit", "-q", "--allow-empty", "-m", "c", date=date)

    def pin(self, text):
        pathlib.Path(self.ours, "setup-deps.ps1").write_bytes(text.encode())
        self.git(self.ours, "add", "setup-deps.ps1")
        self.git(self.ours, "commit", "-q", "--allow-empty", "-m", "pin")
        self.git(self.ours, "update-ref", watch.OURS, "HEAD")

    def run_watch(self, *extra):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = watch.main(["--git-dir", self.ours, "--upstream-url", self.up, *extra])
        return code, out.getvalue()

    def titles(self):
        code, out = self.run_watch()
        self.assertEqual(code, 0, out)
        return [title for title, _ in self.gh.created]

    def test_nothing_new(self):
        self.assertEqual(self.titles(), [])

    def test_version_order(self):
        order = ["v6.2.0", "v6.2.1", "v6.10", "v24.1", "v26"]
        self.assertEqual(sorted(reversed(order), key=watch.version_key), order)
        self.assertEqual(watch.version_key("v26"), watch.version_key("v26.0"))

    def test_release_tags(self):
        self.git(self.up, "tag", "v6.1.0")  # older
        self.commit(self.up, START + DAY)
        self.git(self.up, "tag", "-a", "-m", "annotated", "v6.3.0")
        self.git(self.up, "tag", "v7.0;echo")  # hostile name: never used
        self.assertEqual(self.titles(), ["Upstream release: moonlight-qt v6.3.0"])
        self.assertEqual(self.git(self.ours, "tag"), "v6.2.0\n")  # only what the clone already had

    def test_odd_tag_warning(self):
        self.git(self.up, "tag", "v0.1.0-beta-1")
        self.assertNotIn("::warning::", self.run_watch()[1])
        self.git(self.up, "tag", "v6.3.0-rc1")
        self.assertIn("::warning::1 upstream", self.run_watch()[1])

    def test_contained_release_is_silent(self):
        self.commit(self.up, START + DAY)
        self.git(self.up, "tag", "v6.3.0")
        self.git(self.ours, "fetch", "-q", "--no-tags", "origin")
        self.git(self.ours, "merge", "-q", "--no-edit", "origin/master")
        self.git(self.ours, "update-ref", watch.OURS, "HEAD")
        self.assertEqual(self.titles(), [])

    def test_missing_base_tag_fails(self):
        self.git(self.up, "tag", "-d", "v6.2.0")
        self.assertEqual(self.run_watch()[0], 1)

    def test_advisory_copies_no_upstream_text(self):
        self.gh.advisories["moonlight-common-c"] = [{
            "ghsa_id": GHSA_ID, "severity": "@someone", "summary": "@someone #1 <!-- x -->",
            "published_at": "2026-01-02T03:04:05Z", "html_url": "https://github.com/a/b/issues/1"}]
        self.assertEqual(self.titles(), [f"Upstream advisory {GHSA_ID} (unknown) in moonlight-common-c"])
        body = self.gh.created[0][1]
        self.assertNotIn("@", body)
        self.assertNotIn("issues/1", body)
        self.assertNotIn("//github.com/", body)
        self.assertIn("Published: 2026-01-02", body)

    def test_bad_advisory_id_fails(self):
        self.gh.advisories["moonlight-qt"] = [{"ghsa_id": "GHSA-x\n::set-output"}]
        self.assertEqual(self.run_watch()[0], 1)
        self.assertEqual(self.gh.created, [])

    def test_deps(self):
        self.gh.releases = [{"tag_name": t} for t in ("v25", "v26", "v26.1", "v27", "latest")]
        self.gh.releases.append({"tag_name": "v28", "draft": True})
        self.assertEqual(self.titles(), ["Upstream dependencies: moonlight-qt-deps v26.1",
                                         "Upstream dependencies: moonlight-qt-deps v27"])

    def test_bad_pin_fails(self):
        for text in ("nothing\n", '$Tag = "v26"\n$Tag = "v27"\n', '$Tag = "$(x)"\n'):
            self.pin(text)
            self.assertEqual(self.run_watch()[0], 1, text)

    def test_pinned_release_missing_fails(self):
        self.gh.releases = []
        self.assertEqual(self.run_watch()[0], 1)

    def test_dedup(self):
        self.gh.releases = [{"tag_name": "v26"}, {"tag_name": "v27"}]
        marker = watch.MARKER.format("deps:v27")
        self.gh.issues = [issue(marker)]  # closed still counts
        self.assertEqual(self.titles(), [])
        # Someone else's issue, or a pull request, with the same marker does not count.
        self.gh.issues = [issue(marker, login="someone"), issue(marker, pull_request={})]
        self.assertEqual(len(self.titles()), 1)

    def test_drift_commit_threshold(self):
        for _ in range(60):
            self.commit(self.up, START)
        self.assertEqual(self.titles(), [])
        self.commit(self.up, START)
        self.assertEqual(self.titles(), ["Upstream sync is due"])

    def test_drift_day_threshold(self):
        self.commit(self.up, START + 60 * DAY - 1)
        self.assertEqual(self.titles(), [])
        self.commit(self.up, START + 60 * DAY)
        self.assertEqual(self.titles(), ["Upstream sync is due"])

    def test_one_drift_reminder(self):
        self.commit(self.up, START + 90 * DAY)
        base = self.git(self.up, "rev-parse", "v6.2.0").strip()
        other = watch.MARKER.format("drift:" + "0" * 40)
        self.gh.issues = [issue(other, state="open")]
        self.assertEqual(self.titles(), [])
        self.gh.issues = [issue(watch.MARKER.format("drift:" + base))]  # dismissed for this base
        self.assertEqual(self.titles(), [])
        self.gh.issues = [issue(other)]  # closed after an earlier sync
        self.assertEqual(self.titles(), ["Upstream sync is due"])

    def test_api_failure_fails_and_creates_nothing(self):
        self.gh.releases = [{"tag_name": "v26"}, {"tag_name": "v27"}]
        for part in ("moonlight-qt/security", "common-c/security", "deps/security", "/releases", "/issues"):
            self.gh.fail = part
            self.assertEqual(self.run_watch()[0], 1, part)
        self.assertEqual(self.gh.created, [])

    def test_fetch_failure_fails(self):
        self.up = os.path.join(self.tmp.name, "nowhere")
        self.assertEqual(self.run_watch()[0], 1)

    def test_dry_run_creates_nothing(self):
        self.gh.releases = [{"tag_name": "v26"}, {"tag_name": "v27"}]
        code, out = self.run_watch("--dry-run")
        self.assertIn("would open: Upstream dependencies", out)
        os.environ["DRY_RUN"] = "true"
        self.addCleanup(os.environ.pop, "DRY_RUN", None)
        self.assertEqual((code, self.run_watch()[0], self.gh.created), (0, 0, []))


if __name__ == "__main__":
    unittest.main()
