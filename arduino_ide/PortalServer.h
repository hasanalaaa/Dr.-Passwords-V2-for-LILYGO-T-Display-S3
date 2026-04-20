#pragma once

#include <Arduino.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <functional>
#include <vector>
#include "Config.h"
#include "ImportParsers.h"
#include "VaultManager.h"

namespace drp {

class PortalServer {
 public:
  using SaveSettingsCallback = std::function<void(const DeviceSettings&)>;
  using ChangePinCallback = std::function<bool(const String&, const String&)>;
  using SyncTimeCallback = std::function<bool()>;
  using SendActionCallback = std::function<bool(int, uint8_t)>;
  using SetTimeCallback = std::function<bool(uint32_t)>;

  PortalServer(VaultManager& vault, DeviceSettings& settings);
  void begin(const String& portalPassword, const String& portalCode,
             SaveSettingsCallback settingsCb, ChangePinCallback pinCb, SyncTimeCallback syncCb,
             SendActionCallback sendCb, SetTimeCallback setTimeCb);
  void stop();
  void loop();
  bool active() const;
  uint32_t startedAt() const;
  String apIp() const;

 private:
  VaultManager& vault_;
  DeviceSettings& settings_;
  DNSServer dns_;
  WebServer server_;
  bool active_ = false;
  String portalPassword_;
  String portalCode_;
  String sessionToken_;
  uint32_t startedAt_ = 0;
  uint32_t lastAuthMs_ = 0;
  bool routesRegistered_ = false;
  std::vector<String> generatedPasswords_;
  SaveSettingsCallback settingsCb_;
  ChangePinCallback pinCb_;
  SyncTimeCallback syncCb_;
  SendActionCallback sendCb_;
  SetTimeCallback setTimeCb_;

  void registerRoutes();
  bool isAuthorized();
  void touchAuth();
  void renderLogin(const String& error = "");
  void renderHome();
  void renderEditForm(int index, const String& error = "");
  void renderGroup(const String& key);
  void renderEntryPage(int index, const String& message = "", bool error = false);
  void renderBackup(const String& message = "", bool error = false, const String& exported = "");
  void renderImportPage(const String& message = "", bool error = false, const String& detected = "", size_t parsed = 0, size_t accepted = 0);
  void renderSettings(const String& message = "", bool error = false);
  String pageShell(const String& title, const String& body);
  String htmlEscape(const String& in);
  String randomToken(size_t length = 24);
  String generateStrongPassword(size_t length);
};

}  // namespace drp
