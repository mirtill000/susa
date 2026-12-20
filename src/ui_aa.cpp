// -----------------------------------------------------------------------------
//  ui_aa.cpp
// -----------------------------------------------------------------------------
#include "ui_aa.h"



#include <M5Unified.h>
#include <math.h>
#include <stdlib.h>

#include "lgfx/utility/lgfx_pngle.h"
#include "lgfx/utility/lgfx_miniz.h"

#ifdef ARDUINO
#include <esp_heap_caps.h>
#endif

extern "C" const uint8_t _binary_assets_icons_png_start[];
extern "C" const uint8_t _binary_assets_icons_png_end[];
extern "C" const uint8_t _binary_assets_renders_bin_start[];
extern "C" const uint8_t _binary_assets_renders_bin_end[];

namespace aa {
namespace {

uint16_t* gBuf = nullptr;
int gW = 0, gH = 0;

const uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

inline uint16_t bswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

inline void unpack(uint16_t c, int& r, int& g, int& b) {
  r = (((c >> 11) & 31) * 527 + 23) >> 6;
  g = (((c >> 5) & 63) * 259 + 33) >> 6;
  b = ((c & 31) * 527 + 23) >> 6;
}

inline uint16_t pack(int r, int g, int b, int d) {
  // ordered dither inside one quantisation step
  r = (r * 31 + d * 16) / 255;
  g = (g * 63 + d * 16) / 255;
  b = (b * 31 + d * 16) / 255;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  if (r < 0) r = 0;
  if (g < 0) g = 0;
  if (b < 0) b = 0;
  return bswap((uint16_t)((r << 11) | (g << 5) | b));
}

// Blend colour (r,g,b) with coverage a (0..256) into pixel (x, y).
inline void put(int x, int y, int r, int g, int b, int a) {
  if (a <= 0) return;
  uint16_t* o = gBuf + (size_t)y * gW + x;
  if (a >= 256) {
    *o = pack(r, g, b, kBayer[y & 3][x & 3]);
    return;
  }
  int dr, dg, db;
  unpack(bswap(*o), dr, dg, db);
  *o = pack(dr + ((r - dr) * a >> 8), dg + ((g - dg) * a >> 8), db + ((b - db) * a >> 8), kBayer[y & 3][x & 3]);
}

inline int cov(float d, uint8_t alpha) {   // signed distance -> coverage 0..256
  float c = 0.5f - d;
  if (c <= 0) return 0;
  if (c > 1) c = 1;
  return (int)(c * alpha + 0.5f) + (alpha == 255 && c >= 1 ? 1 : 0);
}

struct Box {
  int x0, y0, x1, y1;   // inclusive-exclusive, clipped
};
Box box(float x0, float y0, float x1, float y1) {
  Box b{(int)floorf(x0) - 1, (int)floorf(y0) - 1, (int)ceilf(x1) + 1, (int)ceilf(y1) + 1};
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > gW) b.x1 = gW;
  if (b.y1 > gH) b.y1 = gH;
  return b;
}

inline void rgbOf(uint32_t c, int& r, int& g, int& b) {
  r = (c >> 16) & 255;
  g = (c >> 8) & 255;
  b = c & 255;
}

float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float r) {
  const float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
  const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  const float in = qx > qy ? qx : qy;
  return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

}  // namespace

void setTarget(uint16_t* buf, int w, int h) {
  gBuf = buf;
  gW = w;
  gH = h;
}

bool ready() { return gBuf != nullptr; }

void disc(float cx, float cy, float r, uint32_t top, uint32_t bottom, uint8_t alpha) {
  if (!gBuf || r <= 0) return;
  int r0, g0, b0, r1, g1, b1;
  rgbOf(top, r0, g0, b0);
  rgbOf(bottom, r1, g1, b1);
  const Box bb = box(cx - r, cy - r, cx + r, cy + r);
  for (int y = bb.y0; y < bb.y1; ++y) {
    const float py = y + 0.5f - cy;
    const int t = (int)((py + r) / (2 * r) * 256);
    const int tt = t < 0 ? 0 : t > 256 ? 256 : t;
    const int cr = r0 + ((r1 - r0) * tt >> 8), cg = g0 + ((g1 - g0) * tt >> 8), cb = b0 + ((b1 - b0) * tt >> 8);
    for (int x = bb.x0; x < bb.x1; ++x) {
      const float px = x + 0.5f - cx;
      put(x, y, cr, cg, cb, cov(sqrtf(px * px + py * py) - r, alpha));
    }
  }
}

