// The built app.bin in dessen's own interpreter, with a stand-in host that
// keeps files between runs: saves across restarts, and how many instructions
// each input costs. Hard limits, so a change that makes a tap slow fails here.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "Bank.h"
#include "Save.h"
#include "dessen_abi.h"
#include "dessen_sysnums.h"
#include "dessen_vm.h"

using namespace traintracks;
using Bytes = std::vector<uint8_t>;

static int checks, failures;
#define CHECK(x) (++checks, (x) ? void() : void((++failures, std::printf("%d: %s\n", __LINE__, #x))))

static Bytes readFile(const char* path) {
  Bytes b(1 << 20);
  std::FILE* f = std::fopen(path, "rb");
  if (!f) return {};
  b.resize(std::fread(b.data(), 1, b.size(), f));
  std::fclose(f);
  return b;
}

struct Reader {
  Bytes image;
  std::map<std::string, Bytes> files;
  std::vector<uint32_t> memory;
  dvm_t vm{};
  unsigned now = 1000;
  std::vector<std::string> texts;  // on the last screen
  struct Drawn {
    int ink = 0, tall = 0;
  };
  std::vector<Drawn> marks;  // each X or ? on it: pixels of ink, and rows with any

  uint32_t fillAt = 0, fillSize = 0;  // the last fill
  int frames = 0, rings = 0;          // since the last input: screens shown, and rings round the board
  int triangles = 0;                  // on the last screen

  std::string str(uint32_t at, uint32_t n) { return std::string(static_cast<char*>(dvm_ptr(&vm, at, n)), n); }

  static int call(dvm_t* vm, void* self) { return static_cast<Reader*>(self)->answer(vm->x + 10, vm->x[17]); }
  int answer(uint32_t* a, const uint32_t number) {
    const uint32_t first = a[0];
    a[0] = 0;
    switch (number) {
      case DSN_SYS_EXIT: return 2;
      case DSN_SYS_WAIT_EVENT: return 1;
      case DSN_SYS_SCREEN: a[0] = 480u << 16 | 800; break;
      case DSN_SYS_RANDOM: a[0] = 7; break;
      case DSN_SYS_TIME: a[0] = now; break;
      case DSN_SYS_CLEAR: texts.clear(), marks.clear(), triangles = 0; break;
      case DSN_SYS_REFRESH: ++frames; break;
      case DSN_SYS_STROKE: rings += (a[1] & 0xffff) > 200 && (a[2] >> 8 & 0xff) == 3; break;
      case DSN_SYS_LINE_HEIGHT: a[0] = 33; break;
      case DSN_SYS_MEASURE_TEXT: a[0] = (a[1] * 14) << 16 | 33; break;
      case DSN_SYS_TEXT_BOX: texts.push_back(str(a[2], a[3])); break;
      case DSN_SYS_FILL: fillAt = first, fillSize = a[1]; break;
      // A reader leaves out a triangle's top row: a fill just before must cover it.
      case DSN_SYS_TRIANGLE: {
        ++triangles;
        CHECK(first == fillAt && a[1] >> 16 == first >> 16);
        CHECK((a[1] & 0xffff) - (first & 0xffff) + 1 == (fillSize & 0xffff));
        break;
      }
      // What a reader draws unlike the desktop: a thick line grows only downward,
      // so a steep one comes out thin, and gray outlines come out black.
      case DSN_SYS_LINE: {
        const int dx = static_cast<int16_t>(a[1]) - static_cast<int16_t>(first);
        const int dy = static_cast<int16_t>(a[1] >> 16) - static_cast<int16_t>(first >> 16);
        CHECK((a[2] & 0xff) <= 1 || std::abs(dy) <= std::abs(dx));
        break;
      }
      case DSN_SYS_BITMAP: {
        a[0] = 0;
        // Curves are a whole square.
        if ((a[4] & 0xffff) > 32) break;
        Drawn drawn;
        const std::string bits = str(a[2], a[3]);
        const size_t stride = ((a[4] & 0xffff) + 7) / 8;
        for (size_t at = 0; at + stride <= bits.size(); at += stride) {
          int row = 0;
          for (size_t k = 0; k < stride; ++k) row += __builtin_popcount(static_cast<uint8_t>(bits[at + k]));
          drawn.ink += row;
          drawn.tall += row > 0;
        }
        marks.push_back(drawn);
        break;
      }
      case DSN_SYS_DEVICE: std::memset(dvm_ptr(&vm, first, a[1]), 1, a[1]); break;
      case DSN_SYS_FS_APP_DIR: std::memcpy(dvm_ptr(&vm, first, 5), "/app", 5); a[0] = 4; break;
      case DSN_SYS_FS_WRITE: {
        const auto* data = static_cast<uint8_t*>(dvm_ptr(&vm, a[2], a[3]));
        files[str(first, a[1])] = Bytes(data, data + a[3]);
        break;
      }
      case DSN_SYS_FS_READ_AT: {
        const auto f = files.find(str(first, a[1]));
        if (f == files.end()) { a[0] = static_cast<uint32_t>(DSN_ERR_IO); break; }
        const uint32_t from = std::min<uint32_t>(a[2], f->second.size());
        a[0] = std::min<uint32_t>(a[4], f->second.size() - from);
        std::memcpy(dvm_ptr(&vm, a[3], a[0]), f->second.data() + from, a[0]);
        break;
      }
    }
    return 0;
  }

