// -----------------------------------------------------------------------------
//  avatar.cpp - see avatar.h. Pack format (little endian), written by
//  tools/avatar_lab/build_assets.py:
//    "AVP3" u16 count u16 0, then count x {char name[20]; i16 ox, oy; u16 w, h; u32 off}
//    layer at off: u32 rowOffset[h] (from the layer start), then per row
//    u16 nspans + nspans x {u16 x, u16 n, n x (u16 rgb565 premultiplied, u8 alpha, u8 rim)}
// -----------------------------------------------------------------------------
#include "avatar.h"

#include "lgfx/utility/lgfx_miniz.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#include <Arduino.h>
#include <esp_heap_caps.h>
static void* bigAlloc(size_t n) {
  return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);  // never internal RAM: too small
}
static void bigFree(void* p) { heap_caps_free(p); }
#else
#include <stdio.h>
static void* bigAlloc(size_t n) { return malloc(n); }
static void bigFree(void* p) { free(p); }
#endif

// Embedded by platformio.ini (board_build.embed_files) or by the preview build (ld -b binary).
extern "C" const uint8_t _binary_assets_pepita_avp_start[];
extern "C" const uint8_t _binary_assets_pepita_avp_end[];

namespace av {
namespace {

// A bitmap of premultiplied pixels. Decoded levels carry a 1 px transparent
// border (so bilinear taps never leave the buffer); cached copies are exact.
struct Level {
  int16_t w = 0, h = 0;
  int16_t orgX = 0, orgY = 0;  // position of pixel (0,0) relative to the box origin, in screen px
  uint32_t* px = nullptr;      // r | g << 8 | b << 16 | a << 24, colour premultiplied by alpha
  uint8_t* rim = nullptr;      // rim light amount, premultiplied by alpha
  int16_t* x0 = nullptr;       // first / last column with alpha per row (x0 > x1: empty row)
  int16_t* x1 = nullptr;
  size_t bytes = 0;
};

struct Layer {
  char name[21];
  int16_t ox, oy;  // offset in the master box
  int16_t w, h;    // content size (full level without its border)
  Level full, half;
};

constexpr int kMaxLayers = 64;
Layer gLayers[kMaxLayers];
int gCount = 0;
bool gReady = false;
size_t gBytes = 0;

// Layers resampled at the scales in use (LRU).
struct Cached {
  int16_t id = -1;
  uint16_t kq = 0;  // scale x 1024
  uint32_t used = 0;
  Level lv;
};
constexpr int kMaxCache = 48;
constexpr size_t kCacheBudget = 1536u * 1024u;  // the layers themselves take ~2.9 MB
Cached gCache[kMaxCache];
size_t gCacheBytes = 0;
uint32_t gTick = 0;

uint16_t* gBuf = nullptr;
int gW = 0, gH = 0;
int gClipTop = 0;   // rows above this are left untouched (setClipTop)
Light gLight;
uint8_t gGlowLut[256];

const uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
constexpr uint32_t kM = 0x00FF00FFu;

inline uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const uint8_t* p) { return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }
inline uint16_t bswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

inline void unpack(uint16_t c, int& r, int& g, int& b) {
  r = ((c >> 11) & 31) * 527 + 23 >> 6;
  g = ((c >> 5) & 63) * 259 + 33 >> 6;
  b = (c & 31) * 527 + 23 >> 6;
}

// Ordered-dithered write of an 8-bit colour (may exceed 255: clamped). The
// thresholds stay inside one quantisation step, so a colour that is already an
// exact RGB565 value (the background under a soft edge) is written back unchanged.
uint8_t gT5[16], gT6[16];
inline uint16_t packDither(int r, int g, int b, int d) {
  r = (r * 31 + gT5[d]) / 255;
  g = (g * 63 + gT6[d]) / 255;
  b = (b * 31 + gT5[d]) / 255;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  return bswap((uint16_t)((r << 11) | (g << 5) | b));
}

// Lights a premultiplied sample and blends it over the frame buffer pixel.
inline void put(uint16_t* o, int d, int r, int g, int b, int a, int rim, const Light& lt, int opacity) {
  r = (r * lt.tr >> 8) + (rim * lt.rr >> 8);
  g = (g * lt.tg >> 8) + (rim * lt.rg >> 8);
  b = (b * lt.tb >> 8) + (rim * lt.rb >> 8);
  if (opacity != 255) {
    r = r * opacity >> 8;
    g = g * opacity >> 8;
    b = b * opacity >> 8;
    a = a * opacity >> 8;
  }
  if (a < 252) {
    int dr, dg, db;
    unpack(bswap(*o), dr, dg, db);
    const int ia = 256 - a;
    r += dr * ia >> 8;
    g += dg * ia >> 8;
    b += db * ia >> 8;
  }
  *o = packDither(r, g, b, d);
}

void freeLevel(Level& L) {
  if (L.px) bigFree(L.px);
  L = Level();
}

bool allocLevel(Level& L, int w, int h) {
  L = Level();
  L.w = (int16_t)w;
  L.h = (int16_t)h;
  const size_t npx = (size_t)w * h;
  const size_t n = npx * 5 + (size_t)h * 2 * sizeof(int16_t) + 4;
  uint8_t* mem = (uint8_t*)bigAlloc(n);
  if (!mem) return false;
  L.bytes = n;
  L.px = (uint32_t*)mem;
  L.rim = mem + npx * 4;
  L.x0 = (int16_t*)(((uintptr_t)(L.rim + npx) + 1) & ~(uintptr_t)1);
  L.x1 = L.x0 + h;
  memset(mem, 0, npx * 5);
  return true;
}

void computeExtents(Level& L) {
  for (int y = 0; y < L.h; ++y) {
    int a = L.w, b = -1;
    const uint32_t* row = L.px + (size_t)y * L.w;
    for (int x = 0; x < L.w; ++x) {
      if (row[x] >> 24) {
        if (x < a) a = x;
        b = x;
      }
    }
    L.x0[y] = (int16_t)a;
    L.x1[y] = (int16_t)b;
  }
}

bool decode(Layer& lay, const uint8_t* base, size_t size, uint32_t off, int w, int h) {
  if (off + (size_t)h * 4 > size) return false;
  if (!allocLevel(lay.full, w + 2, h + 2)) return false;
  gBytes += lay.full.bytes;
  lay.full.orgX = (int16_t)(lay.ox - 1);  // at scale 1 the level itself is the "cached" copy
  lay.full.orgY = (int16_t)(lay.oy - 1);
  const int W = w + 2;
  const uint8_t* L = base + off;
  for (int y = 0; y < h; ++y) {
    const uint32_t ro = rd32(L + y * 4);
    if (off + ro + 2 > size) return false;
    const uint8_t* p = L + ro;
    const int n = rd16(p);
    p += 2;
    for (int s = 0; s < n; ++s) {
      const int x = rd16(p), len = rd16(p + 2);
      p += 4;
      if ((size_t)(p - base) + (size_t)len * 4 > size || x + len > w) return false;
      const size_t at = (size_t)(y + 1) * W + x + 1;
      uint32_t* dst = lay.full.px + at;
      uint8_t* drim = lay.full.rim + at;
      for (int i = 0; i < len; ++i, p += 4) {
        int r, g, b;
        unpack(rd16(p), r, g, b);
        const int a = p[2];
        if (r > a) r = a;  // premultiplied: never brighter than the alpha
        if (g > a) g = a;
        if (b > a) b = a;
        dst[i] = (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24);
        drim[i] = (uint8_t)((p[3] * a + 127) / 255);
      }
    }
  }
  computeExtents(lay.full);
  // Half-size level: 2x2 box filter of the premultiplied values.
  const int w2 = (w + 1) / 2, h2 = (h + 1) / 2, W2 = w2 + 2;
  if (!allocLevel(lay.half, W2, h2 + 2)) return false;
  gBytes += lay.half.bytes;
  for (int y = 0; y < h2; ++y) {
    for (int x = 0; x < w2; ++x) {
      int c[5] = {0, 0, 0, 0, 0};
      for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
          const int sx = x * 2 + i, sy = y * 2 + j;
          if (sx >= w || sy >= h) continue;
          const size_t at = (size_t)(sy + 1) * W + sx + 1;
          const uint32_t q = lay.full.px[at];
          c[0] += q & 255;
          c[1] += (q >> 8) & 255;
          c[2] += (q >> 16) & 255;
          c[3] += q >> 24;
          c[4] += lay.full.rim[at];
        }
      }
      const size_t at = (size_t)(y + 1) * W2 + x + 1;
      lay.half.px[at] = (uint32_t)((c[0] + 2) >> 2) | ((uint32_t)((c[1] + 2) >> 2) << 8) |
                        ((uint32_t)((c[2] + 2) >> 2) << 16) | ((uint32_t)((c[3] + 2) >> 2) << 24);
      lay.half.rim[at] = (uint8_t)((c[4] + 2) >> 2);
    }
  }
  computeExtents(lay.half);
  return true;
}

