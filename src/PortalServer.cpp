#include "PortalServer.h"

#include <WiFi.h>

namespace drp {
namespace {

struct ProviderGroup {
  String key;
  String label;
  std::vector<int> indices;
};

const char* sendModeName(uint8_t mode) {
  switch (static_cast<SendMode>(mode)) {
    case SendMode::Username: return "Username";
    case SendMode::Password: return "Password";
    case SendMode::UsernameTabPassword: return "User + TAB + Pass";
    case SendMode::PasswordEnter: return "Password + Enter";
    case SendMode::TotpOnly: return "TOTP only";
    default: return "Unknown";
  }
}

const char* themeName(uint8_t theme) {
  switch (theme % 3) {
    case 1: return "Cyan";
    case 2: return "Amber";
    default: return "Graphite";
  }
}

String hostFromInput(const String& raw) {
  String s = raw;
  s.trim();
  s.toLowerCase();
  s.replace("https://", "");
  s.replace("http://", "");
  s.replace("www.", "");
  int at = s.indexOf('@');
  if (at >= 0) s = s.substring(at + 1);
  int slash = s.indexOf('/');
  if (slash >= 0) s = s.substring(0, slash);
  int q = s.indexOf('?');
  if (q >= 0) s = s.substring(0, q);
  int hash = s.indexOf('#');
  if (hash >= 0) s = s.substring(0, hash);
  return s;
}

String titleCase(const String& input) {
  String out;
  bool makeUpper = true;
  for (size_t i = 0; i < input.length(); ++i) {
    char c = input[i];
    if (isalnum(static_cast<unsigned char>(c))) {
      out += makeUpper ? static_cast<char>(toupper(static_cast<unsigned char>(c)))
                       : static_cast<char>(tolower(static_cast<unsigned char>(c)));
      makeUpper = false;
    } else {
      if (!out.endsWith(" ")) out += ' ';
      makeUpper = true;
    }
  }
  out.trim();
  return out;
}

String providerLabelFor(const VaultEntry& e) {
  String host = hostFromInput(e.site);
  if (!host.isEmpty()) {
    std::vector<String> parts;
    int start = 0;
    while (start < host.length()) {
      int dot = host.indexOf('.', start);
      if (dot < 0) dot = host.length();
      String part = host.substring(start, dot);
      if (!part.isEmpty()) parts.push_back(part);
      start = dot + 1;
    }
    if (!parts.empty()) {
      int idx = static_cast<int>(parts.size()) - 2;
      if (parts.size() >= 3) {
        String last = parts.back();
        String prev = parts[parts.size() - 2];
        if (last.length() == 2 && (prev == "co" || prev == "com" || prev == "org" || prev == "net" || prev == "gov" || prev == "ac")) {
          idx = static_cast<int>(parts.size()) - 3;
        }
      }
      if (idx < 0) idx = 0;
      String label = parts[idx];
      if (label == "accounts" && parts.size() >= 2) label = parts[idx + 1];
      if (!label.isEmpty()) return titleCase(label);
    }
  }
  if (e.name[0]) return titleCase(String(e.name));
  if (e.username[0]) {
    String u = e.username;
    int at = u.indexOf('@');
    if (at > 0) u = u.substring(0, at);
    return titleCase(u);
  }
  return String("Account");
}

String providerKeyFor(const VaultEntry& e) {
  String label = providerLabelFor(e);
  label.toLowerCase();
  String out;
  for (size_t i = 0; i < label.length(); ++i) {
    char c = label[i];
    if (isalnum(static_cast<unsigned char>(c))) out += c;
  }
  if (out.isEmpty()) out = "account";
  return out;
}

String initialsForLabel(const String& label) {
  String trimmed = label;
  trimmed.trim();
  if (trimmed.isEmpty()) return "?";
  String out;
  bool take = true;
  for (size_t i = 0; i < trimmed.length(); ++i) {
    char c = trimmed[i];
    if (isalnum(static_cast<unsigned char>(c)) && take) {
      out += static_cast<char>(toupper(static_cast<unsigned char>(c)));
      if (out.length() >= 2) break;
      take = false;
    } else if (!isalnum(static_cast<unsigned char>(c))) {
      take = true;
    }
  }
  if (out.isEmpty()) out = String(static_cast<char>(toupper(static_cast<unsigned char>(trimmed[0]))));
  return out;
}

String colorForKey(const String& key) {
  static const char* palette[] = {
    "#4ec9ff", "#7ee787", "#f59e0b", "#a78bfa", "#fb7185", "#34d399", "#60a5fa", "#f97316", "#22c55e", "#e879f9"
  };
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < key.length(); ++i) {
    h ^= static_cast<uint8_t>(key[i]);
    h *= 16777619u;
  }
  return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

String iconHtml(const String& label, const String& key, bool grouped) {
  String html = "<div class='icon";
  if (grouped) html += " stacked";
  html += "' style='--ic:" + colorForKey(key) + "'>" + initialsForLabel(label) + "</div>";
  return html;
}

std::vector<ProviderGroup> buildGroups(VaultManager& vault) {
  std::vector<ProviderGroup> groups;
  for (size_t i = 0; i < vault.count(); ++i) {
    const VaultEntry& e = vault.entry(i);
    String key = providerKeyFor(e);
    bool found = false;
    for (auto& g : groups) {
      if (g.key == key) {
        g.indices.push_back(static_cast<int>(i));
        found = true;
        break;
      }
    }
    if (!found) {
      ProviderGroup g;
      g.key = key;
      g.label = providerLabelFor(e);
      g.indices.push_back(static_cast<int>(i));
      groups.push_back(g);
    }
  }
  return groups;
}

}  // namespace

PortalServer::PortalServer(VaultManager& vault, DeviceSettings& settings)
    : vault_(vault), settings_(settings), server_(80) {}

String PortalServer::randomToken(size_t length) {
  static const char chars[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String out;
  out.reserve(length);
  for (size_t i = 0; i < length; ++i) out += chars[esp_random() % (sizeof(chars) - 1)];
  return out;
}

String PortalServer::htmlEscape(const String& in) {
  String s = in;
  s.replace("&", "&amp;");
  s.replace("<", "&lt;");
  s.replace(">", "&gt;");
  s.replace("\"", "&quot;");
  return s;
}

String PortalServer::generateStrongPassword(size_t length) {
  const char* upper = "ABCDEFGHJKLMNPQRSTUVWXYZ";
  const char* lower = "abcdefghijkmnopqrstuvwxyz";
  const char* digits = "23456789";
  const char* symbols = "!@#$%^&*-_+=?";
  const char* all = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*-_+=?";
  if (length < 12) length = 12;
  if (length > 64) length = 64;
  auto pick = [](const char* chars) -> char {
    size_t n = strlen(chars);
    return chars[esp_random() % n];
  };
  for (uint8_t attempt = 0; attempt < 64; ++attempt) {
    String out;
    out.reserve(length);
    out += pick(upper);
    out += pick(lower);
    out += pick(digits);
    out += pick(symbols);
    while (out.length() < length) out += pick(all);
    for (int i = static_cast<int>(out.length()) - 1; i > 0; --i) {
      int j = esp_random() % (i + 1);
      char a = out[i];
      out.setCharAt(i, out[j]);
      out.setCharAt(j, a);
    }
    bool duplicate = false;
    for (const auto& prev : generatedPasswords_) {
      if (prev == out) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      for (size_t i = 0; i < vault_.count(); ++i) {
        if (String(vault_.entry(i).password) == out) {
          duplicate = true;
          break;
        }
      }
    }
    if (!duplicate) {
      generatedPasswords_.push_back(out);
      if (generatedPasswords_.size() > 64) generatedPasswords_.erase(generatedPasswords_.begin());
      return out;
    }
  }
  return randomToken(length);
}

String PortalServer::pageShell(const String& title, const String& body) {
  String html;
  html.reserve(body.length() + 5000);
  html += "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>";
  html += "<meta http-equiv='Cache-Control' content='no-store'><title>" + title + "</title><style>";
  html += "body{margin:0;font-family:Inter,Arial,sans-serif;background:#06090d;color:#f5f7fb;padding:18px;}";
  html += ".wrap{max-width:1100px;margin:0 auto;} .nav{display:flex;gap:10px;flex-wrap:wrap;margin:0 0 16px 0;}";
  html += ".nav a,.btn{display:inline-block;background:#18202a;color:#fff;padding:10px 14px;border-radius:12px;text-decoration:none;border:none;cursor:pointer;font-weight:600;}";
  html += ".btn-primary{background:#7ee787;color:#08110a;} .btn-danger{background:#ff6b6b;color:#1a0707;} .btn-accent{background:#4ec9ff;color:#031118;} .btn-ghost{background:#202b36;color:#fff;}";
  html += ".card{background:#0e151d;border:1px solid rgba(255,255,255,.08);border-radius:20px;padding:22px;margin-bottom:18px;box-shadow:0 10px 26px rgba(0,0,0,.35);}";
  html += "h1,h2,h3{margin:0 0 12px 0;} table{width:100%;border-collapse:collapse;} th,td{padding:12px 10px;border-bottom:1px solid rgba(255,255,255,.08);text-align:left;vertical-align:top;}";
  html += "input,select,textarea{width:100%;box-sizing:border-box;padding:12px 14px;border-radius:12px;border:1px solid rgba(255,255,255,.12);background:#091019;color:#fff;margin:8px 0 14px 0;}";
  html += "textarea{min-height:220px;font-family:ui-monospace,monospace;} .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:14px;} .muted{color:#9fb0c3;} .good{color:#7ee787;} .bad{color:#ff6b6b;} .small{font-size:13px;} .pill{display:inline-block;padding:4px 9px;border-radius:999px;background:#16202a;color:#9fdcff;font-size:12px;margin-right:6px;}";
  html += ".topstats{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px;margin-bottom:18px;} .stat{background:#101922;border:1px solid rgba(255,255,255,.08);border-radius:16px;padding:14px;} .stat b{font-size:22px;display:block;margin-top:4px;} .account-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(240px,1fr));gap:14px;} .tile{display:flex;align-items:center;gap:14px;padding:16px;border-radius:18px;border:1px solid rgba(255,255,255,.08);background:#0f1720;color:#fff;text-decoration:none;} .tile:hover{border-color:rgba(126,231,135,.45);transform:translateY(-1px);} .tile-main{min-width:0;flex:1;} .tile-main b{display:block;margin-bottom:4px;} .icon{width:46px;height:46px;border-radius:14px;display:flex;align-items:center;justify-content:center;font-weight:800;letter-spacing:.08em;background:var(--ic);color:#061018;box-shadow:inset 0 -8px 20px rgba(255,255,255,.18);} .icon.stacked{position:relative;} .icon.stacked:after{content:'+';position:absolute;right:-6px;bottom:-6px;width:18px;height:18px;border-radius:999px;background:#fff;color:#091019;font-size:12px;display:flex;align-items:center;justify-content:center;border:2px solid #091019;} .count{min-width:34px;height:34px;border-radius:999px;background:#17212b;display:flex;align-items:center;justify-content:center;font-weight:700;} .chev{font-size:28px;color:#8da0b6;} .account-preview{display:flex;align-items:center;gap:14px;margin-bottom:16px;} .action-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(180px,1fr));gap:12px;} details{margin:14px 0;} summary{cursor:pointer;color:#9fdcff;margin-bottom:10px;}";
  html += "</style><script>";
  html += "const drpGeneratedPasswords=new Set();";
  html += "function loadLocalFileToField(fileInput,targetId){const f=fileInput.files&&fileInput.files[0];if(!f)return;const r=new FileReader();r.onload=function(){document.getElementById(targetId).value=r.result||'';};r.readAsText(f);} ";
  html += "function setRangeText(rangeId,labelId){const r=document.getElementById(rangeId),l=document.getElementById(labelId);if(r&&l)l.textContent=r.value+' chars';}";
  html += "function drpHost(v){v=(v||'').trim().toLowerCase().replace('https://','').replace('http://','').replace('www.','');const at=v.indexOf('@');if(at>=0)v=v.slice(at+1);const slash=v.indexOf('/');if(slash>=0)v=v.slice(0,slash);return v;}";
  html += "function drpProviderLabel(v){v=drpHost(v);if(!v)return 'Service';const parts=v.split('.').filter(Boolean);let idx=Math.max(0,parts.length-2);if(parts.length>=3){const last=parts[parts.length-1],prev=parts[parts.length-2];if(last.length===2&&['co','com','org','net','gov','ac'].includes(prev))idx=Math.max(0,parts.length-3);}let label=parts[idx]||v; if(label==='accounts'&&parts[idx+1])label=parts[idx+1]; return label.charAt(0).toUpperCase()+label.slice(1);}";
  html += "function drpInitials(v){const words=(v||'').split(/[^A-Za-z0-9]+/).filter(Boolean); if(!words.length) return '?'; if(words.length===1) return words[0].slice(0,2).toUpperCase(); return (words[0][0]+words[1][0]).toUpperCase();}";
  html += "function drpColor(v){const palette=['#4ec9ff','#7ee787','#f59e0b','#a78bfa','#fb7185','#34d399','#60a5fa','#f97316','#22c55e','#e879f9']; let h=2166136261; for(let i=0;i<v.length;i++){h^=v.charCodeAt(i); h=Math.imul(h,16777619);} return palette[Math.abs(h)%palette.length];}";
  html += "function updateServicePreview(){const site=document.getElementById('site_field'); const name=document.getElementById('name_field'); const title=document.getElementById('service_title'); const wrap=document.getElementById('service_icon_wrap'); if(!site||!title||!wrap) return; const label=drpProviderLabel(site.value); title.textContent=label; wrap.innerHTML='<div class=\'icon\' style=\'--ic:'+drpColor(label.toLowerCase())+'\'>'+drpInitials(label)+'</div>'; if(name && !window.__drpNameTouched && !name.value.trim()) name.value=label+' Account'; }";
  html += "async function syncBrowserTime(){const epoch=Math.floor(Date.now()/1000); const body='epoch='+encodeURIComponent(epoch); const res=await fetch('/set_time',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:body,credentials:'same-origin'}); const txt=(await res.text()).trim(); alert(txt||'Done');}";
  html += "async function fillRandomPassword(targetId,lengthId,labelId){const range=document.getElementById(lengthId);let len=parseInt(range?range.value:'20',10);if(!len||len<12)len=12;if(len>64)len=64;if(range)range.value=len;setRangeText(lengthId,labelId);const res=await fetch('/generate_password?len='+len,{credentials:'same-origin'});const text=(await res.text()).trim();if(!res.ok||!text){alert('Password generation failed');return;}if(drpGeneratedPasswords.has(text)){return fillRandomPassword(targetId,lengthId,labelId);}drpGeneratedPasswords.add(text);document.getElementById(targetId).value=text;}";
  html += "</script></head><body><div class='wrap'>";
  if (active_) {
    html += "<div class='nav'><a href='/'>Dashboard</a><a href='/edit'>Add account</a><a href='/imports'>Import CSV</a><a href='/backup'>Backup</a><a href='/settings'>Settings</a><a href='/logout'>Logout</a></div>";
  }
  html += body;
  html += "</div></body></html>";
  return html;
}

bool PortalServer::isAuthorized() {
  if (!active_) return false;
  if (millis() - lastAuthMs_ > kPortalSessionMs) return false;
  if (!server_.hasHeader("Cookie")) return false;
  return server_.header("Cookie").indexOf("SID=" + sessionToken_) >= 0;
}

void PortalServer::touchAuth() { lastAuthMs_ = millis(); }

void PortalServer::renderLogin(const String& error) {
  String body;
  body += "<div class='card'><h1>Dr. Passwords Portal</h1><p class='muted'>Connect to the device Wi-Fi, then enter the 6-digit portal code shown on the display.</p>";
  body += "<p class='small muted'>SSID: <b>" + htmlEscape(settings_.apSsid) + "</b> &nbsp; Password: <b>" + htmlEscape(portalPassword_) + "</b></p>";
  if (!error.isEmpty()) body += "<p class='bad'>" + htmlEscape(error) + "</p>";
  body += "<form method='POST' action='/login'><label>Portal code</label><input name='code' maxlength='6' placeholder='123456'>";
  body += "<button class='btn btn-primary' type='submit'>Unlock portal</button></form></div>";
  server_.send(200, "text/html", pageShell("Portal Login", body));
}

void PortalServer::renderHome() {
  size_t favorites = 0;
  size_t totp = 0;
  for (size_t i = 0; i < vault_.count(); ++i) {
    const VaultEntry& e = vault_.entry(i);
    if (e.favorite) ++favorites;
    if (e.totpSecret[0]) ++totp;
  }
  std::vector<ProviderGroup> groups = buildGroups(vault_);

  String body;
  body += "<div class='card'><h1>Vault dashboard</h1><p class='muted'>Offline-first account manager. Type a site or app once, get an instant local icon preview, and keep matching accounts grouped automatically.</p></div>";
  body += "<div class='topstats'>";
  body += "<div class='stat'><span class='muted'>Accounts</span><b>" + String(vault_.count()) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Groups</span><b>" + String(groups.size()) + "</b></div>";
  body += "<div class='stat'><span class='muted'>TOTP entries</span><b>" + String(totp) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Portal SSID</span><b>" + htmlEscape(settings_.apSsid) + "</b></div>";
  body += "</div>";
  body += "<div class='card'><h2>Accounts</h2><p class='muted small'>Accounts are grouped automatically by site or app. If there is only one account for a service, it appears as a single card.</p><div class='account-grid'>";
  for (const auto& g : groups) {
    if (g.indices.size() > 1) {
      body += "<a class='tile' href='/group?k=" + htmlEscape(g.key) + "'>";
      body += iconHtml(g.label, g.key, true);
      body += "<div class='tile-main'><b>" + htmlEscape(g.label) + " Accounts</b><span class='muted'>" + String(g.indices.size()) + " accounts inside</span></div>";
      body += "<div class='count'>" + String(g.indices.size()) + "</div></a>";
    } else if (!g.indices.empty()) {
      const VaultEntry& e = vault_.entry(g.indices[0]);
      String display = e.name[0] ? String(e.name) : (g.label + " Account");
      body += "<a class='tile' href='/entry?i=" + String(g.indices[0]) + "'>";
      body += iconHtml(g.label, g.key, false);
      body += "<div class='tile-main'><b>" + htmlEscape(display) + "</b><span class='muted'>" + htmlEscape(maskSecret(e.username)) + (e.totpSecret[0] ? " · TOTP" : "") + "</span></div>";
      body += "<div class='chev'>&rsaquo;</div></a>";
    }
  }
  if (groups.empty()) body += "<p class='muted'>No accounts yet. Use Add account or Import CSV.</p>";
  body += "</div></div>";
  server_.send(200, "text/html", pageShell("Vault Home", body));
}

void PortalServer::renderEditForm(int index, const String& error) {
  bool edit = index >= 0 && static_cast<size_t>(index) < vault_.count();
  VaultEntry tmp = {};
  tmp.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
  if (edit) tmp = vault_.entry(index);
  String provider = providerLabelFor(tmp);
  String key = providerKeyFor(tmp);
  if (provider == "Account") provider = "Service";
  String body;
  body += "<div class='card'><h1>" + String(edit ? "Edit account" : "Add account") + "</h1>";
  body += "<p class='muted'>Minimal form: type the site or app, then add the username and password. The portal generates an offline icon automatically and groups matching accounts together.</p>";
  if (!error.isEmpty()) body += "<p class='bad'>" + htmlEscape(error) + "</p>";
  body += "<form method='POST' action='/save'>";
  if (edit) body += "<input type='hidden' name='i' value='" + String(index) + "'>";
  body += "<div class='account-preview'><div id='service_icon_wrap'>" + iconHtml(provider, key, false) + "</div><div><b id='service_title'>" + htmlEscape(provider) + "</b><div class='muted small'>Local preview only. No internet is used to fetch icons.</div></div></div>";
  body += "<div class='grid'>";
  body += "<div><label>Site or app</label><input id='site_field' name='site' value='" + htmlEscape(tmp.site) + "' placeholder='google.com or Google' oninput='updateServicePreview()'></div>";
  body += "<div><label>Account label (optional)</label><input id='name_field' name='name' value='" + htmlEscape(tmp.name) + "' placeholder='Work, Personal, Family' oninput='window.__drpNameTouched=true'></div>";
  body += "<div><label>Username or email</label><input name='user' value='" + htmlEscape(tmp.username) + "'></div>";
  body += "<div><label>Password</label><input id='password_field' name='pass' value='" + htmlEscape(tmp.password) + "'>";
  body += "<label>Password length: <span id='pass_len_label'>20 chars</span></label>";
  body += "<input id='pass_len' type='range' min='12' max='64' value='20' oninput=\"setRangeText('pass_len','pass_len_label')\">";
  body += "<button class='btn btn-ghost' type='button' onclick=\"fillRandomPassword('password_field','pass_len','pass_len_label')\">Generate secure password</button>";
  body += "<p class='small muted'>Each generated password is random, strong, and checked against the current portal session and stored vault values.</p></div>";
  body += "</div>";
  body += "<details><summary>Advanced</summary><label>TOTP Base32 secret or otpauth:// URI</label><input name='totp' value='" + htmlEscape(tmp.totpSecret) + "' placeholder='Optional'></details>";
  body += "<button class='btn btn-primary' type='submit'>Save account</button></form></div>";
  body += "<script>window.__drpNameTouched=" + String(tmp.name[0] ? "true" : "false") + ";updateServicePreview();setRangeText('pass_len','pass_len_label');</script>";
  server_.send(200, "text/html", pageShell("Edit Account", body));
}

void PortalServer::renderGroup(const String& key) {
  std::vector<ProviderGroup> groups = buildGroups(vault_);
  for (const auto& g : groups) {
    if (g.key != key) continue;
    String body;
    body += "<div class='card'><div class='account-preview'>" + iconHtml(g.label, g.key, true) + "<div><h1>" + htmlEscape(g.label) + " Accounts</h1><p class='muted'>Choose the account you want to use.</p></div></div></div>";
    body += "<div class='card'><div class='account-grid'>";
    for (int idx : g.indices) {
      const VaultEntry& e = vault_.entry(idx);
      String display = e.name[0] ? String(e.name) : (g.label + " Account");
      body += "<a class='tile' href='/entry?i=" + String(idx) + "'>" + iconHtml(g.label, g.key, false) + "<div class='tile-main'><b>" + htmlEscape(display) + "</b><span class='muted'>" + htmlEscape(maskSecret(e.username)) + (e.totpSecret[0] ? " · TOTP" : "") + "</span></div><div class='chev'>&rsaquo;</div></a>";
    }
    body += "</div></div>";
    server_.send(200, "text/html", pageShell(g.label + " Accounts", body));
    return;
  }
  renderHome();
}

void PortalServer::renderEntryPage(int index, const String& message, bool error) {
  if (index < 0 || static_cast<size_t>(index) >= vault_.count()) {
    renderHome();
    return;
  }
  const VaultEntry& e = vault_.entry(index);
  String provider = providerLabelFor(e);
  String key = providerKeyFor(e);
  String display = e.name[0] ? String(e.name) : (provider + " Account");
  String body;
  body += "<div class='card'><div class='account-preview'>" + iconHtml(provider, key, false) + "<div><h1>" + htmlEscape(display) + "</h1><p class='muted'>" + htmlEscape(hostLabel(e.site)) + "</p></div></div>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<div class='grid'>";
  body += "<div class='stat'><span class='muted'>Username</span><b style='font-size:16px'>" + htmlEscape(maskSecret(e.username)) + "</b></div>";
  body += "<div class='stat'><span class='muted'>Password</span><b style='font-size:16px'>" + String(e.password[0] ? "Stored" : "Empty") + "</b></div>";
  body += "<div class='stat'><span class='muted'>TOTP</span><b style='font-size:16px'>" + String(e.totpSecret[0] ? "Ready" : "Not set") + "</b></div>";
  body += "</div></div>";
  body += "<div class='card'><h2>Quick actions</h2><div class='action-grid'>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='0'><button class='btn btn-accent' type='submit'>Type username</button></form>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='1'><button class='btn btn-accent' type='submit'>Type password</button></form>";
  body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='2'><button class='btn btn-primary' type='submit'>Type both</button></form>";
  if (e.totpSecret[0]) body += "<form method='POST' action='/type'><input type='hidden' name='i' value='" + String(index) + "'><input type='hidden' name='action' value='3'><button class='btn btn-ghost' type='submit'>Type TOTP</button></form>";
  body += "</div><p class='muted small'>These actions make the device type through USB HID or Bluetooth HID, depending on the active HID mode.</p></div>";
  body += "<div class='nav'><a href='/edit?i=" + String(index) + "'>Edit</a><a href='/delete?i=" + String(index) + "' class='btn btn-danger'>Delete</a><a href='/'>Back</a></div>";
  server_.send(200, "text/html", pageShell(display, body));
}

void PortalServer::renderBackup(const String& message, bool error, const String& exported) {
  String body;
  body += "<div class='card'><h1>Encrypted backup</h1><p class='muted'>Export creates an encrypted JSON blob. Store it offline and keep the passphrase separate.</p>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<form method='POST' action='/export'><label>Backup passphrase</label><input name='passphrase' type='password'><button class='btn btn-primary' type='submit'>Generate backup</button></form>";
  if (!exported.isEmpty()) {
    body += "<label>Backup payload</label><textarea readonly>" + htmlEscape(exported) + "</textarea>";
  }
  body += "</div><div class='card'><h2>Restore backup</h2><form method='POST' action='/import'><label>Backup passphrase</label><input name='passphrase' type='password'>";
  body += "<label>Backup JSON</label><textarea name='payload' placeholder='Paste backup JSON here'></textarea><button class='btn btn-accent' type='submit'>Import backup</button></form></div>";
  server_.send(200, "text/html", pageShell("Backup", body));
}

void PortalServer::renderImportPage(const String& message, bool error, const String& detected, size_t parsed, size_t accepted) {
  String body;
  body += "<div class='card'><h1>Password import</h1><p class='muted'>Import CSV exports from Chrome / Google Password Manager, Apple Passwords, 1Password, Bitwarden, or a generic URL/username/password CSV. The import happens only after the portal login screen; nothing is imported from the device display.</p>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  if (!detected.isEmpty()) {
    body += "<p><span class='pill'>Detected: " + htmlEscape(detected) + "</span><span class='pill'>Parsed rows: " + String(parsed) + "</span><span class='pill'>Imported: " + String(accepted) + "</span></p>";
  }
  body += "<form method='POST' action='/imports'><div class='grid'>";
  body += "<div><label>Import format</label><select name='format'>";
  for (int i = 0; i <= 5; ++i) {
    body += "<option value='" + String(i) + "'>" + String(csvImportKindLabel(static_cast<CsvImportKind>(i))) + "</option>";
  }
  body += "</select></div>";
  body += "<div><label>Behavior</label><select name='replace_existing'><option value='0'>Merge / update matching rows</option><option value='1'>Replace vault contents first</option></select></div></div>";
  body += "<label>Load CSV file from this device</label><input type='file' accept='.csv,text/csv,.txt' onchange=\"loadLocalFileToField(this,'csv_payload')\">";
  body += "<label>CSV text</label><textarea id='csv_payload' name='csv' placeholder='Paste exported CSV here or use the file picker above'></textarea>";
  body += "<button class='btn btn-primary' type='submit'>Import passwords</button></form></div>";
  body += "<div class='card'><h2>Supported export notes</h2><ul>";
  body += "<li>Chrome / Google Password Manager CSV using url, username, password columns.</li>";
  body += "<li>Apple Passwords CSV exports from macOS / iPhone / iPad.</li>";
  body += "<li>1Password CSV with title, website, username, password, one-time password, and notes fields.</li>";
  body += "<li>Bitwarden CSV with login_uri, login_username, login_password, and optional totp fields.</li>";
  body += "</ul><p class='muted small'>Tip: after importing, review your entries and delete the original CSV from the computer or phone you used for the import.</p></div>";
  server_.send(200, "text/html", pageShell("Import CSV", body));
}

void PortalServer::renderSettings(const String& message, bool error) {
  String body;
  body += "<div class='card'><h1>Device settings</h1>";
  if (!message.isEmpty()) body += "<p class='" + String(error ? "bad" : "good") + "'>" + htmlEscape(message) + "</p>";
  body += "<form method='POST' action='/settings'>";
  body += "<div class='grid'>";
  body += "<div><label>Device name</label><input name='device_name' value='" + htmlEscape(settings_.deviceName) + "'></div>";
  body += "<div><label>Portal SSID</label><input value='Dr. Passwords' readonly></div>";
  body += "<div><label>Portal Wi-Fi password</label><input value='Auto-generated 16 digits on every reboot' readonly></div>";
  body += "<div><label>BLE name</label><input name='ble_name' value='" + htmlEscape(settings_.bleName) + "'></div>";
  body += "<div><label>Auto-lock (seconds)</label><input name='auto_lock' value='" + String(settings_.autoLockSec) + "'></div>";
  body += "<div><label>Brightness (16-255)</label><input name='brightness' value='" + String(settings_.brightness) + "'></div>";
  body += "<div><label>Theme</label><select name='theme'>";
  for (int i = 0; i < 3; ++i) body += "<option value='" + String(i) + "'" + String(settings_.theme == i ? " selected" : "") + ">" + themeName(i) + "</option>";
  body += "</select></div>";
  body += "<div><label>HID Mode</label><select name='hid_mode'>";
  body += "<option value='0'" + String(settings_.hidMode == 0 ? " selected" : "") + ">USB only</option>";
  body += "<option value='1'" + String(settings_.hidMode == 1 ? " selected" : "") + ">Bluetooth only</option>";
  body += "<option value='2'" + String(settings_.hidMode == 2 ? " selected" : "") + ">USB + Bluetooth</option>";
  body += "</select></div></div>";
  body += "<button class='btn btn-primary' type='submit'>Save settings</button></form></div>";
  body += "<div class='card'><h2>Time for TOTP</h2><p class='muted'>Keep the device fully offline. This button sends your current browser time directly to the device over the local portal and enables TOTP without internet.</p><button class='btn btn-accent' type='button' onclick='syncBrowserTime()'>Use browser time now</button></div>";
  body += "<div class='card'><h2>Security</h2><form method='POST' action='/change_pin'><div class='grid'>";
  body += "<div><label>Current PIN</label><input name='old_pin' maxlength='4'></div><div><label>New PIN</label><input name='new_pin' maxlength='4'></div></div><button class='btn btn-accent' type='submit'>Change PIN</button></form>";
  body += "</div>";
  server_.send(200, "text/html", pageShell("Settings", body));
}

void PortalServer::registerRoutes() {
  server_.on("/", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderHome();
  });