  // Runs to the next wait; the instructions it took. 0 when the app ended.
  uint64_t run() {
    const uint64_t before = vm.icount;
    int rc;
    while ((rc = dvm_run(&vm, 1000000, call, this)) == DVM_BUDGET) {}
    CHECK(rc == 1 || rc == 2);
    return rc == 1 ? vm.icount - before : 0;
  }
  uint64_t start() {
    memory.assign(1 << 14, 0);
    std::memcpy(memory.data(), image.data(), image.size());
    CHECK(dvm_load(&vm, reinterpret_cast<uint8_t*>(memory.data()), image.size(), memory.size() * 4) == DVM_LOAD_OK);
    return run();
  }
  uint64_t send(const uint32_t event) {
    ++now;
    frames = rings = 0;
    vm.x[10] = event;
    return run();
  }
  uint64_t tap(const int x, const int y, const int type = DSN_EV_TAP) {
    return send(static_cast<uint32_t>(type | x << 8 | y << 20));
  }
  bool shows(const char* text) const { return std::find(texts.begin(), texts.end(), text) != texts.end(); }

  State state() const {
    State best{};
    for (const char* name : {"/app/save-1", "/app/save-2"}) {
      const auto f = files.find(name);
      State s{};
      if (f == files.end() || f->second.size() != sizeof s) continue;
      std::memcpy(&s, f->second.data(), sizeof s);
      if (validState(s, sizeof s) && s.sequence > best.sequence) best = s;
    }
    return best;
  }
};

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  Reader r;
  r.image = readFile(argv[1]);
  const Bytes bank = r.files["/app/puzzles.bin"] = readFile(argv[2]);
  BankCounts counts;
  if (r.image.empty() || bank.empty() || !readBankHeader(bank.data(), counts)) return 2;

  // The buttons, where 480x800 with a 33px line puts them.
  const int upper = 700, lower = 760;
  uint64_t deal = 0, move = 0, checkCost = 0;
  std::vector<uint64_t> hints;
  uint64_t moves = 0, moveTotal = 0;
  for (int k = 0; k < 3; ++k) {
    const Level level = static_cast<Level>(k);
    for (int round = 0; round < 12; ++round) {
      r.files.erase("/app/save-1");
      r.files.erase("/app/save-2");
      State seed{};
      seed.seeded = 1;
      for (int j = 0; j < 3; ++j) seed.next[j] = static_cast<uint16_t>(round * 40);
      sealState(seed);
      const auto* raw = reinterpret_cast<const uint8_t*>(&seed);
      r.files["/app/save-1"] = Bytes(raw, raw + sizeof seed);
      r.start();
      CHECK(r.shows("Play Puzzle"));
      deal = std::max(deal, r.tap(80 + 160 * k, upper));
      deal = std::max(deal, r.tap(240, lower));
      State s = r.state();
      CHECK(s.hasGame && s.level == k);
      Puzzle p{};
      CHECK(unpackPuzzle(&bank[bankOffset(counts, level, s.index)], level, p) && puzzleHash(p) == s.puzzle);

      // Hints alone, to the last move. Restarted half way: the same game.
      for (int h = 0; h < 80 && !r.shows("Last move is yours"); ++h) {
        hints.push_back(r.tap(360, upper));
        if (h == 5) {
          const State before = r.state();
          r.start();
          CHECK(r.shows("Continue"));
          r.tap(240, upper);
          const State after = r.state();
          CHECK(std::memcmp(&before.board, &after.board, sizeof(Board)) == 0 && after.hints == before.hints);
          CHECK(after.elapsed >= before.elapsed);
        }
      }
      CHECK(r.shows("Last move is yours"));
      checkCost = std::max(checkCost, r.tap(120, upper));
      CHECK(r.shows("Nothing wrong so far"));

      // The last square, found by tapping where the layout puts it.
      s = r.state();
      int left = 0, row = 0, col = 0;
      for (int i = 0; i < kMaxCells; ++i) {
        if (p.solution[i] && s.board.cell[i] != kTrack) ++left, row = rowOf(i), col = colOf(i);
      }
      CHECK(left == 1);
      const int pad = 13, clueW = 28 + 10, clueH = 33 + 4, n = p.size;
      const int cell = std::min({64, (468 - clueW - 2 * pad) / n});
      // Centered across, moved right only to fit the row clues, and midway
      // between the bar and the upper buttons.
      const int x0 = std::max(240 - n * cell / 2, 6 + clueW + pad);
      const int y0 = std::max((8 + 49 + 670) / 2 - n * cell / 2, 8 + 49 + 10 + clueH + pad);
      const int x = x0 + col * cell + cell / 2, y = y0 + row * cell + cell / 2;
      // A square off the route, checked: its notch. Then undone, and checked again.
      for (int i = 0; i < kMaxCells; ++i) {
        if (!inside(p, rowOf(i), colOf(i)) || p.solution[i] || s.board.cell[i] == kTrack) continue;
        r.tap(x0 + colOf(i) * cell + cell / 2, y0 + rowOf(i) * cell + cell / 2);
        r.tap(120, upper);
        CHECK(r.triangles > 0);
        r.tap(120, lower);
        r.tap(120, upper);
        CHECK(r.triangles == 0);
        // The page keys step the cursor's square, one frame each: pieces one way, notes the
        // other. Here, no piece can win.
        const auto now = [&] { return std::pair<int, int>(r.state().board.cell[i], r.state().board.pin[i]); };
        const auto stepped = [&](const uint32_t key, const std::pair<int, int> want) {
          r.send(key);
          CHECK(r.frames == 1 && now() == want);
        };
        r.tap(x0 + colOf(i) * cell + cell / 2, y0 + rowOf(i) * cell + cell / 2);
        const uint8_t shown = r.state().board.shape[i];
        const uint8_t other = kPieces[(pieceIndex(shown) + 1) % 6];
        stepped(DSN_EV_NEXT, {kTrack, other});
        stepped(DSN_EV_PREV, {kTrack, 0});
        stepped(DSN_EV_PREV, {kTrack, kPinUnknown});
        stepped(DSN_EV_PREV, {kCross, 0});
        stepped(DSN_EV_PREV, {kEmpty, 0});
        stepped(DSN_EV_NEXT, {kCross, 0});
        r.tap(120, lower);  // all one move
        CHECK(r.state().board.cell[i] == s.board.cell[i]);
        // Off the board and back, there is no cursor for them.
        r.send(DSN_EV_BACK);
        r.tap(240, upper);
        r.send(DSN_EV_NEXT);
        CHECK(r.frames == 0 && r.state().board.cell[i] == s.board.cell[i]);
        // The selector, at the right of the bar: what a tap puts on an empty square. A tap on
        // the part already chosen does nothing, and a hold crosses whichever it is.
        {
          const int tx = x0 + colOf(i) * cell + cell / 2, ty = y0 + rowOf(i) * cell + cell / 2;
          const int modeX[] = {324, 380, 436};
          const std::pair<int, int> put[] = {{kCross, 0}, {kTrack, kPinUnknown}, {kTrack, 0}};
          r.tap(modeX[2], 28);
          CHECK(r.frames == 0);
          for (const int m : {0, 1, 2}) {
            r.tap(modeX[m], 28);
            CHECK(r.frames == 1 && r.state().board.cell[i] == kEmpty);
            r.tap(tx, ty);
            CHECK(now() == put[m]);
            r.tap(tx, ty);  // and on round, as ever
            CHECK(r.state().board.cell[i] == kTrack && now() != put[m]);
            r.tap(120, lower);
            r.tap(tx, ty, DSN_EV_LONG_PRESS);
            CHECK(r.state().board.cell[i] == kCross);
            r.tap(120, lower);
          }
          // Track again when the board is opened, by the arrow or a restart.
          r.tap(modeX[0], 28);
          r.tap(26, 28);
          r.tap(240, upper);
          r.tap(tx, ty);
          CHECK(now() == put[2]);
          r.tap(120, lower);
          CHECK(r.state().board.cell[i] == kEmpty);
        }
        // A tap on a cross, a ? or track without the cursor only brings it, and the next changes it.
        const int sx = x0 + colOf(i) * cell + cell / 2, sy = y0 + rowOf(i) * cell + cell / 2;
        const auto away = [&] { r.send(DSN_EV_BACK), r.tap(240, upper); };
        r.tap(sx, sy, DSN_EV_LONG_PRESS);
        for (const int pin : {0, static_cast<int>(kPinUnknown), static_cast<int>(kPieces[0])}) {
          away();
          const auto was = now();
          r.tap(sx, sy);
          CHECK(r.frames == 1 && now() == was);
          r.tap(sx, sy);
          CHECK(now() != was && r.state().board.cell[i] == kTrack);
          if (pin == 0) CHECK(was.first == kCross);
          else CHECK(was.second == pin);
        }
        // And the page keys work from there.
        away();
        r.tap(sx, sy);
        const auto was = now();
        r.send(DSN_EV_NEXT);
        CHECK(now() != was);
        r.send(DSN_EV_PREV);
        CHECK(now() == was);
        r.tap(120, lower);
        CHECK(r.state().board.cell[i] == s.board.cell[i]);
        break;
      }
      const auto play = [&](const uint64_t cost) { move = std::max(move, cost), moveTotal += cost, ++moves; };
      // X, then ? (a tap on a cross): near the same height, and neither much the heavier.
      // The selector's own two are drawn after the board's.
      play(r.tap(x, y, DSN_EV_LONG_PRESS));
      CHECK(r.frames == 2 && r.rings == 1);  // a flash, over by the last frame
      const auto cross = r.marks.size() == 3 ? r.marks[0] : decltype(r.marks)::value_type{};
      play(r.tap(x, y));
      CHECK(r.frames == 1 && r.rings == 0);
      const auto unknown = r.marks.size() == 3 ? r.marks[0] : decltype(r.marks)::value_type{};
      CHECK(cross.tall > 0 && std::abs(cross.tall - unknown.tall) <= 3);
      CHECK(std::abs(cross.ink - unknown.ink) * 3 <= cross.ink);
      if (round == 0) std::printf("%dpx squares: X %d px tall, %d of ink; ? %d px tall, %d of ink\n", cell, cross.tall, cross.ink,
                                  unknown.tall, unknown.ink);
      // Undone, being one move, then the move itself.
      play(r.tap(120, lower));
      play(r.tap(x, y));
      CHECK(r.state().solved && r.shows("New Puzzle"));

      // A torn newest save falls back one move, and never to nothing.
      const char* newest = r.state().sequence & 1 ? "/app/save-1" : "/app/save-2";
      r.files[newest].resize(100);
      r.start();
      CHECK(r.shows("Continue"));
      CHECK(r.send(DSN_EV_BACK) == 0);
    }
  }
  std::sort(hints.begin(), hints.end());
  std::printf("Minstr: deal %.2f  move mean %.2f max %.2f  check %.2f  hint median %.2f p99 %.2f max %.2f\n", deal / 1e6,
              moveTotal / 1e6 / moves, move / 1e6, checkCost / 1e6, hints[hints.size() / 2] / 1e6,
              hints[hints.size() * 99 / 100] / 1e6, hints.back() / 1e6);
  std::printf("memory asked for: %u bytes\n", r.vm.mem_size);
  CHECK(move < 1000000);
  CHECK(r.vm.mem_size <= 65536);
  std::printf("app: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
