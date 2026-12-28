---
name: release
description: Prepare and publish a release or pre-release of Train Tracks Puzzle, from choosing the version to checking Plugin Hub. Use when asked to release, publish, ship, tag, bump the version, or make a release candidate or test build for others.
---

# Release Train Tracks Puzzle

**Ask before starting.** Unless the owner asked for this release, get a yes before
step 1. A finished change is not a reason to release: it waits under `[Unreleased]`
for the owner to choose when.

Preparing a release is local and can be undone. Pushing its tag publishes it to
players and cannot be fully undone. **Never push without the owner's approval of
that exact version**, given after the zip has been tried on a reader.

## 1. Choose the kind and the version

| | Release | Pre-release |
|---|---|---|
| For | Everyone | People asked to test a change first |
| Version | `1.2.3` | `1.2.3-rc.1`, then `-rc.2` |
| Reaches players by | Plugin Hub and the zip | The zip only: Plugin Hub skips it |
| Marked on GitHub | Latest | Pre-release |

If the owner did not say which, a release is the default. Suggest a pre-release
when a change needs testing on readers the owner does not have.

Pick the version from what changed since the last release
(`git log $(git describe --tags --abbrev=0 --exclude '*-*')..`; with no release yet, the first is
`1.0.0`):

- **Third number**: fixes only.
- **Second number**: something new or different to a player.
- **First number**: a change that drops saved games. That is any new `kSaveMagic`,
  or a `puzzles.bin` whose existing puzzles moved. Say so in the changelog.

A pre-release uses the version it leads up to: `1.1.0-rc.1` comes before `1.1.0`.

## 2. Check it is ready

- On `main`, with nothing uncommitted: `git status --short` prints nothing.
- Up to date with GitHub: `git fetch --tags origin`, then `git status -sb` is not
  behind.
- `README.md`, and the `README.md` and `DETAILS.md` in
  `train-tracks-puzzle.crosspoint-plugin/`, are true of this version.
- `third_party/dessen` is the commit CrossPoint builds with. If CrossPoint has
  moved on, tell the owner before going further: the game may not run there.

## 3. Bring the changelog up to date

Changes are listed under `[Unreleased]` in `CHANGELOG.md` as they are made. The
script uses that list as the release notes.

1. Compare it with `git log` since the last release. Add anything a player would
   notice that is missing, and remove anything that was undone.
2. Use only these headings, in this order, and only those with entries: Added,
   Changed, Deprecated, Removed, Fixed, Security.
3. Write for players: what they will see, and anything they must do. No code terms.
4. For a pre-release, nothing extra goes in the file. What to test goes in the
   message to testers.
5. Show the list to the owner, then commit it. Do not add the version heading or
   the date: the script does.

## 4. Prepare it

    scripts/release.sh 1.2.3

This runs every test, then commits and tags. It pushes nothing. If it stops, it has
put the files back: fix the cause, commit the fix and run it again.

- **Release:** the entries move under `## [1.2.3]` with today's date, and
  `[Unreleased]` is left empty.
- **Pre-release:** the entries stay under `[Unreleased]`, so the release lists
  everything since the last one.

## 5. Try it on a reader

Give the owner `build/train-tracks-puzzle.zip` and ask them to try it. Desktop
renders do not show how it feels on e-paper. Ask for at least: it opens from Home >
Plugins, a new puzzle opens at each level, a game in progress survives the update,
and whatever this version changed.

If there is a problem, nothing is public yet. Undo the release, while its commit is
still the latest and unpushed:

    git tag -d v1.2.3
    git revert --no-edit HEAD    # only if HEAD is "chore: release 1.2.3"

That puts the entries back under `[Unreleased]`. Commit the fix and go back to
step 3 with the same version.

## 6. Publish

Ask the owner to approve publishing this version. Then:

    git push origin main v1.2.3

Watch the Release workflow: `gh run list --workflow release.yml --limit 1`, then
`gh run watch <id> --exit-status`.

## 7. Check it

- `gh release view v1.2.3` shows the changelog entries and `train-tracks-puzzle.zip`, and
  "Pre-release" only if it is one.
- **Release:** Plugin Hub scans a few times a day, at irregular times, so allow up
  to a day. Its [scan log](https://github.com/crosspoint-reader/crosspoint-plugin-hub/actions/workflows/refresh-catalog.yml)
  shows when it last ran; a scan that finds nothing new makes no commit. After a
  successful scan that started after the release was published, the version should be in
  [its catalog](https://raw.githubusercontent.com/crosspoint-reader/crosspoint-plugin-hub/main/community-catalog.json)
  under `train-tracks-puzzle`. If it is not, check that the repository is public and
  has the topic `crosspoint-plugin`, then read that scan's log.
- **Pre-release:** give the owner a message for testers: the link to its page, that
  the zip is installed by hand, and what to test. Plugin Hub should still show the
  last release.

Tell the owner what was published, with the link, and anything not yet confirmed.

## From pre-release to release

When testing is done, prepare `1.2.3` as a release in its own right, from step 2.
Do not edit the pre-release into one: its files say `-rc`, and Plugin Hub would
refuse it.

Plugin Hub offers testers the latest release as an update, whatever its number. So
until `1.2.3` is out, tell them not to accept an update to an older version.

## When something goes wrong

- **The workflow did not start:** check that the tag is on GitHub, then ask the
  owner before deleting it there and pushing the same one again.
- **The workflow failed before publishing:** if a rerun could fix it, such as a
  failed download, use `gh run rerun <id>`. If the code must change, use the next
  version. Do not move a tag that has been pushed.
- **A bad release is out:** fix it and publish the next version. That is the only
  thing that reaches players who already updated. If it must be stopped at once,
  ask the owner about marking it as a pre-release on GitHub, so that Plugin Hub
  goes back to the one before.