  server_.on("/login", HTTP_POST, [this]() {
    String code = server_.arg("code");
    code.trim();
    if (code != portalCode_) return renderLogin("Wrong portal code.");
    touchAuth();
    sessionToken_ = randomToken();
    server_.sendHeader("Set-Cookie", "SID=" + sessionToken_ + "; HttpOnly; SameSite=Strict");
    server_.sendHeader("Location", "/");
    server_.send(302, "text/plain", "OK");
  });

  server_.on("/logout", HTTP_GET, [this]() {
    server_.sendHeader("Set-Cookie", "SID=deleted; expires=Thu, 01 Jan 1970 00:00:00 GMT");
    renderLogin("Logged out.");
  });

  server_.on("/edit", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    renderEditForm(i);
  });

  server_.on("/group", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderGroup(server_.arg("k"));
  });

  server_.on("/entry", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    renderEntryPage(i);
  });

  server_.on("/save", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int idx = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    bool edit = idx >= 0 && static_cast<size_t>(idx) < vault_.count();
    VaultEntry e = {};
    e.sendMode = static_cast<uint8_t>(SendMode::UsernameTabPassword);
    if (edit) e = vault_.entry(idx);
    safeCopy(e.site, server_.arg("site"), sizeof(e.site));
    safeCopy(e.name, server_.arg("name"), sizeof(e.name));
    safeCopy(e.username, server_.arg("user"), sizeof(e.username));
    safeCopy(e.password, server_.arg("pass"), sizeof(e.password));
    safeCopy(e.totpSecret, server_.arg("totp"), sizeof(e.totpSecret));
    String site = String(e.site);
    site.trim();
    if (!site.length()) return renderEditForm(idx, "Site or app is required.");
    if (!e.name[0]) {
      String autoName = providerLabelFor(e) + " Account";
      safeCopy(e.name, autoName, sizeof(e.name));
    }
    if (!vault_.addOrUpdate(idx, e)) return renderEditForm(idx, "Failed to save account.");
    server_.sendHeader("Location", edit ? ("/entry?i=" + String(idx)) : "/");
    server_.send(302, "text/plain", "Saved");
  });

  server_.on("/delete", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.arg("i").toInt();
    vault_.remove(i);
    server_.sendHeader("Location", "/");
    server_.send(302, "text/plain", "Deleted");
  });

  server_.on("/generate_password", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    size_t length = server_.hasArg("len") ? static_cast<size_t>(server_.arg("len").toInt()) : 20;
    String generated = generateStrongPassword(length);
    if (generated.isEmpty()) {
      server_.send(500, "text/plain", "");
      return;
    }
    server_.send(200, "text/plain", generated);
  });

  server_.on("/type", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    int i = server_.hasArg("i") ? server_.arg("i").toInt() : -1;
    uint8_t action = server_.hasArg("action") ? static_cast<uint8_t>(server_.arg("action").toInt()) : 2;
    bool ok = sendCb_ ? sendCb_(i, action) : false;
    renderEntryPage(i, ok ? "Action sent to the device." : "Failed to send action.", !ok);
  });

  server_.on("/imports", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderImportPage();
  });

  server_.on("/imports", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    CsvImportReport report;
    String parseError;
    CsvImportKind kind = static_cast<CsvImportKind>(server_.arg("format").toInt());
    if (!parseImportedCsv(server_.arg("csv"), kind, report, parseError)) {
      return renderImportPage(parseError, true);
    }
    size_t accepted = 0;
    String importError;
    if (!vault_.importEntries(report.entries, server_.arg("replace_existing") == "1", accepted, importError)) {
      return renderImportPage(importError, true, report.detectedFormat, report.parsedRows, accepted);
    }
    renderImportPage("Passwords imported successfully.", false, report.detectedFormat, report.parsedRows, accepted);
  });

  server_.on("/backup", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderBackup();
  });

  server_.on("/export", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String passphrase = server_.arg("passphrase");
    if (passphrase.length() < 6) return renderBackup("Use at least 6 characters for backup passphrase.", true);
    String payload = vault_.exportBackup(passphrase);
    if (payload.isEmpty()) return renderBackup("Backup generation failed.", true);
    renderBackup("Backup generated successfully.", false, payload);
  });

  server_.on("/import", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String error;
    if (!vault_.importBackup(server_.arg("passphrase"), server_.arg("payload"), error)) {
      return renderBackup(error, true);
    }
    renderBackup("Backup imported successfully.", false);
  });

  server_.on("/settings", HTTP_GET, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderSettings();
  });

  server_.on("/settings", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    safeCopy(settings_.deviceName, server_.arg("device_name"), sizeof(settings_.deviceName));
    safeCopy(settings_.apSsid, kDefaultApSsid, sizeof(settings_.apSsid));
    settings_.apPassword[0] = '\0';
    safeCopy(settings_.bleName, server_.arg("ble_name"), sizeof(settings_.bleName));
    settings_.autoLockSec = max(15, server_.arg("auto_lock").toInt());
    settings_.brightness = constrain(server_.arg("brightness").toInt(), 16, 255);
    settings_.theme = server_.arg("theme").toInt();
    settings_.hidMode = server_.arg("hid_mode").toInt();
    if (settingsCb_) settingsCb_(settings_);
    renderSettings("Settings saved. The portal SSID stays fixed and the Wi-Fi password refreshes on the next reboot.", false);
  });

  server_.on("/change_pin", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    String oldPin = server_.arg("old_pin");
    String newPin = server_.arg("new_pin");
    if (newPin.length() != kPinLength) return renderSettings("PIN must be 4 digits.", true);
    if (!pinCb_ || !pinCb_(oldPin, newPin)) return renderSettings("PIN change failed.", true);
    renderSettings("PIN changed successfully.", false);
  });

  server_.on("/set_time", HTTP_POST, [this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    uint32_t epoch = static_cast<uint32_t>(server_.arg("epoch").toInt());
    bool ok = setTimeCb_ ? setTimeCb_(epoch) : false;
    server_.send(200, "text/plain", ok ? "Device time updated for TOTP." : "Time update failed.");
  });

  server_.onNotFound([this]() {
    if (!isAuthorized()) return renderLogin();
    touchAuth();
    renderHome();
  });
}