void ring(float cx, float cy, float r, float w, uint32_t color, uint8_t alpha) {
  if (!gBuf || r <= 0) return;
  int cr, cg, cb;
  rgbOf(color, cr, cg, cb);
  const Box bb = box(cx - r, cy - r, cx + r, cy + r);
  const float rin = r - w;
  for (int y = bb.y0; y < bb.y1; ++y) {
    const float py = y + 0.5f - cy;
    for (int x = bb.x0; x < bb.x1; ++x) {
      const float px = x + 0.5f - cx;
      const float d2 = px * px + py * py;
      if (d2 < (rin - 1) * (rin - 1)) continue;
      const float d = sqrtf(d2);
      const float sd = fmaxf(d - r, rin - d);
      put(x, y, cr, cg, cb, cov(sd, alpha));
    }
  }
}

void rrect(float x, float y, float w, float h, float r, uint32_t top, uint32_t bottom, uint8_t alpha) {
  if (!gBuf || w <= 0 || h <= 0) return;
  r = fminf(r, fminf(w, h) / 2);
  int r0, g0, b0, r1, g1, b1;
  rgbOf(top, r0, g0, b0);
  rgbOf(bottom, r1, g1, b1);
  const float cx = x + w / 2, cy = y + h / 2;
  const Box bb = box(x, y, x + w, y + h);
  for (int yy = bb.y0; yy < bb.y1; ++yy) {
    const float py = yy + 0.5f;
    const int t = (int)((py - y) / h * 256);
    const int tt = t < 0 ? 0 : t > 256 ? 256 : t;
    const int cr = r0 + ((r1 - r0) * tt >> 8), cg = g0 + ((g1 - g0) * tt >> 8), cb = b0 + ((b1 - b0) * tt >> 8);
    const bool edgeRow = py < y + r + 1 || py > y + h - r - 1;
    for (int xx = bb.x0; xx < bb.x1; ++xx) {
      const float px = xx + 0.5f;
      if (!edgeRow && px > x + r + 1 && px < x + w - r - 1) {   // inside: no distance needed
        put(xx, yy, cr, cg, cb, alpha == 255 ? 256 : alpha);
        continue;
      }
      put(xx, yy, cr, cg, cb, cov(sdRoundRect(px, py, cx, cy, w / 2, h / 2, r), alpha));
    }
  }
}

void rrectStroke(float x, float y, float w, float h, float r, float bw, uint32_t color, uint8_t alpha) {
  if (!gBuf || w <= 0 || h <= 0) return;
  r = fminf(r, fminf(w, h) / 2);
  int cr, cg, cb;
  rgbOf(color, cr, cg, cb);
  const float cx = x + w / 2, cy = y + h / 2;
  const Box bb = box(x, y, x + w, y + h);
  for (int yy = bb.y0; yy < bb.y1; ++yy) {
    const float py = yy + 0.5f;
    const bool edgeRow = py < y + r + bw + 1 || py > y + h - r - bw - 1;
    for (int xx = bb.x0; xx < bb.x1; ++xx) {
      const float px = xx + 0.5f;
      if (!edgeRow && px > x + bw + 1 && px < x + w - bw - 1) continue;
      const float d = sdRoundRect(px, py, cx, cy, w / 2, h / 2, r);
      put(xx, yy, cr, cg, cb, cov(fmaxf(d, -d - bw), alpha));
    }
  }
}

