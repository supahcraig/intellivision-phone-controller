#include "screen.h"
#include <LittleFS.h>
#include <JPEGDEC.h>
#include "pins.h"

static const uint16_t BG = 0x0000;          // around the card
static const uint16_t HILITE = 0xFFE0;      // yellow
static const int BORDER = 4;                // highlight thickness (multiple of 4 for the panel)

struct DrawCtx { uint16_t* fb; int fbW, fbH; };
static JPEGDEC jpeg;

static int onDraw(JPEGDRAW* d) {
  DrawCtx* c = (DrawCtx*)d->pUser;
  for (int row = 0; row < d->iHeight; row++) {
    int y = d->y + row;
    if (y < 0 || y >= c->fbH) continue;
    int w = d->iWidth;
    if (d->x + w > c->fbW) w = c->fbW - d->x;
    if (w <= 0) continue;
    memcpy(c->fb + (size_t)y * c->fbW + d->x, d->pPixels + (size_t)row * d->iWidth, (size_t)w * 2);
  }
  return 1;
}

void Screen::begin(St77922Qspi& l) {
  lcd = &l;
  fb = (uint16_t*)heap_caps_malloc((size_t)SCREEN_W * SCREEN_H * 2, MALLOC_CAP_SPIRAM);
  if (!fb) Serial.println("screen: no PSRAM for the framebuffer");
}

bool Screen::drawJpeg(const char* path, int x, int y, uint16_t* dst, int fbW, int fbH) {
  File f = LittleFS.open(path, "r");
  if (!f) { Serial.printf("screen: %s missing\n", path); return false; }
  size_t n = f.size();
  uint8_t* buf = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
  if (!buf) { f.close(); return false; }
  f.read(buf, n);
  f.close();
  DrawCtx ctx{dst, fbW, fbH};
  bool ok = false;
  if (jpeg.openRAM(buf, (int)n, onDraw)) {
    jpeg.setPixelType(RGB565_BIG_ENDIAN);
    // JPEGDEC 1.8.5 hands the draw callback as many MCUs as fit its 2048-px
    // buffer (8 per group for the 4:2:0 cards the asset tool writes) and
    // corrupts itself when the last group of a row is a single MCU (bench:
    // 260/264/268-px cards crash, 256 and 272+ work). Shrink the group so the
    // row's remainder is never exactly one MCU.
    int sub = jpeg.getSubSample();
    int mcuW = (sub == 0x22 || sub == 0x21) ? 16 : 8, mcuH = (sub == 0x22) ? 16 : 8;
    int w = jpeg.getWidth(), cx = (w + mcuW - 1) / mcuW, k = 2048 / (mcuW * mcuH);
    while (k > 1 && cx > k && cx % k == 1) k--;
    jpeg.setMaxOutputSize(k);
    jpeg.setUserPointer(&ctx);
    ok = jpeg.decode(x, y, 0) != 0;
    jpeg.close();
  }
  if (!ok) Serial.printf("screen: %s failed to decode\n", path);
  free(buf);
  return ok;
}

void Screen::show(const Overlay* o) {
  if (!fb) return;
  uint32_t t0 = millis();
  uint16_t bg = St77922Qspi::swap(BG);
  for (size_t i = 0; i < (size_t)SCREEN_W * SCREEN_H; i++) fb[i] = bg;

  // Card: centred in the 320x400 area, x rounded down to a multiple of 4.
  int w = o ? o->w : 272, h = o ? o->h : 400;
  if (w > SCREEN_W) w = SCREEN_W;
  if (h > CARD_AREA_H) h = CARD_AREA_H;
  card = {((SCREEN_W - w) / 2) & ~3, (CARD_AREA_H - h) / 2, w, h};
  curGrid = o ? o->grid : intv::Grid{{0, 1.f / 3, 2.f / 3, 1}, {0, .25f, .5f, .75f, 1}};
  const char* cardPath = o ? o->file.c_str() : "/keypad-default.jpg";
  if (!drawJpeg(cardPath, card.x, card.y, fb, SCREEN_W, SCREEN_H) && o) {
    // Missing or bad card: fall back to the plain keypad with its default grid.
    card = {((SCREEN_W - 272) / 2) & ~3, 0, 272, 400};
    curGrid = intv::Grid{{0, 1.f / 3, 2.f / 3, 1}, {0, .25f, .5f, .75f, 1}};
    drawJpeg("/keypad-default.jpg", card.x, card.y, fb, SCREEN_W, SCREEN_H);
  }
  const char* sidePath = (o && o->sideFile.length()) ? o->sideFile.c_str() : "/side-default.jpg";
  drawJpeg(sidePath, 0, SIDE_STRIP_Y, fb, SCREEN_W, SCREEN_H);

  lcd->blit(0, 0, SCREEN_W, SCREEN_H, fb);
  Serial.printf("screen: showed %s in %lu ms\n", cardPath, millis() - t0);
}

intv::Rect Screen::buttonRect(int b) const {
  if (b >= 12) {
    int zone = SCREEN_W / 3;
    return {(b - 12) * zone, SIDE_STRIP_Y, zone, SCREEN_H - SIDE_STRIP_Y};
  }
  int col = b % 3, row = b / 3;
  int x0 = card.x + (int)(curGrid.cols[col] * card.w), x1 = card.x + (int)(curGrid.cols[col + 1] * card.w);
  int y0 = card.y + (int)(curGrid.rows[row] * card.h), y1 = card.y + (int)(curGrid.rows[row + 1] * card.h);
  return {x0, y0, x1 - x0, y1 - y0};
}

void Screen::drawFrame(int x, int y, int w, int h, uint16_t colour) {
  lcd->fillRect(x, y, w, BORDER, colour);
  lcd->fillRect(x, y + h - BORDER, w, BORDER, colour);
  lcd->fillRect(x, y, BORDER, h, colour);
  lcd->fillRect(x + w - BORDER, y, BORDER, h, colour);
}

void Screen::restore(int x, int y, int w, int h) {
  // Re-blit from the framebuffer; blit needs x and w on 4-pixel boundaries.
  int x0 = x & ~3, x1 = (x + w + 3) & ~3;
  if (x1 > SCREEN_W) x1 = SCREEN_W;
  if (y < 0) y = 0;
  if (y + h > SCREEN_H) h = SCREEN_H - y;
  static uint16_t line[SCREEN_W];
  for (int row = 0; row < h; row++) {
    memcpy(line, fb + (size_t)(y + row) * SCREEN_W + x0, (size_t)(x1 - x0) * 2);
    lcd->blit(x0, y + row, x1 - x0, 1, line);
  }
}

void Screen::highlight(int b, bool on) {
  if (!fb || b < 0 || b > 14) return;
  intv::Rect r = buttonRect(b);
  if (on) { drawFrame(r.x, r.y, r.w, r.h, HILITE); return; }
  restore(r.x, r.y, r.w, BORDER);
  restore(r.x, r.y + r.h - BORDER, r.w, BORDER);
  restore(r.x, r.y, BORDER, r.h);
  restore(r.x + r.w - BORDER, r.y, BORDER, r.h);
}
