// -----------------------------------------------------------------------------
//  net_http.cpp
//  ESP-IDF esp_http_client replaces Arduino's HTTPClient/NetworkClientSecure,
//  whose Arduino-ESP32 3.x versions log "setSocketOption(): fail on 0,
//  errno: 9" and ignore the socket timeouts.
// -----------------------------------------------------------------------------
#include "net_http.h"

#include <esp_crt_bundle.h>
#include <esp_http_client.h>

namespace net {
namespace {

struct HeaderCapture {
  char retryAfter[16] = {0};
  char requestId[64] = {0};
};

esp_err_t onHttpEvent(esp_http_client_event_t* evt) {
  if (evt->event_id == HTTP_EVENT_ON_HEADER && evt->user_data) {
    auto* h = static_cast<HeaderCapture*>(evt->user_data);
    if (strcasecmp(evt->header_key, "retry-after") == 0) {
      strlcpy(h->retryAfter, evt->header_value, sizeof(h->retryAfter));
    } else if (strcasecmp(evt->header_key, "request-id") == 0 ||
               strcasecmp(evt->header_key, "dg-request-id") == 0) {
      strlcpy(h->requestId, evt->header_value, sizeof(h->requestId));
    }
  }
  return ESP_OK;
}

}  // namespace

HttpResult post(const char* url, const Header* headers, size_t headerCount, const uint8_t* body,
                size_t bodyLen, uint32_t timeoutMs, size_t maxResponse, const char* pinnedCaPem) {
  HttpResult r;
  HeaderCapture hdrs;
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.method = HTTP_METHOD_POST;
  cfg.timeout_ms = (int)timeoutMs;
  cfg.buffer_size = 2048;
  cfg.buffer_size_tx = 2048;
  cfg.keep_alive_enable = false;
  cfg.event_handler = onHttpEvent;
  cfg.user_data = &hdrs;
  if (pinnedCaPem) {
    cfg.cert_pem = pinnedCaPem;
  } else {
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
  }

  const uint32_t t0 = millis();
  esp_http_client_handle_t client = esp_http_client_init(&cfg);
  if (!client) {
    r.error = "esp_http_client_init failed (out of memory?)";
    return r;
  }
  for (size_t i = 0; i < headerCount; ++i) {
    esp_http_client_set_header(client, headers[i].name, headers[i].value);
  }

  auto fail = [&](const char* stage, esp_err_t err) {
    const int sockErrno = esp_http_client_get_errno(client);
    r.error = String("transport (") + stage + "): " + esp_err_to_name(err);
    if (sockErrno) r.error += String(" / errno ") + sockErrno + " " + strerror(sockErrno);
    r.latencyMs = millis() - t0;
    esp_http_client_cleanup(client);
    return r;
  };

  esp_err_t err = esp_http_client_open(client, (int)bodyLen);
  if (err != ESP_OK) return fail("connect/TLS", err);

  // Write in pieces: large bodies (WAV) live in PSRAM.
  size_t sent = 0;
  while (sent < bodyLen) {
    const size_t n = min<size_t>(4096, bodyLen - sent);
    const int w = esp_http_client_write(client, reinterpret_cast<const char*>(body + sent), (int)n);
    if (w <= 0) return fail("write", ESP_ERR_HTTP_WRITE_DATA);
    sent += (size_t)w;
  }

  const int64_t contentLength = esp_http_client_fetch_headers(client);
  if (contentLength < 0) return fail("headers", (esp_err_t)(-contentLength));

  r.status = esp_http_client_get_status_code(client);
  r.body.reserve(contentLength > 0 && (size_t)contentLength < maxResponse ? (size_t)contentLength + 1
                                                                           : 1024);
  char chunk[512];
  for (;;) {
    const int n = esp_http_client_read(client, chunk, sizeof(chunk));
    if (n <= 0) break;
    if (r.body.length() + (size_t)n > maxResponse) break;
    r.body.concat(chunk, n);
  }
  r.latencyMs = millis() - t0;
  r.transportOk = true;
  if (hdrs.retryAfter[0]) r.retryAfterS = (uint32_t)atoi(hdrs.retryAfter);
  strlcpy(r.requestId, hdrs.requestId, sizeof(r.requestId));
  esp_http_client_close(client);
  esp_http_client_cleanup(client);
  return r;
}

namespace {

esp_http_client_handle_t openGet(const char* url, uint32_t timeoutMs, HttpResult& r) {
  esp_http_client_config_t cfg = {};
  cfg.url = url;
  cfg.method = HTTP_METHOD_GET;
  cfg.timeout_ms = (int)timeoutMs;
  cfg.buffer_size = 2048;
  cfg.buffer_size_tx = 1024;
  cfg.keep_alive_enable = false;
  cfg.max_redirection_count = 4;
  cfg.crt_bundle_attach = esp_crt_bundle_attach;
  esp_http_client_handle_t c = esp_http_client_init(&cfg);
  if (!c) {
    r.error = "esp_http_client_init failed";
    return nullptr;
  }
  esp_http_client_set_header(c, "User-Agent", "CavieBuddy/3");
  // Follow redirects (calendar links usually redirect once).
  for (int hop = 0; hop < 4; ++hop) {
    esp_err_t err = esp_http_client_open(c, 0);
    if (err != ESP_OK) {
      r.error = String("transport (connect/TLS): ") + esp_err_to_name(err);
      esp_http_client_cleanup(c);
      return nullptr;
    }
    if (esp_http_client_fetch_headers(c) < 0) {
      r.error = "transport (headers)";
      esp_http_client_cleanup(c);
      return nullptr;
    }
    r.status = esp_http_client_get_status_code(c);
    if (r.status >= 301 && r.status <= 308 && r.status != 304) {
      esp_http_client_set_redirection(c);
      esp_http_client_close(c);
      continue;
    }
    break;
  }
  r.transportOk = true;
  return c;
}

}  // namespace

HttpResult get(const char* url, uint32_t timeoutMs, size_t maxResponse) {
  HttpResult r;
  const uint32_t t0 = millis();
  esp_http_client_handle_t c = openGet(url, timeoutMs, r);
  if (!c) return r;
  char chunk[512];
  for (;;) {
    const int n = esp_http_client_read(c, chunk, sizeof(chunk));
    if (n <= 0) break;
    if (r.body.length() + (size_t)n > maxResponse) break;
    r.body.concat(chunk, n);
  }
  r.latencyMs = millis() - t0;
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  return r;
}

HttpResult getLines(const char* url, uint32_t timeoutMs, bool (*onLine)(const char*, void*),
                    void* ctx, size_t maxLine) {
  HttpResult r;
  const uint32_t t0 = millis();
  esp_http_client_handle_t c = openGet(url, timeoutMs, r);
  if (!c) return r;
  char* line = (char*)malloc(maxLine + 1);
  size_t n = 0;
  bool go = line != nullptr && r.status == 200;
  char chunk[512];
  while (go) {
    const int got = esp_http_client_read(c, chunk, sizeof(chunk));
    if (got <= 0) break;
    for (int i = 0; i < got && go; ++i) {
      const char ch = chunk[i];
      if (ch == '\r') continue;
      if (ch == '\n') {
        line[n] = 0;
        go = onLine(line, ctx);
        n = 0;
      } else if (n < maxLine) {
        line[n++] = ch;
      }
    }
  }
  if (go && line && n) {
    line[n] = 0;
    onLine(line, ctx);
  }
  free(line);
  r.latencyMs = millis() - t0;
  esp_http_client_close(c);
  esp_http_client_cleanup(c);
  return r;
}

}  // namespace net