void arc(float cx, float cy, float r, float w, float a0, float a1, uint32_t color, uint8_t alpha) {
  if (!gBuf || a1 <= a0) return;
  if (a1 - a0 >= 360) {
    ring(cx, cy, r + w / 2, w, color, alpha);
    return;
  }
  int cr, cg, cb;
  rgbOf(color, cr, cg, cb);
  const float hw = w / 2;
  const float rad = 3.14159265f / 180;
  const float c0x = cx + sinf(a0 * rad) * r, c0y = cy - cosf(a0 * rad) * r;
  const float c1x = cx + sinf(a1 * rad) * r, c1y = cy - cosf(a1 * rad) * r;
  const Box bb = box(cx - r - hw, cy - r - hw, cx + r + hw, cy + r + hw);
  for (int y = bb.y0; y < bb.y1; ++y) {
    const float py = y + 0.5f - cy;
    for (int x = bb.x0; x < bb.x1; ++x) {
      const float px = x + 0.5f - cx;
      const float d = sqrtf(px * px + py * py);
      const float dr = fabsf(d - r) - hw;
      if (dr > 1) continue;
      float a = atan2f(px, -py) / rad;
      if (a < 0) a += 360;
      float sd;
      // inside the angular span (also when it wraps past 360)
      const bool in = (a >= a0 && a <= a1) || (a + 360 >= a0 && a + 360 <= a1);
      if (in) {
        sd = dr;
      } else {
        const float e0 = hypotf(x + 0.5f - c0x, y + 0.5f - c0y), e1 = hypotf(x + 0.5f - c1x, y + 0.5f - c1y);
        sd = fminf(e0, e1) - hw;
      }
      put(x, y, cr, cg, cb, cov(sd, alpha));
    }
  }
}

void line(float x0, float y0, float x1, float y1, float w, uint32_t color, uint8_t alpha) {
  if (!gBuf) return;
  int cr, cg, cb;
  rgbOf(color, cr, cg, cb);
  const float hw = w / 2;
  const float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
  const Box bb = box(fminf(x0, x1) - hw, fminf(y0, y1) - hw, fmaxf(x0, x1) + hw, fmaxf(y0, y1) + hw);
  for (int y = bb.y0; y < bb.y1; ++y) {
    for (int x = bb.x0; x < bb.x1; ++x) {
      const float px = x + 0.5f - x0, py = y + 0.5f - y0;
      float t = l2 > 0 ? (px * dx + py * dy) / l2 : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      const float ex = px - t * dx, ey = py - t * dy;
      put(x, y, cr, cg, cb, cov(sqrtf(ex * ex + ey * ey) - hw, alpha));
    }
  }
}

void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color, uint8_t alpha) {
  if (!gBuf) return;
  int cr, cg, cb;
  rgbOf(color, cr, cg, cb);
  const Box bb = box(fminf(x0, fminf(x1, x2)), fminf(y0, fminf(y1, y2)), fmaxf(x0, fmaxf(x1, x2)),
                     fmaxf(y0, fmaxf(y1, y2)));
  const float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
  const float s = area < 0 ? -1.0f : 1.0f;
  for (int y = bb.y0; y < bb.y1; ++y) {
    for (int x = bb.x0; x < bb.x1; ++x) {
      int hits = 0;
      for (int sy = 0; sy < 4; ++sy) {
        for (int sx = 0; sx < 4; ++sx) {
          const float px = x + (sx + 0.5f) / 4, py = y + (sy + 0.5f) / 4;
          const float e0 = ((x1 - x0) * (py - y0) - (y1 - y0) * (px - x0)) * s;
          const float e1 = ((x2 - x1) * (py - y1) - (y2 - y1) * (px - x1)) * s;
          const float e2 = ((x0 - x2) * (py - y2) - (y0 - y2) * (px - x2)) * s;
          if (e0 >= 0 && e1 >= 0 && e2 >= 0) ++hits;
        }
      }
      if (hits) put(x, y, cr, cg, cb, hits * alpha / 16 + (hits == 16 && alpha == 255 ? 1 : 0));
    }
  }
}

void shadow(float cx, float cy, float rx, float ry, uint8_t strength) {
  if (!gBuf || rx <= 0 || ry <= 0) return;
  const Box bb = box(cx - rx, cy - ry, cx + rx, cy + ry);
  for (int y = bb.y0; y < bb.y1; ++y) {
    const float ny = (y + 0.5f - cy) / ry;
    for (int x = bb.x0; x < bb.x1; ++x) {
      const float nx = (x + 0.5f - cx) / rx;
      const float d = nx * nx + ny * ny;
      if (d >= 1) continue;
      put(x, y, 0, 0, 0, (int)((1 - d) * (1 - d) * strength));
    }
  }
}

}  // namespace aa

