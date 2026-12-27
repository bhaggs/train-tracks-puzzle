#pragma once

// The puzzle bank, puzzles.bin: puzzles made on a computer by tools/make_bank,
// since the generator takes from seconds to minutes in the reader's
// interpreter. Freestanding; the tool, the app and the tests share it.
//
// A 16-byte header ("TTB1", then a little-endian u16 count per level), then
// 32-byte records, every Easy one first, then Medium, then Hard.

#include <cstdint>

#include "TrainTracksGenerator.h"

namespace traintracks {

constexpr int kBankHeader = 16;
constexpr int kBankRecord = 32;
constexpr int kRecordGivens = 9;
constexpr int kRecordSteps = 16;  // bytes of 2-bit directions: a path of up to 65

struct BankCounts {
  uint16_t of[kLevelCount];
};

inline bool readBankHeader(const uint8_t* h, BankCounts& counts) {
  if (h[0] != 'T' || h[1] != 'T' || h[2] != 'B' || h[3] != '1') return false;
  for (int k = 0; k < kLevelCount; ++k) {
    counts.of[k] = static_cast<uint16_t>(h[4 + 2 * k] | h[5 + 2 * k] << 8);
    if (counts.of[k] == 0) return false;
  }
  return true;
}

inline uint32_t bankOffset(const BankCounts& counts, const Level level, const int index) {
  uint32_t before = 0;
  for (int k = 0; k < static_cast<int>(level); ++k) before += counts.of[k];
  return kBankHeader + (before + static_cast<uint32_t>(index)) * kBankRecord;
}

// Record: start square, gate sides (start | end << 4), path length, given
// count, given squares, then the path's steps.
inline bool packPuzzle(const Puzzle& p, uint8_t* out) {
  for (int i = 0; i < kBankRecord; ++i) out[i] = 0;
  int cell = cellIndex(p.start.row, p.start.col);
  int from = p.start.side;
  int length = 1;
  out[0] = static_cast<uint8_t>(cell);
  out[1] = static_cast<uint8_t>(p.start.side | p.end.side << 4);
  uint8_t* steps = out + 4 + kRecordGivens;
  for (;;) {
    int to = -1;
    for (int d = 0; d < 4; ++d) {
      if (d != from && (p.solution[cell] & dirBit(d))) to = d;
    }
    if (to < 0) return false;
    if (rowOf(cell) == p.end.row && colOf(cell) == p.end.col) break;
    if (length > kRecordSteps * 4) return false;
    steps[(length - 1) / 4] = static_cast<uint8_t>(steps[(length - 1) / 4] | to << 2 * ((length - 1) % 4));
    cell = cellIndex(rowOf(cell) + kDRow[to], colOf(cell) + kDCol[to]);
    from = opposite(to);
    ++length;
  }
  out[2] = static_cast<uint8_t>(length);
  int givens = 0;
  for (int i = 0; i < kMaxCells; ++i) {
    if (!p.given[i]) continue;
    if (givens == kRecordGivens) return false;
    out[4 + givens++] = static_cast<uint8_t>(i);
  }
  out[3] = static_cast<uint8_t>(givens);
  return true;
}

// Rebuilds a puzzle, or refuses a record that is not one.
inline bool unpackPuzzle(const uint8_t* in, const Level level, Puzzle& p) {
  uint8_t path[kMaxCells];
  const int size = spec(level).size;
  const int length = in[2];
  if (length < 2 || length > kRecordSteps * 4 + 1 || in[3] > kRecordGivens) return false;
  int row = rowOf(in[0]);
  int col = colOf(in[0]);
  for (int i = 0; i < length; ++i) {
    if (row < 0 || col < 0 || row >= size || col >= size) return false;
    path[i] = static_cast<uint8_t>(cellIndex(row, col));
    const int d = in[4 + kRecordGivens + i / 4] >> 2 * (i % 4) & 3;
    if (i + 1 < length) {
      row += kDRow[d];
      col += kDCol[d];
    }
  }
  if (!buildFromPath(p, size, path, length, in[1] & 15, in[1] >> 4)) return false;
  for (int k = 0; k < in[3]; ++k) {
    const int cell = in[4 + k];
    if (cell >= kMaxCells || !p.solution[cell]) return false;
    p.given[cell] = p.solution[cell];
  }
  return validPuzzle(p);
}

}  // namespace traintracks
