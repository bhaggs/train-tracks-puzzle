// Every puzzle in puzzles.bin unpacks, repacks to the same bytes, is unique in
// its level, solves at exactly its level's tier and has one route. Then the
// save's checksum.
#include <cstdio>
#include <set>
#include <vector>

#include "Bank.h"
#include "Save.h"

using namespace traintracks;
static int checks, failures;
#define CHECK(x) (++checks, (x) ? void() : void((++failures, std::printf("%d: %s\n", __LINE__, #x))))

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  std::vector<uint8_t> file(1 << 20);
  std::FILE* f = std::fopen(argv[1], "rb");
  if (!f) return 2;
  file.resize(std::fread(file.data(), 1, file.size(), f));
  std::fclose(f);
  BankCounts counts;
  if (file.size() < kBankHeader || !readBankHeader(file.data(), counts)) return 1;
  CHECK(file.size() == kBankHeader + kBankRecord * (size_t)(counts.of[0] + counts.of[1] + counts.of[2]));
  static Solver solver;
  for (int k = 0; k < kLevelCount; ++k) {
    const Level level = static_cast<Level>(k);
    std::set<uint32_t> seen;
    for (int i = 0; i < counts.of[k]; ++i) {
      const uint8_t* record = &file[bankOffset(counts, level, i)];
      Puzzle p{};
      CHECK(unpackPuzzle(record, level, p));
      uint8_t again[kBankRecord];
      CHECK(packPuzzle(p, again));
      bool same = true;
      for (int b = 0; b < kBankRecord; ++b) same = same && again[b] == record[b];
      CHECK(same);
      CHECK(seen.insert(puzzleHash(p)).second);
      CHECK(solver.load(p));
      const Rating rating = solver.deduce(3);
      CHECK(rating.solved && rating.tier == spec(level).tier);
      CHECK(solver.load(p) && solver.applySolution() && solver.countRoutes(2) == 1);
    }
  }
  uint8_t bad[kBankRecord] = {};
  Puzzle p{};
  CHECK(!unpackPuzzle(bad, Level::Easy, p));
  for (int i = 0; i < kBankRecord; ++i) bad[i] = 0xFF;
  CHECK(!unpackPuzzle(bad, Level::Hard, p));

  static State s{};
  sealState(s);
  CHECK(validState(s, sizeof s));
  CHECK(!validState(s, sizeof s - 1));
  s.board.cell[7] ^= 1;
  CHECK(!validState(s, sizeof s));
  std::printf("bank and save: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
