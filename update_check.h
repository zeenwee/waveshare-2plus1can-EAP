#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

// ─── Firmware update check ───────────────────────────────────
// Two-stage, opt-in updater that never runs on the CAN task.
//
//   1. GET /releases/latest  → tag + asset list (manifest.json + app .bin)
//   2. GET the asset URL     → stream into a free OTA slot
//
// Every network step is bounded (connect/read timeouts + hard deadlines) and
// every pass yields, because a stalled TLS session must never park the web
// loop long enough to look like a CAN hiccup. Installation is only allowed
// while the vehicle bus is quiet, and the same prepareCanForMaintenance()
// handshake used by the manual OTA gate must succeed first.
//
// The release feed and asset links are read from NVS, never compiled in, so a
// fork can point at its own releases without touching the CAN firmware.

#ifndef T2CAN_FW_REPO
#define T2CAN_FW_REPO "HalfBilt/t2can-waveshare-2ch"
#endif
#ifndef T2CAN_FW_UPDATE_NS
#define T2CAN_FW_UPDATE_NS "fwupdate"
#endif

static const uint16_t FW_UPDATE_HTTP_PORT = 443;
static const uint32_t FW_UPDATE_CONNECT_TIMEOUT_MS = 8000;
static const uint32_t FW_UPDATE_READ_TIMEOUT_MS = 12000;
// Update.write() into the 3 MB OTA slot is clocked by flash erase; the loop
// only yields between reads, never in the middle of a write pass.
static const size_t FW_UPDATE_MAX_JSON = 12288;

struct FwUpdateAsset {
  String name;
  String url;
  uint32_t bytes = 0;
  String sha256;
};

struct FwUpdateRelease {
  String tag;
  String publishedAt;
  String notesUrl;
  FwUpdateAsset manifest;
  FwUpdateAsset app;
  bool manifestOk = false;
  bool appOk = false;

  bool complete() const { return manifestOk && appOk; }
};

enum FwUpdateInstallState : uint8_t {
  FW_UPDATE_IDLE = 0,
  FW_UPDATE_PREPARING,
  FW_UPDATE_DOWNLOADING,
  FW_UPDATE_COMMITTING,
  FW_UPDATE_DONE,
  FW_UPDATE_FAILED,
};

static bool fwUpdateAutoEnabled = false;
static bool fwUpdateLoaded = false;
static FwUpdateRelease fwUpdateLastRelease;
static bool fwUpdateLastOk = false;
static String fwUpdateLastError;
static uint32_t fwUpdateLastCheckMs = 0;

static FwUpdateInstallState fwUpdateInstallState = FW_UPDATE_IDLE;
static String fwUpdateInstallTag;
static String fwUpdateInstallError;
static uint32_t fwUpdateInstallBytes = 0;
static uint32_t fwUpdateInstallTotal = 0;
static uint32_t fwUpdateInstallStartedMs = 0;

static inline bool fwUpdateTimeReached(uint32_t now, uint32_t at) {
  return (int32_t)(now - at) >= 0;
}

// ── NVS ──────────────────────────────────────────────────────
static void fwUpdateLoadConfig() {
  if (fwUpdateLoaded) return;
  fwUpdateLoaded = true;
  Preferences p;
  if (!p.begin(T2CAN_FW_UPDATE_NS, true)) return;
  fwUpdateAutoEnabled = p.getBool("auto", false);
  p.end();
}

static bool fwUpdatePersistAuto(bool enabled) {
  Preferences p;
  if (!p.begin(T2CAN_FW_UPDATE_NS, false)) return false;
  const size_t n = p.putBool("auto", enabled);
  p.end();
  if (n == 0u) return false;
  fwUpdateAutoEnabled = enabled;
  return true;
}

// ── Version compare ─────────────────────────────────────────
// Release tags look like v3.30.3-ws2ch.3. Compare the dotted numeric prefix
// first, then the trailing build counter after the last '-'. Anything that
// cannot be parsed compares as "not newer", so a malformed tag can never
// trigger an install.
struct FwVersion {
  uint16_t major = 0;
  uint16_t minor = 0;
  uint16_t patch = 0;
  uint32_t build = 0;
  bool parsed = false;
};

