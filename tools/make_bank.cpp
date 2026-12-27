// Writes puzzles.bin: `count` different puzzles a level, from fixed seeds, so
// the same generator always writes the same file.
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>

#include "Bank.h"
#include "TrainTracksGame.h"

using namespace traintracks;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const int count = std::atoi(argv[2]);
  std::vector<uint8_t> file(kBankHeader);
  const char magic[] = "TTB1";
  for (int i = 0; i < 4; ++i) file[i] = static_cast<uint8_t>(magic[i]);
  static GenWork work;
  static Generated made;
  for (int k = 0; k < kLevelCount; ++k) {
    file[4 + 2 * k] = static_cast<uint8_t>(count);
    file[5 + 2 * k] = static_cast<uint8_t>(count >> 8);
    std::set<uint32_t> seen;
    for (uint32_t seed = 1; static_cast<int>(seen.size()) < count; ++seed) {
      if (!generate(static_cast<Level>(k), 0x01000000u * (k + 1) + seed, 200, made, work)) continue;
      if (!seen.insert(puzzleHash(made.puzzle)).second) continue;
      uint8_t record[kBankRecord];
      if (!packPuzzle(made.puzzle, record)) return 1;
      file.insert(file.end(), record, record + kBankRecord);
    }
  }
  std::FILE* f = std::fopen(argv[1], "wb");
  if (!f || std::fwrite(file.data(), 1, file.size(), f) != file.size() || std::fclose(f)) return 1;
  std::printf("%s: %d puzzles a level, %zu bytes\n", argv[1], count, file.size());
}
