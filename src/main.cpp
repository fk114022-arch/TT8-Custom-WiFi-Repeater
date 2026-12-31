/*
 * TT8 Custom Wi-Fi Repeater
 * Target: NodeMCU ESP8266 (ESP-12E / 30-pin)
 * NAT: ESP8266 Arduino Core LwIP v2 NAPT
 *
 * IMPORTANT: Build with an ESP8266 Arduino core configuration that enables
 * LWIP_FEATURES and IPv4 (LwIP v2 Higher Bandwidth). This source has not been
 * hardware-tested in this environment.
 */

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <EEPROM.h>
#include <lwip/napt.h>
#include <lwip/dns.h>

#define TT8_EEPROM_SIZE 512
#define TT8_MAGIC 0x54543831UL
#define NAPT_TABLE_SIZE 512
#define NAPT_PORTMAP_SIZE 16

struct Settings {
  uint32_t magic;
  char staSsid[33];
  char staPass[65];
  char apSsid[33];
  char apPass[65];
  char adminPass[33];
};

Settings cfg;
ESP8266WebServer server(80);
unsigned long lastReconnectAttempt = 0;
unsigned long lastStatusLog = 0;
bool naptReady = false;
bool naptEnabled = false;

const IPAddress AP_IP(192, 168, 4, 1);
const IPAddress AP_GW(192, 168, 4, 1);
const IPAddress AP_MASK(255, 255, 255, 0);
const IPAddress PUBLIC_DNS(1, 1, 1, 1);

String htmlEscape(const String &s) {
  String o; o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') o += F("&amp;");
    else if (c == '<') o += F("&lt;");
    else if (c == '>') o += F("&gt;");
    else if (c == '\"') o += F("&quot;");
    else if (c == '\'') o += F("&#39;");
    else o += c;
  }
  return o;
}

String jsonEscape(const String &s) {
  String o; o.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\' || c == '\"') { o += '\\'; o += c; }
    else if (c == '\n') o += F("\\n");
    else if (c == '\r') o += F("\\r");
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}

void setDefaults() {
  memset(&cfg, 0, sizeof(cfg));
  cfg.magic = TT8_MAGIC;
  strlcpy(cfg.staSsid, "", sizeof(cfg.staSsid));
  strlcpy(cfg.staPass, "", sizeof(cfg.staPass));
  strlcpy(cfg.apSsid, "TT8", sizeof(cfg.apSsid));
  strlcpy(cfg.apPass, "tt888888", sizeof(cfg.apPass));
  strlcpy(cfg.adminPass, "t8888", sizeof(cfg.adminPass));
}

void loadSettings() {
  EEPROM.begin(TT8_EEPROM_SIZE);
  EEPROM.get(0, cfg);
  if (cfg.magic != TT8_MAGIC || cfg.apSsid[0] == 0 || strlen(cfg.apPass) < 8 || cfg.adminPass[0] == 0) {
    setDefaults();
    EEPROM.put(0, cfg);
    EEPROM.commit();
  }
  cfg.staSsid[32] = 0; cfg.staPass[64] = 0;
  cfg.apSsid[32] = 0; cfg.apPass[64] = 0; cfg.adminPass[32] = 0;
}

bool saveSettings() {
  cfg.magic = TT8_MAGIC;
  EEPROM.put(0, cfg);
  return EEPROM.commit();
}

bool requireAuth() {
  if (server.authenticate("admin", cfg.adminPass)) return true;
  server.requestAuthentication(BASIC_AUTH, "TT8 Admin", "Login required");
  return false;
}

void startAP() {
  WiFi.softAPConfig(AP_IP, AP_GW, AP_MASK);
  // AP and STA share one radio; AP channel follows the connected upstream AP.
  bool ok = WiFi.softAP(cfg.apSsid, cfg.apPass, 1, false, 8);
  Serial.printf("[TT8] SoftAP %s, IP=%s\n", ok ? "started" : "FAILED", WiFi.softAPIP().toString().c_str());
  // Use a public resolver so clients can resolve names through NAPT even
  // when the upstream router's DNS address changes.
  WiFi.softAPDhcpServer().setDns(PUBLIC_DNS);
}

