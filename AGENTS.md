# Working on Train Tracks Puzzle

A logic puzzle for e-paper readers, built as a
[dessen](https://github.com/Free-Ink/dessen) app. Read
[ARCHITECTURE.md](ARCHITECTURE.md) first: it has the build commands, the layout
of the code and the reasons for C++ and the puzzle bank. This file is what else
you need to change it safely.

## Dessen's guides

Follow these, and read the one that applies before you change a screen. They
are in `third_party/dessen/docs/`, at the version this app builds with
([latest](https://github.com/Free-Ink/dessen/tree/master/docs)).

- `writing-apps.md`: events, the calls, limits, and "Laying out a screen" and
  "Screen standards" for how a screen looks and behaves.
- `drawing-icons.md`: drawing pieces, marks and states.
- `renderer-differences.md`: what a reader draws unlike the desktop. Every
  drawing bug found on the reader so far was already listed there.

Where the owner has decided otherwise, "Design decisions" below wins.

## Scope

- The target is **core CrossPoint firmware** with its dessen runtime. The point
  of the project is that no custom firmware or fork is needed.
- Work only in this repository. `src/core/` began as a copy from another
  project; it is maintained here now, and nothing is synced either way.
- `third_party/dessen` is a pinned submodule. Do not edit it. Move the pin only
  to the commit CrossPoint itself builds with.

## Before you finish a change

    make -j6 test

About 15 seconds. It runs the rules, solver, generator and save tests, the
built app inside dessen's VM (with limits on instructions and memory), and the
screen tests in `tests/train-tracks.scenarios` at 480x800, 552x768 and 800x480.

When a screen changes on purpose:

1. Look at the render first. A failing 480x800 screen leaves a picture of the
   difference in `build/screen-diffs/app/`; the other two sizes have no
   goldens, so look at them in `build/screens/app/`.
2. Then update the goldens, and only for a change you have looked at:
   `.tools/bin/dsn test --app . --update build/train-tracks-puzzle/app.bin tests/train-tracks.scenarios`
3. Add a walk (and a fixture in `tests/make_fixtures.cpp`) for a state no walk
   reaches yet.

`dsn new`, `dsn build` and `dsn check` are for Rust apps and do not work here.

Desktop renders do not prove how something looks or feels on e-paper. Say so
when a change has not been on a reader. The current test reader is an EEGO
Reader A4 (552x768 in portrait) running CrossPoint nightly builds.

## Code

- The app is freestanding RV32IM: no standard library, exceptions, RTTI,
  floating point or heap. Code and data must fit in 64 KB.
- The app is interpreted, so count instructions, not milliseconds. Work that a
  move triggers belongs well under a million; `test_app` prints the costs.
- Draw with `dsn_*` calls and take every size from the screen or the square,
  never from a fixed 480x800.
- A reader draws some calls unlike the desktop renders. `dsn_line` over 1 px
  wide thickens only downward, so steep lines come out thin: use `dsn_fill` or
  a bitmap. A triangle loses its top row: put a 1 px fill there. Gray strokes, lines and bitmaps come out black, and text has no
  gray; gray fills do work. The full list is in
  `third_party/dessen/docs/renderer-differences.md`; read it before drawing
  anything new.
- Changing `State` in `src/app/Save.h` needs a new `kSaveMagic`.
- Comments are short and say why. Write them for the code as it is now, not for
  how it used to be.
- **README.md is for players**: what the game is, installing it and playing it.
  Anything for developers goes in ARCHITECTURE.md. Update both when a change
  makes them wrong.
- American English everywhere: code, comments, docs, commits and the app's text.

## Name and release

- The game is **Train Tracks Puzzle** in the plugin list, Plugin Hub and the docs,
  so it reads as a game among other plugins. On its own screens it is just
  **Train Tracks**. Its plugin ID and folder are
  `train-tracks-puzzle`. Do not change the ID once released, because saves live in
  that folder.
- A change a player would notice gets a line under `[Unreleased]` in
  CHANGELOG.md, in the same commit, under Added, Changed, Deprecated, Removed,
  Fixed or Security. Write it for players. Leave out changes only a developer
  would notice.
- **The description has two versions.** GitHub and `README.md` open with "A logic
  puzzle for e-ink readers running CrossPoint." Text shown on a reader (`app.json`
  and the plugin folder's `.md` files) opens with "A logic puzzle.", since the
  player is already on one. The `app.json` one is shorter, since Plugin Hub's list
  shows three lines of about 48 characters. It asks for a CrossPoint nightly build
  because CrossPoint 2.1.0 lists the game but cannot run Dessen plugins. When a
  regular release can, name that version instead, in all three files.
- Do not start a release or pre-release, even locally, unless the owner asks for
  one or says yes when asked. Finished changes wait under `[Unreleased]`, so that
  several can go out together. Then follow `.claude/skills/release/SKILL.md`.
  Pushing its tag publishes, so that needs the owner's approval. In
  `train-tracks-puzzle.crosspoint-plugin/`, edit only `device.json` and the `.md` files.

## Design decisions

Settled with the owner. Do not undo them without asking.

- **X and `?` are symbols, not letters.** The app draws both with one stroke, at
  near the same height and weight, on every board size. Never set them in the
  reader's font, even though dessen's drawing guide says letters should be.
- **Clue boxes are squares**, all the same size on a board, with room for two
  digits and a gap between neighbors. Outlined means met, outlined
  with a light dither means over. Not solid black for met: on a finished puzzle
  it pulls the eye to the numbers.
- **Disabled buttons** are the ordinary outline filled with a light dither.
- **Title Case for names, sentence case for explanations**, as dessen's guide has
  it: titles, buttons and results (`How to Play`, `New Puzzle`, `Clean Win`)
  against messages and lessons (`1 hint used`, `Hold to clear`).
- **Messages and labels have no period at the end**, though the guide asks for one.
- **Messages sit just below the board**, in bold, centered on it, as far from it as the
  column clues above. In landscape they stay over the controls.
- **The bar**: the screen's name in bold over a rule. The home screen has How to Play
  at the right. Every other screen has the way back at the left, CrossPoint's own arrow.
- **The selector**, at the right of the bar while a puzzle is being played, is what a
  tap puts on an empty square: X, ? or track, in the order the page keys go round. It
  changes nothing else: what follows on a square is the same whichever it starts at.
  It is Track again whenever the board is opened, and is never saved.
- **A new puzzle replaces the one in progress without asking**: New Puzzle only
  opens the picker, and nothing is lost until Play Puzzle.
- **Puzzles are packaged at every level, not made on the reader.** Measured and
  decided; ARCHITECTURE.md has the times.
- **How to Play** is four short lessons on one small board. It leaves the page keys and
  holding to cross out to the README: not every reader has the keys, and the hold is a
  shortcut. In portrait the board
  itself, not the board with its numbers, is centered on the screen, and it
  stays still while its marks change. Keep them true when a
  control or a clue's look changes.
- **Given squares show their real piece of track.**
- **Tap** places what the selector says, then steps through `?` and the pieces in a fixed order; it never
  clears a square. **Hold** crosses out an empty square, or clears track or a
  cross.
- **The cursor** is the corner brackets round the last square tapped, or
  changed by a hold, Hint, Undo or Redo. A tap on a square with something on it only
  brings the cursor; a tap there again changes it. An empty square takes what the selector says at once. The page keys step its square round one loop: empty, X, ?,
  best guess, then the five other pieces. So from new track, next is the pieces
  and previous the notes, and each key takes back the other. Taps keep their own order.
  Without a cursor they do nothing. A win or leaving the
  board removes it. Some touch readers have no page keys, so they are only ever
  a shortcut.
- **Changes in a row to one square are one move** to Undo, and none if they end
  where they began.
- **A hold that changes a square flashes a ring round the board**: one frame with
  it, one without. The thumb hides the square, and there are no haptics.
- **Check** judges what is drawn. Its notches stay until the next Check,
  even when their square changes.
  **Hint** clears only its own square's notch, and never makes the winning move.
- **The play screen is centered on the board.** Across, the board itself is on the
  screen's middle, moved only as far as its row numbers need. Down, the column
  numbers, board and message together are centered between the bar and the
  buttons. A win does not move the board.
- **Never shrink the board to gain margins.**
- For a new screen or a big rework, render a few options and let the owner pick
  before building one.

## Git

- Commit when a change is complete and the tests pass. Commit messages are
  `type: short summary` (`feat`, `fix`, `docs`, `test`, `refactor`, `chore`).
- Never push, publish, create a remote or open a pull request without the
  owner's explicit approval.
- Never write to a reader (flash it or install to its card) without approval,
  and back it up before flashing.
