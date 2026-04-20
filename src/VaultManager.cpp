#include "VaultManager.h"

#include <vector>

#include "CryptoUtils.h"

namespace drp {

bool VaultManager::begin() {
  pinConfigured_ = false;
  prefs_.begin(kPrefsNs, false);
  pinConfigured_ = prefs_.isKey("pin_salt") && prefs_.isKey("pin_ver");
  if (!pinConfigured_) clearEntries();
  return true;
}

bool VaultManager::hasPin() const { return pinConfigured_; }

void VaultManager::clearEntries() {
  for (size_t i = 0; i < kMaxEntries; ++i) {
    memset(&entries_[i], 0, sizeof(VaultEntry));
    entries_[i].sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
  }
  entryCount_ = 0;
}

bool VaultManager::savePinMetadata(const uint8_t* salt, size_t saltLen, const uint8_t verifier[32]) {
  return prefs_.putString("pin_salt", hexEncode(salt, saltLen)) > 0 &&
         prefs_.putString("pin_ver", hexEncode(verifier, 32)) > 0;
}

bool VaultManager::loadPinMetadata(std::vector<uint8_t>& salt, std::vector<uint8_t>& verifier) const {
  String saltHex = prefs_.getString("pin_salt", "");
  String verHex = prefs_.getString("pin_ver", "");
  if (saltHex.isEmpty() || verHex.isEmpty()) return false;
  return hexDecode(saltHex, salt) && hexDecode(verHex, verifier);
}

bool VaultManager::createOrReset(const String& pin) {
  clearEntries();
  uint8_t salt[16];
  uint8_t verifier[32];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(pin, salt, sizeof(salt), kKdfIterations, key_)) return false;
  if (!createVerifier(key_, salt, sizeof(salt), verifier)) return false;
  pinConfigured_ = savePinMetadata(salt, sizeof(salt), verifier);
  unlocked_ = pinConfigured_;
  return pinConfigured_ && save();
}

bool VaultManager::unlock(const String& pin) {
  std::vector<uint8_t> salt;
  std::vector<uint8_t> verifier;
  if (!loadPinMetadata(salt, verifier) || verifier.size() != 32) return false;

  uint8_t derived[32];
  uint8_t calcVerifier[32];
  if (!deriveKeyFromPin(pin, salt.data(), salt.size(), kKdfIterations, derived)) return false;
  if (!createVerifier(derived, salt.data(), salt.size(), calcVerifier)) return false;
  if (memcmp(calcVerifier, verifier.data(), 32) != 0) {
    secureZero(derived, sizeof(derived));
    return false;
  }

  memcpy(key_, derived, sizeof(key_));
  secureZero(derived, sizeof(derived));
  unlocked_ = true;
  if (!loadEncryptedVault()) {
    lock();
    return false;
  }
  return true;
}

void VaultManager::lock() {
  clearEntries();
  secureZero(key_, sizeof(key_));
  unlocked_ = false;
}

bool VaultManager::isUnlocked() const { return unlocked_; }

size_t VaultManager::count() const { return entryCount_; }
VaultEntry& VaultManager::entry(size_t index) { return entries_[index]; }
const VaultEntry& VaultManager::entry(size_t index) const { return entries_[index]; }

bool VaultManager::addOrUpdate(int index, const VaultEntry& value) {
  if (!unlocked_) return false;
  if (index < 0) {
    if (entryCount_ >= kMaxEntries) return false;
    entries_[entryCount_] = value;
    ++entryCount_;
    return save();
  }
  if (static_cast<size_t>(index) >= entryCount_) return false;
  entries_[index] = value;
  return save();
}

bool VaultManager::remove(size_t index) {
  if (!unlocked_ || index >= entryCount_) return false;
  for (size_t i = index; i + 1 < entryCount_; ++i) entries_[i] = entries_[i + 1];
  if (entryCount_ > 0) {
    memset(&entries_[entryCount_ - 1], 0, sizeof(VaultEntry));
    entries_[entryCount_ - 1].sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    --entryCount_;
  }
  return save();
}

int VaultManager::favoriteCount() const {
  int c = 0;
  for (size_t i = 0; i < entryCount_; ++i) if (entries_[i].favorite) ++c;
  return c;
}

int VaultManager::favoriteIndexAt(int position) const {
  int c = 0;
  for (size_t i = 0; i < entryCount_; ++i) {
    if (entries_[i].favorite) {
      if (c == position) return static_cast<int>(i);
      ++c;
    }
  }
  return -1;
}

