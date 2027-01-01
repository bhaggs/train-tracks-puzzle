# Architecture

How Train Tracks Puzzle is put together, for someone about to read or change the code.
To play the game, see [README.md](README.md). For the working rules and the
settled design decisions, see [AGENTS.md](AGENTS.md).

## Overview

Train Tracks Puzzle is a [Dessen](https://github.com/Free-Ink/dessen) app: a small
program on the SD card that CrossPoint runs in a sandboxed RISC-V interpreter.
The app never touches the hardware. It draws, reads input and uses files through
`dsn_*` calls, which the firmware carries out.

```
tools/make_bank.cpp ──> puzzles.bin          made once, on a computer
        │                    │
        │ uses               │ read one 32-byte record at a time
        ▼                    ▼
    src/core/  ◄────────  src/app/  ──dsn_* calls──>  CrossPoint
    rules, solver,        screens, input,             screen, touch,
    generator             saves                       SD card
```

## Files

| Path | What it holds |
|---|---|
| `src/core/TrainTracksCore.h` | The puzzle and board, moves, undo history, and which piece a square draws |
| `src/core/TrainTracksSolver.h` | The solver, which also rates difficulty |
| `src/core/TrainTracksGenerator.h` | The levels and the puzzle generator |
| `src/core/TrainTracksGame.h` | Check, Hint and deciding when a puzzle is solved |
| `src/app/main.cpp` | The app: layout, drawing, input and the main loop |
| `src/app/Bank.h` | The format of `puzzles.bin` |
| `src/app/Save.h` | The format of a save |
| `src/shim/` | Two standard C++ headers that a freestanding compiler lacks |
| `tools/make_bank.cpp` | Writes `puzzles.bin` |
| `app.json` | The name, version and file list, which become `manifest.json` |
| `train-tracks-puzzle.crosspoint-plugin/` | The finished game, as Plugin Hub installs it |
| `scripts/`, `.github/workflows/` | Setup, and the release steps |
| `images/` | Social preview pictures for GitHub. `social-preview.png` is the one in use; it is uploaded by hand in the repository settings |
| `third_party/dessen` | The Dessen SDK, pinned to the commit CrossPoint builds with |

`src/core/` knows nothing about Dessen, so the tests and the bank tool compile it
directly on a computer.

## The app

**Main loop.** The app is event driven. It waits for an event, updates its state,
draws the whole screen, asks for a refresh and then saves. Nothing runs while it
waits. Drawing comes before saving so the SD card never delays the response to a
tap.

**Screens.** There are four: `Menu` (continue or start over), `Pick` (choose a
level), `Board` and `Help`. Each frame rebuilds the list of touch targets, so a
button can be pressed only while it is drawn.

**Layout.** Sizes come from the screen and font, never from a fixed resolution.
`fitGrid` finds the largest board that fits with its numbers, and `anchor`
centers it.

**Hold feedback.** When a hold changes a square, the app draws two frames in a
row: one with a ring around the board and one without. CrossPoint shows each
frame it is asked for, so the ring appears as a flash.

**Drawing.** The reader renders some calls differently from the desktop runner.
Straight track is made of fills and curved track is a bitmap because thick
diagonal lines are uneven on the reader. See
`third_party/dessen/docs/renderer-differences.md`.

## Limits

- There is no standard library, heap, exceptions, RTTI or floating point.
- Code, data and stack share one block of memory: about 62 KB now, and at most
  64 KB with the SDK's linker script.
- Code is interpreted. On an EEGO A4 it runs at very roughly 2 to 3 million
  instructions a second, so work done after a move should stay well under a
  million.

## Puzzles

**Levels.** A level sets the board size and the hardest kind of reasoning a
puzzle needs, which is its tier:

| Level | Board | Tier | Reasoning |
|---|---|---|---|
| Easy | 6x6 | 1 | Counting rows and columns, and following the track |
| Medium | 8x8 | 2 | Also avoiding dead ends and closed loops |
| Hard | 10x10 | 3 | Also trying a square and finding a contradiction |

**Generating.** The generator picks two stations, grows a random path between
them and takes the numbers from it. It then chooses the given squares so the
puzzle can be solved by reasoning at exactly its level's tier, and accepts it
only if one route fits.

**Why they are packaged.** The generator is too slow to run on a reader. A Hard
puzzle takes 82 million instructions on average, and the worst of 100 took 615
million. In a timing test on an EEGO A4, the longest of 12 Medium puzzles took
14 seconds and the longest of 5 Hard ones took 50. Packaged puzzles open without
that wait, at every level.

**`puzzles.bin`.** A 16-byte header holds the number of puzzles in each level.
After it come 32-byte records: Easy, then Medium, then Hard. A record holds the
start square, both station sides, the given squares and the path as 2-bit
directions. The app rebuilds the numbers from the path.

Each level is played in order from a random starting point, so nothing repeats
until all 10,000 have been dealt.

**Rebuilding.** `make bank` takes about a minute and is needed only if the
generator or the number of puzzles changes. It always writes the same file. A
larger count adds puzzles to the end of each level and keeps the existing ones.

## Saves

A save is the `State` struct in `Save.h`: the board, undo history, Check marks,
play time and the puzzle's position in the bank. The app writes to `save-1` and
`save-2` in turn, each with a sequence number and checksum, and loads the newest
valid one. If a write is interrupted, only the last move is lost.

- Changing `State` needs a new `kSaveMagic`, which discards existing saves.
- A save also holds a hash of its puzzle. If the bank no longer has that puzzle
  in that position, the game in progress is dropped.

## Build and test

You need macOS or Linux with `git`, `make`, `python3`, `curl` and a C++ compiler.

    scripts/bootstrap.sh   # puts the pinned compiler and dsn in .tools/
    make                   # builds build/train-tracks-puzzle/, the folder for the card
    make -j6 test          # runs every test

`.tools/bin/dsn install build/train-tracks-puzzle` copies the app to a mounted card.

| Test | What it covers |
|---|---|
| `test_traintracks`, `test_generator`, `test_game` | The rules, solver, generator, Check and Hint |
| `test_bank` | Every packaged puzzle: unique in its level, the right tier, one route |
| `test_app` | The built app in Dessen's interpreter, with limits on instructions and memory |
| `tests/train-tracks.scenarios` | Taps through the screens at three sizes, compared with the images in `tests/golden/` at 480x800 |

The README's screenshots are some of those images, so they change with the game.

## Release

[Plugin Hub](https://github.com/crosspoint-reader/crosspoint-plugin-hub) installs
the files committed in `train-tracks-puzzle.crosspoint-plugin/` at the latest GitHub
release's tag. `device.json`, `README.md` and `DETAILS.md` are edited there. The
rest is copied in by the build, so do not edit it by hand.

Write `DETAILS.md` as plain sentences, without a title or bullets, and put what
matters first. The game's page in Plugin Hub shows the start of it as one run of
text, under a title of its own.

1. On `main`, with everything committed, run `scripts/release.sh 1.0.1`. The
   version must be higher than the last. The script sets it, moves the changelog's
   `[Unreleased]` entries under it, runs every test, refreshes the folder and writes
   `build/train-tracks-puzzle.zip`. Then it commits and tags. It does not push.
2. Try the zip on a reader.
3. Run the `git push` command it prints. The tag starts
   `.github/workflows/release.yml`, which tests again on a clean machine, checks
   that the committed folder is exactly what the code builds, and publishes the
   GitHub release with those changelog entries and the zip.

A version such as `1.1.0-rc.1` is published as a pre-release. Plugin Hub skips it,
so only people who install the zip by hand get it. Its changelog entries stay under
`[Unreleased]` until the release.

[The release skill](.claude/skills/release/SKILL.md) has the full checklist, with
choosing a version and what to do when something goes wrong.

`.github/workflows/test.yml` runs the tests on every push to `main` and every pull
request. The repository needs the topic `crosspoint-plugin` for Plugin Hub to find
it.

Plugin Hub looks for new releases a few times a day. The plugin's ID is
`train-tracks-puzzle`. Do not change it once released: saves live in the folder it
names.

## Why C++

Dessen runs any freestanding RV32IM program, and its guide lists C++
as an option. The game's rules, solver and tests were already written in it. The
`dsn` commands `new`, `build` and `check` are for Rust apps, so the Makefile does
the building.