void PortalServer::begin(const String& portalPassword, const String& portalCode,
                         SaveSettingsCallback settingsCb, ChangePinCallback pinCb, SyncTimeCallback syncCb,
                         SendActionCallback sendCb, SetTimeCallback setTimeCb) {
  stop();
  settingsCb_ = settingsCb;
  pinCb_ = pinCb;
  syncCb_ = syncCb;
  sendCb_ = sendCb;
  setTimeCb_ = setTimeCb;
  portalPassword_ = portalPassword;
  portalCode_ = portalCode;
  sessionToken_ = randomToken();
  WiFi.mode(WIFI_AP);
  WiFi.softAP(settings_.apSsid[0] ? settings_.apSsid : kDefaultApSsid, portalPassword_.c_str());
  dns_.start(53, "*", WiFi.softAPIP());
  if (!routesRegistered_) {
    static const char* headers[] = {"Cookie"};
    server_.collectHeaders(headers, 1);
    registerRoutes();
    routesRegistered_ = true;
  }
  server_.begin();
  active_ = true;
  startedAt_ = millis();
  lastAuthMs_ = 0;
}

void PortalServer::stop() {
  if (!active_) return;
  dns_.stop();
  server_.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  active_ = false;
}

void PortalServer::loop() {
  if (!active_) return;
  dns_.processNextRequest();
  server_.handleClient();
  if (millis() - startedAt_ > kPortalAutoStopMs) stop();
}

bool PortalServer::active() const { return active_; }
uint32_t PortalServer::startedAt() const { return startedAt_; }
String PortalServer::apIp() const { return WiFi.softAPIP().toString(); }

}  // namespace drp
