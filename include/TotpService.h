#pragma once

#include <Arduino.h>

namespace drp {

class TotpService {
 public:
  bool syncTime(const char* ssid, const char* password);
  bool setUnixTime(uint32_t epoch);
  bool isTimeValid() const;
  uint32_t unixTime() const;
  uint8_t secondsRemaining() const;
  bool getCode(const char* base32Secret, char outCode[8]);

 private:
  uint32_t baseEpoch_ = 0;
  uint32_t baseMillis_ = 0;
  bool manualTimeValid_ = false;
};

}  // namespace drp
