# Train Tracks Puzzle

A logic puzzle for e-ink readers running CrossPoint. Figure out the route between
the stations. Numbers show how many squares in each row and column have tracks.

| Pick a puzzle | Lay the track | Reach the station |
|---|---|---|
| ![The new puzzle screen with Medium selected](tests/golden/app/readme-new.png) | ![The same Medium puzzle, partly solved](tests/golden/app/readme-play.png) | ![The same puzzle solved, with the message Clean Win](tests/golden/app/readme-won.png) |

- Three levels: Easy (6x6), Medium (8x8) and Hard (10x10)
- 10,000 puzzles in each level, all with exactly one solution
- Saves as you play, so you can stop at any time and continue later
- Works offline

## What you need

- An e-reader with a **touch screen**
- A version of [CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader)
  that can run [Dessen](https://github.com/Free-Ink/dessen) apps. If yours does
  not list the game after you install it, try a recent nightly build.
- About 1 MB free on the SD card

You do not need special firmware. The game has been played on an EEGO Reader A4.
Other touch readers should work but have not been tried.

## Install

### From Plugin Hub

1. On the reader, turn on **Settings > Connectivity > Plugins**.
2. Open **Home > Plugins**. If Plugin Hub is not there yet, choose its entry and
   then **Install**. This needs Wi-Fi.
3. In Plugin Hub, open **Community Plugins**, find **Train Tracks Puzzle** and
   install it.
4. Go back to **Home > Plugins** and open **Train Tracks Puzzle**.

### By hand

1. Download `train-tracks-puzzle.zip` from the latest release on this page, and unzip it.
   You get a folder named `train-tracks-puzzle`.
2. Copy that folder into the `plugins` folder on the reader's SD card. If there
   is no `plugins` folder at the top level of the card, create one. You should
   end up with:

   ```
   plugins/
     train-tracks-puzzle/
       app.bin
       manifest.json
       puzzles.bin
       (and a few small files)
   ```

3. Put the card back in the reader.
4. Turn on **Settings > Connectivity > Plugins**.
5. Open **Home > Plugins > Train Tracks Puzzle**.

## How to play

Connect the two stations, the circles on the edge of the board, with one
continuous line of track. Each number is how many squares in that row or column
have track. Shaded squares are given to you and cannot be changed.
A `?` counts as track whose piece you have not chosen yet.

The game shows the basics on four screens, under **How to Play**:

| 1 | 2 | 3 | 4 |
|---|---|---|---|
| ![Connect the stations with a continuous set of train tracks. Numbers indicate tracks per column or row.](tests/golden/app/help-1.png) | ![Tap to lay track, again to change it. Hold to clear.](tests/golden/app/help-2.png) | ![Choose what a tap places. X means no track. ? means possible track.](tests/golden/app/help-3.png) | ![Outlined number means met. Shaded number means too many.](tests/golden/app/help-4.png) |

| To | Do this |
|---|---|
| Choose what a tap places | Pick X, `?` or track at the top of the screen |
| Place it | Tap an empty square |
| Select a square with something on it | Tap it |
| Change the selected square | Tap it again, or use the page buttons |
| Clear a square | Hold it |
| Cross out a square without switching to X | Hold an empty square |

Use X for a square that has no track, and `?` for one that has track when you do not
know which piece yet. Marking those first is a quick way to start a puzzle. The choice
at the top goes back to track each time you open a puzzle.

Corner brackets show the selected square, which is the last one you tapped or
changed. The border flashes when a hold has worked. A number gets an outline when its row
or column has the right amount of track, and shading when it has too much.

### Changing a square

New track starts as the game's best guess, the piece that fits the track around it.
If that is not the one you want, tap the square again to try the next piece.

Everything a square can be is one loop:

> empty → X → `?` → best guess → the five other pieces → empty

- **A tap** on the selected square goes forward one step. After the last piece, the square
  is empty, and the next tap places what you chose at the top.
- **The page buttons**, if your reader has them, go both ways. From the best guess,
  forward goes to the other pieces, and back goes to `?`, X and empty. If you go too far,
  the other button takes you back.

Let the screen update before you press a page button again, because the reader can miss
a quick press.

### Help along the way

- **Check** marks the corner of each square that is wrong. The marks stay until
  you press Check again.
- **Hint** fills in one correct square. The last move is always left to you.
- **Undo** and **Redo** step back and forward through your moves. Changes in a row to
  the same square count as one move.

Finish without Check or Hint for a **Clean Win**.

## Update

Open Plugin Hub now and then. When there is a new version, Train Tracks Puzzle
shows **Update**. Your puzzle in progress is kept.

To update by hand, copy the files from the new `train-tracks-puzzle` folder over the old
ones. Leave `save-1` and `save-2` where they are: they hold your puzzle in
progress.

[CHANGELOG.md](CHANGELOG.md) lists what is new in each version.

## Remove

In **Home > Plugins**, hold **Train Tracks Puzzle** and confirm. Or delete the
`train-tracks-puzzle` folder from the card. Either way, this also deletes your saved
puzzle.

## If something goes wrong

- **Plugins is not on the Home screen:** turn on
  **Settings > Connectivity > Plugins**.
- **Train Tracks Puzzle is not in the list:** check that the files are in
  `plugins/train-tracks-puzzle/`, not in a second `train-tracks-puzzle` folder inside it.
- **It shows a page of text instead of the game:** the firmware cannot run Dessen
  apps. Update CrossPoint.
- **"No puzzles found":** `puzzles.bin` is missing. Copy it next to `app.bin`.
- **"Could not save to the card":** check that the card has free space and is
  not locked.

## Where it came from

I originally developed the e-ink reader version of the Train Tracks puzzle game for
[CrossPlay](https://github.com/ma-r-s/crossplay), a fork of the CrossPoint
firmware. This version is a port built on
[Dessen](https://github.com/Free-Ink/dessen), so it runs natively on the CrossPoint
firmware.

## For developers

[ARCHITECTURE.md](ARCHITECTURE.md) explains how the game is built and how to
build and test it yourself.

## Credits

Created by [Bryan Haggerty](https://bryanhaggerty.com). Built with AI coding agents
under his direction and review.

## License

Released under the [MIT license](LICENSE). Copyright (c) 2026-2027 Bryan Haggerty.
