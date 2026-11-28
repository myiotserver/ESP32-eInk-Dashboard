// Client for the Immich frame service: the host renders the e-ink bitmap, the device only
// downloads it and writes the bytes to the panel. No decode, resize or dithering happens here.
#include "immichFrame.h"

#if IMMICH_FRAME_ENABLED

#include "app.h"
#include "display.h"
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include <cstring>

#if defined(__has_include)
  #if __has_include("include/secrets.h")
    #include "include/secrets.h"
  #endif
#endif

// Fall back to the public URL so the build still works without include/secrets.h.
#ifndef IMMICH_FRAME_URL
  #define IMMICH_FRAME_URL "https://e-ink.vaoi.cloud"
#endif
#ifndef IMMICH_FRAME_LAN_URL
  #define IMMICH_FRAME_LAN_URL ""
#endif
#ifndef IMMICH_FRAME_TOKEN
  #define IMMICH_FRAME_TOKEN ""
#endif

// Certificate bundle embedded by ESP-IDF (CONFIG_MBEDTLS_CERTIFICATE_BUNDLE): the Cloudflare
// chain is verified instead of turning validation off.
extern const uint8_t trustBundleStart[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t trustBundleEnd[] asm("_binary_x509_crt_bundle_end");

static constexpr size_t FRAME_WIDTH  = DashboardPanel::WIDTH;
static constexpr size_t FRAME_HEIGHT = DashboardPanel::HEIGHT;
static constexpr size_t FRAME_BYTES  = FRAME_WIDTH / 8 * FRAME_HEIGHT;
static_assert(FRAME_WIDTH == 800 && FRAME_HEIGHT == 480, "Immich requires an 800x480 panel");

// Static, not on the stack: a 48 KB local would overflow the task stack.
static uint8_t frameBuffer[FRAME_BYTES];

RTC_DATA_ATTR static time_t immichLastFrameAt = 0;   // last successfully shown photo
RTC_DATA_ATTR static time_t immichRetryAt = 0;       // earliest retry after a failure
RTC_DATA_ATTR static uint8_t immichLastSha[32] = {};
RTC_DATA_ATTR static uint8_t immichShaValid = 0;

enum class FetchStatus : uint8_t { NotSent, Retry, Rejected, Ready };
static constexpr unsigned long HTTP_TIMEOUT_MS = 20000;

static size_t readFrameBody(NetworkClient& stream, size_t length) {
  const unsigned long started = millis();
  size_t received = 0;
  while (received < length && millis() - started < HTTP_TIMEOUT_MS) {
    // On ESP32 TLS, readBytes() can stop between records: read() returns -1 when none is ready.
    const int available = stream.available();
    if (available > 0) {
      const size_t remaining = length - received;
      const size_t chunk = size_t(available) < remaining ? size_t(available) : remaining;
      const size_t count = stream.readBytes(frameBuffer + received, chunk);
      if (count > 0) {
        received += count;
        continue;
      }
    }
    if (!stream.connected()) break;
    delay(2);
  }
  return received;
}

static bool sha256OfFrame(uint8_t out[32]) {
  return mbedtls_sha256(frameBuffer, FRAME_BYTES, out, 0) == 0;
}

static FetchStatus requestFrame(const char* baseUrl, const char* endpoint, uint8_t sha[32]) {
  const bool tls = strncmp(baseUrl, "https://", 8) == 0;
  if (!tls && strcmp(baseUrl, "http://192.168.21.72:3571") != 0) return FetchStatus::Rejected;
  String url(baseUrl);
  if (!url.endsWith("/")) url += '/';
  url += endpoint;

  WiFiClientSecure secureClient;
  WiFiClient plainClient;
  NetworkClient* client = &plainClient;
  if (tls) {
#ifdef DEV_INSECURE_TLS
    secureClient.setInsecure();
#else
    const size_t bundleSize = reinterpret_cast<uintptr_t>(trustBundleEnd) -
                              reinterpret_cast<uintptr_t>(trustBundleStart);
    secureClient.setCACertBundle(trustBundleStart, bundleSize);
#endif
    secureClient.setHandshakeTimeout(20);
    client = &secureClient;
  }

  HTTPClient http;
  http.useHTTP10(true);
  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.setUserAgent("eink-frame/1.0");
  const char* keys[] = {"Content-Length", "Content-Type", "Content-Encoding", "Transfer-Encoding",
                        "X-Frame-Bits", "X-Frame-Width", "X-Frame-Height", "X-Frame-Sha256"};
  http.collectHeaders(keys, sizeof(keys) / sizeof(keys[0]));
  if (!http.begin(*client, url)) return FetchStatus::Rejected;
  http.addHeader("X-Auth-Token", IMMICH_FRAME_TOKEN);
  http.addHeader("Accept-Encoding", "identity");

  const unsigned long started = millis();
  const int code = http.GET();
  if (code != 200) {
    Serial.printf("[Immich] HTTP %d bytes=0 ms=%lu\n", code, millis() - started);
    if (code == HTTPC_ERROR_CONNECTION_REFUSED) return FetchStatus::NotSent;
    return (code < 0 || code >= 500 || code == 408 || code == 429) ? FetchStatus::Retry
                                                                  : FetchStatus::Rejected;
  }

  // Check the declared format before trusting the length or reading into the buffer.
  const int length = http.getSize();
  const String encoding = http.header("Content-Encoding");
  if (http.header("X-Frame-Bits") != "1" || http.header("X-Frame-Width") != String(FRAME_WIDTH) ||
      http.header("X-Frame-Height") != String(FRAME_HEIGHT) ||
      http.header("Content-Length") != String(FRAME_BYTES) || length != int(FRAME_BYTES) ||
      !http.header("Content-Type").equalsIgnoreCase("application/octet-stream") ||
      (encoding.length() && !encoding.equalsIgnoreCase("identity")) || http.hasHeader("Transfer-Encoding")) {
    Serial.printf("[Immich] HTTP 200 bytes=0 invalid frame headers ms=%lu\n", millis() - started);
    return FetchStatus::Retry;
  }

  NetworkClient* stream = http.getStreamPtr();
  const size_t received = stream ? readFrameBody(*stream, size_t(length)) : 0;
  if (received != size_t(length) || !sha256OfFrame(sha)) {
    Serial.printf("[Immich] HTTP 200 bytes=%u/%u incomplete or unreadable frame ms=%lu\n",
                  unsigned(received), unsigned(length), millis() - started);
    return FetchStatus::Retry;
  }

  char hex[65];
  for (unsigned i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", sha[i]);
  if (http.hasHeader("X-Frame-Sha256") && !http.header("X-Frame-Sha256").equalsIgnoreCase(hex)) {
    Serial.printf("[Immich] HTTP 200 bytes=%u SHA mismatch ms=%lu\n", unsigned(received), millis() - started);
    return FetchStatus::Retry;
  }
  Serial.printf("[Immich] HTTP 200 bytes=%u sha=%.8s ms=%lu\n", unsigned(received), hex, millis() - started);
  return FetchStatus::Ready;
}

bool immichFrameDue() {
  const time_t now = time(nullptr);
  // Without a plausible clock the hourly schedule is meaningless; skip and try next wake.
  if (now < 1700000000) return false;
  if (immichRetryAt && now < immichRetryAt) return false;
  // First run after a flash / power loss: show a photo right away so it can be verified.
  if (immichLastFrameAt == 0) return true;
  return now - immichLastFrameAt >= (time_t)IMMICH_FRAME_INTERVAL_MIN * 60;
}

bool immichShowNextFrame(bool photoOnScreen) {
  uint8_t sha[32];
  FetchStatus status = FetchStatus::Rejected;
  if (strncmp(IMMICH_FRAME_URL, "https://", 8) == 0) {
    bool advance = true;
    for (int attempt = 0; attempt < 3; ++attempt) {
      const char* base = attempt == 2 && IMMICH_FRAME_LAN_URL[0] ? IMMICH_FRAME_LAN_URL : IMMICH_FRAME_URL;
      status = requestFrame(base, advance ? "next.bin" : "frame.bin", sha);
      if (status != FetchStatus::Retry && status != FetchStatus::NotSent) break;
      // A lost response may have advanced the slideshow; only advance if no request was sent.
      if (status == FetchStatus::Retry) advance = false;
      if (attempt < 2) delay(2000UL << attempt);
    }
  }
  const time_t now = time(nullptr);
  if (status != FetchStatus::Ready) {
    DBG("[Immich] no valid frame; returning to the dashboard");
    immichRetryAt = now + time_t(IMMICH_FRAME_RETRY_MIN) * 60;
    return false;
  }

  immichLastFrameAt = now;
  immichRetryAt = 0;
  if (immichShaValid && memcmp(sha, immichLastSha, sizeof(sha)) == 0) {
    DBG("[Immich] same frame as last time; skipping refresh");
    return photoOnScreen;
  }

  initDisplay(true);
  display.writeImage(frameBuffer, 0, 0, FRAME_WIDTH, FRAME_HEIGHT);
  // display(false) would overwrite the uploaded bytes with the GFX buffer.
  display.epd2.refresh(false);
  while (isPinAssigned(activePins.epdBusy) && digitalRead(activePins.epdBusy) == LOW) delay(10);
  memcpy(immichLastSha, sha, sizeof(sha));
  immichShaValid = 1;
  return true;
}

#endif  // IMMICH_FRAME_ENABLED
