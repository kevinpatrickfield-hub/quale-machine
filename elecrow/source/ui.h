/* The controller's screen: what it draws and what a touch means. No hardware here, so it can also run on a computer
   for testing. The Mac holds the truth. A touch is sent to it as "T,what,value", and the screen draws what comes back. */
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fonts.h"

constexpr int VERSION = 2;   // PAD_VERSION in index.html
constexpr int BACK_BEAT = 58, EVERY = 56, SLOWER = 54, HALF = 51, FLIP = 73, DRIFT = 42, SET = 1000, OWN = 72, MOST = 24;
constexpr int COLORS[7] = {36, 38, 40, 41, 43, 45, 47};
struct Palette { const char *name; int hue[7]; };
/* The same list, in the same order, as PALETTES in index.html. */
constexpr Palette PALETTES[8] = {{"Rainbow", {285, 215, 178, 140, 48, 30, 8}}, {"Fire", {8, 17, 26, 34, 42, 50, 58}}, {"Ocean", {178, 190, 202, 214, 226, 238, 250}}, {"Forest", {85, 98, 111, 124, 137, 150, 165}},
  {"Violet", {252, 260, 268, 276, 284, 292, 300}}, {"Blue, gold", {215, 215, 215, 215, 48, 48, 48}}, {"Teal, orange", {178, 178, 178, 178, 32, 32, 32}}, {"Pink, blue", {300, 300, 300, 300, 215, 215, 215}}};
struct Choice { int n; const char *name; };
constexpr Choice WAVES[4] = {{57, "Breath"}, {50, "Fade"}, {55, "Punch"}, {OWN, "Mine"}};
constexpr Choice MOVES[6] = {{60, "All"}, {62, "Around"}, {64, "Random"}, {69, "Halves"}, {71, "Pairs"}, {63, "Every other"}};
constexpr Choice BEATS[4] = {{0, "On the 1"}, {BACK_BEAT, "2 and 4"}, {EVERY, "Every beat"}, {SLOWER, "Every 2 bars"}};
constexpr const char *TABS[5] = {"Color", "Wave", "Sequence", "Tempo", "Lights"};

struct Set { int color, shape, lights, beat, half, flip; };   // the choices, as note numbers, 0 for none
struct State {   // everything the Mac says, in the order it says it
  int phase, on, count, locked, bpm, palette, hue[7]; Set want, now; int mine, up, hold, down;
};
enum Phase { SETUP, PLAYING, STOPPED, SESSION, STEADY };
enum Mine { M_COLOR = 1, M_SHAPE = 2, M_LIGHTS = 4, M_BEAT = 8, M_HALF = 16, M_FLIP = 32 };
struct Box { int x, y, w, h; bool has(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; } };

inline float smooth(float a, float b, float x) { float k = (x - a) / (b - a); k = k < 0 ? 0 : k > 1 ? 1 : k; return k * k * (3 - 2 * k); }
inline uint16_t rgb(int r, int g, int b) { return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3; }
inline uint16_t grey(int v) { return rgb(v & 248, v & 248, v & 248); }
/* The same color the Mac's screen shows for a hue, at a level from 0 to 1. */
inline uint16_t tint(float h, float level = 1) {
  auto f = [&](float n) { float k = fmodf(n + h / 30, 12), m = fminf(k - 3, fminf(9 - k, 1)); return int(255 * level * (0.55f - 0.351f * fmaxf(-1, m))); };
  return rgb(f(0), f(8), f(4));
}

