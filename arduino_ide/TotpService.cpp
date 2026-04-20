#include "TotpService.h"

#include <WiFi.h>
#include <time.h>

#include <mbedtls/md.h>

#include "Config.h"

namespace drp {

static int base32Value(char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a';
  if (c >= '2' && c <= '7') return c - '2' + 26;
  return -1;
}

static size_t decodeBase32(const char* input, uint8_t* output, size_t maxOutputLen) {
  int buffer = 0;
  int bitsLeft = 0;
  size_t outLen = 0;
  while (*input) {
    char c = *input++;
    if (c == ' ' || c == '=' || c == '-') continue;
    int val = base32Value(c);
    if (val < 0) continue;
    buffer = (buffer << 5) | val;
    bitsLeft += 5;
    if (bitsLeft >= 8) {
      bitsLeft -= 8;
      if (outLen >= maxOutputLen) return 0;
      output[outLen++] = (buffer >> bitsLeft) & 0xFF;
    }
  }
  return outLen;
}

bool TotpService::setUnixTime(uint32_t epoch) {
  if (epoch < 1700000000UL) return false;
  baseEpoch_ = epoch;
  baseMillis_ = millis();
  manualTimeValid_ = true;
  return true;
}

bool TotpService::syncTime(const char* ssid, const char* password) {
  if (!ssid || !ssid[0]) return false;
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(true);
  delay(100);
  WiFi.begin(ssid, password ? password : "");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(200);
  }
  if (WiFi.status() != WL_CONNECTED) return false;
  configTime(kGmtOffsetSec, kDaylightOffsetSec, kNtp1, kNtp2);
  start = millis();
  struct tm info;
  while (millis() - start < 15000) {
    if (getLocalTime(&info, 200)) {
      time_t now = 0;
      time(&now);
      if (now > 1700000000) setUnixTime(static_cast<uint32_t>(now));
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      return true;
    }
    delay(50);
  }
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  return false;
}

bool TotpService::isTimeValid() const {
  if (manualTimeValid_) return unixTime() > 1700000000UL;
  time_t now = 0;
  time(&now);
  return now > 1700000000;
}

uint32_t TotpService::unixTime() const {
  if (manualTimeValid_) return baseEpoch_ + ((millis() - baseMillis_) / 1000UL);
  time_t now = 0;
  time(&now);
  return static_cast<uint32_t>(now);
}

uint8_t TotpService::secondsRemaining() const {
  uint32_t now = unixTime();
  if (now == 0) return 0;
  uint8_t remaining = kTotpPeriodSec - (now % kTotpPeriodSec);
  return remaining == 0 ? kTotpPeriodSec : remaining;
}

bool TotpService::getCode(const char* base32Secret, char outCode[8]) {
  if (!base32Secret || !base32Secret[0] || !isTimeValid()) return false;

  uint8_t secret[64];
  size_t secretLen = decodeBase32(base32Secret, secret, sizeof(secret));
  if (secretLen == 0) return false;

  uint64_t counter = unixTime() / kTotpPeriodSec;
  uint8_t msg[8];
  for (int i = 7; i >= 0; --i) {
    msg[i] = counter & 0xFF;
    counter >>= 8;
  }

  const mbedtls_md_info_t* md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA1);
  if (!md) return false;
  uint8_t hmac[20];
  if (mbedtls_md_hmac(md, secret, secretLen, msg, sizeof(msg), hmac) != 0) return false;

  int offset = hmac[19] & 0x0F;
  uint32_t binary = ((hmac[offset] & 0x7F) << 24) |
                    ((hmac[offset + 1] & 0xFF) << 16) |
                    ((hmac[offset + 2] & 0xFF) << 8) |
                    (hmac[offset + 3] & 0xFF);
  uint32_t otp = binary % 1000000;
  snprintf(outCode, 8, "%06lu", static_cast<unsigned long>(otp));
  return true;
}

}  // namespace drp