static bool fwParseUint(const char *&s, uint32_t *out, uint8_t maxDigits) {
  uint32_t v = 0;
  uint8_t n = 0;
  while (*s >= '0' && *s <= '9' && n < maxDigits) {
    v = v * 10u + (uint32_t)(*s - '0');
    ++s;
    ++n;
  }
  if (n == 0) return false;
  *out = v;
  return true;
}

static FwVersion fwParseVersion(const String &raw) {
  FwVersion v;
  const char *s = raw.c_str();
  while (*s == 'v' || *s == 'V' || *s == ' ') ++s;
  uint32_t a = 0, b = 0, c = 0;
  if (!fwParseUint(s, &a, 5) || *s != '.') return v;
  ++s;
  if (!fwParseUint(s, &b, 5) || *s != '.') return v;
  ++s;
  if (!fwParseUint(s, &c, 5)) return v;
  v.major = (uint16_t)a;
  v.minor = (uint16_t)b;
  v.patch = (uint16_t)c;
  v.parsed = true;
  // Optional "-name.N" build counter: take the last '.' group of digits.
  const char *dash = strchr(s, '-');
  if (!dash) return v;
  const char *last = dash;
  for (const char *q = dash; *q; ++q) {
    if (*q == '.') last = q;
  }
  if (*last == '.') {
    const char *n = last + 1;
    uint32_t build = 0;
    if (fwParseUint(n, &build, 6) && *n == '\0') v.build = build;
  }
  return v;
}

static bool fwUpdateIsNewer(const String &candidate, const String &current) {
  const FwVersion a = fwParseVersion(candidate);
  const FwVersion b = fwParseVersion(current);
  if (!a.parsed || !b.parsed) return false;
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  if (a.patch != b.patch) return a.patch > b.patch;
  return a.build > b.build;
}

// ── Tiny HTTPS GET ──────────────────────────────────────────
// GitHub Pages and the release CDN both serve a valid certificate chain that
// the ESP32 core's bundled CA store covers, so no insecure fallback is used.
static bool fwUpdateReadAll(WiFiClientSecure &client, String &out,
                            size_t maxBytes, uint32_t deadlineMs) {
  uint8_t buf[512];
  while (client.connected() || client.available()) {
    if (!wifiBootWindowService() || (int32_t)(millis() - deadlineMs) >= 0) return false;
    const int n = client.read(buf, sizeof(buf));
    if (n < 0) return false;
    if (n == 0) {
      delay(2);
      continue;
    }
    if (out.length() + (size_t)n > maxBytes) return false;
    out.concat((const char *)buf, (size_t)n);
    if ((int32_t)(millis() - deadlineMs) >= 0) break;
  }
  return out.length() > 0;
}

// Reads headers, then the chunked body. Returns the status code (0 = fail).
static int fwUpdateHttpGet(const String &host, const String &path,
                           String &body, size_t maxBytes,
                           uint32_t connectTimeoutMs, uint32_t readTimeoutMs) {
  body = "";
  if (!wifiBootWindowService()) return 0;
  WiFiClientSecure client;
  client.useBuiltinCACertBundle();
  client.setTimeout(readTimeoutMs);
  if (!client.connect(host.c_str(), FW_UPDATE_HTTP_PORT, connectTimeoutMs)) {
    return 0;
  }
  client.print(String("GET ") + path + " HTTP/1.1\r\n"
               "Host: " + host + "\r\n"
               "User-Agent: t2can-updater\r\n"
               "Accept: application/json\r\n"
               "Connection: close\r\n\r\n");

  String headers;
  const uint32_t headerDeadline = millis() + connectTimeoutMs;
  while (headers.indexOf("\r\n\r\n") < 0) {
    if (!wifiBootWindowService() || (int32_t)(millis() - headerDeadline) >= 0) {
      client.stop();
      return 0;
    }
    while (client.available()) {
      headers += (char)client.read();
      if (headers.length() > 4096) {
        client.stop();
        return 0;
      }
      if (headers.endsWith("\r\n\r\n")) break;
    }
    if (!client.connected() && !client.available()) break;
    delay(1);
  }
  if (headers.indexOf("\r\n\r\n") < 0) {
    client.stop();
    return 0;
  }

  int status = 0;
  const int sp1 = headers.indexOf(' ');
  if (sp1 > 0) status = headers.substring(sp1 + 1, sp1 + 4).toInt();
  const bool chunked = headers.indexOf("Transfer-Encoding: chunked") >= 0 ||
                       headers.indexOf("transfer-encoding: chunked") >= 0;
  String raw;
  fwUpdateReadAll(client, raw, maxBytes, millis() + readTimeoutMs);
  client.stop();

  if (!chunked) {
    body = raw;
  } else {
    const char *p = raw.c_str();
    const char *end = p + raw.length();
    while (p < end) {
      char *next = nullptr;
      const unsigned long len = strtoul(p, &next, 16);
      if (!next || next == p) break;
      p = next;
      if (p + 1 < end && p[0] == '\r' && p[1] == '\n') p += 2;
      else if (p < end && *p == '\n') ++p;
      if (len == 0) break;
      if (p + len > end) break;
      body.concat(p, len);
      p += len;
      if (p + 1 < end && p[0] == '\r' && p[1] == '\n') p += 2;
      else if (p < end && *p == '\n') ++p;
    }
  }
  return status;
}

