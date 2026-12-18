// -----------------------------------------------------------------------------
//  mjpeg_player.cpp
// -----------------------------------------------------------------------------
#include "mjpeg_player.h"

#include <JPEGDEC.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>

#include <new>

namespace {

lgfx::LGFXBase* gDrawTarget = nullptr;

// JPEGDEC hands us decoded MCU blocks as big-endian RGB565.
int jpegDrawCallback(JPEGDRAW* d) {
  if (!gDrawTarget) return 0;
  gDrawTarget->pushImage(d->x, d->y, d->iWidth, d->iHeight,
                         reinterpret_cast<const lgfx::swap565_t*>(d->pPixels));
  return 1;  // continue decoding
}

void* psramOrInternal(size_t n) {
  void* p = psramFound() ? heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) : nullptr;
  return p ? p : heap_caps_malloc(n, MALLOC_CAP_8BIT);
}

}  // namespace

MjpegPlayer::~MjpegPlayer() {
  close();
  if (jpeg_) {
    jpeg_->~JPEGDEC();
    heap_caps_free(jpeg_);
  }
  if (frame_) heap_caps_free(frame_);
}

bool MjpegPlayer::begin(size_t maxFrameBytes) {
  if (jpeg_ && frame_) return true;
  // JPEGDEC carries ~20 KB of internal buffers: keep it out of internal SRAM.
  void* mem = psramOrInternal(sizeof(JPEGDEC));
  if (!mem) return false;
  jpeg_ = new (mem) JPEGDEC();
  frame_ = static_cast<uint8_t*>(psramOrInternal(maxFrameBytes));
  frameCap_ = frame_ ? maxFrameBytes : 0;
  return frame_ != nullptr;
}

bool MjpegPlayer::open(const char* path) {
  close();
  file_ = LittleFS.open(path, "r");
  if (!file_) return false;
  path_ = path;
  return true;
}

void MjpegPlayer::close() {
  if (file_) file_.close();
  path_ = String();
}

// Copies bytes from SOI (FFD8) through EOI (FFD9) into frame_.
// Inside entropy-coded JPEG data 0xFF is always byte-stuffed, so the first
// FFD9 after an SOI really is the end of the frame (ffmpeg emits no thumbnails).
bool MjpegPlayer::readFrame(size_t& len) {
  len = 0;
  int prev = -1;
  bool inFrame = false;
  uint8_t chunk[512];

  for (int pass = 0; pass < 2; ++pass) {
    while (true) {
      int n = file_.read(chunk, sizeof(chunk));
      if (n <= 0) break;
      for (int i = 0; i < n; ++i) {
        const uint8_t c = chunk[i];
        if (!inFrame) {
          if (prev == 0xFF && c == 0xD8) {
            inFrame = true;
            frame_[0] = 0xFF;
            frame_[1] = 0xD8;
            len = 2;
          }
        } else {
          if (len >= frameCap_) {
            log_e("MJPEG frame > %u bytes, increase buffer", (unsigned)frameCap_);
            return false;
          }
          frame_[len++] = c;
          if (prev == 0xFF && c == 0xD9) {
            // Rewind the unread tail of this chunk for the next frame.
            file_.seek(file_.position() - (n - i - 1));
            return true;
          }
        }
        prev = c;
      }
    }
    if (inFrame) return false;  // truncated last frame
    file_.seek(0);              // end of clip -> loop
    prev = -1;
  }
  return false;
}

bool MjpegPlayer::drawNextFrame(lgfx::LGFXBase* dst, int cx, int cy) {
  if (!file_ || !jpeg_ || !frame_ || !dst) return false;
  size_t len = 0;
  if (!readFrame(len)) {
    close();
    return false;
  }
  gDrawTarget = dst;
  bool ok = false;
  if (jpeg_->openRAM(frame_, (int)len, jpegDrawCallback)) {
    jpeg_->setPixelType(RGB565_BIG_ENDIAN);
    w_ = jpeg_->getWidth();
    h_ = jpeg_->getHeight();
    ok = jpeg_->decode(cx - w_ / 2, cy - h_ / 2, 0) == 1;
    jpeg_->close();
  }
  gDrawTarget = nullptr;
  if (!ok) log_w("JPEG decode failed in %s", path_.c_str());
  return ok;
}
