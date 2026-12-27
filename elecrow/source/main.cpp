/* Quale Machine's touchscreen, for the Elecrow CrowPanel 7.0" Basic (DIS08070H, V3.0).
   It talks to the page on the Mac through its own USB cable, at 115200. The screen itself is in ui.h. */
#include <Arduino.h>
#include <Wire.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include "link.h"
#include "ui.h"

struct Screen : public lgfx::LGFX_Device {
  lgfx::Bus_RGB bus; lgfx::Panel_RGB panel; lgfx::Light_PWM backlight;
  Screen() {
    auto p = panel.config(); p.memory_width = p.panel_width = 800; p.memory_height = p.panel_height = 480; p.offset_x = p.offset_y = 0; panel.config(p);
    auto d = panel.config_detail(); d.use_psram = 1; panel.config_detail(d);
    auto b = bus.config(); b.panel = &panel;
    b.pin_d0 = 15; b.pin_d1 = 7; b.pin_d2 = 6; b.pin_d3 = 5; b.pin_d4 = 4;                    // blue
    b.pin_d5 = 9; b.pin_d6 = 46; b.pin_d7 = 3; b.pin_d8 = 8; b.pin_d9 = 16; b.pin_d10 = 1;    // green
    b.pin_d11 = 14; b.pin_d12 = 21; b.pin_d13 = 47; b.pin_d14 = 48; b.pin_d15 = 45;           // red
    b.pin_henable = 41; b.pin_vsync = 40; b.pin_hsync = 39; b.pin_pclk = 0; b.freq_write = 15000000;
    b.hsync_polarity = 0; b.hsync_front_porch = 40; b.hsync_pulse_width = 48; b.hsync_back_porch = 40;
    b.vsync_polarity = 0; b.vsync_front_porch = 1; b.vsync_pulse_width = 31; b.vsync_back_porch = 13;
    b.pclk_active_neg = 1; b.de_idle_high = 0; b.pclk_idle_high = 0; bus.config(b); panel.setBus(&bus);
    auto l = backlight.config(); l.pin_bl = 2; backlight.config(l); panel.light(&backlight);
    setPanel(&panel);
  }
};