int VaultManager::findExistingImportMatch(const VaultEntry& value) const {
  String site = String(value.site);
  site.toLowerCase();
  String user = String(value.username);
  user.toLowerCase();
  String name = String(value.name);
  name.toLowerCase();

  for (size_t i = 0; i < entryCount_; ++i) {
    String existingSite = String(entries_[i].site);
    existingSite.toLowerCase();
    String existingUser = String(entries_[i].username);
    existingUser.toLowerCase();
    String existingName = String(entries_[i].name);
    existingName.toLowerCase();

    if (!site.isEmpty() && !user.isEmpty() && existingSite == site && existingUser == user) return static_cast<int>(i);
    if (!name.isEmpty() && !user.isEmpty() && existingName == name && existingUser == user) return static_cast<int>(i);
  }
  return -1;
}

bool VaultManager::importEntries(const std::vector<VaultEntry>& values, bool replaceExisting, size_t& acceptedCount, String& errorOut) {
  acceptedCount = 0;
  errorOut = "";
  if (!unlocked_) {
    errorOut = "Unlock vault first.";
    return false;
  }

  if (replaceExisting) clearEntries();

  for (const VaultEntry& value : values) {
    int idx = findExistingImportMatch(value);
    if (idx >= 0) {
      entries_[idx] = value;
      ++acceptedCount;
      continue;
    }
    if (entryCount_ >= kMaxEntries) {
      errorOut = "Vault is full. Increase kMaxEntries or import fewer rows.";
      return false;
    }
    entries_[entryCount_++] = value;
    ++acceptedCount;
  }

  if (!save()) {
    errorOut = "Failed to save imported accounts.";
    return false;
  }
  return true;
}

