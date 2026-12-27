#pragma once

// What the app keeps between runs. Freestanding, and the same bytes on every
// little-endian machine, so tests can write one.
//
// The reader's write is not atomic, and Home or a long Back can end the app
// at any time. So saves alternate between two files, each with a sequence
// number and a checksum: a torn write costs the last move, not the game.

#include <cstdint>

#include "TrainTracksGame.h"

namespace traintracks {

constexpr uint32_t kSaveMagic = 0x31535454;  // "TTS1"; change it when State changes

struct State {
  uint32_t magic;
  uint32_t sequence;
  uint32_t puzzle;        // puzzleHash of the game's puzzle
  uint32_t elapsed;       // seconds of play
  uint16_t next[kLevelCount];  // the next puzzle to deal, per level
  uint16_t index;         // the game's puzzle, in its level
  uint16_t hints;
  uint16_t checks;
  uint8_t seeded;         // `next` has its random start
  uint8_t hasGame;
  uint8_t solved;
  uint8_t level;          // the game's
  uint8_t menuLevel;      // the one last picked
  uint8_t marked[kMaxCells];
  Board board;
  uint32_t checksum;      // of everything above
};
static_assert(sizeof(Move) == 5 && sizeof(Board) == 3 * kMaxCells + 5 * kHistoryDepth + 3, "the save's layout moved");

inline uint32_t stateChecksum(const State& s) {
  const auto* bytes = reinterpret_cast<const uint8_t*>(&s);
  uint32_t h = 2166136261u;
  for (unsigned i = 0; i < sizeof(State) - sizeof(s.checksum); ++i) h = (h ^ bytes[i]) * 16777619u;
  return h;
}

inline void sealState(State& s) {
  s.magic = kSaveMagic;
  ++s.sequence;
  s.checksum = stateChecksum(s);
}

inline bool validState(const State& s, const int bytes) {
  return bytes == static_cast<int>(sizeof(State)) && s.magic == kSaveMagic && s.checksum == stateChecksum(s) &&
         s.level < kLevelCount && s.menuLevel < kLevelCount;
}

}  // namespace traintracks
