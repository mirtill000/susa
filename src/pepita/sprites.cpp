// -----------------------------------------------------------------------------
//  sprites.cpp - animation pack, frame cache, background scenes, drawing
//  (pack formats: tools/anim_gallery/pack.py and pack_bg.py)
// -----------------------------------------------------------------------------
#include "sprites.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "lgfx/utility/lgfx_miniz.h"

#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

namespace spr {
namespace {

// ---- animation pack ("GAL1") -----------------------------------------------------
struct Anim {
  char id[16], name[40], group[16], desc[160];
  uint16_t first, frames, cellW, cellH, planFrames;
  uint8_t fps, flags, priority, loopFrom, pad[10];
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
int gAnims = 0, gFrames = 0;
const Anim* anim(int i) { return (const Anim*)(gData + 8) + i; }
const Frame* frame(int i) { return (const Frame*)(gData + 8 + (size_t)gAnims * sizeof(Anim)) + i; }

// ---- background pack ("BGS1") ----------------------------------------------------
struct Bg {
  char id[16], name[32];
  uint32_t off, size;
  int16_t ground;
  uint16_t w, h, pad;
};
static_assert(sizeof(Bg) == 64, "backgrounds.bin entry");
const uint8_t* gBgData = nullptr;
int gBgs = 0;
const Bg* bg(int i) { return (const Bg*)(gBgData + 8) + i; }
LGFX_Sprite* gBgSpr = nullptr;   // decoded scene, canvas-sized, PSRAM
int gBgDecoded = -1;

// ---- frame cache: fixed pool (PSRAM), LRU --------------------------------------
// The current animation, the next one and the menu's thumbnails stay decoded.
constexpr int kSlots = 40;
struct Slot {
  int frame = -1;
  uint32_t used = 0;
};
Slot gSlot[kSlots];
uint8_t* gPool = nullptr;
size_t gSlotBytes = 0;
uint32_t gTick = 0;
lgfx_tinfl_decompressor* gDec = nullptr;   // ~11 KB: heap, never the stack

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
  gSlot[v].frame = ok ? f : -1;
  gSlot[v].used = ++gTick;
  return ok ? buf : nullptr;
}

// ---- canvas access ------------------------------------------------------------
uint16_t* gBuf = nullptr;
int gW = 466, gH = 466, gStride = 466;

void bind(LGFX_Sprite* c) {
  gBuf = (uint16_t*)c->getBuffer();
  gW = c->width();
  gH = c->height();
  gStride = gH > 0 && c->bufferLength() >= (uint32_t)gW * gH * 2 ? (int)(c->bufferLength() / 2 / gH) : gW;
}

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

inline void darken(uint16_t& px, int k) {
  const uint16_t v = (uint16_t)((px >> 8) | (px << 8));
  const int r = (((v >> 11) & 31) * k) >> 8, g = (((v >> 5) & 63) * k) >> 8, b = ((v & 31) * k) >> 8;
  const uint16_t c = (uint16_t)(r << 11 | g << 5 | b);
  px = (uint16_t)((c >> 8) | (c << 8));
}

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

}  // namespace

bool begin(const uint8_t* data, size_t len, const uint8_t* bgs, size_t bgLen) {
  if (data && len >= 8 && memcmp(data, "GAL1", 4) == 0 && !gData) {
    gData = data;
    gAnims = data[4] | data[5] << 8;
    gFrames = data[6] | data[7] << 8;
    bool ok = 8 + (size_t)gAnims * sizeof(Anim) + (size_t)gFrames * sizeof(Frame) <= len;
    size_t biggest = 1;
    for (int i = 0; ok && i < gFrames; ++i) {
      ok = frame(i)->off + frame(i)->size <= len;
      const size_t n = (size_t)frame(i)->w * frame(i)->h;
      if (n > biggest) biggest = n;
    }
    for (int i = 0; ok && i < gAnims; ++i) ok = anim(i)->first + anim(i)->frames <= gFrames;
    if (ok) {
      gSlotBytes = biggest;
#ifdef ARDUINO
      gPool = (uint8_t*)heap_caps_malloc(gSlotBytes * kSlots, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
      gPool = (uint8_t*)malloc(gSlotBytes * kSlots);
#endif
      gDec = (lgfx_tinfl_decompressor*)malloc(sizeof(lgfx_tinfl_decompressor));
      ok = gPool && gDec;
    }
    if (!ok) gData = nullptr, gAnims = 0;
  }
  if (bgs && bgLen >= 8 && memcmp(bgs, "BGS1", 4) == 0) {
    const int n = bgs[4] | bgs[5] << 8;
    if (8 + (size_t)n * sizeof(Bg) <= bgLen) {
      gBgData = bgs, gBgs = n;
      for (int i = 0; i < n; ++i)
        if (bg(i)->off + bg(i)->size > bgLen) gBgData = nullptr, gBgs = 0;
    }
  }
  return gData != nullptr;
}

int find(const char* id) {
  for (int i = 0; i < gAnims; ++i)
    if (strncmp(anim(i)->id, id, 16) == 0) return anim(i)->frames ? i : -1;
  return -1;
}

int frames(int a) { return a >= 0 && a < gAnims ? anim(a)->frames : 0; }
int fps(int a) { return a >= 0 && a < gAnims && anim(a)->fps ? anim(a)->fps : 8; }
bool loops(int a) { return a >= 0 && a < gAnims && (anim(a)->flags & 1); }

int frameAt(int a, uint32_t ms) {
  const int n0 = frames(a);
  if (!n0) return 0;
  const Anim* an = anim(a);
  const uint32_t n = (uint32_t)((uint64_t)ms * fps(a) / 1000);
  if (an->flags & 1) {
    if (an->loopFrom == 0 || an->loopFrom >= n0) return (int)(n % n0);
    return n < (uint32_t)n0 ? (int)n : an->loopFrom + (int)((n - n0) % (n0 - an->loopFrom));
  }
  return n >= (uint32_t)n0 ? n0 - 1 : (int)n;
}

uint32_t passMs(int a) { return (uint32_t)frames(a) * 1000u / (uint32_t)fps(a); }

void prefetch(int a) {
  for (int f = 0; f < frames(a); ++f) pixels(anim(a)->first + f);
}

void draw(LGFX_Sprite* c, int a, int fi, int cx, int ground, float scale, int maxW, int maxH) {
  if (a < 0 || a >= gAnims || !anim(a)->frames) return;
  bind(c);
  const Anim* an = anim(a);
  const int f = an->first + (fi < 0 ? 0 : fi >= an->frames ? an->frames - 1 : fi);
  const Frame* fr = frame(f);
  const uint8_t* px = pixels(f);
  if (!px) return;
  int ux0, uy0, ux1, uy1;
  unionBox(an, ux0, uy0, ux1, uy1);
  if ((ux1 - ux0) * scale > maxW) scale = (float)maxW / (ux1 - ux0);
  if ((uy1 - uy0) * scale > maxH) scale = (float)maxH / (uy1 - uy0);
  const uint8_t* pal = gData + fr->off;
  const float left = cx - (ux0 + ux1) * 0.5f * scale + fr->x * scale;
  const float top = ground - uy1 * scale + fr->y * scale;
  const int ow = (int)ceilf(fr->w * scale) + 1, oh = (int)ceilf(fr->h * scale) + 1;
  const int x0 = (int)floorf(left), y0 = (int)floorf(top);
  const float inv = 1.0f / scale;
  for (int j = 0; j < oh; ++j) {
    const int y = y0 + j;
    if (y < 0 || y >= gH) continue;
    const float sy = (y + 0.5f - top) * inv - 0.5f;
    if (sy < -0.5f || sy > fr->h - 0.5f) continue;
    const int ya = sy < 0 ? 0 : (int)sy, yb = ya + 1 < fr->h ? ya + 1 : fr->h - 1;
    const int fy = sy < 0 ? 0 : (int)((sy - (int)sy) * 256) & 255;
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
      const int fx = sx < 0 ? 0 : (int)((sx - (int)sx) * 256) & 255;
      const int w0 = (256 - fx) * (256 - fy) >> 8, w1 = fx * (256 - fy) >> 8, w2 = (256 - fx) * fy >> 8,
                w3 = fx * fy >> 8;
      const int a0 = w0 * c0[3], a1 = w1 * c1[3], a2 = w2 * c2[3], a3 = w3 * c3[3];
      const int A = a0 + a1 + a2 + a3;
      if (A < 256) continue;
      const int r = (c0[0] * a0 + c1[0] * a1 + c2[0] * a2 + c3[0] * a3) / A;
      const int g = (c0[1] * a0 + c1[1] * a1 + c2[1] * a2 + c3[1] * a3) / A;
      const int b = (c0[2] * a0 + c1[2] * a1 + c2[2] * a2 + c3[2] * a3) / A;
      const int al = A / 255;
      blend(x, y, r, g, b, al >= 255 ? 256 : al);
    }
  }
}

int bgCount() { return gBgs; }

int bgFind(const char* id) {
  for (int i = 0; i < gBgs; ++i)
    if (strncmp(bg(i)->id, id, 16) == 0) return i;
  return -1;
}

const char* bgName(int i) { return i >= 0 && i < gBgs ? bg(i)->name : ""; }

int bgGround(int i) { return i >= 0 && i < gBgs ? bg(i)->ground + (gH - bg(i)->h) / 2 : 378; }

bool drawBg(LGFX_Sprite* c, int i) {
  if (i < 0 || i >= gBgs) return false;
  bind(c);
  if (!gBgSpr || gBgSpr->width() != gW || gBgSpr->height() != gH) {
    if (!gBgSpr) gBgSpr = new LGFX_Sprite();
    gBgSpr->deleteSprite();
    gBgSpr->setColorDepth(16);
    gBgSpr->setPsram(true);
    gBgDecoded = -1;
    if (!gBgSpr->createSprite(gW, gH)) return false;
  }
  if (gBgDecoded != i) {
    gBgSpr->fillScreen(TFT_BLACK);
    gBgSpr->drawJpg(gBgData + bg(i)->off, bg(i)->size, (gW - bg(i)->w) / 2, (gH - bg(i)->h) / 2);
    gBgDecoded = i;
  }
  const uint32_t n = c->bufferLength() < gBgSpr->bufferLength() ? c->bufferLength() : gBgSpr->bufferLength();
  memcpy(gBuf, gBgSpr->getBuffer(), n);
  return true;
}

void shade(LGFX_Sprite* c, int x0, int y0, int x1, int y1, int r, int k) {
  bind(c);
  if (x0 < 0) x0 = 0;
  if (y0 < 0) y0 = 0;
  if (x1 > gW) x1 = gW;
  if (y1 > gH) y1 = gH;
  for (int y = y0; y < y1; ++y) {
    int in = 0;
    const int dy = y - y0 < r ? r - (y - y0) : (y1 - 1 - y < r ? r - (y1 - 1 - y) : 0);
    if (dy > 0) in = r - (int)sqrtf((float)(r * r - dy * dy));
    uint16_t* row = gBuf + y * gStride;
    for (int x = x0 + in; x < x1 - in; ++x) darken(row[x], k);
  }
}

void shadeDisc(LGFX_Sprite* c, int cx, int cy, int r, int k) {
  bind(c);
  for (int y = cy - r; y <= cy + r; ++y) {
    if (y < 0 || y >= gH) continue;
    const int dy = y - cy, hw = (int)sqrtf((float)(r * r - dy * dy));
    uint16_t* row = gBuf + y * gStride;
    for (int x = cx - hw < 0 ? 0 : cx - hw; x <= cx + hw && x < gW; ++x) darken(row[x], k);
  }
}

}  // namespace spr