// ---- resampled copies ------------------------------------------------------------------------
// Area filter (each screen pixel averages exactly the artwork it covers), so the
// fur keeps the same look at every position instead of shimmering.
bool buildScaled(Level& C, const Layer& L, float k) {
  const int w = L.w, h = L.h, W = L.full.w;
  const int cx = (int)floorf(L.ox * k), cy = (int)floorf(L.oy * k);
  const int cw = (int)ceilf((L.ox + w) * k) - cx, ch = (int)ceilf((L.oy + h) * k) - cy;
  if (cw <= 0 || ch <= 0 || !allocLevel(C, cw, ch)) return false;
  C.orgX = (int16_t)cx;
  C.orgY = (int16_t)cy;
  float* acc = (float*)bigAlloc((size_t)w * 5 * sizeof(float));
  if (!acc) {
    freeLevel(C);
    return false;
  }
  const float inv = 1.0f / k;
  for (int j = 0; j < ch; ++j) {
    float lo = (cy + j) * inv - L.oy, hi = (cy + j + 1) * inv - L.oy;
    if (lo < 0) lo = 0;
    if (hi > h) hi = (float)h;
    if (hi <= lo) continue;
    memset(acc, 0, (size_t)w * 5 * sizeof(float));
    int xa = w, xb = -1;
    for (int sy = (int)lo; sy < h && sy < hi; ++sy) {
      const float wt = fminf(hi, sy + 1.0f) - fmaxf(lo, (float)sy);
      if (wt <= 0) continue;
      const int r0 = L.full.x0[sy + 1] - 1, r1 = L.full.x1[sy + 1] - 1;
      if (r0 > r1) continue;
      if (r0 < xa) xa = r0;
      if (r1 > xb) xb = r1;
      const uint32_t* row = L.full.px + (size_t)(sy + 1) * W + 1;
      const uint8_t* rr = L.full.rim + (size_t)(sy + 1) * W + 1;
      for (int x = r0; x <= r1; ++x) {
        const uint32_t q = row[x];
        float* a = acc + x * 5;
        a[0] += (q & 255) * wt;
        a[1] += ((q >> 8) & 255) * wt;
        a[2] += ((q >> 16) & 255) * wt;
        a[3] += (q >> 24) * wt;
        a[4] += rr[x] * wt;
      }
    }
    if (xa > xb) continue;
    const float norm = k * k;
    uint32_t* out = C.px + (size_t)j * cw;
    uint8_t* orim = C.rim + (size_t)j * cw;
    for (int i = 0; i < cw; ++i) {
      float l2 = (cx + i) * inv - L.ox, h2 = (cx + i + 1) * inv - L.ox;
      if (l2 < xa) l2 = (float)xa;
      if (h2 > xb + 1) h2 = (float)(xb + 1);
      if (h2 <= l2) continue;
      float s[5] = {0, 0, 0, 0, 0};
      for (int sx = (int)l2; sx < h2; ++sx) {
        const float wt = fminf(h2, sx + 1.0f) - fmaxf(l2, (float)sx);
        const float* a = acc + sx * 5;
        for (int c = 0; c < 5; ++c) s[c] += a[c] * wt;
      }
      int v[5];
      for (int c = 0; c < 5; ++c) {
        v[c] = (int)(s[c] * norm + 0.5f);
        if (v[c] > 255) v[c] = 255;
      }
      if (v[3] == 0) continue;
      out[i] = (uint32_t)v[0] | ((uint32_t)v[1] << 8) | ((uint32_t)v[2] << 16) | ((uint32_t)v[3] << 24);
      orim[i] = (uint8_t)v[4];
    }
  }
  bigFree(acc);
  computeExtents(C);
  return true;
}

