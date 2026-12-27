/* The controller's screen on a computer, for testing. Reads commands from standard input:
   the Mac's own lines, or !down id x y, !move id x y, !up id, !shot file.ppm, !page n. Prints what the board would send. */
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <mutex>
#include "ui.h"
#include "link.h"
static LGFX_Sprite screen;
static uint32_t now() { static auto t = std::chrono::steady_clock::now(); return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t).count(); }
static void out(const char *b) { char l[80]; seal(b, l, sizeof l); fputs(l, stdout); fflush(stdout); }
int main() {
  screen.setColorDepth(16); if (!screen.createSprite(800, 480)) return 1;
  static UI<LGFX_Sprite, LGFX_Sprite> ui(screen, out); if (!ui.begin()) { puts("no start"); return 1; }
  static std::mutex m; static bool end = false;
  std::thread t([] { uint32_t hello = 0; while (!end) { { std::lock_guard<std::mutex> g(m); if (now() - hello > 1000) { hello = now(); char b[24]; snprintf(b, sizeof b, "H,%d,1", VERSION); out(b); } ui.draw(now()); } std::this_thread::sleep_for(std::chrono::milliseconds(15)); } });
  std::string l;
  while (std::getline(std::cin, l)) {
    std::lock_guard<std::mutex> g(m); int id, x, y; char f[300];
    if (sscanf(l.c_str(), "!down %d %d %d", &id, &x, &y) == 3) ui.down(id, x, y, now());
    else if (sscanf(l.c_str(), "!move %d %d %d", &id, &x, &y) == 3) ui.move(id, x, y);
    else if (sscanf(l.c_str(), "!up %d", &id) == 1) ui.up(id);
    else if (sscanf(l.c_str(), "!page %d", &id) == 1) ui.page = id;
    else if (sscanf(l.c_str(), "!shot %299s", f) == 1) { ui.draw(now()); FILE *o = fopen(f, "wb"); fprintf(o, "P6 800 480 255\n"); for (int j = 0; j < 480; j++) for (int i = 0; i < 800; i++) { auto c = screen.readPixelRGB(i, j); fputc(c.r, o); fputc(c.g, o); fputc(c.b, o); } fclose(o); puts("shot"); fflush(stdout); }
    else { char b[256]; strncpy(b, l.c_str(), 255); b[255] = 0; if (unseal(b)) ui.hear(b, now()); }
  }
  end = true; t.join();
}
