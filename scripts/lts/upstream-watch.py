#!/usr/bin/env python3
"""Open one issue in our repository per new upstream finding.

Needs git and an authenticated gh. Writes nothing but issues in REPO, and nothing at all with --dry-run.

No upstream free text (titles, summaries, release names or bodies) goes into an issue or the log: only tags, ids,
severities, dates and commit ids that match a strict pattern. Issue bodies link to upstream releases, advisories and
compare pages only, never to upstream issues, pull requests or commits, and go through redirect.github.com.
"""
import argparse
import base64
import json
import os
import re
import subprocess
import sys

REPO = "Adam4125-officiel/moonlight-desktop-lts"
BOT = "github-actions[bot]"
UPSTREAM_ORG = "moonlight-stream"
UPSTREAM_URL = f"https://github.com/{UPSTREAM_ORG}/moonlight-qt.git"
# GitHub documents that redirect.github.com links create no backlink on the page they point to.
LINKS = f"https://redirect.github.com/{UPSTREAM_ORG}"
ADVISORY_REPOS = ("moonlight-qt", "moonlight-common-c", "moonlight-qt-deps")
BASE_RELEASE = "v6.2.0"
MAX_COMMITS = 60  # remind when upstream is more than this many commits ahead
MAX_DAYS = 60  # or this many days ahead

OURS = "refs/remotes/origin/master"
UPSTREAM_MASTER = "refs/lts-watch/master"
UPSTREAM_TAGS = "refs/upstream-tags/"  # never refs/tags: our version numbers collide with upstream's

VERSION = re.compile(r"v\d{1,4}(\.\d{1,4}){0,3}")
GHSA = re.compile(r"GHSA(-[23456789cfghjmpqrvwx]{4}){3}")
SHA = re.compile(r"[0-9a-f]{40}")
DATE = re.compile(r"(\d{4}-\d{2}-\d{2})T[0-9:.]+(Z|[+-]\d{2}:\d{2})")
SEVERITIES = ("low", "medium", "high", "critical")
MARKER = "<!-- moonlight-lts-watch:{} -->"
DRIFT_PREFIX = "<!-- moonlight-lts-watch:drift:"


class WatchError(Exception):
    """Something we rely on is missing or malformed. The run must fail."""


def run(args, *, cwd=None, stdin=None, ok=(0,)):
    env = dict(os.environ, GIT_TERMINAL_PROMPT="0")
    result = subprocess.run(args, cwd=cwd, input=stdin, env=env, capture_output=True, text=True, errors="replace")
    if result.returncode not in ok:
        # repr() keeps remote text on one line, so it cannot become a workflow command.
        raise WatchError(f"`{' '.join(args[:4])} ...` exited {result.returncode}: {result.stderr.strip()[-600:]!r}")
    return result


def gh(args, stdin=None):
    return run(["gh", *args], stdin=stdin).stdout


def gh_list(path):
    """Every item of a paginated REST listing. One base64 line per item survives any content."""
    out = gh(["api", "--paginate", path, "--jq", ".[] | @base64"])
    return [json.loads(base64.b64decode(line)) for line in out.split()]


def version_key(tag):
    parts = [int(p) for p in tag[1:].split(".")]
    return tuple(parts + [0] * (4 - len(parts)))


def date_of(value):
    match = DATE.fullmatch(value or "")
    return match.group(1) if match else "unknown"


def finding(key, title, lines):
    marker = MARKER.format(key)
    return {"marker": marker, "title": title, "body": "\n".join([marker, *lines]) + "\n"}


def fetch_upstream(git_dir, url):
    run(["git", "fetch", "--quiet", "--no-tags", "--prune", "--force", url,
         f"+refs/heads/master:{UPSTREAM_MASTER}", f"+refs/tags/*:{UPSTREAM_TAGS}*"], cwd=git_dir)