const Level* scaled(int id, float k) {
  const uint16_t kq = (uint16_t)lroundf(k * 1024.0f);
  ++gTick;
  int freeSlot = -1;
  for (int i = 0; i < kMaxCache; ++i) {
    if (gCache[i].id == id && gCache[i].kq == kq) {
      gCache[i].used = gTick;
      return &gCache[i].lv;
    }
    if (gCache[i].id < 0 && freeSlot < 0) freeSlot = i;
  }
  const Layer& L = gLayers[id];
  const size_t need = (size_t)((L.w * k + 2) * (L.h * k + 2) * 5);
  // Evict the least recently used copies until the new one fits.
  while (freeSlot < 0 || gCacheBytes + need > kCacheBudget) {
    int lru = -1;
    for (int i = 0; i < kMaxCache; ++i) {
      if (gCache[i].id >= 0 && (lru < 0 || gCache[i].used < gCache[lru].used)) lru = i;
    }
    if (lru < 0) break;
    gCacheBytes -= gCache[lru].lv.bytes;
    freeLevel(gCache[lru].lv);
    gCache[lru].id = -1;
    if (freeSlot < 0) freeSlot = lru;
  }
  if (freeSlot < 0) return nullptr;
  Cached& c = gCache[freeSlot];
  if (!buildScaled(c.lv, L, k)) return nullptr;
  c.id = (int16_t)id;
  c.kq = kq;
  c.used = gTick;
  gCacheBytes += c.lv.bytes;
  return &c.lv;
}