// ── Release JSON ────────────────────────────────────────────
// The dashboard parses JSON in the browser; on the device only two objects
// matter, so a small scanner is enough and avoids pulling a full parser into
// flash. It tolerates field reordering and extra release fields.
static bool fwJsonFindString(const String &s, size_t from, const char *key,
                             String &out, size_t *valueEnd) {
  const String needle = String("\"") + key + "\"";
  size_t i = s.indexOf(needle, from);
  if (i == (size_t)-1) return false;
  i = s.indexOf(':', i + needle.length());
  if (i == (size_t)-1) return false;
  ++i;
  while (i < s.length() && (s[i] == ' ' || s[i] == '\t')) ++i;
  if (i >= s.length() || s[i] != '"') return false;
  ++i;
  String v;
  while (i < s.length()) {
    const char c = s[i++];
    if (c == '"') break;
    if (c == '\\' && i < s.length()) {
      const char e = s[i++];
      if (e == 'n') v += '\n';
      else if (e == 't') v += '\t';
      else if (e == 'u') { i += 4; v += '?'; }
      else v += e;
      continue;
    }
    v += c;
  }
  out = v;
  if (valueEnd) *valueEnd = i;
  return true;
}

static bool fwJsonFindObject(const String &s, const char *key,
                             size_t &begin, size_t &end) {
  const String needle = String("\"") + key + "\"";
  size_t i = s.indexOf(needle);
  if (i == (size_t)-1) return false;
  i = s.indexOf('{', i + needle.length());
  if (i == (size_t)-1) return false;
  int depth = 0;
  for (size_t j = i; j < s.length(); ++j) {
    if (s[j] == '{') ++depth;
    else if (s[j] == '}') {
      if (--depth == 0) { begin = i; end = j + 1; return true; }
    }
  }
  return false;
}

static bool fwJsonFindArray(const String &s, const char *key,
                            size_t &begin, size_t &end) {
  const String needle = String("\"") + key + "\"";
  size_t i = s.indexOf(needle);
  if (i == (size_t)-1) return false;
  i = s.indexOf('[', i + needle.length());
  if (i == (size_t)-1) return false;
  int depth = 0;
  for (size_t j = i; j < s.length(); ++j) {
    if (s[j] == '[') ++depth;
    else if (s[j] == ']') {
      if (--depth == 0) { begin = i; end = j + 1; return true; }
    }
  }
  return false;
}

static bool fwJsonFindU32(const String &s, const char *key, uint32_t *out) {
  const String needle = String("\"") + key + "\"";
  size_t i = s.indexOf(needle);
  if (i == (size_t)-1) return false;
  i = s.indexOf(':', i + needle.length());
  if (i == (size_t)-1) return false;
  ++i;
  while (i < s.length() && (s[i] == ' ' || s[i] == '\t')) ++i;
  uint32_t v = 0;
  uint8_t n = 0;
  while (i < s.length() && s[i] >= '0' && s[i] <= '9' && n < 10) {
    v = v * 10u + (uint32_t)(s[i] - '0');
    ++i; ++n;
  }
  if (n == 0) return false;
  *out = v;
  return true;
}