def release_findings(git_dir, warnings):
    """Upstream release tags newer than BASE_RELEASE that our master does not contain."""
    refs = run(["git", "for-each-ref", "--format=%(refname)", UPSTREAM_TAGS], cwd=git_dir).stdout.split()
    names = [ref[len(UPSTREAM_TAGS):] for ref in refs]
    if BASE_RELEASE not in names:
        raise WatchError(f"upstream tag {BASE_RELEASE} is missing, so the tag fetch is not trustworthy")
    tags = [name for name in names if VERSION.fullmatch(name)]
    # Old suffixed tags such as v0.1.0-beta-1 are expected; anything else odd may be a release we would miss.
    odd = [name for name in names if not VERSION.fullmatch(name) and not re.match(r"v[0-5]\.", name)]
    if odd:
        warnings.append(f"{len(odd)} upstream moonlight-qt tag(s) don't look like a version; ignored")

    found = []
    for tag in sorted(tags, key=version_key):
        if version_key(tag) <= version_key(BASE_RELEASE):
            continue
        contained = run(["git", "merge-base", "--is-ancestor", f"{UPSTREAM_TAGS}{tag}^{{commit}}", OURS],
                        cwd=git_dir, ok=(0, 1)).returncode == 0
        if contained:
            continue
        found.append(finding(f"qt-tag:{tag}", f"Upstream release: moonlight-qt {tag}", [
            f"Upstream tagged moonlight-qt `{tag}`, and our `master` does not contain it.",
            "",
            f"- Release: {LINKS}/moonlight-qt/releases/tag/{tag}",
            "",
            "- [ ] Merge it (see `docs/lts/UPSTREAM-SYNC.md`), or record why not",
        ]))
    return found


def advisory_findings():
    found = []
    for repo in ADVISORY_REPOS:
        advisories = gh_list(f"repos/{UPSTREAM_ORG}/{repo}/security-advisories?state=published&per_page=100")
        print(f"{repo}: {len(advisories)} published advisories")
        for advisory in advisories:
            ghsa = advisory.get("ghsa_id") or ""
            if not GHSA.fullmatch(ghsa):
                raise WatchError(f"unexpected advisory id from {repo}")
            severity = advisory.get("severity")
            severity = severity if severity in SEVERITIES else "unknown"
            found.append(finding(f"advisory:{ghsa}", f"Upstream advisory {ghsa} ({severity}) in {repo}", [
                f"A security advisory is published for `{UPSTREAM_ORG}/{repo}`.",
                "",
                f"- Advisory: {LINKS}/{repo}/security/advisories/{ghsa}",
                f"- Severity: {severity}",
                f"- Published: {date_of(advisory.get('published_at'))}",
                "",
                "- [ ] Check whether our build contains the affected code",
                "- [ ] Take the fix (upstream merge or new dependency pin), or record why it does not apply",
            ]))
    return found


def pinned_deps_tag(git_dir):
    script = run(["git", "show", f"{OURS}:setup-deps.ps1"], cwd=git_dir).stdout
    tags = re.findall(r'^\$Tag[ \t]*=[ \t]*"([^"\r\n]*)"[ \t\r]*$', script, re.MULTILINE)
    if len(tags) != 1 or not VERSION.fullmatch(tags[0]):
        raise WatchError("setup-deps.ps1 must pin exactly one $Tag that looks like vN or vN.N")
    return tags[0]


def deps_findings(git_dir, warnings):
    pinned = pinned_deps_tag(git_dir)
    releases = [r for r in gh_list(f"repos/{UPSTREAM_ORG}/moonlight-qt-deps/releases?per_page=100")
                if not r.get("draft")]
    if pinned not in [r.get("tag_name") for r in releases]:
        raise WatchError(f"pinned release {pinned} is not in the moonlight-qt-deps release list")
    found = []
    skipped = 0
    for release in releases:
        tag = release.get("tag_name") or ""
        if not VERSION.fullmatch(tag):
            skipped += 1
        elif version_key(tag) > version_key(pinned):
            kind = "pre-release" if release.get("prerelease") else "release"
            found.append(finding(f"deps:{tag}", f"Upstream dependencies: moonlight-qt-deps {tag}", [
                f"moonlight-qt-deps has a {kind} `{tag}`; `setup-deps.ps1` pins `{pinned}`.",
                "",
                f"- Release: {LINKS}/moonlight-qt-deps/releases/tag/{tag}",
                f"- Published: {date_of(release.get('published_at'))}",
                "",
                "- [ ] Update `$Tag` and `$LtsHashes` in `setup-deps.ps1`, or record why not",
            ]))
    if skipped:
        warnings.append(f"{skipped} moonlight-qt-deps release tag(s) don't look like a version; ignored")
    return sorted(found, key=lambda f: f["title"])


