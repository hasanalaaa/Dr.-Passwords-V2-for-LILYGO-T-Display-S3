#pragma once

#include <Arduino.h>
#include <vector>
#include "Config.h"

namespace drp {

enum class CsvImportKind : uint8_t {
  Auto = 0,
  Chrome = 1,
  Apple = 2,
  OnePassword = 3,
  Bitwarden = 4,
  Generic = 5
};

struct CsvImportReport {
  std::vector<VaultEntry> entries;
  size_t parsedRows = 0;
  size_t skippedRows = 0;
  String detectedFormat;
};

bool parseImportedCsv(const String& csvText, CsvImportKind kind, CsvImportReport& report, String& errorOut);
const char* csvImportKindLabel(CsvImportKind kind);

}  // namespace drp