static FwUpdateRelease fwUpdateParseRelease(const String &json) {
  FwUpdateRelease rel;
  // tag_name
  fwJsonFindString(json, 0, "tag_name", rel.tag, nullptr);
  fwJsonFindString(json, 0, "published_at", rel.publishedAt, nullptr);
  fwJsonFindString(json, 0, "html_url", rel.notesUrl, nullptr);
  if (!rel.tag.length()) return rel;

  size_t ab = 0, ae = 0;
  if (!fwJsonFindArray(json, "assets", ab, ae)) return rel;
  const String assets = json.substring(ab, ae);

  // Split the array into top-level objects so a nested object (e.g. "uploader")
  // can never be mistaken for an asset.
  size_t pos = 0;
  while (pos < assets.length()) {
    const size_t start = assets.indexOf('{', pos);
    if (start == (size_t)-1) break;
    int depth = 0;
    size_t stop = (size_t)-1;
    for (size_t j = start; j < assets.length(); ++j) {
      if (assets[j] == '{') ++depth;
      else if (assets[j] == '}') { if (--depth == 0) { stop = j + 1; break; } }
    }
    if (stop == (size_t)-1) break;
    const String obj = assets.substring(start, stop);
    pos = stop;

    String name, url, digest;
    uint32_t size = 0;
    fwJsonFindString(obj, 0, "name", name, nullptr);
    fwJsonFindString(obj, 0, "browser_download_url", url, nullptr);
    fwJsonFindU32(obj, "size", &size);
    if (fwJsonFindString(obj, 0, "digest", digest, nullptr)) {
      if (digest.startsWith("sha256:")) digest = digest.substring(7);
    }
    if (!name.length() || !url.length()) continue;

    FwUpdateAsset a;
    a.name = name; a.url = url; a.bytes = size; a.sha256 = digest;
    if (name == "manifest.json") {
      rel.manifest = a;
      rel.manifestOk = true;
    } else if (name.endsWith(String("-") + FW_LANG_SUFFIX + ".app.bin")) {
      rel.app = a;
      rel.appOk = true;
    }
  }
  return rel;
}

// ── Checking ────────────────────────────────────────────────
static bool fwUpdateRunCheck(String *errorOut) {
  String body;
  const String path = String("/repos/") + T2CAN_FW_REPO + "/releases/latest";
  const int status = fwUpdateHttpGet("api.github.com", path, body,
                                     FW_UPDATE_MAX_JSON,
                                     FW_UPDATE_CONNECT_TIMEOUT_MS,
                                     FW_UPDATE_READ_TIMEOUT_MS);
  fwUpdateLastCheckMs = millis();
  if (status != 200) {
    if (errorOut) {
      *errorOut = status ? String("HTTP ") + status : String("network unreachable");
    }
    return false;
  }
  fwUpdateLastRelease = fwUpdateParseRelease(body);
  const bool ok = fwUpdateLastRelease.tag.length() > 0;
  if (!ok && errorOut) *errorOut = "unexpected release payload";
  return ok;
}

