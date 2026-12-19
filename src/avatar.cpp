// -----------------------------------------------------------------------------
//  avatar.cpp - see avatar.h. Pack format (little endian), written by
//  tools/avatar_lab/build_assets.py:
//    "AVP2" u16 count u16 0, then count x {char name[20]; i16 ox, oy; u16 w, h; u32 off}
//    layer at off: u32 rowOffset[h] (from the layer start), then per row
//    u16 nspans + nspans x {u16 x, u16 n, n x (u16 rgb565 premultiplied, u8 a4<<4|rim4)}
// -----------------------------------------------------------------------------
#include "avatar.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef ARDUINO
#include <Arduino.h>
#include <esp_heap_caps.h>
static void* bigAlloc(size_t n) {
  void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : nullptr;  // never fall back to internal RAM: it is too small
}
#else
#include <stdio.h>
static void* bigAlloc(size_t n) { return malloc(n); }
#endif

// Embedded by platformio.ini (board_build.embed_files) or by the preview build (ld -b binary).
extern "C" const uint8_t _binary_assets_pepita_avp_start[];
extern "C" const uint8_t _binary_assets_pepita_avp_end[];

namespace av {
namespace {

struct Px {
  uint16_t c;   // RGB565, premultiplied by alpha, native byte order
  uint8_t a;    // 0..255
  uint8_t rim;  // 0..255
};

struct Level {
  int16_t w = 0, h = 0;
  Px* px = nullptr;
  int16_t* x0 = nullptr;  // first / last solid column per row (x0 > x1: empty row)
  int16_t* x1 = nullptr;
};

struct Layer {
  char name[21];
  int16_t ox, oy;  // offset in the master box
  Level full, half;
};

constexpr int kMaxLayers = 64;
Layer gLayers[kMaxLayers];
int gCount = 0;
bool gReady = false;
size_t gBytes = 0;

uint16_t* gBuf = nullptr;
int gW = 0, gH = 0;
Light gLight;
uint8_t gGlowLut[256];

inline uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const uint8_t* p) { return (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); }
inline uint16_t bswap(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }

inline void unpack(uint16_t c, int& r, int& g, int& b) {
  r = ((c >> 11) & 31) * 527 + 23 >> 6;
  g = ((c >> 5) & 63) * 259 + 33 >> 6;
  b = (c & 31) * 527 + 23 >> 6;
}
inline uint16_t pack(int r, int g, int b) {
  if (r > 255) r = 255;
  if (g > 255) g = 255;
  if (b > 255) b = 255;
  return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

bool allocLevel(Level& L, int w, int h) {
  L.w = (int16_t)w;
  L.h = (int16_t)h;
  const size_t n = (size_t)w * h * sizeof(Px) + (size_t)h * 2 * sizeof(int16_t);
  uint8_t* mem = (uint8_t*)bigAlloc(n);
  if (!mem) return false;
  gBytes += n;
  L.px = (Px*)mem;
  L.x0 = (int16_t*)(mem + (size_t)w * h * sizeof(Px));
  L.x1 = L.x0 + h;
  memset(L.px, 0, (size_t)w * h * sizeof(Px));
  return true;
}

void computeExtents(Level& L) {
  for (int y = 0; y < L.h; ++y) {
    int a = L.w, b = -1;
    const Px* row = L.px + (size_t)y * L.w;
    for (int x = 0; x < L.w; ++x) {
      if (row[x].a) {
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
  if (!allocLevel(lay.full, w, h)) return false;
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
      if ((size_t)(p - base) + (size_t)len * 3 > size || x + len > w) return false;
      Px* dst = lay.full.px + (size_t)y * w + x;
      for (int i = 0; i < len; ++i, p += 3) {
        dst[i].c = rd16(p);
        const uint8_t ar = p[2];
        dst[i].a = (uint8_t)((ar >> 4) * 17);
        dst[i].rim = (uint8_t)((ar & 15) * 17);
      }
    }
  }
  computeExtents(lay.full);
  // Half-size level: 2x2 box filter of the premultiplied values.
  const int w2 = (w + 1) / 2, h2 = (h + 1) / 2;
  if (!allocLevel(lay.half, w2, h2)) return false;
  for (int y = 0; y < h2; ++y) {
    for (int x = 0; x < w2; ++x) {
      int r = 0, g = 0, b = 0, a = 0, rim = 0, n = 0;
      for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < 2; ++i) {
          const int sx = x * 2 + i, sy = y * 2 + j;
          ++n;
          if (sx >= w || sy >= h) continue;
          const Px& q = lay.full.px[(size_t)sy * w + sx];
          if (!q.a) continue;
          int qr, qg, qb;
          unpack(q.c, qr, qg, qb);
          r += qr;
          g += qg;
          b += qb;
          a += q.a;
          rim += q.rim * q.a;
        }
      }
      Px& d = lay.half.px[(size_t)y * w2 + x];
      d.a = (uint8_t)(a / 4);
      if (d.a < 8) {
        d.a = 0;
        continue;
      }
      d.c = pack(r / 4, g / 4, b / 4);
      d.rim = (uint8_t)(a ? rim / a : 0);
    }
  }
  computeExtents(lay.half);
  return true;
}

void blit(const Level& L, int ox, int oy, int f, int x, int y, float k, int bw, int bh, bool flipX, bool flipY,
          uint8_t opacity) {
  if (!gBuf || !L.px || k <= 0) return;
  // Destination rectangle of the layer.
  const float mw = (float)L.w * f, mh = (float)L.h * f;  // size in master px
  const float lx = flipX ? (float)(bw - ox) - mw : (float)ox;
  const float ly = flipY ? (float)(bh - oy) - mh : (float)oy;
  int dx0 = (int)floorf(x + lx * k), dx1 = (int)ceilf(x + (lx + mw) * k);
  int dy0 = (int)floorf(y + ly * k), dy1 = (int)ceilf(y + (ly + mh) * k);
  if (dx0 < 0) dx0 = 0;
  if (dy0 < 0) dy0 = 0;
  if (dx1 > gW) dx1 = gW;
  if (dy1 > gH) dy1 = gH;
  if (dx0 >= dx1 || dy0 >= dy1) return;

  const float inv = 1.0f / (k * f);  // level px per screen px
  const int32_t stepX = (int32_t)(inv * 65536.0f) * (flipX ? -1 : 1);
  const Light lt = gLight;
  for (int dy = dy0; dy < dy1; ++dy) {
    float sy = ((dy + 0.5f - y) / k - ly) / f;
    if (flipY) sy = L.h - sy;
    const int isy = (int)floorf(sy);
    if (isy < 0 || isy >= L.h) continue;
    const int rx0 = L.x0[isy], rx1 = L.x1[isy];
    if (rx0 > rx1) continue;
    const Px* row = L.px + (size_t)isy * L.w;
    float sx0 = ((dx0 + 0.5f - x) / k - lx) / f;
    if (flipX) sx0 = L.w - sx0;
    int32_t fx = (int32_t)(sx0 * 65536.0f);
    uint16_t* out = gBuf + (size_t)dy * gW;
    for (int dx = dx0; dx < dx1; ++dx, fx += stepX) {
      const int sx = fx >> 16;
      if (sx < rx0 || sx > rx1) continue;
      const Px p = row[sx];
      if (!p.a) continue;
      int sr, sg, sb;
      unpack(p.c, sr, sg, sb);
      int a = p.a;
      // light: tint the colour, add the rim (premultiplied by alpha)
      const int rim = p.rim * a >> 8;
      sr = (sr * lt.tr >> 8) + (rim * lt.rr >> 8);
      sg = (sg * lt.tg >> 8) + (rim * lt.rg >> 8);
      sb = (sb * lt.tb >> 8) + (rim * lt.rb >> 8);
      if (opacity != 255) {
        sr = sr * opacity >> 8;
        sg = sg * opacity >> 8;
        sb = sb * opacity >> 8;
        a = a * opacity >> 8;
      }
      if (a >= 250) {
        out[dx] = bswap(pack(sr, sg, sb));
      } else {
        int dr, dg, db;
        unpack(bswap(out[dx]), dr, dg, db);
        const int ia = 256 - a;
        out[dx] = bswap(pack(sr + (dr * ia >> 8), sg + (dg * ia >> 8), sb + (db * ia >> 8)));
      }
    }
  }
}

}  // namespace