void startStation() {
  if (cfg.staSsid[0] == 0) {
    Serial.println(F("[TT8] No upstream SSID configured; AP/admin remain available."));
    return;
  }
  WiFi.begin(cfg.staSsid, cfg.staPass);
  Serial.printf("[TT8] Connecting to upstream SSID: %s\n", cfg.staSsid);
}

void enableNaptIfReady() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (!naptReady) {
    err_t e = ip_napt_init(NAPT_TABLE_SIZE, NAPT_PORTMAP_SIZE);
    Serial.printf("[TT8] ip_napt_init=%d (ERR_OK=%d)\n", (int)e, (int)ERR_OK);
    naptReady = (e == ERR_OK);
  }
  if (naptReady && !naptEnabled) {
    err_t e = ip_napt_enable_no(SOFTAP_IF, 1);
    Serial.printf("[TT8] NAPT enable=%d (ERR_OK=%d)\n", (int)e, (int)ERR_OK);
    naptEnabled = (e == ERR_OK);
  }
}

void disableNapt() {
  if (naptReady && naptEnabled) {
    ip_napt_enable_no(SOFTAP_IF, 0);
    naptEnabled = false;
  }
}

String pageHtml() {
  String h;
  h.reserve(5000);
  h += F("<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
         "<meta charset='utf-8'><title>TT8 Admin</title><style>"
         "body{font:15px Arial;background:#f2f4f7;margin:0;color:#17202a}.wrap{max-width:620px;margin:20px auto;padding:14px}"
         ".card{background:white;padding:18px;border-radius:14px;box-shadow:0 2px 12px #0001;margin:12px 0}"
         "h2{margin:4px 0 14px}label{display:block;font-weight:bold;margin:12px 0 5px}"
         "input,select,button{box-sizing:border-box;width:100%;padding:12px;border:1px solid #ccd2d8;border-radius:8px;font-size:16px}"
         "button{background:#1769aa;color:white;border:0;margin-top:10px;font-weight:bold}small,.muted{color:#667085}"
         ".status{padding:10px;background:#edf6ff;border-radius:8px;line-height:1.6}</style></head><body><div class='wrap'>"
         "<div class='card'><h2>TT8 Wi-Fi Repeater</h2><div class='status'>AP: <b>");
  h += htmlEscape(cfg.apSsid);
  h += F("</b><br>AP IP: 192.168.4.1<br>Upstream: ");
  h += (WiFi.status() == WL_CONNECTED ? F("Connected") : F("Disconnected / reconnecting"));
  h += F("<br>NAPT: ");
  h += (naptEnabled ? F("Enabled") : F("Waiting for upstream"));
  h += F("<br>STA IP: "); h += WiFi.localIP().toString();
  h += F("</div></div><form method='POST' action='/save'><div class='card'><h3>1. Main Wi-Fi</h3>"
         "<button type='button' onclick='scan()'>Scan Wi-Fi Networks</button><label>Select Main Wi-Fi</label>"
         "<select id='networks' onchange=\"document.getElementById('ssid').value=this.value\"><option value=''>Scan to list networks</option></select>"
         "<label>Main Wi-Fi SSID</label><input id='ssid' name='ssid' maxlength='32' value='");
  h += htmlEscape(cfg.staSsid);
  h += F("'><label>Main Wi-Fi Password</label><input name='staPass' type='password' maxlength='64' placeholder='Leave blank for open network'></div>"
         "<div class='card'><h3>2. TT8 Wi-Fi</h3><label>Repeater SSID</label><input name='apSsid' maxlength='32' required value='");
  h += htmlEscape(cfg.apSsid);
  h += F("'><label>Repeater Password (minimum 8 characters)</label><input name='apPass' type='password' minlength='8' maxlength='63' placeholder='Blank keeps current password'></div>"
         "<div class='card'><h3>3. Admin Panel</h3><label>New Admin Password</label><input name='adminPass' type='password' minlength='4' maxlength='32' placeholder='Enter new admin password'></div>"
         "<button type='submit'>Save Settings & Restart TT8</button></form><p class='muted'>After changing Wi-Fi credentials, reconnect using the new TT8 network.</p></div>"
         "<script>async function scan(){let s=document.getElementById('networks');s.innerHTML='<option>Scanning...</option>';try{let r=await fetch('/scan');let a=await r.json();s.innerHTML='';a.forEach(n=>{let o=document.createElement('option');o.value=n.ssid;o.textContent=n.ssid+' ('+n.rssi+' dBm)'+(n.secure?' 🔒':'');s.appendChild(o)});if(!a.length)s.innerHTML='<option>No networks found</option>';}catch(e){s.innerHTML='<option>Scan failed</option>'}}</script></body></html>");
  return h;
}

