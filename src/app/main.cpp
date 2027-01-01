// Train Tracks for dessen: screens, input and saves. The rules are in src/core.

#include "Bank.h"
#include "Save.h"
extern "C" {
#include "dessen.h"
}

using namespace traintracks;

inline void* operator new(decltype(sizeof 0), void* at) noexcept { return at; }

// The stack the image asks for past its data (third_party/dessen/sdk/app.ld).
__asm__(".globl __app_stack\n.set __app_stack, 8192\n");

namespace {

// ---- State ------------------------------------------------------------------

enum class Screen : uint8_t { Menu, Pick, Board, Help };

// What a tap puts on an empty square.
enum class TapMode : uint8_t { Cross, Unknown, Track };

State saved;
Puzzle puzzle;         // of the game in `saved`
BankCounts bank;
bool bankReady = false;

// The puzzle the picker shows, which PLAY makes the game.
Puzzle preview;
Board previewBoard;
int previewIndex = 0;
bool previewReady = false;

Solver solver;
Board probe;
Screen screen = Screen::Pick;
int helpPage = 0;

// For the one thing at a time too big for the stack: a save being read, or the
// Game a hint works on.
alignas(4) uint8_t scratch[sizeof(State) > sizeof(Game) ? sizeof(State) : sizeof(Game)];

TapMode mode = TapMode::Track;  // Track again whenever the board is opened
int cursor = -1;    // the last square changed or tapped, which the page keys change too
uint8_t guess = 0;  // the piece it has as automatic track
bool ring = false;  // round the board for one frame: a hold took
char notice[40];
unsigned lastTime = 0;
bool saveFailed = false;

bool unfinished() { return saved.hasGame && !saved.solved; }

// ---- Text -------------------------------------------------------------------

struct Text {
  char s[40];
  int n = 0;
  Text& add(const char* t) {
    while (*t && n < 39) s[n++] = *t++;
    s[n] = 0;
    return *this;
  }
  Text& add(unsigned v, int digits = 1) {
    char d[10];
    int k = 0;
    do d[k++] = static_cast<char>('0' + v % 10); while ((v /= 10) || k < digits);
    while (k && n < 39) s[n++] = d[--k];
    s[n] = 0;
    return *this;
  }
};

void setNotice(const char* text) {
  Text t;
  t.add(text);
  for (int i = 0; i <= t.n; ++i) notice[i] = t.s[i];
}

const char* levelName(const int level) { return level == 0 ? "Easy" : level == 1 ? "Medium" : "Hard"; }

void clockText(Text& t, const unsigned seconds) {
  if (seconds >= 3600) t.add(seconds / 3600).add(":").add(seconds / 60 % 60, 2);
  else t.add(seconds / 60);
  t.add(":").add(seconds % 60, 2);
}

// ---- Drawing ----------------------------------------------------------------

struct Rect {
  int x, y, w, h;
  bool has(const int px, const int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

constexpr int kGutter = 16;
constexpr int kBarTop = 8;
constexpr int kGap = 8;
constexpr int kEdge = 6;      // beside the board; every pixel is grid
constexpr int kFrame = 4;     // the board's frame
constexpr int kStation = 11;  // a station's radius
constexpr int kRail = 3;
constexpr int kMaxCell = 64;

int width, height, bodyLine, smallLine, barHeight;

int textWidth(const char* s, const int font, const int flags = 0) {
  return static_cast<int>(dsn_measure_text(s, dsn__len(s), font, flags) >> 16);
}

void text(const Rect& r, const char* s, const int font, const int align, const int flags = 0) {
  dsn_text_box(r.x, r.y, r.w, r.h, s, dsn__len(s), font, align, 1, flags);
}

// What a tap on the screen as drawn does.
enum class Action : uint8_t { None, Mode, Back, Continue, NewPuzzle, Level, Play, Undo, Redo, Check, Hint, Help, Page };
struct Target {
  Rect r;
  Action action;
  uint8_t value;
};
Target targets[10];
int targetCount = 0;

void addTarget(Rect r, const Action action, const int value = 0) {
  // A control on the bottom margin owns the edge: fingers aimed at it land low.
  if (r.y + r.h >= height - kGutter - 1) r.h = height - r.y;
  if (targetCount < 10) targets[targetCount++] = Target{r, action, static_cast<uint8_t>(value)};
}

enum class Style : uint8_t { Outline, Chosen, Solid, Off };

void button(const Rect& r, const char* label, const Style style, const Action action, const int value = 0) {
  const int radius = r.h / 2;
  if (style == Style::Solid) dsn_fill_round(r.x, r.y, r.w, r.h, DSN_BLACK, radius, 15);
  if (style == Style::Off) dsn_fill_round(r.x, r.y, r.w, r.h, DSN_LIGHT_GRAY, radius, 15);
  if (style != Style::Solid) dsn_stroke(r.x, r.y, r.w, r.h, DSN_BLACK, style == Style::Chosen ? 6 : 2, radius, 15);
  const int font = textWidth(label, DSN_FONT_BODY, DSN_TEXT_BOLD) + 24 > r.w ? DSN_FONT_SMALL : DSN_FONT_BODY;
  text(r, label, font, DSN_ALIGN_CENTER, style == Style::Solid ? DSN_TEXT_BOLD | DSN_TEXT_INVERTED : DSN_TEXT_BOLD);
  if (style != Style::Off) addTarget(r, action, value);
}

struct Grid {
  int n, cell, x, y;
  int rowClueX, colClueY, clueW, clueH;
  int side() const { return n * cell; }
  Rect at(const int i) const { return {x + colOf(i) * cell, y + rowOf(i) * cell, cell, cell}; }
};

constexpr int kPad = kStation + 2;  // round the board, for its stations

// The largest board that fits `room`, with its clues, in the middle of it.
Grid fitGrid(const Rect& room, const int n, const bool clues) {
  Grid g{};
  g.n = n;
  g.clueW = clues ? textWidth("10", DSN_FONT_BODY, DSN_TEXT_BOLD) + 10 : 0;
  g.clueH = clues ? bodyLine + 4 : 0;
  const int across = (room.w - g.clueW - 2 * kPad) / n;
  const int down = (room.h - g.clueH - 2 * kPad) / n;
  g.cell = across < down ? across : down;
  if (g.cell > kMaxCell) g.cell = kMaxCell;
  g.rowClueX = room.x + (room.w - (g.clueW + 2 * kPad + g.side())) / 2;
  g.x = g.rowClueX + g.clueW + kPad;
  g.colClueY = room.y + (room.h - (g.clueH + 2 * kPad + g.side())) / 2;
  g.y = g.colClueY + g.clueH + kPad;
  return g;
}

struct Pt {
  int x, y;
};
int clamp(const int v, const int low, const int high) { return v < low ? low : v > high ? high : v; }

// Centers the board itself, not the board with its clues, on `at`: moved off
// it only as far as its clues need to stay in `room`.
void anchor(Grid& g, const Rect& room, const Pt at) {
  g.x = clamp(at.x - g.side() / 2, room.x + g.clueW + kPad, room.x + room.w - kPad - g.side());
  g.y = clamp(at.y - g.side() / 2, room.y + g.clueH + kPad, room.y + room.h - kPad - g.side());
  g.rowClueX = g.x - kPad - g.clueW;
  g.colClueY = g.y - kPad - g.clueH;
}

Pt toward(const Pt p, const int dir, const int by) { return {p.x + kDCol[dir] * by, p.y + kDRow[dir] * by}; }
Pt middle(const Rect& r) { return {r.x + r.w / 2, r.y + r.h / 2}; }

int ink = DSN_BLACK;  // what track and marks are drawn in

void sleeper(const Pt at, const int dir, const int length) {
  if (kDRow[dir]) dsn_fill(at.x - length / 2, at.y - 1, length, kRail, ink);
  else dsn_fill(at.x - 1, at.y - length / 2, kRail, length, ink);
}

// Ink within half a stroke of the line a-b. All in 1/16 px.
bool nearLine(const Pt p, const Pt a, const Pt b, const int half) {
  const int dx = b.x - a.x, dy = b.y - a.y;
  const int px = p.x - a.x, py = p.y - a.y;
  const int length2 = dx * dx + dy * dy;
  int along = px * dx + py * dy;
  along = along < 0 ? 0 : along > length2 ? length2 : along;
  const int ex = length2 ? px - dx * along / length2 : px;
  const int ey = length2 ? py - dy * along / length2 : py;
  return ex * ex + ey * ey <= half * half;
}

// The four curves, about a square's top left, top right, bottom left and bottom
// right corners. Bitmaps, because a reader thickens a dsn_line only downward:
// the steeper the line, the thinner it comes out.
struct CurveArt {
  int cell = 0;  // the board's square these were made for
  uint8_t bits[4][kMaxCell * kMaxCell / 8];
} curves;

void makeCurves(const int cell) {
  curves = CurveArt{};
  curves.cell = cell;
  const int half = cell / 2;
  const int reach = cell * 45 / 100 / 2;
  const int inner = (2 * half - kRail) * (2 * half - kRail), outer = (2 * half + kRail) * (2 * half + kRail);
  const int near = (half - reach - 1) * (half - reach - 1), far = (half + reach + 1) * (half + reach + 1);
  // Sleepers a third and two thirds of the way round, in 1/16 px.
  const int from = (half - reach + 1) * 16, to = (half + reach - 1) * 16;
  const Pt a{from * 866 / 1000, from / 2}, b{to * 866 / 1000, to / 2};
  const int stride = (cell + 7) / 8;
  // u, v: how far a pixel is from the corner. Each lands in all four curves.
  for (int v = 0; v <= 2 * half; ++v) {
    for (int u = 0; u <= 2 * half; ++u) {
      const int d = u * u + v * v;
      if (d < near || d > far) continue;
      const Pt p{u * 16, v * 16};
      if (!(4 * d >= inner && 4 * d <= outer) && !nearLine(p, a, b, kRail * 8) &&
          !nearLine(p, {a.y, a.x}, {b.y, b.x}, kRail * 8)) {
        continue;
      }
      for (int k = 0; k < 4; ++k) {
        const int x = k & 1 ? 2 * half - u : u;
        const int y = k & 2 ? 2 * half - v : v;
        if (x >= cell || y >= cell) continue;
        uint8_t& byte = curves.bits[k][y * stride + x / 8];
        byte = static_cast<uint8_t>(byte | 0x80 >> x % 8);
      }
    }
  }
}

// One whole piece: two sleepers on a straight, or on a quarter circle about
// the corner its two ends share.
void drawRail(const Rect& box, const uint8_t mask) {
  if (popcount4(mask) != 2) return;
  int d[2];
  int k = 0;
  for (int i = 0; i < 4; ++i) {
    if (mask & dirBit(i)) d[k++] = i;
  }
  const Pt c = middle(box);
  if (d[1] == opposite(d[0])) {
    if (kDRow[d[0]]) dsn_fill(c.x - kRail / 2, box.y, kRail, box.h, ink);
    else dsn_fill(box.x, c.y - kRail / 2, box.w, kRail, ink);
    for (const int dir : d) sleeper(toward(c, dir, box.w / 4), dir, box.w * 45 / 100);
    return;
  }
  if (curves.cell != box.w) makeCurves(box.w);
  const int corner = (kDCol[d[0]] + kDCol[d[1]] > 0 ? 1 : 0) | (kDRow[d[0]] + kDRow[d[1]] > 0 ? 2 : 0);
  dsn_bitmap(box.x, box.y, box.w, box.h, curves.bits[corner], box.h * ((box.w + 7) / 8), box.w, box.h, DSN_BITMAP_BW,
             DSN_BITMAP_CENTER, ink, 0);
}

// The marks the player works with, X and ?, are one family: the same stroke
// and near the same height, so neither outweighs the other. The ? is drawn, not
// set in the reader's font, whose weight is not ours to match. Each is worked
// out once a board size, as a bitmap, and costs one call a square.
enum class Mark : uint8_t { Cross, Unknown };

struct MarkArt {
  static constexpr int kMax = 32;
  int cell = 0;  // the board's square these were made for
  int size = 0;
  uint8_t bits[2][kMax * kMax / 8];
} art;

void makeMarks(const int cell) {
  art = MarkArt{};
  art.cell = cell;
  const int size = art.size = clamp(cell * 53 / 100, 17, 26);
  const int side = size * 16;
  // A tenth of the square: heavier than the rails, and the ?'s hook stays open.
  const int half = clamp(cell * 16 / 10, 48, 80) / 2;
  // ?: a hook about (side / 2, half + r), a stem, and a dot at the foot. In
  // thousandths of r from the hook's centre.
  static constexpr int16_t kHook[][2] = {{-940, -230}, {-866, -500}, {-500, -866}, {0, -1000},
                                         {500, -866},  {866, -500},  {980, -170},  {960, 220},
                                         {800, 520},   {480, 780},   {130, 980},   {0, 1200}};
  constexpr int kPoints = sizeof(kHook) / sizeof(kHook[0]);
  const int dot = half * 6 / 5;
  const int r = (side - 3 * half - 2 * dot) * 100 / 220;
  Pt hook[kPoints];
  for (int k = 0; k < kPoints; ++k) {
    hook[k] = {side / 2 + kHook[k][0] * r / 1000, half + r + kHook[k][1] * r / 1000};
  }
  const Pt foot{side / 2, side - dot};
  auto paint = [&](const Mark mark, auto&& covers) {
    for (int y = 0; y < size; ++y) {
      for (int x = 0; x < size; ++x) {
        if (!covers(Pt{x * 16 + 8, y * 16 + 8})) continue;
        uint8_t& byte = art.bits[static_cast<int>(mark)][y * ((size + 7) / 8) + x / 8];
        byte = static_cast<uint8_t>(byte | 0x80 >> x % 8);
      }
    }
  };
  paint(Mark::Unknown, [&](const Pt p) {
    bool on = nearLine(p, foot, foot, dot);
    for (int k = 1; k < kPoints && !on; ++k) on = nearLine(p, hook[k - 1], hook[k], half);
    return on;
  });
  // X: a little shorter than the ?, or being wider it would look the heavier.
  const int in = side * 10 / 100 + half;
  const int out = side - in;
  paint(Mark::Cross, [&](const Pt p) {
    return nearLine(p, {in, in}, {out, out}, half) || nearLine(p, {in, out}, {out, in}, half);
  });
}

void drawMark(const Rect& box, const Mark mark) {
  if (art.cell != box.w) makeMarks(box.w);
  const int size = art.size;
  dsn_bitmap(box.x + (box.w - size + 1) / 2, box.y + (box.h - size + 1) / 2, size, size, art.bits[static_cast<int>(mark)],
             size * ((size + 7) / 8), size, size, DSN_BITMAP_BW, DSN_BITMAP_CENTER, ink, 0);
}

// CHECK's mark: a notch in the corner, clear of a curve's sleepers.
void drawWrong(const Rect& box) {
  const int k = box.w / 4;
  const int right = box.x + box.w - 1;
  // A reader never draws a triangle's top row, so a fill does.
  dsn_fill(right - k, box.y, k + 1, 1, DSN_BLACK);
  dsn_triangle(right - k, box.y, right, box.y, right, box.y + k, DSN_BLACK);
}

// The cursor: brackets on the square's own corners, where no track runs.
void drawCursor(const Rect& b) {
  const int arm = b.w / 5;
  for (int k = 0; k < 4; ++k) {
    const int cx = b.x + (k & 1 ? b.w : 0);
    const int cy = b.y + (k & 2 ? b.h : 0);
    dsn_fill(k & 1 ? cx - arm : cx - 1, cy - 1, arm + 2, kRail, DSN_BLACK);
    dsn_fill(cx - 1, k & 2 ? cy - arm : cy - 1, kRail, arm + 2, DSN_BLACK);
  }
}

void drawStation(const Grid& g, const Gate& gate) {
  const Pt c = toward(middle(g.at(cellIndex(gate.row, gate.col))), gate.side, g.cell / 2 + kFrame / 2);
  dsn_fill_round(c.x - kStation, c.y - kStation, 2 * kStation + 1, 2 * kStation + 1, DSN_BLACK, kStation, 15);
  const int hole = kStation - 4;
  dsn_fill_round(c.x - hole, c.y - hole, 2 * hole + 1, 2 * hole + 1, DSN_WHITE, hole, 15);
}

// Boxed when met, the box gray when over. Every box on a board is the same square:
// room for two digits, and a gap to the next clue's box.
void drawClue(const Rect& box, const int cell, const int clue, const ClueState state) {
  Text t;
  t.add(static_cast<unsigned>(clue));
  const int font = box.w < bodyLine || box.h < bodyLine ? DSN_FONT_SMALL : DSN_FONT_BODY;
  const int tall = font == DSN_FONT_BODY ? bodyLine : smallLine;
  const int two = textWidth("10", font, DSN_TEXT_BOLD) + 8;
  const int side = clamp(tall > two ? tall : two, 0, cell - 4);
  const Rect chip{box.x + (box.w - side) / 2, box.y + (box.h - side) / 2, side, side};
  if (state == ClueState::Over) dsn_fill(chip.x, chip.y, chip.w, chip.h, DSN_LIGHT_GRAY);
  if (state != ClueState::Under) dsn_stroke(chip.x, chip.y, chip.w, chip.h, DSN_BLACK, 2, 0, 0);
  text({box.x, box.y + (box.h - tall) / 2, box.w, tall}, t.s, font, DSN_ALIGN_CENTER, DSN_TEXT_BOLD);
}

void drawBoard(const Grid& g, const Puzzle& p, const Board& b, const uint8_t* wrong, const int selected) {
  static uint8_t shapes[kMaxCells];
  inferShapes(b, p, shapes);
  const int side = g.side();
  dsn_stroke(g.x - kFrame, g.y - kFrame, side + 2 * kFrame, side + 2 * kFrame, DSN_BLACK, kFrame, 0, 0);
  for (int r = 0; r < g.n; ++r) {
    for (int c = 0; c < g.n; ++c) {
      const int i = cellIndex(r, c);
      const Rect box = g.at(i);
      if (p.given[i]) dsn_fill(box.x, box.y, box.w, box.h, DSN_LIGHT_GRAY);
      if (b.cell[i] == kCross) {
        drawMark(box, Mark::Cross);
      } else if (b.cell[i] == kTrack && b.pin[i] == kPinUnknown) {
        drawMark(box, Mark::Unknown);
      } else if (b.cell[i] == kTrack) {
        drawRail(box, shapes[i]);
      }
      if (wrong && wrong[i]) drawWrong(box);
    }
  }
  for (int k = 1; k < g.n; ++k) {
    dsn_fill(g.x + k * g.cell, g.y, 1, side, DSN_BLACK);
    dsn_fill(g.x, g.y + k * g.cell, side, 1, DSN_BLACK);
  }
  if (selected >= 0) drawCursor(g.at(selected));
  drawStation(g, p.start);
  drawStation(g, p.end);
  if (!g.clueW) return;
  for (int k = 0; k < g.n; ++k) {
    drawClue({g.rowClueX, g.y + k * g.cell, g.clueW, g.cell}, g.cell, p.rowClue[k], clueState(rowCount(b, p, k), p.rowClue[k]));
    drawClue({g.x + k * g.cell, g.colClueY, g.cell, g.clueH}, g.cell, p.colClue[k], clueState(colCount(b, p, k), p.colClue[k]));
  }
}

// The selector: what a tap puts on an empty square, in the order the page keys
// go round. One outline, the chosen part solid.
constexpr int kModeWidth = 56;

// `cell` is the board's square. Not `live`, it is a picture of itself.
void drawModes(const Pt at, const int cell, const TapMode shown, const bool live) {
  const Rect all{at.x, at.y, 3 * kModeWidth, barHeight - 6};
  for (int k = 0; k < 3; ++k) {
    const Rect r{all.x + k * kModeWidth, all.y, kModeWidth, all.h};
    const bool chosen = static_cast<int>(shown) == k;
    if (chosen) {
      // Round only where the outline is.
      const int square = k == 1 ? r.w : r.w / 2;
      if (k != 1) dsn_fill_round(r.x, r.y, r.w, r.h, DSN_BLACK, r.h / 2, 15);
      dsn_fill(k == 0 ? r.x + r.w - square : r.x, r.y, square, r.h, DSN_BLACK);
    }
    if (k) dsn_fill(r.x - 1, r.y, 2, r.h, DSN_BLACK);
    ink = chosen ? DSN_WHITE : DSN_BLACK;
    const Pt c = middle(r);
    // The marks at the size the board has them, so they are worked out once.
    if (k == 2) drawRail({c.x - 17, c.y - 17, 34, 34}, dirBit(kEast) | dirBit(kWest));
    else drawMark({c.x - cell / 2, c.y - cell / 2, cell, cell}, k ? Mark::Unknown : Mark::Cross);
    ink = DSN_BLACK;
    if (!live) continue;
    // Easier to hit than it looks: up to the edge of the screen.
    addTarget({r.x - (k ? 0 : 8), 0, r.w + (k == 1 ? 0 : k ? width - r.x - r.w : 8), kBarTop + barHeight}, Action::Mode, k);
  }
  dsn_stroke(all.x, all.y, all.w, all.h, DSN_BLACK, 2, all.h / 2, 15);
}

// CrossPoint's own back arrow, line for line: 20 pixels square, about `c`.
void drawBack(const Pt c) {
  const int x = c.x - 10, y = c.y - 1;
  dsn_fill(x, y, 21, 2, DSN_BLACK);
  for (int k = 1; k < 10; ++k) {
    dsn_fill(x + k, y - k, k < 9 ? 4 : 3, 1, DSN_BLACK);
    dsn_fill(x + k, y + 1 + k, k < 9 ? 4 : 3, 1, DSN_BLACK);
  }
}

// The bar: a bold title over a rule. The home screen has How to Play at the
// right, and every other screen the way back at the left.
void bar(const bool home) {
  const char* title = screen == Screen::Help ? "How to Play" : "Train Tracks";
  int left = kGutter;
  if (home) {
    const char* label = "How to Play";
    const int w = textWidth(label, DSN_FONT_BODY, DSN_TEXT_BOLD) + 32;
    const int h = barHeight - 10;
    const Rect r{width - kGutter - w, kBarTop + (barHeight - h) / 2 - 1, w, h};
    button(r, label, Style::Outline, Action::Help);
    // Easier to hit than it looks: the whole corner.
    addTarget({r.x - 12, 0, width - r.x + 12, kBarTop + barHeight}, Action::Help);
  } else {
    drawBack({kGutter + 10, kBarTop + barHeight / 2});
    left += 20 + 12;
    addTarget({0, 0, left + 40, kBarTop + barHeight}, Action::Back);
  }
  text({left, kBarTop, textWidth(title, DSN_FONT_BODY, DSN_TEXT_BOLD) + 8, barHeight}, title, DSN_FONT_BODY,
       DSN_ALIGN_LEFT, DSN_TEXT_BOLD);
  dsn_line(0, kBarTop + barHeight, width - 1, kBarTop + barHeight, 1, DSN_BLACK);
}

// ---- Screens ----------------------------------------------------------------

int buttonHeight() { return bodyLine + 20; }

// A wide screen puts the controls beside the board, a tall one below it.
bool wide() { return width > height; }
int panelLeft() { return wide() ? width - width * 2 / 5 : 0; }

// Rows of controls stacked up from the bottom margin; 0 is the lowest.
Rect controlRow(const int row) {
  const int h = buttonHeight();
  return {panelLeft() + kGutter, height - kGutter - h - row * (h + kGap), width - panelLeft() - 2 * kGutter, h};
}
Rect part(const Rect& r, const int k, const int of) {
  const int w = (r.w - (of - 1) * kGap) / of;
  return {r.x + k * (w + kGap), r.y, w, r.h};
}

// The board's room: above `bottom` on a tall screen, the left side of a wide one.
Rect contentAbove(const int bottom) {
  const int top = kBarTop + barHeight + 10;
  if (wide()) return {kEdge, top, panelLeft() - 2 * kEdge, height - kEdge - top};
  return {kEdge, top, width - 2 * kEdge, bottom - top};
}

// The lowest a message goes: the board stops above it.
Rect statusLine() {
  const int h = bodyLine + 4;
  return {controlRow(1).x, controlRow(1).y - h - 6, controlRow(1).w, h};
}
Grid playGrid() {
  const Rect room = contentAbove(statusLine().y - 4);
  Grid g = fitGrid(room, puzzle.size, true);
  // Across, the board alone is centered. Down, the column clues, the board and
  // the message are, between the bar and the controls: the message takes the
  // same room as the clues, so the board's middle is theirs too.
  const int mid = wide() ? g.y + g.side() / 2 : (kBarTop + barHeight + controlRow(1).y) / 2;
  anchor(g, room, {room.x + room.w / 2, mid});
  return g;
}

// Messages mirror the column clues: centered on the board, and as far below it
// as the clues are above. Beside a wide screen's board, they top the controls.
Rect message(const Grid& g, const int row) {
  if (wide()) return row ? Rect{controlRow(1).x, controlRow(1).y, controlRow(1).w, buttonHeight()} : statusLine();
  const int mid = g.x + g.side() / 2;
  const int reach = (mid < width - mid ? mid : width - mid) - kEdge;
  const int gap = g.y - g.colClueY - g.clueH;
  return {mid - reach, g.y + g.side() + gap + row * g.clueH + (g.clueH - bodyLine) / 2, 2 * reach, bodyLine};
}

void drawPlay() {
  bar(false);
  const Grid g = playGrid();
  if (ring) {
    // Outside the frame, where the thumb that covers the square does not reach.
    const int out = kFrame + 6;
    dsn_stroke(g.x - out, g.y - out, g.side() + 2 * out, g.side() + 2 * out, DSN_BLACK, 3, 0, 0);
  }
  drawBoard(g, puzzle, saved.board, saved.marked, cursor);
  if (saved.solved) {
    Text t;
    clockText(t, saved.elapsed);
    text(message(g, 0), saved.hints || saved.checks ? "Track Complete" : "Clean Win", DSN_FONT_BODY, DSN_ALIGN_CENTER,
         DSN_TEXT_BOLD);
    if (saved.hints) t.add(", ").add(saved.hints).add(saved.hints == 1 ? " hint" : " hints");
    if (saved.checks) t.add(", ").add(saved.checks).add(saved.checks == 1 ? " check" : " checks");
    text(message(g, 1), t.s, DSN_FONT_BODY, DSN_ALIGN_CENTER);
    button(controlRow(0), "New Puzzle", Style::Solid, Action::NewPuzzle);
    return;
  }
  drawModes({width - kGutter - 3 * kModeWidth, kBarTop + 2}, g.cell, mode, true);
  text(message(g, 0), saveFailed ? "Could not save to the card" : notice, DSN_FONT_BODY, DSN_ALIGN_CENTER,
       DSN_TEXT_BOLD);
  button(part(controlRow(1), 0, 2), "Check", Style::Outline, Action::Check);
  button(part(controlRow(1), 1, 2), "Hint", Style::Outline, Action::Hint);
  button(part(controlRow(0), 0, 2), "Undo", canUndo(saved.board) ? Style::Outline : Style::Off, Action::Undo);
  button(part(controlRow(0), 1, 2), "Redo", canRedo(saved.board) ? Style::Outline : Style::Off, Action::Redo);
}

void drawMenu() {
  bar(true);
  const Grid g = fitGrid(contentAbove(controlRow(1).y - 10), puzzle.size, false);
  drawBoard(g, puzzle, saved.board, nullptr, -1);
  button(controlRow(1), "Continue", Style::Solid, Action::Continue);
  button(controlRow(0), "New Puzzle", Style::Outline, Action::NewPuzzle);
}

void drawPick() {
  bar(!unfinished());
  if (!previewReady) {
    const Rect room = contentAbove(controlRow(1).y);
    text({kGutter, room.y + room.h / 2 - bodyLine, room.w - 2 * kGutter, bodyLine + 4}, "No puzzles found",
         DSN_FONT_BODY, DSN_ALIGN_CENTER, DSN_TEXT_BOLD);
    text({kGutter, room.y + room.h / 2 + 8, width - 2 * kGutter, smallLine + 4},
         "Copy puzzles.bin beside app.bin", DSN_FONT_SMALL, DSN_ALIGN_CENTER);
    return;
  }
  drawBoard(fitGrid(contentAbove(controlRow(1).y - 10), preview.size, false), preview, previewBoard, nullptr, -1);
  // The level shown has the heavy outline; the one solid button is the way on.
  for (int k = 0; k < kLevelCount; ++k) {
    const Rect r = part(controlRow(1), k, kLevelCount);
    button(r, levelName(k), k == saved.menuLevel ? Style::Chosen : Style::Outline, Action::Level, k);
  }
  button(controlRow(0), "Play Puzzle", Style::Solid, Action::Play);
}

// ---- How to Play ------------------------------------------------------------

// A sentence above a 4 x 4 board and one below it, broken by hand where they
// read best. The board has the same given on every page. Faces go row by row:
// '.' empty, 'T' track, 'x' cross, '?' undecided track, 'G' the given.
struct Lesson {
  const char* above[3];
  const char* below[2];
  const char* face;
};
constexpr Lesson kLessons[] = {
    {{"Connect the stations", "with a continuous set", "of train tracks"},
     {"Numbers indicate tracks", "per column or row"},
     ".TT."
     "TGT."
     "..TT"
     "...."},
    {{"Tap to lay track,", "again to change it", nullptr},
     {"Hold to clear", nullptr},
     ".TT."
     "TG.."
     "...."
     "...."},
    {{"Choose what a tap places", nullptr, nullptr},  // and the selector
     {"X means no track", "? means possible track"},
     // Crossed where the numbers say: column 1's track is the station's
     // square, and row 4 has none.
     "x?T."
     "TG?."
     "x..."
     "xxxx"},
    {{"Outlined number", "means met", nullptr},
     {"Shaded number", "means too many"},
     ".TT."
     "TGT."
     "...."
     ".T.."},
};
constexpr int kLessonCount = sizeof(kLessons) / sizeof(kLessons[0]);

// The example: in from the west at row 2, out to the east at row 3.
void lessonBoard(Puzzle& p, Board& b, const char* face) {
  static constexpr uint8_t kPath[] = {cellIndex(1, 0), cellIndex(1, 1), cellIndex(0, 1), cellIndex(0, 2),
                                      cellIndex(1, 2), cellIndex(2, 2), cellIndex(2, 3)};
  buildFromPath(p, 4, kPath, sizeof kPath, kWest, kEast);
  for (int k = 0; k < 16; ++k) {
    if (face[k] == 'G') p.given[cellIndex(k / 4, k % 4)] = p.solution[cellIndex(k / 4, k % 4)];
  }
  resetBoard(b, p);
  for (int k = 0; k < 16; ++k) {
    const char c = face[k];
    if (c == 'T' || c == '?') setCell(b, p, k / 4, k % 4, kTrack, c == '?' ? kPinUnknown : 0);
    if (c == 'x') setCell(b, p, k / 4, k % 4, kCross);
  }
  settle(b, p);
}

template <int N>
void sentence(const char* const (&lines)[N], const int x, int y, const int w) {
  for (const char* line : lines) {
    if (!line) break;
    text({x, y, w, bodyLine}, line, DSN_FONT_BODY, DSN_ALIGN_CENTER, DSN_TEXT_BOLD);
    y += bodyLine;
  }
}

void drawHelp() {
  constexpr int kLift = 18;  // between the words above and the column clues
  static Puzzle example;
  const Lesson& lesson = kLessons[helpPage];
  Text page;
  page.add(static_cast<unsigned>(helpPage + 1)).add(" of ").add(static_cast<unsigned>(kLessonCount));
  bar(false);
  lessonBoard(example, probe, lesson.face);

  // On a tall screen the board itself is dead center, and its numbers and the
  // words go around it. Every page leaves the same room, so it stands still.
  const Rect foot = controlRow(0);
  const Rect count{foot.x, foot.y - bodyLine - 8, foot.w, bodyLine};
  text(count, page.s, DSN_FONT_BODY, DSN_ALIGN_CENTER);
  Rect room = contentAbove(count.y);
  Grid g = fitGrid(room, example.size, true);
  if (!wide()) {
    const int up = height / 2 - room.y - 3 * bodyLine - kLift - g.clueH - kPad;
    const int down = count.y - height / 2 - kPad - 2 * bodyLine - 4;
    const int across = width / 2 - kEdge - g.clueW - kPad;
    const int least = up < down ? up : down;
    g.cell = clamp(2 * (least < across ? least : across) / g.n, 0, kMaxCell);
    anchor(g, room, {width / 2, height / 2});
  }
  // The cursor on the page about tapping, and the selector on its own.
  drawBoard(g, example, probe, nullptr, helpPage == 1 ? cellIndex(0, 2) : -1);
  const int lines = lesson.above[2] ? 3 : lesson.above[1] ? 2 : 1;
  const int modes = helpPage == 2 ? barHeight + 4 : 0;  // its height, and a gap
  const auto selector = [&](const int x, const int y) {
    if (modes) drawModes({x - 3 * kModeWidth / 2, y}, g.cell, TapMode::Cross, false);
  };
  if (wide()) {
    const int y = room.y + (count.y - room.y - 6 * bodyLine) / 2;
    sentence(lesson.above, foot.x, y, foot.w);
    selector(foot.x + foot.w / 2, y + lines * bodyLine + 10);
    sentence(lesson.below, foot.x, y + (lines + 1) * bodyLine + modes, foot.w);
  } else {
    const Rect under = message(g, 0);
    sentence(lesson.above, under.x, g.colClueY - kLift - modes - lines * bodyLine, under.w);
    selector(width / 2, g.colClueY - kLift - modes + 10);
    sentence(lesson.below, under.x, under.y, under.w);
  }

  const bool last = helpPage == kLessonCount - 1;
  button(part(foot, 0, 2), "Previous", helpPage ? Style::Outline : Style::Off, Action::Page, helpPage - 1);
  button(part(foot, 1, 2), last ? "Got It" : "Next", Style::Solid, last ? Action::Back : Action::Page, helpPage + 1);
}

void draw() {
  targetCount = 0;
  dsn_clear();
  if (screen == Screen::Board) drawPlay();
  else if (screen == Screen::Help) drawHelp();
  else if (screen == Screen::Menu) drawMenu();
  else drawPick();
  dsn_refresh();
}

// ---- Files ------------------------------------------------------------------

const char* saveName(const unsigned sequence) { return sequence & 1 ? "save-1" : "save-2"; }

void save() {
  char path[256];
  sealState(saved);
  const int n = dsn_config_path(saveName(saved.sequence), path, sizeof path);
  saveFailed = n < 0 || dsn_fs_write(path, n, &saved, sizeof saved) != 0;
}

bool loadPuzzle(const int level, const int index, Puzzle& p) {
  char path[256];
  uint8_t record[kBankRecord];
  const int n = dsn_config_path("puzzles.bin", path, sizeof path);
  if (n < 0 || !bankReady || index >= bank.of[level]) return false;
  const uint32_t at = bankOffset(bank, static_cast<Level>(level), index);
  return dsn_fs_read_at(path, n, at, record, kBankRecord) == kBankRecord &&
         unpackPuzzle(record, static_cast<Level>(level), p);
}

void load() {
  char path[256];
  uint8_t header[kBankHeader];
  int n = dsn_config_path("puzzles.bin", path, sizeof path);
  bankReady = n > 0 && dsn_fs_read_at(path, n, 0, header, kBankHeader) == kBankHeader && readBankHeader(header, bank);

  State& read = *new (scratch) State;
  for (unsigned k = 1; k <= 2; ++k) {
    n = dsn_config_path(saveName(k), path, sizeof path);
    if (n > 0 && validState(read, dsn_fs_read_at(path, n, 0, &read, sizeof read)) && read.sequence > saved.sequence) {
      saved = read;
    }
  }
  // A game whose puzzle the bank no longer holds is dropped, not misread.
  if (saved.hasGame &&
      (!loadPuzzle(saved.level, saved.index, puzzle) || puzzleHash(puzzle) != saved.puzzle)) {
    saved.hasGame = 0;
  }
  if (!saved.seeded && bankReady) {
    for (int k = 0; k < kLevelCount; ++k) saved.next[k] = static_cast<uint16_t>(dsn_random() % bank.of[k]);
    saved.seeded = 1;
  }
}

// ---- Play -------------------------------------------------------------------

// Shows the next puzzle of a level. Asking again deals another.
void deal(const int level) {
  saved.menuLevel = static_cast<uint8_t>(level);
  previewReady = false;
  if (!bankReady) return;
  previewIndex = saved.next[level] % bank.of[level];
  saved.next[level] = static_cast<uint16_t>((previewIndex + 1) % bank.of[level]);
  previewReady = loadPuzzle(level, previewIndex, preview);
  if (previewReady) resetBoard(previewBoard, preview), settle(previewBoard, preview);
}

void play() {
  puzzle = preview;
  saved.board = previewBoard;
  saved.level = saved.menuLevel;
  saved.index = static_cast<uint16_t>(previewIndex);
  saved.puzzle = puzzleHash(puzzle);
  saved.elapsed = 0;
  saved.hints = saved.checks = 0;
  saved.hasGame = 1;
  saved.solved = 0;
  for (uint8_t& m : saved.marked) m = 0;
  cursor = -1;
  mode = TapMode::Track;
  notice[0] = 0;
  screen = Screen::Board;
}

void select(const int cell) {
  cursor = cell;
  guess = guessPiece(saved.board, puzzle, cell, probe);
}

// After a change to `cell`.
void afterMove(const int cell) {
  notice[0] = 0;
  settle(saved.board, puzzle);
  // Kept while the cursor stays, so that the page keys' loop does.
  if (cursor != cell || (saved.board.cell[cell] == kTrack && !saved.board.pin[cell])) select(cell);
  if (!isSolved(puzzle, saved.board, solver)) return;
  tidySolved(saved.board, puzzle);
  saved.solved = 1;
  cursor = -1;
  for (uint8_t& m : saved.marked) m = 0;
}

void check() {
  if (saved.checks < 0xFFFF) ++saved.checks;
  const int wrong = checkBoard(puzzle, saved.board, saved.marked);
  Text t;
  if (wrong) t.add(static_cast<unsigned>(wrong)).add(" wrong");
  setNotice(wrong ? t.s : "Nothing wrong so far");
}

// HINT's answer is a Game's to apply, and the app keeps its game in State.
void hint() {
  Game& game = *new (scratch) Game;
  game.puzzle = puzzle;
  game.board = saved.board;
  const Hint found = findHint(puzzle, saved.board, solver);
  if (hintSolves(game, found, probe, solver)) {
    setNotice("Last move is yours");
    return;
  }
  if (!applyHint(game, found)) return;
  saved.board = game.board;
  if (saved.hints < 0xFFFF) ++saved.hints;
  saved.marked[found.cell] = 0;
  afterMove(found.cell);
  if (saved.solved) return;
  Text t;
  setNotice(t.add(saved.hints).add(saved.hints == 1 ? " hint used" : " hints used").s);
}

// Play time, counted between inputs. A long gap is the reader put down, so
// it counts for two minutes at most.
void tick() {
  const unsigned now = dsn_time();
  const unsigned gap = now - lastTime;
  lastTime = now;
  if (screen == Screen::Board && !saved.solved) saved.elapsed += gap < 120 ? gap : gap < 0x80000000u ? 120 : 0;
}

// False when there was nothing to do; `leave` when the app should end.
bool act(const Action action, const int value, bool& leave) {
  const bool live = screen == Screen::Board && !saved.solved;
  switch (action) {
    case Action::Mode:
      if (!live || value == static_cast<int>(mode)) return false;
      mode = static_cast<TapMode>(value);
      return true;
    case Action::Help:
      helpPage = 0;
      screen = Screen::Help;
      return true;
    case Action::Page:
      if (screen != Screen::Help || value < 0 || value >= kLessonCount) return false;
      helpPage = value;
      return true;
    case Action::Back:
      if (screen == Screen::Help) {
        screen = unfinished() ? Screen::Menu : Screen::Pick;
      } else if (screen == Screen::Menu || (screen == Screen::Pick && !unfinished())) {
        leave = true;
      } else if (unfinished()) {
        screen = Screen::Menu;
      } else {
        screen = Screen::Pick;
        deal(saved.level);
      }
      return true;
    case Action::Continue:
      cursor = -1;
      mode = TapMode::Track;
      screen = Screen::Board;
      return true;
    case Action::NewPuzzle:
      screen = Screen::Pick;
      deal(saved.menuLevel);
      return true;
    case Action::Level:
      deal(value);
      return true;
    case Action::Play:
      if (previewReady) play();
      return previewReady;
    case Action::Undo:
    case Action::Redo: {
      const int cell = !live ? -1 : action == Action::Undo ? undo(saved.board) : redo(saved.board);
      if (cell < 0) return false;
      afterMove(cell);
      return true;
    }
    case Action::Check:
      if (live) check();
      return live;
    case Action::Hint:
      if (live) hint();
      return live;
    case Action::None:
      break;
  }
  return false;
}

// The page keys: through the help's pages, or all that the cursor's square can be.
bool turn(const int by, bool& leave) {
  if (screen == Screen::Help) return act(Action::Page, helpPage + by, leave);
  if (screen != Screen::Board || saved.solved || cursor < 0) return false;
  if (!turnCell(saved.board, puzzle, rowOf(cursor), colOf(cursor), by, guess, probe)) return false;
  afterMove(cursor);
  return true;
}

bool touch(const int x, const int y, const bool held, bool& leave) {
  if (screen == Screen::Board && !saved.solved) {
    const Grid g = playGrid();
    if (Rect{g.x, g.y, g.side(), g.side()}.has(x, y)) {
      const int row = (y - g.y) / g.cell;
      const int col = (x - g.x) / g.cell;
      const int cell = cellIndex(row, col);
      // A tap on a square with something on it only brings the cursor.
      if (!held && cell != cursor && saved.board.cell[cell] != kEmpty && !puzzle.given[cell]) {
        select(cell);
        return true;
      }
      // And a tap on the cursor's is the page key forward.
      if (!held && cell == cursor && saved.board.cell[cell] != kEmpty) return turn(1, leave);
      const bool took = held ? holdCell(saved.board, puzzle, row, col)
                             : setCell(saved.board, puzzle, row, col, mode == TapMode::Cross ? kCross : kTrack,
                                       mode == TapMode::Unknown ? kPinUnknown : 0);
      if (!took) return false;
      afterMove(cell);
      ring = held && !saved.solved;
      return true;
    }
  }
  if (held) return false;
  for (int k = 0; k < targetCount; ++k) {
    if (targets[k].r.has(x, y)) return act(targets[k].action, targets[k].value, leave);
  }
  return false;
}

}  // namespace

extern "C" int main() {
  dsn_require(DSN_NEED_TOUCH);
  width = dsn_screen_width();
  height = dsn_screen_height();
  bodyLine = dsn_line_height(DSN_FONT_BODY);
  smallLine = dsn_line_height(DSN_FONT_SMALL);
  barHeight = bodyLine + 16;
  load();
  if (unfinished()) screen = Screen::Menu;
  else deal(saved.menuLevel);
  lastTime = dsn_time();

  draw();
  for (bool leave = false; !leave;) {
    const unsigned e = dsn_wait_event();
    tick();
    bool changed = false;
    switch (DSN_EV_TYPE(e)) {
      case DSN_EV_TAP:
      case DSN_EV_LONG_PRESS:
        changed = touch(DSN_EV_X(e), DSN_EV_Y(e), DSN_EV_TYPE(e) == DSN_EV_LONG_PRESS, leave);
        break;
      case DSN_EV_BACK: changed = act(Action::Back, 0, leave); break;
      case DSN_EV_PREV: changed = turn(-1, leave); break;
      case DSN_EV_NEXT: changed = turn(1, leave); break;
    }
    if (!changed) continue;
    // Drawn before it is saved, so the card never delays the answer to a tap.
    if (!leave) draw();
    // The ring is a flash: the reader shows each frame before going on.
    if (ring) ring = false, draw();
    if (saved.seeded) save();
  }
  return 0;
}