// ---- Icons --------------------------------------------------------------------------------
namespace ic {
namespace {

// The atlas is a 256-colour PNG: kept as palette indices (1 byte/pixel) plus
// the RGBA palette, a quarter of the PSRAM a decoded RGBA image would take.
uint8_t* gIdx = nullptr;   // kAtlasW x kAtlasH
uint8_t gPal[256][4];      // r, g, b, a
int gPalN = 0;
uint16_t gHash[512];       // RGBA -> index + 1 (0 = empty)
bool gTried = false;

struct Reader {
  const uint8_t* p;
  size_t left;
};

uint32_t readCb(void* user, uint8_t* buf, uint32_t len) {
  Reader* r = (Reader*)user;
  if (len > r->left) len = (uint32_t)r->left;
  if (buf) memcpy(buf, r->p, len);   // nullptr: skip
  r->p += len;
  r->left -= len;
  return len;
}

inline uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
inline uint32_t key(const uint8_t* rgba) { return (uint32_t)rgba[0] << 24 | rgba[1] << 16 | rgba[2] << 8 | rgba[3]; }
inline uint32_t slot(uint32_t k) { return (k * 2654435761u) >> 23; }   // 9 bits

// Reads PLTE / tRNS straight from the PNG chunks.
bool readPalette(const uint8_t* png, size_t n) {
  size_t o = 8;
  gPalN = 0;
  while (o + 12 <= n) {
    const uint32_t len = be32(png + o);
    const uint8_t* type = png + o + 4;
    const uint8_t* d = png + o + 8;
    if (o + 12 + len > n) break;
    if (!memcmp(type, "PLTE", 4)) {
      gPalN = (int)(len / 3);
      if (gPalN > 256) gPalN = 256;
      for (int i = 0; i < gPalN; ++i) {
        gPal[i][0] = d[i * 3];
        gPal[i][1] = d[i * 3 + 1];
        gPal[i][2] = d[i * 3 + 2];
        gPal[i][3] = 255;
      }
    } else if (!memcmp(type, "tRNS", 4)) {
      for (uint32_t i = 0; i < len && (int)i < gPalN; ++i) gPal[i][3] = d[i];
    } else if (!memcmp(type, "IDAT", 4)) {
      break;
    }
    o += 12 + len;
  }
  if (!gPalN) return false;
  memset(gHash, 0, sizeof(gHash));
  for (int i = 0; i < gPalN; ++i) {
    uint32_t h = slot(key(gPal[i]));
    while (gHash[h]) h = (h + 1) & 511;
    gHash[h] = (uint16_t)(i + 1);
  }
  return true;
}

uint8_t lookup(const uint8_t* rgba) {
  const uint32_t k = key(rgba);
  uint32_t h = slot(k);
  for (int n = 0; n < 512 && gHash[h]; ++n, h = (h + 1) & 511) {
    const int i = gHash[h] - 1;
    if (key(gPal[i]) == k) return (uint8_t)i;
  }
  return 0;
}

void drawCb(void* user, uint32_t x, uint32_t y, uint_fast8_t divX, size_t len, const uint8_t* argb) {
  (void)user;
  uint8_t rgba[4];
  for (size_t i = 0; i < len; ++i, x += divX, argb += 4) {
    if (x >= (uint32_t)kAtlasW || y >= (uint32_t)kAtlasH) continue;
    rgba[0] = argb[1];
    rgba[1] = argb[2];
    rgba[2] = argb[3];
    rgba[3] = argb[0];
    gIdx[(size_t)y * kAtlasW + x] = lookup(rgba);
  }
}

}  // namespace

bool begin() {
  if (gTried) return gIdx != nullptr;
  gTried = true;
  const uint8_t* png = _binary_assets_icons_png_start;
  const size_t pngN = (size_t)(_binary_assets_icons_png_end - _binary_assets_icons_png_start);
  if (!readPalette(png, pngN)) {
    Serial.printf("[ui] icon atlas: no palette\n");
    return false;
  }
  const size_t n = (size_t)kAtlasW * kAtlasH;
#ifdef ARDUINO
  gIdx = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
  gIdx = (uint8_t*)malloc(n);
#endif
  if (!gIdx) return false;
  memset(gIdx, 0, n);
  pngle_t* p = lgfx_pngle_new();
  Reader rd{png, pngN};
  bool ok = p && lgfx_pngle_prepare(p, readCb, &rd) >= 0 && lgfx_pngle_decomp(p, drawCb) >= 0;
  if (p) lgfx_pngle_destroy(p);
  Serial.printf("[ui] icon atlas %s (%dx%d, %d colours)\n", ok ? "ok" : "FAILED", kAtlasW, kAtlasH, gPalN);
  if (!ok) {
    free(gIdx);
    gIdx = nullptr;
  }
  return ok;
}

int width(Id id) { return kRects[(int)id].w; }
int height(Id id) { return kRects[(int)id].h; }

void draw(Id id, int cx, int cy, uint8_t alpha) {
  using namespace aa;
  if (!gIdx || !gBuf || id >= Id::Count) return;
  const Rect& rc = kRects[(int)id];
  const int x0 = cx - rc.w / 2, y0 = cy - rc.h / 2;
  for (int j = 0; j < rc.h; ++j) {
    const int y = y0 + j;
    if (y < 0 || y >= gH) continue;
    const uint8_t* s = gIdx + (size_t)(rc.y + j) * kAtlasW + rc.x;
    for (int i = 0; i < rc.w; ++i, ++s) {
      const uint8_t* c = gPal[*s];
      const int x = x0 + i;
      if (!c[3] || x < 0 || x >= gW) continue;
      const int a = c[3] * alpha / 255;
      put(x, y, c[0], c[1], c[2], a == 255 ? 256 : a);
    }
  }
}

}  // namespace ic