void clearCache() {
  for (auto& c : gCache) {
    if (c.id >= 0) freeLevel(c.lv);
    c.id = -1;
  }
  gCacheBytes = 0;
}

// 1:1 copy of a level placed at integer coordinates (optionally mirrored).
void blitCopy(const Level& C, int x, int y, bool flipX, bool flipY, int bwK, int bhK, int opacity) {
  const Light lt = gLight;
  const int baseX = flipX ? x + bwK - 1 - C.orgX : x + C.orgX;
  const int baseY = flipY ? y + bhK - 1 - C.orgY : y + C.orgY;
  for (int j = 0; j < C.h; ++j) {
    const int dy = flipY ? baseY - j : baseY + j;
    if (dy < gClipTop || dy >= gH) continue;
    int i0 = C.x0[j], i1 = C.x1[j];
    if (i0 > i1) continue;
    // keep 0 <= dx < gW
    if (flipX) {
      if (i0 < baseX - gW + 1) i0 = baseX - gW + 1;
      if (i1 > baseX) i1 = baseX;
    } else {
      if (i0 < -baseX) i0 = -baseX;
      if (i1 > gW - 1 - baseX) i1 = gW - 1 - baseX;
    }
    const uint32_t* row = C.px + (size_t)j * C.w;
    const uint8_t* rr = C.rim + (size_t)j * C.w;
    uint16_t* out = gBuf + (size_t)dy * gW;
    const uint8_t* bay = kBayer[dy & 3];
    for (int i = i0; i <= i1; ++i) {
      const uint32_t q = row[i];
      if (!(q >> 24)) continue;
      const int dx = flipX ? baseX - i : baseX + i;
      put(out + dx, bay[dx & 3], q & 255, (q >> 8) & 255, (q >> 16) & 255, q >> 24, rr[i], lt, opacity);
    }
  }
}

