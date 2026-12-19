// -----------------------------------------------------------------------------
//  net_http.h - one blocking HTTPS POST on top of ESP-IDF esp_http_client.
//  Used by the Claude client and the speech-to-text upload. TLS is always
//  verified against the ESP-IDF certificate bundle. Call only from the AI task.
// -----------------------------------------------------------------------------
#pragma once

#include <Arduino.h>

namespace net {

struct Header {
  const char* name;
  const char* value;
};

struct HttpResult {
  int status = 0;            // 0 = no HTTP response
  bool transportOk = false;
  String body;               // capped at maxResponse bytes
  String error;              // transport diagnostic
  uint32_t retryAfterS = 0;  // retry-after header, if any
  char requestId[64] = {0};
  uint32_t latencyMs = 0;
};

HttpResult post(const char* url, const Header* headers, size_t headerCount, const uint8_t* body,
                size_t bodyLen, uint32_t timeoutMs, size_t maxResponse = 16 * 1024,
                const char* pinnedCaPem = nullptr);

// GET; the whole body (capped) in HttpResult::body.
HttpResult get(const char* url, uint32_t timeoutMs, size_t maxResponse = 16 * 1024);

// GET streamed line by line (for large files such as iCal calendars):
// `onLine` gets every line without CR/LF; return false to stop early.
HttpResult getLines(const char* url, uint32_t timeoutMs, bool (*onLine)(const char* line, void* ctx),
                    void* ctx, size_t maxLine = 512);

}  // namespace net
