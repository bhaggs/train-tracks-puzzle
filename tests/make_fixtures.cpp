// Storage folders for the screen tests: the bank alone, a game part-way, a
// game one square from solved (the square tests tap is printed), and a card
// whose newer save is torn.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Bank.h"
#include "Save.h"

using namespace traintracks;
namespace fs = std::filesystem;

static std::vector<uint8_t> bank;

static State game(const Level level, const int index, Puzzle& p) {
  BankCounts counts;
  readBankHeader(bank.data(), counts);
  unpackPuzzle(&bank[bankOffset(counts, level, index)], level, p);
  State s{};
  s.seeded = s.hasGame = 1;
  s.level = s.menuLevel = static_cast<uint8_t>(level);
  s.index = static_cast<uint16_t>(index);
  s.puzzle = puzzleHash(p);
  s.elapsed = 754;
  resetBoard(s.board, p);
  settle(s.board, p);
  return s;
}

static void lay(State& s, const Puzzle& p, const int cell) {
  setCell(s.board, p, rowOf(cell), colOf(cell), kTrack, p.solution[cell]);
  settle(s.board, p);
}

static void write(const fs::path& root, const State* one, const State* two = nullptr, const int bytes = sizeof(State)) {
  fs::create_directories(root / "app");
  std::ofstream(root / "app/puzzles.bin", std::ios::binary).write(reinterpret_cast<const char*>(bank.data()), bank.size());
  if (one) std::ofstream(root / "app/save-1", std::ios::binary).write(reinterpret_cast<const char*>(one), sizeof *one);
  if (two) std::ofstream(root / "app/save-2", std::ios::binary).write(reinterpret_cast<const char*>(two), bytes);
}

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  std::ifstream in(argv[1], std::ios::binary);
  bank.assign(std::istreambuf_iterator<char>(in), {});
  const fs::path out = argv[2];
  fs::remove_all(out);
  write(out / "new", nullptr);

  Puzzle p{};
  State mid = game(Level::Hard, 3, p);
  int laid = 0;
  for (int i = 0; i < kMaxCells; ++i) {
    if (!inside(p, rowOf(i), colOf(i)) || p.given[i]) continue;
    if (p.solution[i] && laid < 24) lay(mid, p, i), ++laid;
    else if (!p.solution[i] && i % 5 == 0) setCell(mid.board, p, rowOf(i), colOf(i), kCross);
  }
  settle(mid.board, p);
  sealState(mid);
  write(out / "hard", &mid);
  State newer = mid;
  newer.board.cell[0] ^= 1;
  ++newer.sequence;
  write(out / "torn", &mid, &newer, sizeof(State) / 2);

  // X and ? side by side, on the smallest squares and the largest.
  for (const Level level : {Level::Easy, Level::Hard}) {
    State marks = game(level, 3, p);
    for (int i = 0; i < kMaxCells; ++i) {
      if (!inside(p, rowOf(i), colOf(i)) || p.given[i] || rowOf(i) % 3 == 2) continue;
      if ((rowOf(i) + colOf(i)) % 2) setCell(marks.board, p, rowOf(i), colOf(i), kCross);
      else setCell(marks.board, p, rowOf(i), colOf(i), kTrack, kPinUnknown);
    }
    settle(marks.board, p);
    sealState(marks);
    write(out / (level == Level::Easy ? "marks-easy" : "marks-hard"), &marks);
  }

  // A row of ten, met, and the row above it one over.
  State ten = game(Level::Hard, 0, p);
  for (int c = 0; c < p.size; ++c) {
    for (const int row : {3, 4}) {
      if (!p.given[cellIndex(row, c)]) setCell(ten.board, p, row, c, kTrack);
    }
  }
  settle(ten.board, p);
  sealState(ten);
  write(out / "ten", &ten);

  State last = game(Level::Easy, 0, p);
  int missing = -1;
  for (int i = 0; i < kMaxCells; ++i) {
    if (!p.solution[i] || p.given[i]) continue;
    if (missing < 0) missing = i;
    else lay(last, p, i);
  }
  sealState(last);
  write(out / "last", &last);
  std::printf("last: row %d col %d\n", rowOf(missing), colOf(missing));

  // The same on Hard, after a long game with help: the longest result there is.
  State late = game(Level::Hard, 3, p);
  missing = -1;
  for (int i = 0; i < kMaxCells; ++i) {
    if (!p.solution[i] || p.given[i]) continue;
    if (missing < 0) missing = i;
    else lay(late, p, i);
  }
  late.elapsed = 36754;
  late.hints = 12;
  late.checks = 13;
  sealState(late);
  write(out / "last-hard", &late);
  std::printf("last-hard: row %d col %d\n", rowOf(missing), colOf(missing));

  // The README's pictures: one Medium puzzle about to be played, part-way and
  // a square from solved. Track runs on from the start, and a finished row or
  // column has its empty squares crossed out.
  constexpr int kShown = 9;
  State fresh = game(Level::Medium, kShown, p);
  fresh.hasGame = 0;
  fresh.next[static_cast<int>(Level::Medium)] = kShown;
  sealState(fresh);
  write(out / "readme-new", &fresh);

  std::vector<int> path{cellIndex(p.start.row, p.start.col)};
  for (int from = p.start.side; path.back() != cellIndex(p.end.row, p.end.col);) {
    int to = 0;
    while (to == from || !(p.solution[path.back()] & dirBit(to))) ++to;
    path.push_back(cellIndex(rowOf(path.back()) + kDRow[to], colOf(path.back()) + kDCol[to]));
    from = opposite(to);
  }
  State part = game(Level::Medium, kShown, p);
  State won = part;
  for (size_t i = 0; i < path.size(); ++i) {
    if (p.given[path[i]]) continue;
    if (i < path.size() * 3 / 5) lay(part, p, path[i]);
    if (path[i] != path[path.size() - 2]) lay(won, p, path[i]);
  }
  for (int i = 0; i < kMaxCells; ++i) {
    if (!inside(p, rowOf(i), colOf(i)) || p.solution[i]) continue;
    if (rowCount(part.board, p, rowOf(i)) == p.rowClue[rowOf(i)] || colCount(part.board, p, colOf(i)) == p.colClue[colOf(i)]) {
      setCell(part.board, p, rowOf(i), colOf(i), kCross);
    }
  }
  sealState(part);
  write(out / "readme-part", &part);
  sealState(won);
  write(out / "readme-last", &won);
  std::printf("readme-last: row %d col %d\n", rowOf(path[path.size() - 2]), colOf(path[path.size() - 2]));
}