def drift_finding(git_dir):
    def git(*args):
        return run(["git", *args], cwd=git_dir).stdout.strip()

    base = git("merge-base", OURS, UPSTREAM_MASTER)
    tip = git("rev-parse", "--verify", f"{UPSTREAM_MASTER}^{{commit}}")
    if not (SHA.fullmatch(base) and SHA.fullmatch(tip)):
        raise WatchError("could not find the upstream commit that our master contains")
    commits = int(git("rev-list", "--count", f"{OURS}..{UPSTREAM_MASTER}"))
    seconds = int(git("log", "-1", "--format=%ct", tip)) - int(git("log", "-1", "--format=%ct", base))
    days = max(seconds // 86400, 0)
    print(f"upstream master: {commits} commits and {days} days ahead of {base[:12]}")
    if not (commits > MAX_COMMITS or (commits > 0 and days >= MAX_DAYS)):
        return None
    return finding(f"drift:{base}", "Upstream sync is due", [
        f"Upstream `master` is {commits} commits and {days} days ahead of the upstream commit we contain.",
        "",
        f"- We contain: `{base}`",
        f"- Upstream `master`: `{tip}`",
        f"- Compare: {LINKS}/moonlight-qt/compare/{base}...{tip}",
        "",
        "- [ ] Merge upstream (see `docs/lts/UPSTREAM-SYNC.md`), then close this issue",
    ])


def existing_issues():
    """Issues, open or closed, that this workflow opened. Anyone else's copy of a marker is ignored."""
    items = gh_list(f"repos/{REPO}/issues?state=all&creator=github-actions%5Bbot%5D&per_page=100")
    return [
        {"open": item.get("state") == "open",
         "lines": {line.strip() for line in (item.get("body") or "").splitlines()}}
        for item in items
        if "pull_request" not in item and (item.get("user") or {}).get("login") == BOT
    ]


def is_new(item, issues):
    if any(item["marker"] in issue["lines"] for issue in issues):
        return False
    if item["marker"].startswith(DRIFT_PREFIX):
        # One reminder at a time, even if our upstream base has moved since it was opened.
        return not any(issue["open"] and any(line.startswith(DRIFT_PREFIX) for line in issue["lines"])
                       for issue in issues)
    return True


def watch(git_dir, upstream_url, dry_run):
    warnings = []
    # Collect everything before creating anything, so that any failure fails the run with no partial report.
    fetch_upstream(git_dir, upstream_url)
    found = release_findings(git_dir, warnings) + advisory_findings() + deps_findings(git_dir, warnings)
    drift = drift_finding(git_dir)
    if drift:
        found.append(drift)
    issues = existing_issues()
    new = [item for item in found if is_new(item, issues)]

    for warning in warnings:
        print(f"::warning::{warning}")
    for item in new:
        if dry_run:
            print(f"\n--- would open: {item['title']}\n{item['body']}", end="")
        else:
            url = gh(["issue", "create", "-R", REPO, "--title", item["title"], "--body-file", "-"],
                     stdin=item["body"])
            print(f"opened {url.strip()}")

    summary = (f"Findings: {len(found)}, already reported: {len(found) - len(new)}, "
               f"{'would open (dry run)' if dry_run else 'opened'}: {len(new)}")
    print(summary)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as out:
            out.write("\n".join([summary, *warnings]) + "\n")
    return new


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dry-run", action="store_true", help="print the issues instead of opening them")
    parser.add_argument("--git-dir", default=".", help="clone of our repository with full history")
    parser.add_argument("--upstream-url", default=UPSTREAM_URL)
    args = parser.parse_args(argv)
    dry_run = args.dry_run or os.environ.get("DRY_RUN", "").lower() == "true"
    try:
        watch(args.git_dir, args.upstream_url, dry_run)
    except (WatchError, ValueError) as error:
        print(f"::error::Upstream watch failed: {error}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