// Bilinear sampling through an affine transform (rotation, stretch, flips, any scale).
void blitBilinear(const Level& L, float f, int ox, int oy, const Place& p) {
  const float c = cosf(p.rot), s = sinf(p.rot);
  auto fwd = [&](float u, float v, float& X, float& Y) {  // level -> screen
    float mx = ox + (u - 1) * f, my = oy + (v - 1) * f;
    const float lx = (mx - p.pivX) * p.sx, ly = (my - p.pivY) * p.sy;
    mx = p.pivX + lx * c - ly * s;
    my = p.pivY + lx * s + ly * c;
    if (p.flipX) mx = p.bw - mx;
    if (p.flipY) my = p.bh - my;
    X = p.x + mx * p.k;
    Y = p.y + my * p.k;
  };
  auto inv = [&](float X, float Y, float& u, float& v) {  // screen -> level
    float mx = (X - p.x) / p.k, my = (Y - p.y) / p.k;
    if (p.flipX) mx = p.bw - mx;
    if (p.flipY) my = p.bh - my;
    const float dx = mx - p.pivX, dy = my - p.pivY;
    const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
    mx = p.pivX + lx / p.sx;
    my = p.pivY + ly / p.sy;
    u = (mx - ox) / f + 1;
    v = (my - oy) / f + 1;
  };
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
  for (int i = 0; i < 4; ++i) {
    float X, Y;
    fwd((i & 1) ? L.w : 0, (i & 2) ? L.h : 0, X, Y);
    bx0 = fminf(bx0, X), bx1 = fmaxf(bx1, X), by0 = fminf(by0, Y), by1 = fmaxf(by1, Y);
  }
  int dx0 = (int)floorf(bx0), dx1 = (int)ceilf(bx1), dy0 = (int)floorf(by0), dy1 = (int)ceilf(by1);
  if (dx0 < 0) dx0 = 0;
  if (dy0 < gClipTop) dy0 = gClipTop;
  if (dx1 > gW) dx1 = gW;
  if (dy1 > gH) dy1 = gH;
  if (dx0 >= dx1 || dy0 >= dy1) return;
  float u0, v0, ux, vx, uy, vy;
  inv(dx0 + 0.5f, dy0 + 0.5f, u0, v0);
  inv(dx0 + 1.5f, dy0 + 0.5f, ux, vx);
  inv(dx0 + 0.5f, dy0 + 1.5f, uy, vy);
  ux -= u0, vx -= v0, uy -= u0, vy -= v0;
  const int32_t dux = (int32_t)lroundf(ux * 65536.0f), dvx = (int32_t)lroundf(vx * 65536.0f);
  const bool axis = dvx == 0;
  const Light lt = gLight;
  const int W = L.w;
  for (int dy = dy0; dy < dy1; ++dy) {
    const float ru = u0 + uy * (dy - dy0) - 0.5f, rv = v0 + vy * (dy - dy0) - 0.5f;
    int32_t fu = (int32_t)floorf(ru * 65536.0f), fv = (int32_t)floorf(rv * 65536.0f);
    int lo = 0, hi = W - 2;
    if (axis) {  // whole row samples the same two source rows: use their extents
      const int iv = fv >> 16;
      if (iv < 0 || iv >= L.h - 1) continue;
      const int a = L.x0[iv] < L.x0[iv + 1] ? L.x0[iv] : L.x0[iv + 1];
      const int b = L.x1[iv] > L.x1[iv + 1] ? L.x1[iv] : L.x1[iv + 1];
      if (a > b) continue;
      lo = a - 1 < 0 ? 0 : a - 1;
      hi = b < W - 2 ? b : W - 2;
    }
    uint16_t* out = gBuf + (size_t)dy * gW;
    const uint8_t* bay = kBayer[dy & 3];
    for (int dx = dx0; dx < dx1; ++dx, fu += dux, fv += dvx) {
      const int iu = fu >> 16, iv = fv >> 16;
      if (iu < lo || iu > hi || iv < 0 || iv >= L.h - 1) continue;
      const size_t at = (size_t)iv * W + iu;
      const uint32_t* r0 = L.px + at;
      const uint32_t p00 = r0[0], p10 = r0[1], p01 = r0[W], p11 = r0[W + 1];
      if (!((p00 | p10 | p01 | p11) >> 24)) continue;
      const uint32_t wx = (fu >> 12) & 15, wy = (fv >> 12) & 15;
      const uint32_t w00 = (16 - wx) * (16 - wy), w10 = wx * (16 - wy), w01 = (16 - wx) * wy, w11 = wx * wy;
      const uint32_t lo2 = (p00 & kM) * w00 + (p10 & kM) * w10 + (p01 & kM) * w01 + (p11 & kM) * w11;
      const uint32_t hi2 = ((p00 >> 8) & kM) * w00 + ((p10 >> 8) & kM) * w10 + ((p01 >> 8) & kM) * w01 +
                           ((p11 >> 8) & kM) * w11;
      const int a = hi2 >> 24;
      if (!a) continue;
      const uint8_t* rr = L.rim + at;
      const int rim = (rr[0] * w00 + rr[1] * w10 + rr[W] * w01 + rr[W + 1] * w11) >> 8;
      put(out + dx, bay[dx & 3], (lo2 >> 8) & 255, (hi2 >> 8) & 255, (lo2 >> 24) & 255, a, rim, lt, p.opacity);
    }
  }
}

}  // namespace

