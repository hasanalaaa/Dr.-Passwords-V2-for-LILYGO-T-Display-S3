#include "ImportParsers.h"

#include <ctype.h>
#include <vector>

namespace drp {
namespace {

using Row = std::vector<String>;

String trimCopy(String s) {
  s.trim();
  return s;
}

String normalizeHeader(const String& raw) {
  String out;
  out.reserve(raw.length());
  for (size_t i = 0; i < raw.length(); ++i) {
    char c = raw[i];
    if (isalnum(static_cast<unsigned char>(c))) out += static_cast<char>(tolower(c));
  }
  return out;
}

bool hasAny(const String& header, const std::initializer_list<const char*> patterns) {
  for (const char* p : patterns) {
    if (header == p) return true;
  }
  return false;
}

String extractField(const Row& row, int idx) {
  if (idx < 0 || static_cast<size_t>(idx) >= row.size()) return String();
  return trimCopy(row[idx]);
}

String hostnameFromUrl(String url) {
  url.trim();
  if (url.isEmpty()) return String();
  url.replace("https://", "");
  url.replace("http://", "");
  int slash = url.indexOf('/');
  if (slash >= 0) url = url.substring(0, slash);
  if (url.startsWith("www.")) url.remove(0, 4);
  return url;
}

String queryValue(const String& text, const String& key) {
  int start = text.indexOf(key + "=");
  if (start < 0) return String();
  start += key.length() + 1;
  int end = text.indexOf('&', start);
  String value = end < 0 ? text.substring(start) : text.substring(start, end);
  value.replace("%3D", "=");
  value.replace("%3d", "=");
  value.replace("%20", " ");
  value.replace("%2F", "/");
  value.replace("%2f", "/");
  return value;
}

String normalizeTotpSecret(String raw) {
  raw.trim();
  if (raw.isEmpty()) return String();

  if (raw.startsWith("otpauth://")) {
    raw = queryValue(raw, "secret");
  }

  raw.replace(" ", "");
  raw.replace("-", "");
  raw.replace("\r", "");
  raw.replace("\n", "");
  raw.toUpperCase();

  if (raw.isEmpty()) return String();
  for (size_t i = 0; i < raw.length(); ++i) {
    char c = raw[i];
    bool valid = (c >= 'A' && c <= 'Z') || (c >= '2' && c <= '7') || c == '=';
    if (!valid) return String();
  }
  return raw;
}

bool parseCsvRows(const String& text, std::vector<Row>& rows) {
  rows.clear();
  Row row;
  String cell;
  bool inQuotes = false;

  for (size_t i = 0; i < text.length(); ++i) {
    char c = text[i];
    if (inQuotes) {
      if (c == '"') {
        if (i + 1 < text.length() && text[i + 1] == '"') {
          cell += '"';
          ++i;
        } else {
          inQuotes = false;
        }
      } else {
        cell += c;
      }
      continue;
    }

    if (c == '"') {
      inQuotes = true;
    } else if (c == ',') {
      row.push_back(cell);
      cell = "";
    } else if (c == '\n') {
      row.push_back(cell);
      cell = "";
      rows.push_back(row);
      row.clear();
    } else if (c == '\r') {
      continue;
    } else {
      cell += c;
    }
  }

  if (inQuotes) return false;
  if (!cell.isEmpty() || !row.empty()) {
    row.push_back(cell);
    rows.push_back(row);
  }
  return !rows.empty();
}

struct HeaderMap {
  int name = -1;
  int site = -1;
  int user = -1;
  int pass = -1;
  int totp = -1;
  int notes = -1;
};

HeaderMap mapHeaders(const Row& header) {
  HeaderMap m;
  for (size_t i = 0; i < header.size(); ++i) {
    String h = normalizeHeader(header[i]);
    if (m.name < 0 && hasAny(h, {"name", "title", "itemname", "account", "accountname", "loginname"})) m.name = i;
    else if (m.site < 0 && hasAny(h, {"url", "website", "websiteurl", "loginuri", "uri", "site", "loginurl"})) m.site = i;
    else if (m.user < 0 && hasAny(h, {"username", "user", "loginusername", "email", "accountusername"})) m.user = i;
    else if (m.pass < 0 && hasAny(h, {"password", "pass", "loginpassword", "accountpassword"})) m.pass = i;
    else if (m.totp < 0 && hasAny(h, {"totp", "logintotp", "otpauth", "otpauthuri", "onetimepassword", "verificationcode", "onetimecode"})) m.totp = i;
    else if (m.notes < 0 && hasAny(h, {"note", "notes", "memo"})) m.notes = i;
  }
  return m;
}

String detectFormat(const Row& header) {
  bool hasLoginUri = false;
  bool hasLoginUser = false;
  bool hasLoginPass = false;
  bool hasOtpAuth = false;
  bool hasTitle = false;
  bool hasUrl = false;
  bool hasName = false;

  for (const String& raw : header) {
    String h = normalizeHeader(raw);
    if (h == "loginuri") hasLoginUri = true;
    if (h == "loginusername") hasLoginUser = true;
    if (h == "loginpassword") hasLoginPass = true;
    if (h == "otpauth" || h == "otpauthuri") hasOtpAuth = true;
    if (h == "title") hasTitle = true;
    if (h == "url") hasUrl = true;
    if (h == "name") hasName = true;
  }

  if (hasLoginUri && hasLoginUser && hasLoginPass) return "Bitwarden";
  if (hasTitle && hasOtpAuth) return "1Password / Apple style";
  if (hasName && hasUrl) return "Chrome/Google style";
  if (hasUrl) return "Generic URL/username/password";
  return "Generic CSV";
}

String chooseName(const String& name, const String& site, const String& user, size_t rowIndex) {
  String trimmedName = trimCopy(name);
  if (!trimmedName.isEmpty()) return trimmedName;
  String host = hostnameFromUrl(site);
  if (!host.isEmpty()) return host;
  if (!user.isEmpty()) return user;
  return "Imported " + String(rowIndex + 1);
}

uint8_t chooseMode(const String& user, const String& pass, const String& totp) {
  if (!user.isEmpty() && !pass.isEmpty()) return static_cast<uint8_t>(SendMode::UsernameTabPassword);
  if (!pass.isEmpty()) return static_cast<uint8_t>(SendMode::Password);
  if (!totp.isEmpty()) return static_cast<uint8_t>(SendMode::TotpOnly);
  return static_cast<uint8_t>(SendMode::Username);
}

bool appendEntry(const Row& row, const HeaderMap& map, CsvImportReport& report) {
  String name = extractField(row, map.name);
  String site = extractField(row, map.site);
  String user = extractField(row, map.user);
  String pass = extractField(row, map.pass);
  String totp = normalizeTotpSecret(extractField(row, map.totp));
  if (totp.isEmpty() && map.notes >= 0) {
    String notes = extractField(row, map.notes);
    int pos = notes.indexOf("otpauth://");
    if (pos >= 0) totp = normalizeTotpSecret(notes.substring(pos));
  }

  if (name.isEmpty() && site.isEmpty() && user.isEmpty() && pass.isEmpty() && totp.isEmpty()) {
    report.skippedRows++;
    return true;
  }
  if (user.isEmpty() && pass.isEmpty() && totp.isEmpty()) {
    report.skippedRows++;
    return true;
  }

  VaultEntry entry = {};
  safeCopy(entry.name, chooseName(name, site, user, report.parsedRows).substring(0, kMaxNameLen - 1), sizeof(entry.name));
  safeCopy(entry.site, hostnameFromUrl(site), sizeof(entry.site));
  safeCopy(entry.username, user, sizeof(entry.username));
  safeCopy(entry.password, pass, sizeof(entry.password));
  safeCopy(entry.totpSecret, totp, sizeof(entry.totpSecret));
  entry.favorite = false;
  entry.sendMode = chooseMode(user, pass, totp);
  report.entries.push_back(entry);
  report.parsedRows++;
  return true;
}

}  // namespace

const char* csvImportKindLabel(CsvImportKind kind) {
  switch (kind) {
    case CsvImportKind::Auto: return "Auto";
    case CsvImportKind::Chrome: return "Chrome / Google";
    case CsvImportKind::Apple: return "Apple Passwords";
    case CsvImportKind::OnePassword: return "1Password";
    case CsvImportKind::Bitwarden: return "Bitwarden";
    case CsvImportKind::Generic: return "Generic CSV";
    default: return "Auto";
  }
}

bool parseImportedCsv(const String& csvText, CsvImportKind kind, CsvImportReport& report, String& errorOut) {
  report = CsvImportReport{};
  String text = csvText;
  text.trim();
  if (text.isEmpty()) {
    errorOut = "CSV text is empty.";
    return false;
  }

  std::vector<Row> rows;
  if (!parseCsvRows(text, rows) || rows.size() < 2) {
    errorOut = "Failed to parse CSV or file does not contain data rows.";
    return false;
  }

  const Row& header = rows.front();
  HeaderMap headerMap = mapHeaders(header);
  report.detectedFormat = detectFormat(header);

  if (headerMap.user < 0 && headerMap.pass < 0 && headerMap.totp < 0) {
    errorOut = "Could not detect username/password/TOTP columns in the CSV header.";
    return false;
  }

  (void)kind;
  for (size_t i = 1; i < rows.size(); ++i) {
    appendEntry(rows[i], headerMap, report);
  }

  if (report.entries.empty()) {
    errorOut = "No usable rows were found in the CSV.";
    return false;
  }
  errorOut = "";
  return true;
}

}  // namespace drp
