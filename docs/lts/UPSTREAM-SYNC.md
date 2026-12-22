# Upstream sync

We merge upstream wholesale, with a regular merge commit.

## Remote setup (once per clone, both repos)

```bash
git remote add upstream https://github.com/moonlight-stream/moonlight-qt.git   # or moonlight-common-c.git
git config remote.upstream.tagOpt --no-tags
git config --add remote.upstream.fetch '+refs/tags/*:refs/upstream-tags/*'
git remote set-url --push upstream DISABLED
git fetch upstream
```

## Merging

1. Protocol library first, if we carry changes to it: merge the commit that the new moonlight-qt base pins.
2. In this repo, branch `sync/<short-sha>`, `git merge <upstream commit>`. Prefer a release tag once one contains our base.
3. Conflicts: keep upstream's version and re-apply our `moonlight-lts:` hooks (`git grep -n "moonlight-lts:"`).
4. Look for new workflow triggers, new uses of the upstream organization name, and new `moonlight-stream.org` update URLs.
   New fields shown from a host must go through `HostText::plain()` (`app/lts/hosttext/`).
   Box art paths must use `BoxArtFolder` (`app/lts/boxart/`).
   Also check our window title in `session.cpp` and the install folder search in `Bundle.wxs`.
5. PR, green CI, merge commit. Update the base in `ROADMAP.md` and `CHANGELOG.md`.

## What a merge doesn't cover

- Windows OpenSSL, FFmpeg and SDL come from `moonlight-stream/moonlight-qt-deps`, pinned in `setup-deps.ps1` (`v26`).
- Qt is pinned in the workflow, currently the same version as upstream's `build-win-mac.yml`.

## Automatic watch

`.github/workflows/lts-upstream-watch.yml` runs weekly and opens one issue per new upstream release, published advisory or
`moonlight-qt-deps` release, and a reminder when upstream is more than 60 commits or 60 days ahead. Closed issues don't come
back; a closed reminder stays silent until our base changes. GitHub pauses schedules after 60 days without repository
activity. Try it with `gh workflow run lts-upstream-watch.yml -f dry_run=true -R Adam4125-officiel/moonlight-desktop-lts`.

Checked 2026-12-22: `GHSA-5rvh-v25g-vrgv`, `GHSA-f3h8-j898-5h5v`, `GHSA-4927-23jw-rq62` and `GHSA-r8cf-45f4-vf8m` are fixed in
our base.
