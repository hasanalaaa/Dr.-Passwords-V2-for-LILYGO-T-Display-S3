#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <vector>
#include <ArduinoJson.h>
#include "Config.h"

namespace drp {

class VaultManager {
 public:
  bool begin();
  bool hasPin() const;
  bool createOrReset(const String& pin);
  bool unlock(const String& pin);
  void lock();
  bool isUnlocked() const;
  bool save();

  size_t count() const;
  VaultEntry& entry(size_t index);
  const VaultEntry& entry(size_t index) const;
  bool addOrUpdate(int index, const VaultEntry& value);
  bool remove(size_t index);
  int favoriteCount() const;
  int favoriteIndexAt(int position) const;
  bool importEntries(const std::vector<VaultEntry>& values, bool replaceExisting, size_t& acceptedCount, String& errorOut);

  bool changePin(const String& oldPin, const String& newPin);
  String exportBackup(const String& backupPassphrase);
  bool importBackup(const String& backupPassphrase, const String& payload, String& errorOut);

 private:
  Preferences prefs_;
  bool unlocked_ = false;
  bool pinConfigured_ = false;
  uint8_t key_[32] = {0};
  VaultEntry entries_[kMaxEntries] = {};
  size_t entryCount_ = 0;

  bool loadEncryptedVault();
  bool savePinMetadata(const uint8_t* salt, size_t saltLen, const uint8_t verifier[32]);
  bool loadPinMetadata(std::vector<uint8_t>& salt, std::vector<uint8_t>& verifier) const;
  String serializeVaultJson() const;
  bool deserializeVaultJson(const String& json);
  void clearEntries();
  int findExistingImportMatch(const VaultEntry& value) const;
};

}  // namespace drp
