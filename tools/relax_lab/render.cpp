// Renders the relax sounds of the firmware (src/relax.cpp) to WAV files on a PC,
// to listen to them and tune the synthesisers without flashing:
//   g++ -O2 -std=gnu++17 -Isrc tools/relax_lab/render.cpp src/relax.cpp -o /tmp/relax && /tmp/relax out_dir
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "relax.h"

namespace relax {
void renderForTest(Sound s, int16_t* out, int n, uint32_t seed);
}

static void wav(const char* path, const int16_t* d, int n) {
  FILE* f = fopen(path, "wb");
  if (!f) return;
  const int rate = 16000, bytes = n * 2;
  auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 1, 4, f); u32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f);
  u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
  fwrite("data", 1, 4, f); u32(bytes); fwrite(d, 2, n, f);
  fclose(f);
}

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  const int n = 16000 * 40;
  int16_t* buf = new int16_t[n];
  for (int i = 0; i < relax::kSoundCount; ++i) {
    relax::renderForTest((relax::Sound)i, buf, n, 1234 + i);
    double sum = 0; int peak = 0, clip = 0;
    for (int k = 0; k < n; ++k) {
      sum += (double)buf[k] * buf[k];
      peak = abs(buf[k]) > peak ? abs(buf[k]) : peak;
      clip += abs(buf[k]) > 31000;
    }
    char path[256];
    snprintf(path, sizeof(path), "%s/relax_%d.wav", dir, i + 1);
    wav(path, buf, n);
    printf("%-16s rms %5.0f  peak %5d  clipped %d\n", relax::name((relax::Sound)i, false), sqrt(sum / n), peak, clip);
  }
  return 0;
}