// ---- Mockup renders of Pepita (v3.9) ------------------------------------------------------
namespace rnd {
namespace {

struct Entry {
  char name[12];
  int16_t x, y;
  uint16_t w, h;
  uint32_t off, size;
  uint16_t ncol, pad;
};
static_assert(sizeof(Entry) == 32, "renders.bin entry");

const uint8_t* gData = nullptr;
size_t gLen = 0;
int gCount = 0;

struct AnimEntry {
  char name[12];
  uint16_t first, frames, cellW, cellH;
  uint8_t fps, flags;
  uint16_t pad;
};
static_assert(sizeof(AnimEntry) == 24, "renders.bin animation entry");
int gAnims = 0;

struct Slot {
  int entry = -1;
  uint8_t* idx = nullptr;
  size_t cap = 0;   // the buffer is reused while it is big enough (no malloc per frame)
  uint32_t used = 0;
};
// 12 decoded sprites (~60 KB each in PSRAM): a whole animation plus the scene
// renders around it stay decoded, so playing a loop never decodes again.
constexpr int kSlots = 12;
Slot gSlots[kSlots];
uint32_t gTick = 0;

const Entry* entry(int i) { return (const Entry*)(gData + 8) + i; }
const AnimEntry* anim(int i) { return (const AnimEntry*)(gData + 8 + (size_t)gCount * sizeof(Entry)) + i; }

int findAnim(const char* name) {
  for (int i = 0; i < gAnims; ++i)
    if (strncmp(anim(i)->name, name, sizeof(AnimEntry::name)) == 0) return i;
  return -1;
}

int find(const char* name) {
  for (int i = 0; i < gCount; ++i)
    if (strncmp(entry(i)->name, name, sizeof(Entry::name)) == 0) return i;
  return -1;
}

// Palette indices of entry i, inflated into PSRAM on first use.
const uint8_t* pixels(int i) {
  for (Slot& s : gSlots)
    if (s.entry == i) {
      s.used = ++gTick;
      return s.idx;
    }
  Slot* v = &gSlots[0];
  for (Slot& s : gSlots)
    if (s.used < v->used) v = &s;
  v->entry = -1;
  const Entry* e = entry(i);
  const size_t n = (size_t)e->w * e->h;
  uint8_t* buf = v->idx;
  if (!buf || v->cap < n) {
    free(v->idx);
    v->idx = nullptr;
    v->cap = 0;
#ifdef ARDUINO
    buf = (uint8_t*)heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    buf = (uint8_t*)malloc(n);
#endif
    if (buf) v->idx = buf, v->cap = n;
  }
  // the ~11 KB decompressor lives on the heap, never on the task stack
  auto* dec = (lgfx_tinfl_decompressor*)malloc(sizeof(lgfx_tinfl_decompressor));
  bool ok = buf && dec;
  if (ok) {
    lgfx_tinfl_init(dec);
    const uint8_t* src = gData + e->off + e->ncol * 4;
    size_t inN = e->size - e->ncol * 4, outN = n;
    ok = lgfx_tinfl_decompress(dec, src, &inN, buf, buf, &outN,
                               TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) ==
             TINFL_STATUS_DONE && outN == n;
  }
  free(dec);
  if (!ok) {
#ifdef ARDUINO
    Serial.printf("[ui] render %s: decode failed\n", e->name);
#endif
    return nullptr;
  }
  v->entry = i;
  v->used = ++gTick;
  return buf;
}

}  // namespace

bool begin() {
  gData = _binary_assets_renders_bin_start;
  gLen = (size_t)(_binary_assets_renders_bin_end - _binary_assets_renders_bin_start);
  if (gLen < 8 || memcmp(gData, "RND1", 4) != 0) {
    gData = nullptr;
    return false;
  }
  gCount = gData[4] | gData[5] << 8;
  gAnims = gData[6] | gData[7] << 8;
  if (8 + (size_t)gCount * sizeof(Entry) + (size_t)gAnims * sizeof(AnimEntry) > gLen) gCount = gAnims = 0;
  for (int i = 0; i < gCount; ++i)
    if (entry(i)->off + entry(i)->size > gLen) {
      gAnims = 0;   // a truncated pack: keep the sprites that are whole, drop the animations
      gCount = i;
    }
  for (int i = 0; i < gAnims; ++i)
    if (anim(i)->first + anim(i)->frames > gCount || !anim(i)->frames) gAnims = i;
#ifdef ARDUINO
  Serial.printf("[ui] %d renders, %d animations (%u KB)\n", gCount, gAnims, (unsigned)(gLen / 1024));
#endif
  return gCount > 0;
}

bool has(const char* name) { return gData && find(name) >= 0; }

bool box(const char* name, int& x, int& y, int& w, int& h) {
  const int i = gData ? find(name) : -1;
  if (i < 0) return false;
  const Entry* e = entry(i);
  x = e->x, y = e->y, w = e->w, h = e->h;
  return true;
}

bool draw(const char* name, int dx, int dy, uint8_t alpha) {
  using namespace aa;
  const int i = gData ? find(name) : -1;
  if (i < 0 || !gBuf) return false;
  const Entry* e = entry(i);
  const uint8_t* px = pixels(i);
  if (!px) return false;
  const uint8_t* pal = gData + e->off;
  const int x0 = e->x + dx, y0 = e->y + dy;
  for (int j = 0; j < e->h; ++j) {
    const int y = y0 + j;
    if (y < 0 || y >= gH) continue;
    const uint8_t* s = px + (size_t)j * e->w;
    for (int k = 0; k < e->w; ++k, ++s) {
      const uint8_t* c = pal + *s * 4;
      const int x = x0 + k;
      if (!c[3] || x < 0 || x >= gW) continue;
      const int a = c[3] * alpha / 255;
      put(x, y, c[0], c[1], c[2], a == 255 ? 256 : a);
    }
  }
  return true;
}

bool drawScaled(const char* name, int cx, int bottom, float scale, uint8_t alpha, bool flip) {
  using namespace aa;
  const int i = gData ? find(name) : -1;
  if (i < 0 || !gBuf || scale <= 0.05f) return false;
  if (fabsf(scale - 1.0f) < 0.01f && !flip) {
    const Entry* e = entry(i);
    return draw(name, cx - e->w / 2 - e->x, bottom - e->h - e->y, alpha);
  }
  const Entry* e = entry(i);
  const uint8_t* px = pixels(i);
  if (!px) return false;
  const uint8_t* pal = gData + e->off;
  const int ow = (int)(e->w * scale), oh = (int)(e->h * scale);
  const int x0 = cx - ow / 2, y0 = bottom - oh;
  const float inv = 1.0f / scale;
  for (int j = 0; j < oh; ++j) {
    const int y = y0 + j;
    if (y < 0 || y >= gH) continue;
    const float sy = (j + 0.5f) * inv - 0.5f;
    const int ya = sy < 0 ? 0 : (int)sy, yb = ya + 1 < e->h ? ya + 1 : e->h - 1;
    const int fy = (int)((sy - ya) * 256) & 255;
    for (int k = 0; k < ow; ++k) {
      const int x = x0 + k;
      if (x < 0 || x >= gW) continue;
      const float sx = ((flip ? ow - 1 - k : k) + 0.5f) * inv - 0.5f;
      const int xa = sx < 0 ? 0 : (int)sx, xb = xa + 1 < e->w ? xa + 1 : e->w - 1;
      const int fx = (int)((sx - xa) * 256) & 255;
      const uint8_t* c[4] = {pal + px[ya * e->w + xa] * 4, pal + px[ya * e->w + xb] * 4,
                             pal + px[yb * e->w + xa] * 4, pal + px[yb * e->w + xb] * 4};
      // weights sum to 256; premultiplied sums stay well inside 32 bits
      const int wgt[4] = {(256 - fx) * (256 - fy) >> 8, fx * (256 - fy) >> 8, (256 - fx) * fy >> 8, fx * fy >> 8};
      int r = 0, gg = 0, b = 0, a = 0;
      for (int q = 0; q < 4; ++q) {
        const int wa = wgt[q] * c[q][3];
        r += c[q][0] * wa, gg += c[q][1] * wa, b += c[q][2] * wa, a += wa;
      }
      if (a < 256) continue;   // < 1/255 coverage
      const int A = (a >> 8) * alpha / 255;
      if (!A) continue;
      put(x, y, r / a, gg / a, b / a, A >= 255 ? 256 : A);
    }
  }
  return true;
}

bool drawWith(const char* name, const char* ref, int cx, int bottom, float scale, uint8_t alpha, bool flip) {
  const int i = gData ? find(name) : -1, r = gData ? find(ref) : -1;
  if (i < 0 || r < 0) return false;
  const Entry* e = entry(i);
  const Entry* f = entry(r);
  if (fabsf(scale - 1.0f) < 0.01f && !flip)   // same path as drawScaled at 1:1
    return draw(name, cx - f->w / 2 - f->x, bottom - f->h - f->y, alpha);
  const int rw = (int)(f->w * scale), rh = (int)(f->h * scale);
  const int ow = (int)(e->w * scale), oh = (int)(e->h * scale);
  const float ox = (e->x - f->x) * scale;   // offset of name's box inside ref's box
  const int left = flip ? (int)lroundf(cx - rw / 2 + rw - ox - ow) : (int)lroundf(cx - rw / 2 + ox);
  const int top = (int)lroundf(bottom - rh + (e->y - f->y) * scale);
  return drawScaled(name, left + ow / 2, top + oh, scale, alpha, flip);
}

bool animInfo(const char* name, AnimInfo& out) {
  const int a = gData ? findAnim(name) : -1;
  if (a < 0) return false;
  const AnimEntry* e = anim(a);
  out.first = e->first, out.frames = e->frames, out.cellW = e->cellW, out.cellH = e->cellH;
  out.fps = e->fps, out.loop = e->flags & 1;
  return true;
}

bool drawFrame(const char* name, int frame, int cx, int bottom, float scale, uint8_t alpha, bool flip) {
  const int a = gData ? findAnim(name) : -1;
  if (a < 0) return false;
  const AnimEntry* an = anim(a);
  frame = ((frame % an->frames) + an->frames) % an->frames;
  const Entry* e = entry(an->first + frame);
  char fn[sizeof(Entry::name) + 1] = {};
  memcpy(fn, e->name, sizeof(Entry::name));
  // the frame inside the cell, mirrored with it when flipped
  const float left = cx - an->cellW * scale / 2, top = bottom - an->cellH * scale;
  const float fx = flip ? an->cellW - e->x - e->w : e->x;
  const int fcx = (int)lroundf(left + (fx + e->w / 2.0f) * scale);
  const int fb = (int)lroundf(top + (e->y + e->h) * scale);
  if (fabsf(scale - 1.0f) < 0.01f && !flip)
    return draw(fn, (int)lroundf(left), (int)lroundf(top), alpha);   // 1:1: the frame's x, y are inside the cell
  return drawScaled(fn, fcx, fb, scale, alpha, flip);
}

void cacheStats(int& slots, int& decoded, size_t& used, size_t& cap) {
  slots = kSlots, decoded = 0, used = cap = 0;
  for (const Slot& s : gSlots) {
    cap += s.cap;
    if (s.entry >= 0) ++decoded, used += (size_t)entry(s.entry)->w * entry(s.entry)->h;
  }
}

void prefetch(const char* name) {
  const int a = gData ? findAnim(name) : -1;
  if (a < 0) return;
  for (int f = 0; f < anim(a)->frames; ++f) pixels(anim(a)->first + f);
}

}  // namespace rnd