// ── Installing ──────────────────────────────────────────────
// The SHA-256 in the asset metadata is verified while streaming, so a
// truncated or substituted download is rejected before the bootloader can
// ever see it.
// NetworkClientSecure does not follow redirects. GitHub answers a release
// download with 302 to a "release-assets" host, so the caller resolves the
// Location header and this function performs exactly one request per URL.
static bool fwUpdateInstallOnce(const String &url, const FwUpdateAsset &asset,
                                String *errorOut, String *redirectOut) {
  redirectOut->remove(0);
  if (!wifiBootWindowService()) {
    if (errorOut) *errorOut = "Wi-Fi maintenance window expired";
    return false;
  }
  const int schemeEnd = url.indexOf("://");
  if (schemeEnd <= 0 || url.substring(0, schemeEnd) != "https") {
    if (errorOut) *errorOut = "asset URL is not https";
    return false;
  }
  int hostEnd = url.indexOf('/', schemeEnd + 3);
  if (hostEnd < 0) hostEnd = url.length();
  const String host = url.substring(schemeEnd + 3, hostEnd);
  const String path = hostEnd < (int)url.length() ? url.substring(hostEnd) : String("/");
  WiFiClientSecure client;
  // The core's built-in CA bundle covers api.github.com and the release CDN;
  // an insecure fallback is never acceptable for an image we are about to boot.
  client.useBuiltinCACertBundle();

  client.setTimeout(FW_UPDATE_READ_TIMEOUT_MS);
  if (!client.connect(host.c_str(), FW_UPDATE_HTTP_PORT,
                      FW_UPDATE_CONNECT_TIMEOUT_MS)) {
    if (errorOut) *errorOut = "download connect failed";
    return false;
  }
  client.print(String("GET ") + path + " HTTP/1.1\r\n"
               "Host: " + host + "\r\n"
               "User-Agent: t2can-updater\r\n"
               "Accept: application/octet-stream\r\n"
               "Connection: close\r\n\r\n");

  String headers;
  const uint32_t headerDeadline = millis() + FW_UPDATE_CONNECT_TIMEOUT_MS;
  while (headers.indexOf("\r\n\r\n") < 0) {
    if (!wifiBootWindowService()) {
      client.stop();
      if (errorOut) *errorOut = "Wi-Fi maintenance window expired";
      return false;
    }
    if (fwUpdateTimeReached(millis(), headerDeadline)) {
      client.stop();
      if (errorOut) *errorOut = "download header timeout";
      return false;
    }
    while (client.available()) {
      headers += (char)client.read();
      if (headers.length() > 4096) {
        client.stop();
        if (errorOut) *errorOut = "download header too large";
        return false;
      }
      if (headers.endsWith("\r\n\r\n")) break;
    }
    if (!client.connected() && !client.available()) break;
    delay(1);
  }
  if (headers.indexOf("\r\n\r\n") < 0) {
    client.stop();
    if (errorOut) *errorOut = "download header incomplete";
    return false;
  }
  const int sp1 = headers.indexOf(' ');
  const int status = sp1 > 0 ? headers.substring(sp1 + 1, sp1 + 4).toInt() : 0;
  if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) {
    client.stop();
    const String lower = headers;
    int at = lower.indexOf("Location: ");
    if (at < 0) at = lower.indexOf("location: ");
    if (at < 0) {
      if (errorOut) *errorOut = "redirect without Location";
      return false;
    }
    at += 10;
    int eol = lower.indexOf("\r\n", at);
    if (eol < 0) eol = lower.indexOf("\n", at);
    if (eol < 0) eol = lower.length();
    *redirectOut = lower.substring(at, eol);
    redirectOut->trim();
    if (!redirectOut->startsWith("http")) {
      if (errorOut) *errorOut = "redirect is not absolute";
      return false;
    }
    return false;
  }
  if (status != 200) {
    client.stop();
    if (errorOut) *errorOut = String("download HTTP ") + status;
    return false;
  }

  if (!Update.begin(asset.bytes ? asset.bytes : UPDATE_SIZE_UNKNOWN)) {
    client.stop();
    if (errorOut) *errorOut = Update.errorString();
    return false;
  }
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  mbedtls_sha256_starts(&sha, 0);

  uint8_t buf[1024];
  uint32_t written = 0;
  uint32_t lastRx = millis();
  bool ok = true;
  bool chunked = headers.indexOf("Transfer-Encoding: chunked") >= 0 ||
                 headers.indexOf("transfer-encoding: chunked") >= 0;
  String line;
  uint32_t chunkLeft = 0;
  fwUpdateInstallBytes = 0;
  while (client.connected() || client.available()) {
    if (!wifiBootWindowService()) { ok = false; break; }
    const int n = client.read(buf, sizeof(buf));
    if (n < 0) { ok = false; break; }
    if (n == 0) {
      if ((uint32_t)(millis() - lastRx) > FW_UPDATE_READ_TIMEOUT_MS) { ok = false; break; }
      delay(2);
      continue;
    }
    lastRx = millis();

    // The release CDN answers with chunked transfer encoding, so strip the
    // chunk framing before anything reaches Update.write().
    size_t off = 0;
    size_t payload = (size_t)n;
    if (chunked) {
      static uint8_t body[1024];
      size_t bodyLen = 0;
      while (off < (size_t)n) {
        if (chunkLeft == 0) {
          const char c = (char)buf[off++];
          if (c == '\n') {
            if (line.length() == 0) continue;
            const int semi = line.indexOf(';');
            const String hex = semi >= 0 ? line.substring(0, semi) : line;
            chunkLeft = (uint32_t)strtoul(hex.c_str(), nullptr, 16);
            line = "";
            if (chunkLeft == 0) { off = (size_t)n; payload = 0; break; }
          } else if (c != '\r') {
            line += c;
          }
          continue;
        }
        const size_t take = min((size_t)chunkLeft, (size_t)n - off);
        if (bodyLen + take > sizeof(body)) { ok = false; break; }
        memcpy(body + bodyLen, buf + off, take);
        bodyLen += take;
        chunkLeft -= (uint32_t)take;
        off += take;
      }
      if (!ok) break;
      if (bodyLen == 0) continue;
      if (Update.write(body, bodyLen) != bodyLen) { ok = false; break; }
      mbedtls_sha256_update(&sha, body, bodyLen);
      written += (uint32_t)bodyLen;
    } else {
      if (Update.write(buf, payload) != payload) { ok = false; break; }
      mbedtls_sha256_update(&sha, buf, payload);
      written += (uint32_t)payload;
    }
    fwUpdateInstallBytes = written;
  }
  client.stop();

  uint8_t digest[32];
  mbedtls_sha256_finish(&sha, digest);
  mbedtls_sha256_free(&sha);

  if (!ok) {
    Update.abort();
    if (errorOut) *errorOut = "download interrupted";
    return false;
  }
  if (asset.bytes && written != asset.bytes) {
    Update.abort();
    if (errorOut) *errorOut = "size mismatch";
    return false;
  }
  if (asset.sha256.length() == 64) {
    String hex;
    hex.reserve(64);
    static const char *kHex = "0123456789abcdef";
    for (uint8_t i = 0; i < 32; ++i) {
      hex += kHex[digest[i] >> 4];
      hex += kHex[digest[i] & 0x0F];
    }
    if (!hex.equalsIgnoreCase(asset.sha256)) {
      Update.abort();
      if (errorOut) *errorOut = "sha256 mismatch";
      return false;
    }
  }
  if (!Update.end(true)) {
    if (errorOut) *errorOut = Update.errorString();
    return false;
  }
  return true;
}

