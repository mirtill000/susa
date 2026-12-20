// -----------------------------------------------------------------------------
//  gallery.cpp - animation gallery: pack, frame cache, swipe, drawing
// -----------------------------------------------------------------------------
#include "gallery.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lgfx/utility/lgfx_miniz.h"

#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

namespace gal {
namespace {

// ---- pack ("GAL1", see tools/anim_gallery/pack.py) ---------------------------
struct Anim {
  char id[16], name[40], group[16], desc[160];
  uint16_t first, frames, cellW, cellH, planFrames;
  uint8_t fps, flags, priority, loopFrom, pad[10];   // loopFrom: intro, then loop from there
};
static_assert(sizeof(Anim) == 256, "gallery.bin animation entry");
struct Frame {
  int16_t x, y;
  uint16_t w, h;
  uint32_t off, size;
  uint16_t ncol, pad;
};
static_assert(sizeof(Frame) == 20, "gallery.bin frame entry");

const uint8_t* gData = nullptr;
size_t gLen = 0;
int gAnims = 0, gFrames = 0;
const Anim* anim(int i) { return (const Anim*)(gData + 8) + i; }
const Frame* frame(int i) { return (const Frame*)(gData + 8 + (size_t)gAnims * sizeof(Anim)) + i; }

// ---- frame cache: fixed pool allocated once (PSRAM), LRU --------------------
constexpr int kSlots = 32;   // a page and its two neighbours (3 x 10 frames) stay decoded
struct Slot {
  int frame = -1;
  uint32_t used = 0;
};
Slot gSlot[kSlots];
uint8_t* gPool = nullptr;
size_t gSlotBytes = 0;
uint32_t gTick = 0;
lgfx_tinfl_decompressor* gDec = nullptr;   // ~11 KB: on the heap, never on the stack

const uint8_t* pixels(int f) {
  for (int i = 0; i < kSlots; ++i)
    if (gSlot[i].frame == f) {
      gSlot[i].used = ++gTick;
      return gPool + i * gSlotBytes;
    }
  int v = 0;
  for (int i = 1; i < kSlots; ++i)
    if (gSlot[i].used < gSlot[v].used) v = i;
  const Frame* fr = frame(f);
  uint8_t* buf = gPool + v * gSlotBytes;
  const size_t n = (size_t)fr->w * fr->h;
  lgfx_tinfl_init(gDec);
  size_t inN = fr->size - fr->ncol * 4, outN = n;
  const bool ok = lgfx_tinfl_decompress(gDec, gData + fr->off + fr->ncol * 4, &inN, buf, buf, &outN,
                                        TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) ==
                      TINFL_STATUS_DONE &&
                  outN == n;
  if (!ok) {
    gSlot[v].frame = -1;
    return nullptr;
  }
  gSlot[v].frame = f;
  gSlot[v].used = ++gTick;
  return buf;
}

// ---- backgrounds ("BGS1", see tools/anim_gallery/pack_bg.py) ------------------
struct Bg {
  char id[16], name[32];
  uint32_t off, size;
  int16_t ground;
  uint16_t w, h, pad;
};
static_assert(sizeof(Bg) == 64, "backgrounds.bin entry");
const uint8_t* gBgData = nullptr;
size_t gBgLen = 0;
int gBgs = 0;
int gBg = -1;                       // shown background, -1 = none
int gBgDecoded = -1;                // what gBgSpr holds
LGFX_Sprite* gBgSpr = nullptr;      // the decoded background, canvas-sized (PSRAM)
const Bg* bgAt(int i) { return (const Bg*)(gBgData + 8) + i; }
constexpr uint32_t kToastMs = 1500;  // background name after a change
uint32_t gToastT0 = 0;
bool gToast = false, gToastShown = false;

// ---- state --------------------------------------------------------------------
// Canvas size and row stride, read from the canvas in render(): never assume
// 466, the panel's canvas can be wider than what is visible (row padding).
int gW = 466, gH = 466, gCx = 233, gStride = 466;
// The animation fits this box between the title and the info line: its frames
// common bounding box (so the registration of the zip is kept) is centred
// there and scaled up to kMaxScale.
constexpr float kMaxScale = 1.4f;
constexpr int kBoxCy = 252, kBoxW = 330, kBoxH = 262;
constexpr uint32_t kSlideMs = 240;   // page transition
constexpr uint32_t kHoldMs = 900;    // one-shot animations: last frame held, then again

int gCur = 0;
uint32_t gT0 = 0;          // start of the current page's animation
bool gPaused = false;
uint32_t gPausedAt = 0;
// horizontal offset of the page (px): > 0 shows the previous page coming in
float gOff = 0;
bool gDragging = false;
int gDownX = 0, gDownY = 0, gLastX = 0;
int gDownRawX = 0;         // where the finger went down
bool gVertical = false;    // this drag is a vertical swipe (background), not a page swipe
uint32_t gDownMs = 0, gLastMs = 0;
float gVel = 0;            // px/ms at release
// transition: from gFrom to gTo (px) between gSlideT0 and +kSlideMs
bool gSliding = false;
float gFrom = 0, gTo = 0;
uint32_t gSlideT0 = 0;
// what was drawn last, to skip identical frames
int gShownCur = -1, gShownFrame = -1;
float gShownOff = 1e9f;
bool gShownPaused = false, gDirty = true;

const lgfx::IFont* gTitle = nullptr;
const lgfx::IFont* gInfo = nullptr;
const lgfx::IFont* gText = nullptr;

int wrap(int i) { return gAnims ? ((i % gAnims) + gAnims) % gAnims : 0; }

// frame of the current page at time `now`
int frameAt(int a, uint32_t now) {
  const Anim* an = anim(a);
  if (!an->frames) return 0;
  const uint32_t t = (gPaused ? gPausedAt : now) - gT0;
  const uint32_t n = (uint32_t)((uint64_t)t * (an->fps ? an->fps : 1) / 1000);
  if (an->flags & 1) {
    if (an->loopFrom == 0 || an->loopFrom >= an->frames) return (int)(n % an->frames);
    // intro played once, then the loop runs from frame loopFrom
    return n < an->frames ? (int)n : an->loopFrom + (int)((n - an->frames) % (an->frames - an->loopFrom));
  }
  // one-shot: play, hold the last frame, play again
  const uint32_t cycle = an->frames + (uint32_t)((uint64_t)kHoldMs * an->fps / 1000);
  const uint32_t k = n % cycle;
  return k >= an->frames ? an->frames - 1 : (int)k;
}

void prefetch(int a) {
  const Anim* an = anim(a);
  for (int f = 0; f < an->frames; ++f) pixels(an->first + f);
}

// ---- drawing --------------------------------------------------------------------
uint16_t* gBuf = nullptr;

inline void blend(int x, int y, int r, int g, int b, int a) {   // a 0..256
  uint16_t& d = gBuf[y * gStride + x];
  if (a >= 256) {
    const uint16_t c = (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    d = (uint16_t)((c >> 8) | (c << 8));
    return;
  }
  const uint16_t s = (uint16_t)((d >> 8) | (d << 8));
  const int dr = (s >> 8) & 0xF8, dg = (s >> 3) & 0xFC, db = (s << 3) & 0xF8;
  const int nr = dr + (((r - dr) * a) >> 8), ng = dg + (((g - dg) * a) >> 8), nb = db + (((b - db) * a) >> 8);
  const uint16_t c = (uint16_t)(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
  d = (uint16_t)((c >> 8) | (c << 8));
}

// Union of the visible pixels of all the frames of `an` (cell coordinates).
void unionBox(const Anim* an, int& x0, int& y0, int& x1, int& y1) {
  x0 = y0 = 1 << 30, x1 = y1 = -(1 << 30);
  for (int i = 0; i < an->frames; ++i) {
    const Frame* f = frame(an->first + i);
    if (f->x < x0) x0 = f->x;
    if (f->y < y0) y0 = f->y;
    if (f->x + f->w > x1) x1 = f->x + f->w;
    if (f->y + f->h > y1) y1 = f->y + f->h;
  }
}

// One frame, bilinear: the animation's common box centred on (cx, cy), fitted
// in kBoxW x kBoxH (never above kMaxScale). With ground >= 0 the box stands on
// that row instead (Pepita on the background's rug), its top kept below the texts.
constexpr int kTopY = 128;
void drawFrame(int f, const Anim* an, int cx, int cy, int ground = -1) {
  const Frame* fr = frame(f);
  const uint8_t* px = pixels(f);
  if (!px) return;
  int ux0, uy0, ux1, uy1;
  unionBox(an, ux0, uy0, ux1, uy1);
  float scale = kMaxScale;
  if ((ux1 - ux0) * scale > kBoxW) scale = (float)kBoxW / (ux1 - ux0);
  const int boxH = ground >= 0 ? ground - kTopY : kBoxH;
  if ((uy1 - uy0) * scale > boxH) scale = (float)boxH / (uy1 - uy0);
  const uint8_t* pal = gData + fr->off;
  const float left = cx - (ux0 + ux1) * 0.5f * scale + fr->x * scale;
  const float top = ground >= 0 ? ground - uy1 * scale + fr->y * scale
                                : cy - (uy0 + uy1) * 0.5f * scale + fr->y * scale;
  const int ow = (int)ceilf(fr->w * scale), oh = (int)ceilf(fr->h * scale);
  const int x0 = (int)floorf(left), y0 = (int)floorf(top);
  const float inv = 1.0f / scale;
  for (int j = 0; j < oh; ++j) {
    const int y = y0 + j;
    if (y < 0 || y >= gH) continue;
    const float sy = (y + 0.5f - top) * inv - 0.5f;
    if (sy < -0.5f || sy > fr->h - 0.5f) continue;
    const int ya = sy < 0 ? 0 : (int)sy, yb = ya + 1 < fr->h ? ya + 1 : fr->h - 1;
    const int fy = (int)((sy - (int)sy) * 256) & 255;
    const uint8_t* ra = px + ya * fr->w;
    const uint8_t* rb = px + yb * fr->w;
    for (int k = 0; k < ow; ++k) {
      const int x = x0 + k;
      if (x < 0 || x >= gW) continue;
      const float sx = (x + 0.5f - left) * inv - 0.5f;
      if (sx < -0.5f || sx > fr->w - 0.5f) continue;
      const int xa = sx < 0 ? 0 : (int)sx, xb = xa + 1 < fr->w ? xa + 1 : fr->w - 1;
      const uint8_t* c0 = pal + ra[xa] * 4;
      const uint8_t* c1 = pal + ra[xb] * 4;
      const uint8_t* c2 = pal + rb[xa] * 4;
      const uint8_t* c3 = pal + rb[xb] * 4;
      if (!(c0[3] | c1[3] | c2[3] | c3[3])) continue;
      const int fx = (int)((sx - (int)sx) * 256) & 255;
      const int w0 = (256 - fx) * (256 - fy) >> 8, w1 = fx * (256 - fy) >> 8, w2 = (256 - fx) * fy >> 8,
                w3 = fx * fy >> 8;
      const int a0 = w0 * c0[3], a1 = w1 * c1[3], a2 = w2 * c2[3], a3 = w3 * c3[3];
      const int A = a0 + a1 + a2 + a3;   // <= 256 * 255
      if (A < 256) continue;
      const int r = (c0[0] * a0 + c1[0] * a1 + c2[0] * a2 + c3[0] * a3) / A;
      const int g = (c0[1] * a0 + c1[1] * a1 + c2[1] * a2 + c3[1] * a3) / A;
      const int b = (c0[2] * a0 + c1[2] * a1 + c2[2] * a2 + c3[2] * a3) / A;
      const int al = A / 255;   // 0..256
      blend(x, y, r, g, b, al >= 255 ? 256 : al);
    }
  }
}

// Darkens a rounded rectangle to k/256 (pills behind the texts on a background).
void shade(int x0, int y0, int x1, int y1, int r, int k) {
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > gW) x1 = gW;
  if (y1 > gH) y1 = gH;
  const int h = y1 - y0;
  for (int y = y0; y < y1; ++y) {
    int in = 0;   // rounded corners: rows near the top / bottom start further in
    const int dy = y - y0 < r ? r - (y - y0) : (y1 - 1 - y < r ? r - (y1 - 1 - y) : 0);
    if (dy > 0 && h > 2 * r - 1) in = r - (int)sqrtf((float)(r * r - dy * dy));
    uint16_t* row = gBuf + y * gStride;
    for (int x = x0 + in; x < x1 - in; ++x) {
      const uint16_t v = (uint16_t)((row[x] >> 8) | (row[x] << 8));
      const int rr = (((v >> 11) & 31) * k) >> 8, gg = (((v >> 5) & 63) * k) >> 8, bb = ((v & 31) * k) >> 8;
      const uint16_t c = (uint16_t)(rr << 11 | gg << 5 | bb);
      row[x] = (uint16_t)((c >> 8) | (c << 8));
    }
  }
}

// The current background decoded into a canvas-sized sprite (once per change).
bool backgroundReady() {
  if (gBg < 0 || !gBgData) return false;
  if (gBgSpr && gBgDecoded == gBg && gBgSpr->width() == gW && gBgSpr->height() == gH) return true;
  if (!gBgSpr || gBgSpr->width() != gW || gBgSpr->height() != gH) {
    if (!gBgSpr) gBgSpr = new LGFX_Sprite();
    gBgSpr->deleteSprite();
    gBgSpr->setColorDepth(16);
    gBgSpr->setPsram(true);
    if (!gBgSpr->createSprite(gW, gH)) return false;
  }
  const Bg* b = bgAt(gBg);
  gBgSpr->fillScreen(TFT_BLACK);
  gBgSpr->drawJpg(gBgData + b->off, b->size, (gW - b->w) / 2, (gH - b->h) / 2);
  gBgDecoded = gBg;
  return true;
}

const uint32_t kWhite = 0xFFFFFFu, kDim = 0x9A93A8u, kPink = 0xF27BA6u, kGold = 0xF5C542u, kLine = 0x3A3446u;

void text(LGFX_Sprite* c, const lgfx::IFont* f, const char* s, int x, int y, uint32_t col, textdatum_t d = middle_center) {
  if (f) c->setFont(f);
  else c->setFont(&fonts::Font2);
  c->setTextDatum(d);
  c->setTextColor(col);
  c->drawString(s, x, y);
}

// Word-wrapped, centred lines inside `width`; returns the y after the last line.
int paragraph(LGFX_Sprite* c, const char* s, int cx, int y, int width, int lineH, uint32_t col, int maxLines) {
  c->setFont(gText ? gText : (const lgfx::IFont*)&fonts::Font2);
  char line[160] = "", word[64];
  int lines = 0;
  const char* p = s;
  auto flush = [&]() {
    if (!line[0]) return;
    text(c, gText, line, cx, y, col);
    y += lineH;
    line[0] = 0;
    ++lines;
  };
  while (*p && lines < maxLines) {
    while (*p == ' ') ++p;
    int n = 0;
    while (*p && *p != ' ' && n < 63) word[n++] = *p++;
    word[n] = 0;
    if (!n) break;
    char tryLine[224];
    snprintf(tryLine, sizeof(tryLine), "%s%s%s", line, line[0] ? " " : "", word);
    c->setFont(gText ? gText : (const lgfx::IFont*)&fonts::Font2);
    if (line[0] && c->textWidth(tryLine) > width) {
      flush();
      if (lines >= maxLines) break;
      snprintf(line, sizeof(line), "%s", word);
    } else {
      snprintf(line, sizeof(line), "%s", tryLine);
    }
  }
  if (lines < maxLines) flush();
  return y;
}

// One page (the animation or its placeholder) shifted by `dx`.
// A dark pill behind a line of text, on a background only.
void pill(LGFX_Sprite* c, const lgfx::IFont* f, const char* s, int cx, int cy, int h, bool on) {
  if (!on) return;
  c->setFont(f ? f : (const lgfx::IFont*)&fonts::Font2);
  const int w = c->textWidth(s) + h;
  shade(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2, h / 2, 90);
}

void drawPage(LGFX_Sprite* c, int a, int dx, uint32_t now, bool bg) {
  const Anim* an = anim(a);
  const int cx = gCx + dx;
  char buf[96];
  const int ground = bg ? bgAt(gBg)->ground + (gH - bgAt(gBg)->h) / 2 : -1;
  if (bg && !an->frames) shade(cx - 205, 140, cx + 205, 404, 40, 70);   // placeholder: a dark card
  // the name in the big font when it fits the top of the round panel
  c->setFont(gTitle ? gTitle : (const lgfx::IFont*)&fonts::Font4);
  const lgfx::IFont* tf = c->textWidth(an->name) <= 320 ? gTitle : gText;
  snprintf(buf, sizeof(buf), "%s  \xC2\xB7  %d / %d", an->group, a + 1, gAnims);
  if (an->frames) {   // the dog first, the texts on top
    const int f = frameAt(a, now);
    drawFrame(an->first + f, an, cx, kBoxCy, ground);
  }
  pill(c, tf, an->name, cx, 70, 44, bg);
  text(c, tf, an->name, cx, 70, kWhite);
  pill(c, gInfo, buf, cx, 106, 28, bg);
  text(c, gInfo, buf, cx, 106, kPink);
  if (an->frames) {
    const int f = frameAt(a, now);
    char mode[24];
    if (!(an->flags & 1)) snprintf(mode, sizeof(mode), "una volta");
    else if (an->loopFrom && an->loopFrom < an->frames) snprintf(mode, sizeof(mode), "loop da %d", an->loopFrom + 1);
    else snprintf(mode, sizeof(mode), "loop");
    snprintf(buf, sizeof(buf), "frame %d/%d  \xC2\xB7  %d fps  \xC2\xB7  %s", f + 1, an->frames, an->fps, mode);
    pill(c, gInfo, buf, cx, 400, 28, bg);
    text(c, gInfo, buf, cx, 398, bg ? 0xD8D2E2u : kDim);
  } else {
    // placeholder: dashed ring, what is planned, the description
    for (int i = 0; i < 48; i += 2) {
      const float a0 = i * 6.2832f / 48, a1 = (i + 1) * 6.2832f / 48;
      c->drawLine(cx + (int)(cosf(a0) * 92), 214 + (int)(sinf(a0) * 92), cx + (int)(cosf(a1) * 92),
                  214 + (int)(sinf(a1) * 92), kLine);
    }
    text(c, gTitle, "Da creare", cx, 200, kGold);
    snprintf(buf, sizeof(buf), "%d frame  \xC2\xB7  %d fps  \xC2\xB7  %s", an->planFrames, an->fps,
             (an->flags & 1) ? "loop" : "una volta");
    text(c, gInfo, buf, cx, 236, kDim);
    paragraph(c, an->desc, cx, 322, 340, 24, 0xD8D2E2u, 4);
  }
}

}  // namespace

bool begin(const uint8_t* data, size_t len) {
  if (gData) return true;
  if (!data || len < 8 || memcmp(data, "GAL1", 4) != 0) return false;
  gData = data;
  gLen = len;
  gAnims = data[4] | data[5] << 8;
  gFrames = data[6] | data[7] << 8;
  if (8 + (size_t)gAnims * sizeof(Anim) + (size_t)gFrames * sizeof(Frame) > len) return gData = nullptr, false;
  size_t biggest = 1;
  for (int i = 0; i < gFrames; ++i) {
    if (frame(i)->off + frame(i)->size > len) return gData = nullptr, false;
    const size_t n = (size_t)frame(i)->w * frame(i)->h;
    if (n > biggest) biggest = n;
  }
  for (int i = 0; i < gAnims; ++i)
    if (anim(i)->first + anim(i)->frames > gFrames) return gData = nullptr, false;
  gSlotBytes = biggest;
#ifdef ARDUINO
  gPool = (uint8_t*)heap_caps_malloc(gSlotBytes * kSlots, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  gPool = (uint8_t*)malloc(gSlotBytes * kSlots);
#endif
  gDec = (lgfx_tinfl_decompressor*)malloc(sizeof(lgfx_tinfl_decompressor));
  if (!gPool || !gDec) return gData = nullptr, false;
  if (gAnims) prefetch(0);
  return gAnims > 0;
}

void setFonts(const lgfx::IFont* title, const lgfx::IFont* info, const lgfx::IFont* txt) {
  gTitle = title, gInfo = info, gText = txt;
  gDirty = true;
}

int count() { return gAnims; }
int current() { return gCur; }
bool paused() { return gPaused; }

void go(int index, uint32_t now) {
  if (!gAnims) return;
  gCur = wrap(index);
  gT0 = now;
  gPausedAt = now;
  gOff = 0;
  gSliding = false;
  prefetch(gCur);
  gDirty = true;
}

static void slideTo(float to, uint32_t now) {
  gSliding = true;
  gFrom = gOff;
  gTo = to;
  gSlideT0 = now;
  prefetch(wrap(gCur + (to > 0 ? -1 : 1)));
}

void next(uint32_t now) {
  if (gAnims > 1) slideTo(-gW, now);
}
void prev(uint32_t now) {
  if (gAnims > 1) slideTo(gW, now);
}

void togglePause(uint32_t now) {
  if (gPaused) gT0 += now - gPausedAt;   // continue from the same frame
  else gPausedAt = now;
  gPaused = !gPaused;
  gDirty = true;
}

void touchDown(int x, int y, uint32_t now) {
  gDragging = true;
  gDownX = gLastX = gDownRawX = x;
  gDownY = y;
  gDownMs = gLastMs = now;
  gVel = 0;
  gVertical = false;
  gSliding = false;          // a page caught mid-transition stays under the finger
  gDownX -= (int)gOff;
}

void touchMove(int x, int y, uint32_t now) {
  if (!gDragging || gAnims < 2) return;
  // a drag that goes up / down more than sideways changes background: the page stays
  if (!gVertical && abs(y - gDownY) > 24 && abs(y - gDownY) > abs(x - gDownRawX) * 1.2f &&
      fabsf(gOff) < 24)
    gVertical = true;
  if (gVertical) {
    if (gOff != 0) gOff = 0, gDirty = true;
    return;
  }
  if (now != gLastMs) gVel = (float)(x - gLastX) / (float)(now - gLastMs);
  gLastX = x;
  gLastMs = now;
  gOff = (float)(x - gDownX);
  if (gOff > gW) gOff = gW;
  if (gOff < -gW) gOff = -gW;
  gDirty = true;
}

void touchUp(int x, int y, uint32_t now) {
  if (!gDragging) return;
  gDragging = false;
  (void)x;
  const bool tap = abs(gOff) < 12 && abs(y - gDownY) < 20 && now - gDownMs < 400;
  if (tap) {
    gOff = 0;
    togglePause(now);
    return;
  }
  if (gVertical || (abs(y - gDownY) > 70 && fabsf(gOff) < 40)) {
    gOff = 0;
    if (abs(y - gDownY) > 50) nextBackground(y < gDownY ? 1 : -1, now);
    gDirty = true;
    return;
  }
  if (gAnims < 2) return;
  const bool fast = fabsf(gVel) > 0.6f;
  if (gOff < -90 || (fast && gVel < 0 && gOff < -20)) slideTo(-gW, now);
  else if (gOff > 90 || (fast && gVel > 0 && gOff > 20)) slideTo(gW, now);
  else slideTo(0, now);
}

bool update(uint32_t now) {
  if (!gAnims) return false;
  if (gSliding) {
    float t = (float)(now - gSlideT0) / kSlideMs;
    if (t >= 1) {
      gSliding = false;
      if (gTo != 0) {   // the neighbour became the page
        go(gCur + (gTo > 0 ? -1 : 1), now);
        prefetch(wrap(gCur + 1));
        prefetch(wrap(gCur - 1));
      }
      gOff = 0;
      return true;
    }
    t = 1 - (1 - t) * (1 - t) * (1 - t);   // ease out
    gOff = gFrom + (gTo - gFrom) * t;
    return true;
  }
  const int f = frameAt(gCur, now);
  if (gToast && now - gToastT0 >= kToastMs) gToast = false;
  const bool changed = gToastShown != gToast || gDirty || f != gShownFrame || gCur != gShownCur || gOff != gShownOff || gPaused != gShownPaused;
  return changed;
}

void render(LGFX_Sprite* c, uint32_t now) {
  gBuf = (uint16_t*)c->getBuffer();
  gW = c->width();
  gH = c->height();
  gCx = gW / 2;
  gStride = gH > 0 && c->bufferLength() >= (uint32_t)gW * gH * 2 ? (int)(c->bufferLength() / 2 / gH) : gW;
  const bool bg = backgroundReady();
  if (bg) memcpy(gBuf, gBgSpr->getBuffer(), c->bufferLength() < gBgSpr->bufferLength() ? c->bufferLength() : gBgSpr->bufferLength());
  else c->fillScreen(TFT_BLACK);
  if (!gAnims) {
    text(c, gTitle, "gallery.bin mancante", gCx, 233, kWhite);
    return;
  }
  const int off = (int)lroundf(gOff);
  drawPage(c, gCur, off, now, bg);
  if (off > 0) drawPage(c, wrap(gCur - 1), off - gW, now, bg);
  if (off < 0) drawPage(c, wrap(gCur + 1), off + gW, now, bg);

  // page dots (fixed), the current one wider
  const int n = gAnims, gap = n > 30 ? 6 : 9, w = (n - 1) * gap;
  if (bg) shade(gCx - w / 2 - 10, 422, gCx + w / 2 + 11, 438, 8, 90);
  for (int i = 0; i < n; ++i) {
    const int x = gCx - w / 2 + i * gap;
    if (i == gCur) c->fillRoundRect(x - 4, 428, 9, 4, 2, kPink);
    else c->fillCircle(x, 430, 1, anim(i)->frames ? kWhite : kLine);
  }
  if (gPaused) {   // pause sign
    if (bg) shade(gCx - 24, 341, gCx + 24, 389, 24, 110);
    c->fillRoundRect(gCx - 12, 352, 8, 26, 2, kWhite);
    c->fillRoundRect(gCx + 4, 352, 8, 26, 2, kWhite);
  }
  gToastShown = gToast && now - gToastT0 < kToastMs;
  if (gToastShown) {   // the background's name, for a moment after a change
    const char* nm = gBg >= 0 ? bgAt(gBg)->name : "Nessuno sfondo";
    c->setFont(gText ? gText : (const lgfx::IFont*)&fonts::Font2);
    const int tw = c->textWidth(nm) + 40;
    if (bg) shade(gCx - tw / 2, 132, gCx + tw / 2, 168, 18, 70);
    else c->fillRoundRect(gCx - tw / 2, 132, tw, 36, 18, 0x2A2533u);
    text(c, gText, nm, gCx, 150, kWhite);
  }
  gShownCur = gCur;
  gShownFrame = frameAt(gCur, now);
  gShownOff = gOff;
  gShownPaused = gPaused;
  gDirty = false;
}

bool setBackgrounds(const uint8_t* data, size_t len) {
  if (!data || len < 8 || memcmp(data, "BGS1", 4) != 0) return false;
  const int n = data[4] | data[5] << 8;
  if (8 + (size_t)n * sizeof(Bg) > len) return false;
  gBgData = data, gBgLen = len, gBgs = n;
  for (int i = 0; i < n; ++i)
    if (bgAt(i)->off + bgAt(i)->size > len) return gBgData = nullptr, gBgs = 0, false;
  gBg = n ? 0 : -1;
  gBgDecoded = -1;
  gDirty = true;
  return true;
}

int backgroundCount() { return gBgs; }
int background() { return gBg; }
const char* backgroundName(int i) { return i >= 0 && i < gBgs ? bgAt(i)->name : ""; }

void setBackground(int i, uint32_t now) {
  gBg = i >= 0 && i < gBgs ? i : -1;
  gToast = true;
  gToastT0 = now;
  gDirty = true;
}

void nextBackground(int dir, uint32_t now) {
  if (!gBgs) return;
  // order: 0 .. n-1, none, 0 ...
  int i = gBg + (dir >= 0 ? 1 : -1);
  if (i >= gBgs) i = -1;
  else if (i < -1) i = gBgs - 1;
  setBackground(i, now);
}

void stats(int& slots, int& used, size_t& bytes) {
  slots = kSlots, used = 0, bytes = gSlotBytes * kSlots;
  for (const Slot& s : gSlot)
    if (s.frame >= 0) ++used;
}

}  // namespace gal
