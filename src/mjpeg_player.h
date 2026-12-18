// -----------------------------------------------------------------------------
//  mjpeg_player.h - plays raw MJPEG (concatenated baseline JPEG frames, as
//  produced by `ffmpeg -f mjpeg`) from LittleFS into any LovyanGFX target.
//
//  Drop clips into the project folder  data/clips/<mood>.mjpeg  (idle, happy,
//  curious, hungry, sleepy, alert) and run `pio run -t uploadfs`; they appear
//  as /clips/<mood>.mjpeg on the device and the UI uses them automatically.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>
#include <FS.h>
#include <M5GFX.h>

class JPEGDEC;

class MjpegPlayer {
 public:
  MjpegPlayer() = default;
  ~MjpegPlayer();

  // Allocates the frame buffer + decoder (PSRAM preferred). Call once.
  bool begin(size_t maxFrameBytes = 96 * 1024);

  bool open(const char* path);      // opens and rewinds a clip
  void close();
  bool isOpen() const { return (bool)file_; }
  const String& path() const { return path_; }

  // Decodes the next frame into `dst`, centred on (cx, cy); loops at end of
  // file. Returns false on a decode/read error (clip is then closed).
  bool drawNextFrame(lgfx::LGFXBase* dst, int cx, int cy);

  int frameWidth() const { return w_; }
  int frameHeight() const { return h_; }

 private:
  bool readFrame(size_t& len);

  JPEGDEC* jpeg_ = nullptr;
  uint8_t* frame_ = nullptr;
  size_t frameCap_ = 0;
  fs::File file_;
  String path_;
  int w_ = 0, h_ = 0;
};