bool begin() {
  if (gReady) return true;
  for (int i = 0; i < 256; ++i) {  // glow falloff for t = d^2 / r^2
    const float t = i / 255.0f;
    const float v = expf(-4.5f * t) * (1.0f - t);
    gGlowLut[i] = (uint8_t)(v * 255.0f + 0.5f);
  }
  const uint8_t* base = _binary_assets_pepita_avp_start;
  const size_t size = (size_t)(_binary_assets_pepita_avp_end - _binary_assets_pepita_avp_start);
  if (size < 8 || memcmp(base, "AVP2", 4) != 0) return false;
  const int n = rd16(base + 4);
  if (n > kMaxLayers || 8 + (size_t)n * 32 > size) return false;
  for (int i = 0; i < n; ++i) {
    const uint8_t* e = base + 8 + i * 32;
    Layer& L = gLayers[i];
    memcpy(L.name, e, 20);
    L.name[20] = 0;
    L.ox = (int16_t)rd16(e + 20);
    L.oy = (int16_t)rd16(e + 22);
    const int w = rd16(e + 24), h = rd16(e + 26);
    const uint32_t off = rd32(e + 28);
    if (!decode(L, base, size, off, w, h)) {
#ifdef ARDUINO
      Serial.printf("[avatar] layer %d (%s) failed (PSRAM?)\n", i, L.name);
#endif
      gCount = i;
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

bool ready() { return gReady && gBuf; }
size_t memoryUsed() { return gBytes; }

void setTarget(uint16_t* buf, int w, int h) {
  gBuf = buf;
  gW = w;
  gH = h;
}
bool hasTarget() { return gBuf != nullptr; }

void setLight(const Light& l) { gLight = l; }

static uint8_t lerp8(int a, int b, float t) {
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return (uint8_t)(a + (b - a) * t);
}

Light lightFor(float h, bool night, bool grey) {
  Light day, l;
  day.tr = 255, day.tg = 252, day.tb = 245;
  day.rr = 120, day.rg = 108, day.rb = 90;
  if (night) {
    l.tr = 150, l.tg = 162, l.tb = 210;
    l.rr = 90, l.rg = 140, l.rb = 255;
    return l;
  }
  if (h < 5.0f || h >= 21.0f) {
    l.tr = 180, l.tg = 178, l.tb = 215;
    l.rr = 140, l.rg = 120, l.rb = 255;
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
    l.tr = 205, l.tg = 190, l.tb = 220;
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

void drawLayer(int id, int x, int y, float k, int bw, int bh, bool flipX, bool flipY, uint8_t opacity) {
  if (!ready() || id < 0 || id >= gCount) return;
  const Layer& L = gLayers[id];
  if (k < 0.62f && L.half.px) {
    blit(L.half, L.ox, L.oy, 2, x, y, k, bw, bh, flipX, flipY, opacity);
  } else {
    blit(L.full, L.ox, L.oy, 1, x, y, k, bw, bh, flipX, flipY, opacity);
  }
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
    for (int x = x0; x <= x1; ++x) {
      const int d2 = dy2 + (x - cx) * (x - cx);
      if (d2 >= r2) continue;
      const int f = gGlowLut[d2 * 255 / r2];
      if (!f) continue;
      int dr, dg, db;
      unpack(bswap(out[x]), dr, dg, db);
      out[x] = bswap(pack(dr + (R * f >> 8), dg + (Gc * f >> 8), db + (B * f >> 8)));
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
    for (int x = x0; x <= x1; ++x) {
      const float nx = (float)(x - cx) / rx;
      const float d = nx * nx + ny * ny;
      if (d >= 1.0f) continue;
      const int f = 256 - (int)((1.0f - d) * (1.0f - d) * strength);
      int dr, dg, db;
      unpack(bswap(out[x]), dr, dg, db);
      out[x] = bswap(pack(dr * f >> 8, dg * f >> 8, db * f >> 8));
    }
  }
}

}  // namespace av