String VaultManager::serializeVaultJson() const {
  JsonDocument doc;
  doc["version"] = 3;
  JsonArray entries = doc["entries"].to<JsonArray>();
  for (size_t i = 0; i < entryCount_; ++i) {
    JsonObject item = entries.add<JsonObject>();
    item["name"] = entries_[i].name;
    item["site"] = entries_[i].site;
    item["username"] = entries_[i].username;
    item["password"] = entries_[i].password;
    item["totp"] = entries_[i].totpSecret;
    item["favorite"] = entries_[i].favorite;
    item["send_mode"] = entries_[i].sendMode;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool VaultManager::deserializeVaultJson(const String& json) {
  JsonDocument doc;
  auto err = deserializeJson(doc, json);
  if (err) return false;
  JsonArray entries = doc["entries"].as<JsonArray>();
  clearEntries();
  for (JsonObject item : entries) {
    if (entryCount_ >= kMaxEntries) break;
    VaultEntry& e = entries_[entryCount_++];
    safeCopy(e.name, item["name"].as<String>(), sizeof(e.name));
    safeCopy(e.site, item["site"].as<String>(), sizeof(e.site));
    safeCopy(e.username, item["username"].as<String>(), sizeof(e.username));
    safeCopy(e.password, item["password"].as<String>(), sizeof(e.password));
    safeCopy(e.totpSecret, item["totp"].as<String>(), sizeof(e.totpSecret));
    e.favorite = item["favorite"] | false;
    e.sendMode = item["send_mode"] | static_cast<uint8_t>(SendMode::UsernameTabPassword);
  }
  return true;
}

bool VaultManager::loadEncryptedVault() {
  clearEntries();
  String cipherHex = prefs_.getString("vault_ct", "");
  if (cipherHex.isEmpty()) return true;

  std::vector<uint8_t> cipher, iv, tag, plain;
  if (!hexDecode(cipherHex, cipher) ||
      !hexDecode(prefs_.getString("vault_iv", ""), iv) ||
      !hexDecode(prefs_.getString("vault_tag", ""), tag)) return false;
  if (iv.size() != 12 || tag.size() != 16) return false;

  if (!aesGcmDecrypt(key_, cipher.data(), cipher.size(), iv.data(), tag.data(), plain)) return false;
  String json;
  json.reserve(plain.size());
  for (uint8_t b : plain) json += static_cast<char>(b);
  return deserializeVaultJson(json);
}

bool VaultManager::save() {
  if (!unlocked_) return false;
  String json = serializeVaultJson();
  std::vector<uint8_t> cipher;
  uint8_t iv[12];
  uint8_t tag[16];
  if (!aesGcmEncrypt(key_, reinterpret_cast<const uint8_t*>(json.c_str()), json.length(), cipher, iv, tag)) return false;
  return prefs_.putString("vault_ct", hexEncode(cipher.data(), cipher.size())) > 0 &&
         prefs_.putString("vault_iv", hexEncode(iv, sizeof(iv))) > 0 &&
         prefs_.putString("vault_tag", hexEncode(tag, sizeof(tag))) > 0;
}

bool VaultManager::changePin(const String& oldPin, const String& newPin) {
  if (!unlock(oldPin)) return false;
  String currentVault = serializeVaultJson();
  uint8_t salt[16];
  uint8_t verifier[32];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(newPin, salt, sizeof(salt), kKdfIterations, key_)) return false;
  if (!createVerifier(key_, salt, sizeof(salt), verifier)) return false;
  if (!savePinMetadata(salt, sizeof(salt), verifier)) return false;
  pinConfigured_ = true;
  unlocked_ = true;
  if (!deserializeVaultJson(currentVault)) return false;
  return save();
}

String VaultManager::exportBackup(const String& backupPassphrase) {
  if (!unlocked_) return "";
  String payload = serializeVaultJson();
  uint8_t salt[16];
  uint8_t key[32];
  uint8_t iv[12];
  uint8_t tag[16];
  randomBytes(salt, sizeof(salt));
  if (!deriveKeyFromPin(backupPassphrase, salt, sizeof(salt), kKdfIterations, key)) return "";
  std::vector<uint8_t> cipher;
  if (!aesGcmEncrypt(key, reinterpret_cast<const uint8_t*>(payload.c_str()), payload.length(), cipher, iv, tag)) {
    secureZero(key, sizeof(key));
    return "";
  }
  secureZero(key, sizeof(key));

  JsonDocument doc;
  doc["format"] = "drp2_backup";
  doc["version"] = 2;
  doc["iterations"] = kKdfIterations;
  doc["salt"] = hexEncode(salt, sizeof(salt));
  doc["iv"] = hexEncode(iv, sizeof(iv));
  doc["tag"] = hexEncode(tag, sizeof(tag));
  doc["ciphertext"] = hexEncode(cipher.data(), cipher.size());
  String out;
  serializeJsonPretty(doc, out);
  return out;
}

bool VaultManager::importBackup(const String& backupPassphrase, const String& payload, String& errorOut) {
  if (!unlocked_) {
    errorOut = "Unlock vault first.";
    return false;
  }
  JsonDocument doc;
  auto err = deserializeJson(doc, payload);
  if (err) {
    errorOut = "Invalid backup JSON.";
    return false;
  }
  if (String(doc["format"].as<const char*>()) != "drp2_backup") {
    errorOut = "Unsupported backup format.";
    return false;
  }
  std::vector<uint8_t> salt, iv, tag, ct, plain;
  if (!hexDecode(doc["salt"].as<String>(), salt) || !hexDecode(doc["iv"].as<String>(), iv) ||
      !hexDecode(doc["tag"].as<String>(), tag) || !hexDecode(doc["ciphertext"].as<String>(), ct)) {
    errorOut = "Invalid backup fields.";
    return false;
  }
  if (salt.empty() || iv.size() != 12 || tag.size() != 16) {
    errorOut = "Corrupt backup parameters.";
    return false;
  }
  uint8_t backupKey[32];
  uint32_t iterations = doc["iterations"] | kKdfIterations;
  if (!deriveKeyFromPin(backupPassphrase, salt.data(), salt.size(), iterations, backupKey)) {
    errorOut = "Backup KDF failed.";
    return false;
  }
  bool ok = aesGcmDecrypt(backupKey, ct.data(), ct.size(), iv.data(), tag.data(), plain);
  secureZero(backupKey, sizeof(backupKey));
  if (!ok) {
    errorOut = "Wrong backup passphrase or corrupted file.";
    return false;
  }
  String json;
  json.reserve(plain.size());
  for (uint8_t b : plain) json += static_cast<char>(b);
  if (!deserializeVaultJson(json)) {
    errorOut = "Backup payload invalid.";
    return false;
  }
  if (!save()) {
    errorOut = "Failed to save imported vault.";
    return false;
  }
  errorOut = "";
  return true;
}

}  // namespace drp