template <class Gfx, class Sprite> class UI {
 public:
  UI(Gfx &g, void (*out)(const char *)) : lcd(g), out(out), tabs(&g), body(&g), wave(&g), ring(&g), side(&g) {}
  bool begin() {
    const uint8_t *data[5] = {font16, font20, font26, font40, font76};
    for (int i = 0; i < 5; i++) { file[i].set(data[i]); if (!font[i].loadFont(&file[i])) return false; }
    Sprite *s[5] = {&tabs, &body, &wave, &ring, &side}; const Box b[5] = {TAB, BODY, WAVE, RING, SIDE};
    for (int i = 0; i < 5; i++) { s[i]->setColorDepth(16); s[i]->setPsram(true); if (!s[i]->createSprite(b[i].w, b[i].h)) return false; }
    lcd.fillScreen(0); return true;
  }

  /* One line from the Mac, without its check value. */
  void hear(char *line, uint32_t ms) {
    if (line[0] == 'S' && line[1] == ',') {
      int v[32], n = 0; for (char *p = line + 1; n < 32 && *p == ','; ) v[n++] = strtol(p + 1, &p, 10);
      if (n != sizeof(State) / sizeof(int)) return;
      memcpy(&s, v, sizeof s); s.count = s.count < 1 ? 1 : s.count > MOST ? MOST : s.count; heard = ms; ever = true;
      if (s.phase == SETUP || s.phase == STOPPED) stopping = 0;
    } else if (line[0] == 'L' && line[1] == ',') {
      char *p; beat = strtol(line + 2, &p, 10); if (*p == ',') cycle = strtol(p + 1, &p, 10); if (*p == ',') lampHue = strtol(p + 1, &p, 10); if (*p++ != ',') return;
      for (int i = 0; i < MOST && p[0] > ' ' && p[1] > ' '; i++, p += 2) { char h[3] = {p[0], p[1], 0}; level[i] = strtol(h, nullptr, 16); }
    }
  }

  void down(int id, int x, int y, uint32_t ms) {
    if (!linked(ms)) return;
    if (STOP.has(x, y)) { if (playing()) { stopping = ms ? ms : 1; stopSent = ms; tell("stop", 1); } return; }
    if (AGAIN.has(x, y)) { if (s.phase == STOPPED) tell("start", 1); else if (s.phase == PLAYING && s.mine) tell("back", 1); return; }
    if (TAB.has(x, y)) { page = (y - TAB.y) / 94; if (page > 4) page = 4; return; }
    if (RING.has(x, y)) { for (int i = 0; i < s.count; i++) { float dx = x - RING.x - lampX(i), dy = y - RING.y - lampY(i); if (dx * dx + dy * dy < 1.5f * lampR() * lampR()) { tell("lamp", i); return; } } return; }
    if (!BODY.has(x, y)) return;
    int px = x - BODY.x, py = y - BODY.y;
    if (page == 0) { if (py < 124) { int i = px / 110 + 4 * (py / 64); tell("palette", i > 7 ? 7 : i); } else { finger = id; slide = 1; paint(px, py); } }
    else if (page == 1) {
      if (py < 128) { int i = px / 110; tell("shape", WAVES[i > 3 ? 3 : i].n); }
      else if (py < 344) { if (s.want.shape != OWN) tell("shape", OWN); finger = id; slide = 2; grab(px); drag(px); }
      else if (px < 215) tell("flip", s.want.flip ? 0 : FLIP); else tell("half", s.want.half ? 0 : HALF);
    } else if (page == 2) { int n = moves(), row = py / 236, i = row ? 3 + px / (n == 5 ? 219 : 146) : px / 146; if (i < n) tell("lights", MOVES[i].n); }
    else if (page == 3) { if (py >= 120) tell("beat", BEATS[(px >= 215) + 2 * (py >= 296)].n); }
    else if (py < 396 && !s.locked && !playing()) tell("count", px < 215 ? 4 : 8);
  }
  void move(int id, int x, int y) {
    if (id != finger) return;
    if (slide == 1) paint(x - BODY.x, y - BODY.y); else if (slide == 2) drag(x - BODY.x);
  }
  void up(int id) { if (id == finger) finger = -1, slide = 0; }

  /* Draws only what changed. Stop is repeated until the Mac says that it stopped. */
  void draw(uint32_t ms) {
    if (stopping && playing() && ms - stopping < 5000 && ms - stopSent > 100) { stopSent = ms; tell("stop", 1); }
    bool link = linked(ms);
    if (link != wasLinked || !drawn) { lcd.fillScreen(0); wasLinked = link; drawn = true; for (auto &k : key) k[0] = 0; if (!link) lost(); }
    if (!link) return;
    char k[200]; const Set &w = s.want, &n = s.now;
    int all = snprintf(k, sizeof k, "%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d", page, s.palette, s.hue[0], s.hue[6], w.color, w.shape, w.flip, n.color, n.shape, n.flip, s.count, s.mine, s.up, s.hold, s.down, s.hue[3]);
    if (fresh(1, k, all)) wavePage(ms);   // drawn first, so a drag feels quick
    snprintf(k + all, sizeof k - all, " %d %d", w.lights, s.bpm); if (fresh(0, k)) tabBar();
    snprintf(k, sizeof k, "%d %d %d %d %d %d | %d %d %d %d %d %d | %d %d %d %d %d %d %d %d %d", w.color, w.shape, w.lights, w.beat, w.half, w.flip, n.color, n.shape, n.lights, n.beat, n.half, n.flip, page, s.palette, s.hue[0], s.hue[3], s.hue[6], s.count, s.bpm, s.mine, s.phase * 2 + s.locked);
    if (page == 1) snprintf(k + strlen(k), 40, " %d %d %d", s.up, s.hold, s.down);
    if (fresh(2, k)) pageBody();
    int c = snprintf(k, sizeof k, "%d %d %d %d %d %d ", s.count, s.bpm, beat, lampHue, w.lights, s.phase); for (int i = 0; i < s.count; i++) c += snprintf(k + c, sizeof k - c, "%02x", level[i] >> 1);
    if (fresh(3, k)) room();
    snprintf(k, sizeof k, "%d %d %d", s.phase, s.on, s.mine != 0); if (fresh(4, k)) buttons();
  }
  int page = 0;

 private:
  static constexpr Box TAB{8, 8, 104, 464}, BODY{120, 8, 430, 464}, WAVE{120, 136, 430, 208}, RING{558, 8, 234, 242}, SIDE{558, 258, 234, 214}, AGAIN{558, 258, 234, 80}, STOP{558, 346, 234, 126};
  static constexpr int EX = 24, EW = 382, EY = 26, EH = 152;   // the wave you draw, inside WAVE
  Gfx &lcd; void (*out)(const char *); Sprite tabs, body, wave, ring, side;
  lgfx::PointerWrapper file[5]; lgfx::VLWfont font[5];
  State s{}; int beat = 255, cycle = 255, lampHue = 210; uint8_t level[MOST] = {};
  uint32_t heard = 0, stopping = 0, stopSent = 0; bool ever = false, wasLinked = false, drawn = false;
  int finger = -1, slide = 0, held = 0, lastColor = 0; char key[5][200] = {};

  bool linked(uint32_t ms) const { return ever && ms - heard < 2000; }
  bool playing() const { return s.phase == PLAYING || s.phase == SESSION || s.phase == STEADY; }
  bool fresh(int i, const char *k, int = 0) { if (!strcmp(key[i], k)) return false; strncpy(key[i], k, sizeof key[i] - 1); return true; }
  void tell(const char *what, int v) { char b[40]; snprintf(b, sizeof b, "T,%s,%d", what, v); out(b); }

  /* ---- touches that slide ---- */
  bool two() const { int turns = 0; for (int i = 1; i < 7; i++) turns += s.hue[i] != s.hue[i - 1]; return turns < 2; }
  void paint(int x, int y) {
    x = x < 0 ? 0 : x > 429 ? 429 : x; y = y < 128 ? 128 : y > 463 ? 463 : y;
    int c = two() ? (y >= 384 ? DRIFT : COLORS[x < 215 ? 0 : 6]) : x / 110 + 4 * (y >= 300) == 7 ? DRIFT : COLORS[x / 110 + 4 * (y >= 300)];
    if (c != s.want.color || !(s.mine & M_COLOR)) { if (c != lastColor || slide == 1) tell("color", c); }
    lastColor = c;
  }
  void corners(int *a) const { int t = s.up + s.hold + s.down, k = t > 100 ? t : 100; a[0] = 100 * s.up / k; a[1] = 100 * (s.up + s.hold) / k; a[2] = 100 * t / k; }
  void grab(int px) {
    int a[3]; corners(a); float x = 100.f * (px - EX) / EW; held = 0; float best = 999;
    for (int i = 0; i < 3; i++) { float d = fabsf(x - a[i]); if (d < best || (d == best && x > a[i])) best = d, held = i; }
  }
  void drag(int px) {
    int a[3]; corners(a); int x = lroundf(100.f * (px - EX) / EW), lo = held ? a[held - 1] + 3 : 0, hi = held < 2 ? a[held + 1] - 3 : 100;
    if (held == 0 && hi > 90) hi = 90;
    x = x < lo ? lo : x > hi ? hi : x; if (x == a[held]) return; a[held] = x;
    int v[3] = {a[0], a[1] - a[0], a[2] - a[1]}; const char *n[3] = {"up", "hold", "down"}; int old[3] = {s.up, s.hold, s.down};
    for (int i = 0; i < 3; i++) if (v[i] != old[i]) tell(n[i], v[i]);
    s.up = v[0]; s.hold = v[1]; s.down = v[2];   // so the next move starts from here, before the Mac answers
  }

  /* ---- drawing ---- */
  template <class G> void text(G &g, int f, const char *t, int x, int y, uint16_t c, uint16_t under, lgfx::textdatum_t d = lgfx::middle_center) { g.setFont(&font[f]); g.setTextDatum(d); g.setTextColor(c, under); g.drawString(t, x, y); }
  /* A button: outlined while a choice is on its way, light grey when Logic chose it, white when you did. */
  uint16_t plate(Sprite &g, Box b, bool want, bool now, bool mine, uint16_t *ink) {
    uint16_t fill = now ? mine ? grey(255) : grey(76) : grey(29); *ink = now && mine ? 0 : 0xffff;
    g.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, fill); if (want && !now) frame(g, b, 0xffff, grey(29), 3); return fill;
  }
  void frame(Sprite &g, Box b, uint16_t c, uint16_t in, int t) { g.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, c); g.fillSmoothRoundRect(b.x + t, b.y + t, b.w - 2 * t, b.h - 2 * t, 12 - t, in); }
  float height(int shape, float x, bool flip) const {
    float v = 0; auto swell = [](float x, float r) { float f = 1 - r; return x < f ? 0.5f + 0.5f * cosf(M_PI * x / f) : 0.5f - 0.5f * cosf(M_PI * (x - f) / r); };
    if (shape == 57) v = swell(fmodf(x + 0.58f, 1), 0.42f);
    else if (shape == 48) v = swell(x, 0.5f);
    else if (shape == 52) v = x;
    else if (shape == 53) v = smooth(0, 0.05f, x) * (1 - smooth(0.5f, 0.6f, x));
    else if (shape == 55) v = 1 - smooth(0.07f, 0.13f, x);
    else if (shape == 59 || shape == 49) return 0.8f;
    else if (shape == OWN) { int a[3]; corners(a); float p = x * 100; v = p < a[0] ? smooth(0, a[0], p) : p <= a[1] ? 1 : 1 - smooth(a[1], a[2] + 0.001f, p); }
    else v = x < 0.92f ? 0.5f + 0.5f * cosf(M_PI * x / 0.92f) : 0;
    return flip ? 1 - v : v;
  }
  /* A curve, column by column, with soft edges. */
  void curve(Sprite &g, int x, int y, int w, int h, int shape, bool flip, uint16_t c, uint16_t under, float thick) {
    float before = height(shape, 0, flip);
    for (int i = 0; i <= w; i++) {
      float v = height(shape, float(i) / w, flip), a = y + h * (1 - fmaxf(v, before)) - thick / 2, b = y + h * (1 - fminf(v, before)) + thick / 2; before = v;
      int t = ceilf(a), e = floorf(b); if (e > t) g.drawFastVLine(x + i, t, e - t, c);
      g.drawPixel(x + i, t - 1, blend(under, c, t - a)); g.drawPixel(x + i, e, blend(under, c, b - e));
    }
  }
  static uint16_t blend(uint16_t a, uint16_t b, float k) { auto m = [&](int s, int n) { int p = a >> s & n, q = b >> s & n; return int(p + (q - p) * k) << s; }; return m(11, 31) | m(5, 63) | m(0, 31); }
  void strip(Sprite &g, int x, int y, int w, int h, const int *hue) { for (int i = 0; i < w; i++) g.drawFastVLine(x + i, y, h, tint(hue[i * 7 / w])); }
  float angle(int i, int n) const { return (i + 0.5f) / n * 2 * M_PI - M_PI / 2; }
  float lampR() const { return s.count > 12 ? 13 : s.count > 8 ? 20 : s.count > 4 ? 28 : 37; }
  float lampX(int i) const { return 117 + 80 * cosf(angle(i, s.count)); }
  float lampY(int i) const { return 121 + 80 * sinf(angle(i, s.count)); }
  int moves() const { return s.count > 4 ? 6 : 5; }   // with 4 lights, Every other and Pairs are the same
  bool lit(int pick, int i, int n) const {
    int half = (n + 1) / 2, pairs = n / 2 ? n / 2 : 1;
    if (pick > SET) return (pick - SET) >> i & 1;
    switch (pick) { case 62: case 61: return i == 0; case 64: return i == (n > 2 ? 2 : 0); case 65: case 69: return i < half; case 67: return i >= half; case 71: return i % pairs == 0; case 63: return i % 2 == 0; default: return true; }
  }
  void dots(Sprite &g, int x, int y, float r, int pick, int n, uint16_t c, uint16_t dim) {
    float d = n > 12 ? r * 0.13f : n > 4 ? r * 0.28f : r * 0.36f;
    for (int i = 0; i < n; i++) g.fillSmoothCircle(lroundf(x + r * cosf(angle(i, n))), lroundf(y + r * sinf(angle(i, n))), lroundf(d), lit(pick, i, n) ? c : dim);
  }
  int shownColor() const { return s.want.color ? s.want.color : s.now.color; }
  int shownShape() const { return s.want.shape ? s.want.shape : 50; }
  float waveHue() const { int c = shownColor(); for (int i = 0; i < 7; i++) if (COLORS[i] == c) return s.hue[i]; return lampHue; }

  void tabBar() {
    tabs.fillScreen(0); char t[8];
    for (int i = 0; i < 5; i++) {
      Box b{0, i * 94, 104, 88}; uint16_t under = i == page ? grey(76) : 0;
      if (i == page) tabs.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, under); else frame(tabs, b, grey(57), 0, 2);
      int y = b.y + 30;
      if (i == 0) { if (shownColor() == DRIFT) strip(tabs, 25, y - 14, 54, 28, s.hue); else tabs.fillSmoothRoundRect(25, y - 14, 54, 28, 7, tint(waveHue())); }
      else if (i == 1) curve(tabs, 25, y - 13, 54, 26, shownShape(), s.want.flip, tint(waveHue()), under, 3);
      else if (i == 2) dots(tabs, 52, y, 15, s.want.lights ? s.want.lights : 60, s.count, 0xffff, grey(90));
      else { if (i == 3) s.bpm ? (void)snprintf(t, sizeof t, "%d", s.bpm) : (void)strcpy(t, "–"); else snprintf(t, sizeof t, "%d", s.count); text(tabs, 2, t, 52, y, 0xffff, under); }
      text(tabs, 1, TABS[i], 52, b.y + 66, i == page ? 0xffff : grey(200), under);
    }
    tabs.pushSprite(TAB.x, TAB.y);
  }

  void pageBody() {
    body.fillScreen(0); uint16_t ink, under; const Set &w = s.want, &n = s.now;
    if (page == 0) {
      for (int i = 0; i < 8; i++) {
        Box b{(i % 4) * 110, (i / 4) * 64, 100, 56}; bool on = s.palette == i; under = on ? grey(51) : grey(29);
        if (on) frame(body, b, 0xffff, under, 3); else body.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, under);
        strip(body, b.x + 14, b.y + 12, b.w - 28, 11, PALETTES[i].hue); text(body, 0, PALETTES[i].name, b.x + b.w / 2, b.y + 39, 0xffff, under);
      }
      bool pair = two(); int hueNow = -1, hueWant = -1; for (int i = 0; i < 7; i++) { if (COLORS[i] == n.color) hueNow = s.hue[i]; if (COLORS[i] == w.color) hueWant = s.hue[i]; }
      for (int i = 0; i < (pair ? 2 : 7); i++) {
        int h = s.hue[pair ? i * 6 : i]; Box b = pair ? Box{i * 219, 128, 211, 248} : Box{(i % 4) * 110, 128 + (i / 4) * 172, 100, 164};
        bool now = h == hueNow, want = h == hueWant; uint16_t fill = tint(h, now ? 1 : 0.42f);
        if (now && (s.mine & M_COLOR)) frame(body, b, 0xffff, fill, 5); else if (want && !now) frame(body, b, tint(h), fill, 5); else body.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, fill);
      }
      Box b = pair ? Box{0, 384, 430, 80} : Box{330, 300, 100, 164}; under = plate(body, b, w.color == DRIFT, n.color == DRIFT, s.mine & M_COLOR, &ink);
      if (pair) { strip(body, 24, 418, 180, 13, s.hue); text(body, 1, "Slow drift", 317, 424, ink, under); }
      else { strip(body, b.x + 12, b.y + 56, 76, 13, s.hue); text(body, 1, "Slow drift", b.x + 50, b.y + 100, ink, under); }
    } else if (page == 1) {
      uint16_t c = tint(waveHue());
      for (int i = 0; i < 4; i++) {
        Box b{i * 110, 0, 100, 120}; int v = WAVES[i].n; bool now = n.shape == v; under = grey(now ? 76 : 29);
        if ((now && (s.mine & M_SHAPE)) || (w.shape == v && !now)) frame(body, b, 0xffff, grey(29), now ? 5 : 3), under = grey(29); else body.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, under);
        curve(body, b.x + 14, 24, 72, 42, v, w.flip, c, under, 4); text(body, 1, WAVES[i].name, b.x + 50, 94, 0xffff, under);
      }
      under = plate(body, {0, 344, 211, 120}, w.flip, n.flip, s.mine & M_FLIP, &ink); text(body, 2, "Invert", 105, 404, ink, under);
      under = plate(body, {219, 344, 211, 120}, w.half, n.half, s.mine & M_HALF, &ink); text(body, 2, "Half as bright", 324, 404, ink, under);
    } else if (page == 2) {
      int m = moves(); for (int i = 0; i < m; i++) {
        Box b = i > 2 && m == 5 ? Box{(i - 3) * 219, 236, 211, 228} : Box{(i % 3) * 146, (i / 3) * 236, 138, 228}; int v = MOVES[i].n;
        under = plate(body, b, w.lights == v, n.lights == v, s.mine & M_LIGHTS, &ink); dots(body, b.x + b.w / 2, b.y + 90, 40, v, s.count, ink, blend(under, ink, 0.3f)); text(body, 1, MOVES[i].name, b.x + b.w / 2, b.y + 180, ink, under);
      }
    } else if (page == 3) {
      char t[8] = "–"; if (s.bpm) snprintf(t, sizeof t, "%d", s.bpm); text(body, 4, t, 12, 56, 0xffff, 0, lgfx::middle_left); int x = 12 + body.textWidth(t);
      text(body, 1, s.bpm ? "BPM, set by Logic" : "No tempo from Logic", x + 18, 56, grey(200), 0, lgfx::middle_left);
      bool slow = w.shape == 57;   // a breath has its own slow time
      for (int i = 0; i < 4; i++) { Box b{(i % 2) * 219, 120 + (i / 2) * 176, 211, 168}; int v = BEATS[i].n; under = plate(body, b, s.on && w.beat == v, s.on && n.beat == v, s.mine & M_BEAT, &ink); if (slow && (i == 1 || i == 2) && n.beat != v) ink = grey(110); text(body, 2, BEATS[i].name, b.x + 105, b.y + 84, ink, under); }
    } else {
      bool fixed = s.locked || playing();
      for (int i = 0; i < 2; i++) { int v = i ? 8 : 4; Box b{i * 219, 0, 211, 396}; bool on = s.count == v; under = on ? grey(76) : grey(29); if (on) frame(body, b, 0xffff, under, 4); else body.fillSmoothRoundRect(b.x, b.y, b.w, b.h, 12, under);
        ink = fixed && !on ? grey(120) : 0xffff; dots(body, b.x + 105, 160, 58, 60, v, ink, 0); text(body, 2, i ? "8 lights" : "4 lights", b.x + 105, 290, ink, under); }
      text(body, 1, s.locked ? "Set by the light setup on the Mac." : playing() ? "Press Stop to change this." : "Set this before you start.", 215, 430, grey(200), 0);
    }
    /* The wave you draw has its own picture, so dragging it redraws less. */
    if (page == 1) { body.pushSprite(BODY.x, BODY.y); wave.pushSprite(WAVE.x, WAVE.y); } else body.pushSprite(BODY.x, BODY.y);
  }

  void wavePage(uint32_t) {
    if (page != 1) return;
    bool own = s.want.shape == OWN; uint16_t under = grey(own ? 29 : 14), c = own ? tint(waveHue()) : tint(waveHue(), 0.4f); wave.fillScreen(0); wave.fillSmoothRoundRect(0, 0, WAVE.w, WAVE.h, 12, under);
    for (int i = 0; i <= 4; i++) wave.drawFastVLine(EX + EW * i / 4, EY - 8, EH + 16, grey(i % 4 ? 50 : 80));
    curve(wave, EX, EY, EW, EH, OWN, s.want.flip, c, under, 6);
    int a[3]; corners(a); for (int i = 0; i < 3; i++) { bool high = (i < 2) != !!s.want.flip; wave.fillSmoothCircle(EX + EW * a[i] / 100, high ? EY : EY + EH, own ? 17 : 11, own ? 0xffff : grey(110)); }
    if (own) for (int i = 0; i < 4; i++) { char t[2] = {char('1' + i), 0}; text(wave, 0, t, EX + EW * i / 4 + 12, WAVE.h - 12, grey(150), under); } else text(wave, 1, "Touch here to draw your own", WAVE.w / 2, WAVE.h / 2, 0xffff, under);
    wave.pushSprite(WAVE.x, WAVE.y);
  }

  void room() {
    ring.fillScreen(0); ring.drawCircle(117, 121, 113, grey(57)); ring.drawCircle(117, 121, 112, grey(57)); int r = lampR();
    for (int i = 0; i < s.count; i++) {
      int x = lroundf(lampX(i)), y = lroundf(lampY(i)); bool mine = s.want.lights > SET && lit(s.want.lights, i, s.count);
      ring.fillSmoothCircle(x, y, r, mine ? 0xffff : grey(91)); ring.fillSmoothCircle(x, y, r - 3, 0); if (level[i] > 7) ring.fillSmoothCircle(x, y, r - 4, tint(lampHue, level[i] / 255.f));
    }
    char t[8] = "–"; if (s.bpm) snprintf(t, sizeof t, "%d", s.bpm); text(ring, 3, t, 117, 112, 0xffff, 0);
    for (int i = 0; i < 4; i++) ring.fillSmoothCircle(93 + i * 16, 142, 5, i == beat ? 0xffff : grey(68));
    ring.pushSprite(RING.x, RING.y);
  }

  void buttons() {
    side.fillScreen(0); bool go = s.phase == STOPPED || (s.phase == PLAYING && s.mine);
    side.fillSmoothRoundRect(0, 0, 234, 80, 12, go ? 0xffff : grey(29));
    if (s.phase == SETUP) { text(side, 1, "Press Begin", 117, 28, grey(200), grey(29)); text(side, 1, "on the Mac", 117, 53, grey(200), grey(29)); }
    else text(side, go ? 2 : 1, s.phase == STOPPED ? "Start" : s.phase == SESSION ? "The Mac is leading" : s.phase == STEADY ? "Steady light" : s.mine ? "Back to Logic" : s.on ? "Logic is leading" : "Waiting for Logic", 117, 40, go ? 0 : grey(200), go ? 0xffff : grey(29));
    bool p = playing(); frame(side, {0, 88, 234, 126}, p ? 0xffff : grey(85), 0, 4); text(side, p ? 3 : 2, p ? "Stop" : "Stopped", 117, 151, p ? 0xffff : grey(170), 0);
    side.pushSprite(SIDE.x, SIDE.y);
  }
  void lost() {
    text(lcd, 3, ever ? "Lost the Mac" : "Quale Machine", 400, 190, 0xffff, 0);
    text(lcd, 2, ever ? "Use the space bar to stop the lights." : "Open Quale Machine on the Mac,", 400, 250, grey(200), 0);
    text(lcd, 2, ever ? "This screen comes back when the cable does." : "with this plugged into it.", 400, 288, grey(200), 0);
  }
};