/* ---- touch: a GT911 chip, whose reset wire goes through a small PCA9557 chip ---- */
struct Event { uint8_t kind, id; int16_t x, y; };   // 0 down, 1 move, 2 up
static QueueHandle_t events;
static volatile bool touchWorks = false;
static uint8_t gt = 0;
static bool wrote(uint8_t at, std::initializer_list<uint8_t> b) { Wire.beginTransmission(at); for (uint8_t x : b) Wire.write(x); return Wire.endTransmission() == 0; }
static bool gtRead(uint16_t reg, uint8_t *to, int n) {
  Wire.beginTransmission(gt); Wire.write(reg >> 8); Wire.write(reg & 255); if (Wire.endTransmission()) return false;
  if (Wire.requestFrom((int)gt, n) != n) return false; for (int i = 0; i < n; i++) to[i] = Wire.read(); return true;
}
/* What was found, for the page on the Mac: 1 the small chip answers, 2 and 4 the two wires are free, and then how touch was woken, times 8. */
static volatile uint8_t found = 0;
static bool answers() { for (uint8_t at : {0x5d, 0x14}) { gt = at; if (wrote(at, {0x81, 0x4e, 0})) return true; } return false; }
/* Boards differ in what wakes the touch chip, and on some a reset is what stops it. So the first tries leave it alone. */
static bool wakeTouch() {
  static uint8_t turn = 0; uint8_t way = turn++ % 5; pinMode(38, INPUT);
  if (way == 2) { wrote(0x18, {3, 0xff}); delay(300); }                                  // let go of both wires, as after power-up
  else if (way > 2) {                                                                    // Elecrow's own reset, and the same one that then lets go of both wires
    if (way == 3) { pinMode(38, OUTPUT); digitalWrite(38, LOW); }
    wrote(0x18, {2, 0x00}); wrote(0x18, {1, 0x00}); wrote(0x18, {3, 0xfc}); delay(20);
    if (way == 3) { wrote(0x18, {1, 0x01}); delay(100); wrote(0x18, {3, 0xfe}); } else { wrote(0x18, {3, 0xfd}); delay(100); wrote(0x18, {3, 0xff}); }
    delay(200);
  }
  Wire.beginTransmission(0x18); bool small = Wire.endTransmission() == 0; bool ok = answers();
  found = small | gpio_get_level(GPIO_NUM_19) << 1 | gpio_get_level(GPIO_NUM_20) << 2 | way << 3; if (ok) turn = 0;
  return ok;
}
static void touchTask(void *) {
  delay(300); Wire.begin(19, 20, 100000); Wire.setTimeOut(20); int wide = 800, tall = 480, misses = 0; uint32_t tried = 0; bool on[16] = {}; int16_t lx[16], ly[16];
  auto letGo = [&] { for (uint8_t i = 0; i < 16; i++) if (on[i]) { Event e{2, i, 0, 0}; xQueueSend(events, &e, 0); on[i] = false; } };
  for (;; vTaskDelay(pdMS_TO_TICKS(8))) {
    if (!touchWorks) {   // tried again every second, in different ways, for as long as it takes
      if (tried && millis() - tried < 1000) continue;
      tried = millis(); if (!wakeTouch()) continue;
      uint8_t c[4]; if (gtRead(0x8048, c, 4)) { int w = c[0] | c[1] << 8, h = c[2] | c[3] << 8; if (w >= 100 && h >= 100 && w <= 4096 && h <= 4096) wide = w, tall = h; }
      touchWorks = true; misses = 0;
    }
    uint8_t s; if (!gtRead(0x814e, &s, 1)) { if (++misses > 20) { touchWorks = false; letGo(); } continue; }
    misses = 0; if (!(s & 0x80)) continue;
    int n = s & 15; uint8_t b[40]; bool good = n <= 5 && (!n || gtRead(0x814f, b, n * 8)); wrote(gt, {0x81, 0x4e, 0}); if (!good) continue;
    bool still[16] = {};
    for (int i = 0; i < n; i++) {
      uint8_t *p = b + i * 8, id = p[0] & 15; int16_t x = constrain((p[1] | p[2] << 8) * 800 / wide, 0, 799), y = constrain((p[3] | p[4] << 8) * 480 / tall, 0, 479);
      still[id] = true; if (on[id] && x == lx[id] && y == ly[id]) continue;
      Event e{uint8_t(on[id] ? 1 : 0), id, x, y}; if (xQueueSend(events, &e, on[id] ? 0 : 50) == pdTRUE) on[id] = true, lx[id] = x, ly[id] = y;
    }
    for (uint8_t i = 0; i < 16; i++) if (on[i] && !still[i]) { Event e{2, i, 0, 0}; xQueueSend(events, &e, 20); on[i] = false; }
  }
}

static Screen *screen; static UI<Screen, LGFX_Sprite> *ui;
static void out(const char *b) { char l[80]; seal(b, l, sizeof l); Serial.print(l); }
void setup() {
  Serial.setRxBufferSize(8192); Serial.begin(115200);
  events = xQueueCreate(64, sizeof(Event)); xTaskCreatePinnedToCore(touchTask, "touch", 4096, nullptr, 3, nullptr, 0);
  screen = new Screen; screen->init(); screen->setBrightness(200);
  ui = new UI<Screen, LGFX_Sprite>(*screen, out);
  if (!ui->begin()) { screen->setTextSize(3); screen->print("Not enough memory to start."); for (;;) delay(1000); }
}
void loop() {
  static char line[256]; static int n = 0; static uint32_t hello = 0, last = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') { line[n] = 0; if (unseal(line)) ui->hear(line, millis()); n = 0; } else if (n < 255) line[n++] = c; else n = 0;
  }
  Event e; while (xQueueReceive(events, &e, 0)) e.kind == 0 ? ui->down(e.id, e.x, e.y, millis()) : e.kind == 1 ? ui->move(e.id, e.x, e.y) : ui->up(e.id);
  if (millis() - hello > 1000) { hello = millis(); char b[32]; snprintf(b, sizeof b, "H,%d,%d,%d", VERSION, touchWorks ? 1 : 0, found); out(b); }
  if (millis() - last > 15) { last = millis(); ui->draw(last); }
  delay(1);
}