void handleRoot() {
  if (!requireAuth()) return;
  server.send(200, "text/html; charset=utf-8", pageHtml());
}

void handleScan() {
  if (!requireAuth()) return;
  int count = WiFi.scanNetworks(false, true);
  String out = "[";
  for (int i = 0; i < count; i++) {
    if (i) out += ',';
    out += "{\"ssid\":\"" + jsonEscape(WiFi.SSID(i)) + "\",\"rssi\":" + String(WiFi.RSSI(i)) +
           ",\"secure\":" + String(WiFi.encryptionType(i) != ENC_TYPE_NONE ? "true" : "false") + "}";
  }
  out += "]";
  WiFi.scanDelete();
  server.send(200, "application/json", out);
}

void handleSave() {
  if (!requireAuth()) return;
  String ssid = server.arg("ssid");
  String staPass = server.arg("staPass");
  String apSsid = server.arg("apSsid");
  String apPass = server.arg("apPass");
  String adminPass = server.arg("adminPass");
  if (apSsid.length() < 1 || apSsid.length() > 32 || (apPass.length() > 0 && (apPass.length() < 8 || apPass.length() > 63)) ||
      ssid.length() > 32 || staPass.length() > 64 || adminPass.length() > 32 || (adminPass.length() > 0 && adminPass.length() < 4)) {
    server.send(400, "text/plain", "Invalid settings. Check SSID/password lengths."); return;
  }
  strlcpy(cfg.staSsid, ssid.c_str(), sizeof(cfg.staSsid));
  // Empty STA password is valid for open Wi-Fi; the form currently sends blank.
  strlcpy(cfg.staPass, staPass.c_str(), sizeof(cfg.staPass));
  strlcpy(cfg.apSsid, apSsid.c_str(), sizeof(cfg.apSsid));
  if (apPass.length()) strlcpy(cfg.apPass, apPass.c_str(), sizeof(cfg.apPass));
  if (adminPass.length()) strlcpy(cfg.adminPass, adminPass.c_str(), sizeof(cfg.adminPass));
  if (!saveSettings()) { server.send(500, "text/plain", "Flash save failed"); return; }
  server.send(200, "text/html", "<html><meta name='viewport' content='width=device-width'><body><h3>Settings saved. TT8 is restarting...</h3></body></html>");
  delay(700);
  ESP.restart();
}

void handleNotFound() {
  if (!requireAuth()) return;
  server.sendHeader("Location", "http://192.168.4.1/", true);
  server.send(302, "text/plain", "Redirecting to TT8 Admin");
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println(); Serial.println(F("=== TT8 Custom Wi-Fi Repeater ==="));
  loadSettings();

  WiFi.persistent(false);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleepMode(WIFI_NONE_SLEEP);
  startAP();                         // Keep setup/admin AP available at all times.
  startStation();                    // Connect to saved upstream if configured.

  server.on("/", HTTP_GET, handleRoot);
  server.on("/scan", HTTP_GET, handleScan);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println(F("[TT8] Admin panel: http://192.168.4.1/"));
}

void loop() {
  server.handleClient();
  if (WiFi.status() == WL_CONNECTED) {
    enableNaptIfReady();
  } else {
    disableNapt();
    if (cfg.staSsid[0] && millis() - lastReconnectAttempt > 15000) {
      lastReconnectAttempt = millis();
      Serial.println(F("[TT8] Upstream disconnected; retrying..."));
      WiFi.disconnect(false);
      WiFi.begin(cfg.staSsid, cfg.staPass);
    }
  }
  if (millis() - lastStatusLog > 30000) {
    lastStatusLog = millis();
    Serial.printf("[TT8] STA=%s AP clients=%u freeHeap=%u NAPT=%s\n",
      WiFi.status() == WL_CONNECTED ? "connected" : "offline",
      WiFi.softAPgetStationNum(), ESP.getFreeHeap(), naptEnabled ? "on" : "off");
  }
  yield();
}