bool begin() {
  if (gReady) return true;
  for (int d = 0; d < 16; ++d) {
    gT5[d] = (uint8_t)(16 + d * 223 / 15);
    gT6[d] = (uint8_t)(32 + d * 191 / 15);
  }
  for (int i = 0; i < 256; ++i) {  // glow falloff for t = d^2 / r^2
    const float t = i / 255.0f;
    const float v = expf(-4.5f * t) * (1.0f - t);
    gGlowLut[i] = (uint8_t)(v * 255.0f + 0.5f);
  }
  const uint8_t* base = _binary_assets_pepita_avp_start;
  size_t size = (size_t)(_binary_assets_pepita_avp_end - _binary_assets_pepita_avp_start);
  // v3.8: the pack is stored zlib-compressed ("AVPZ" + raw size + zlib stream,
  // tools/avatar_lab/pack_z.py): inflate it once into PSRAM, freed below.
  uint8_t* raw = nullptr;
  if (size >= 8 && memcmp(base, "AVPZ", 4) == 0) {
    const size_t rawN = rd32(base + 4);
#ifdef ARDUINO
    raw = (uint8_t*)heap_caps_malloc(rawN, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    raw = (uint8_t*)malloc(rawN);
#endif
    if (!raw) return false;
    // The ~11 KB decompressor state goes on the heap: on the stack
    // (tinfl_decompress_mem_to_mem) it overflowed the 8 KB loop task at boot.
    auto* dec = (lgfx_tinfl_decompressor*)malloc(sizeof(lgfx_tinfl_decompressor));
    if (!dec) {
      free(raw);
      return false;
    }
    lgfx_tinfl_init(dec);
    size_t inN = size - 8, got = rawN;
    const lgfx_tinfl_status st = lgfx_tinfl_decompress(dec, base + 8, &inN, raw, raw, &got,
                                                       TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    free(dec);
    if (st != TINFL_STATUS_DONE || got != rawN) {
#ifdef ARDUINO
      Serial.printf("[avatar] pack inflate failed (%d)\n", (int)st);
#endif
      free(raw);
      return false;
    }
    base = raw;
    size = rawN;
  }
  struct RawFree {   // gives the inflated copy back on every return path
    uint8_t* p;
    ~RawFree() { free(p); }
  } rawFree{raw};
  if (size < 8 || memcmp(base, "AVP3", 4) != 0) return false;
  const int n = rd16(base + 4);
  if (n > kMaxLayers || 8 + (size_t)n * 32 > size) return false;
  for (int i = 0; i < n; ++i) {
    const uint8_t* e = base + 8 + i * 32;
    Layer& L = gLayers[i];
    memcpy(L.name, e, 20);
    L.name[20] = 0;
    L.ox = (int16_t)rd16(e + 20);
    L.oy = (int16_t)rd16(e + 22);
    L.w = (int16_t)rd16(e + 24);
    L.h = (int16_t)rd16(e + 26);
    const uint32_t off = rd32(e + 28);
    if (!decode(L, base, size, off, L.w, L.h)) {
#ifdef ARDUINO
      Serial.printf("[avatar] layer %d (%s) failed (PSRAM?)\n", i, L.name);
#endif
      gCount = i + 1;
      end();  // give back whatever was decoded
      return false;
    }
  }
  gCount = n;
  gReady = true;
#ifdef ARDUINO
  Serial.printf("[avatar] %d layers, %u KB in PSRAM\n", gCount, (unsigned)(gBytes / 1024));
#endif
  return true;
}

void end() {
  clearCache();
  for (int i = 0; i < gCount; ++i) {
    freeLevel(gLayers[i].full);
    freeLevel(gLayers[i].half);
  }
  gCount = 0;
  gBytes = 0;
  gReady = false;
}

bool ready() { return gReady && gBuf; }
size_t memoryUsed() { return gBytes + gCacheBytes; }

void setTarget(uint16_t* buf, int w, int h) {
  gBuf = buf;
  gW = w;
  gH = h;
}
bool hasTarget() { return gBuf != nullptr; }

void setLight(const Light& l) { gLight = l; }
Light light() { return gLight; }

static uint8_t lerp8(int a, int b, float t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return (uint8_t)(a + (b - a) * t);
}

Light lightFor(float h, bool night, bool grey) {
  Light day, l;
  day.tr = 255, day.tg = 252, day.tb = 245;
  day.rr = 120, day.rg = 108, day.rb = 90;
  if (night) {  // moonlight: cool but not blue, so the white fur stays white
    l.tr = 186, l.tg = 184, l.tb = 205;
    l.rr = 110, l.rg = 140, l.rb = 225;
    return l;
  }
  if (h < 5.0f || h >= 21.0f) {
    l.tr = 196, l.tg = 192, l.tb = 215;
    l.rr = 140, l.rg = 125, l.rb = 235;
  } else if (h < 8.0f) {  // dawn: pink and warm, fading into daylight
    const float t = (h - 5.0f) / 3.0f;
    l.tr = 255, l.tg = lerp8(205, day.tg, t), l.tb = lerp8(190, day.tb, t);
    l.rr = lerp8(255, day.rr, t), l.rg = lerp8(130, day.rg, t), l.rb = lerp8(140, day.rb, t);
  } else if (h < 17.0f) {
    l = day;
  } else if (h < 20.0f) {  // sunset: golden rim
    const float t = (h - 17.0f) / 3.0f;
    l.tr = 255, l.tg = lerp8(day.tg, 195, t), l.tb = lerp8(day.tb, 160, t);
    l.rr = lerp8(day.rr, 255, t), l.rg = lerp8(day.rg, 140, t), l.rb = lerp8(day.rb, 50, t);
  } else {  // evening
    l.tr = 215, l.tg = 200, l.tb = 222;
    l.rr = 170, l.rg = 110, l.rb = 230;
  }
  if (grey) {
    l.tr = (uint8_t)((l.tr * 3 + 225) / 4), l.tg = (uint8_t)((l.tg * 3 + 228) / 4), l.tb = (uint8_t)((l.tb * 3 + 235) / 4);
    l.rr = (uint8_t)(l.rr / 2 + 30), l.rg = (uint8_t)(l.rg / 2 + 32), l.rb = (uint8_t)(l.rb / 2 + 40);
  }
  return l;
}

Light neutralLight() {
  Light l;
  l.rr = 70, l.rg = 70, l.rb = 95;
  return l;
}

int find(const char* name) {
  for (int i = 0; i < gCount; ++i) {
    if (!strcmp(gLayers[i].name, name)) return i;
  }
  return -1;
}

void draw(int id, const Place& p) {
  if (!ready() || id < 0 || id >= gCount || p.k <= 0 || p.sx <= 0 || p.sy <= 0) return;
  const Layer& L = gLayers[id];
  const bool xf = p.filter || p.rot != 0 || p.sx != 1 || p.sy != 1;
  if (!xf && p.k <= 1.001f) {
    const Level* C = fabsf(p.k - 1.0f) < 0.001f ? &L.full : scaled(id, p.k);
    if (C) {
      blitCopy(*C, (int)lroundf(p.x), (int)lroundf(p.y), p.flipX, p.flipY, (int)lroundf(p.bw * p.k),
               (int)lroundf(p.bh * p.k), p.opacity);
      return;
    }
  }
  const bool half = p.k * fmaxf(p.sx, p.sy) < 0.62f && L.half.px;
  blitBilinear(half ? L.half : L.full, half ? 2.0f : 1.0f, L.ox, L.oy, p);
}

void setClipTop(int y) { gClipTop = y < 0 ? 0 : y; }

void drawLayer(int id, float x, float y, float k, int bw, int bh, bool flipX, bool flipY, uint8_t opacity) {
  Place p;
  p.x = x, p.y = y, p.k = k, p.bw = bw, p.bh = bh, p.flipX = flipX, p.flipY = flipY, p.opacity = opacity;
  draw(id, p);
}

void glow(int cx, int cy, int r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t strength) {
  if (!gBuf || r <= 0) return;
  const int x0 = cx - r < 0 ? 0 : cx - r, x1 = cx + r >= gW ? gW - 1 : cx + r;
  const int y0 = cy - r < 0 ? 0 : cy - r, y1 = cy + r >= gH ? gH - 1 : cy + r;
  const int r2 = r * r;
  const int R = cr * strength >> 8, Gc = cg * strength >> 8, B = cb * strength >> 8;
  for (int y = y0; y <= y1; ++y) {
    const int dy2 = (y - cy) * (y - cy);
    uint16_t* out = gBuf + (size_t)y * gW;
    const uint8_t* bay = kBayer[y & 3];
    for (int x = x0; x <= x1; ++x) {
      const int d2 = dy2 + (x - cx) * (x - cx);
      if (d2 >= r2) continue;
      const int f = gGlowLut[(int)((int64_t)d2 * 255 / r2)];
      if (!f) continue;
      int dr, dg, db;
      unpack(bswap(out[x]), dr, dg, db);
      out[x] = packDither(dr + (R * f >> 8), dg + (Gc * f >> 8), db + (B * f >> 8), bay[x & 3]);
    }
  }
}

void shadow(int cx, int cy, int rx, int ry, uint8_t strength) {
  if (!gBuf || rx <= 0 || ry <= 0) return;
  const int x0 = cx - rx < 0 ? 0 : cx - rx, x1 = cx + rx >= gW ? gW - 1 : cx + rx;
  const int y0 = cy - ry < 0 ? 0 : cy - ry, y1 = cy + ry >= gH ? gH - 1 : cy + ry;
  for (int y = y0; y <= y1; ++y) {
    const float ny = (float)(y - cy) / ry;
    uint16_t* out = gBuf + (size_t)y * gW;
    const uint8_t* bay = kBayer[y & 3];
    for (int x = x0; x <= x1; ++x) {
      const float nx = (float)(x - cx) / rx;
      const float d = nx * nx + ny * ny;
      if (d >= 1.0f) continue;
      const int f = 256 - (int)((1.0f - d) * (1.0f - d) * strength);
      int dr, dg, db;
      unpack(bswap(out[x]), dr, dg, db);
      out[x] = packDither(dr * f >> 8, dg * f >> 8, db * f >> 8, bay[x & 3]);
    }
  }
}

}  // namespace av