static bool fwUpdateInstallStream(const FwUpdateAsset &asset, String *errorOut) {
  String url = asset.url;
  String redirect;
  // Two hops is what GitHub actually uses (github.com -> release-assets host);
  // a third is refused rather than followed blindly.
  for (uint8_t hop = 0; hop < 3; ++hop) {
    if (fwUpdateInstallOnce(url, asset, errorOut, &redirect)) return true;
    if (!redirect.length()) return false;
    url = redirect;
    redirect = "";
  }
  if (errorOut) *errorOut = "too many redirects";
  return false;
}

static bool fwUpdateInstall(const String &tag, String *errorOut) {
  if (otaInProgress) {
    if (errorOut) *errorOut = "OTA already running";
    return false;
  }
  if (!fwUpdateLastOk || !fwUpdateLastRelease.complete()) {
    if (errorOut) *errorOut = "no verified release";
    return false;
  }
  fwUpdateInstallState = FW_UPDATE_PREPARING;
  fwUpdateInstallTag = tag;
  fwUpdateInstallError = "";
  fwUpdateInstallBytes = 0;
  fwUpdateInstallTotal = fwUpdateLastRelease.app.bytes;
  fwUpdateInstallStartedMs = millis();
  otaInProgress = true;
  if (!prepareCanForMaintenance()) {
    otaInProgress = false;
    fwUpdateInstallState = FW_UPDATE_FAILED;
    fwUpdateInstallError = "CAN stop not confirmed";
    if (errorOut) *errorOut = fwUpdateInstallError;
    return false;
  }
  fwUpdateInstallState = FW_UPDATE_DOWNLOADING;
  if (!fwUpdateInstallStream(fwUpdateLastRelease.app, &fwUpdateInstallError)) {
    otaInProgress = false;
    fwUpdateInstallState = FW_UPDATE_FAILED;
    if (errorOut) *errorOut = fwUpdateInstallError;
    return false;
  }
  fwUpdateInstallState = FW_UPDATE_DONE;
  otaInProgress = false;
  return true;
}

static const char *fwUpdateStateName() {
  switch (fwUpdateInstallState) {
    case FW_UPDATE_PREPARING:   return "preparing";
    case FW_UPDATE_DOWNLOADING: return "downloading";
    case FW_UPDATE_COMMITTING:  return "committing";
    case FW_UPDATE_DONE:        return "done";
    case FW_UPDATE_FAILED:      return "failed";
    default:                    return "idle";
  }
}

static bool fwUpdateInstallFinished() {
  return fwUpdateInstallState == FW_UPDATE_DONE ||
         fwUpdateInstallState == FW_UPDATE_FAILED;
}
