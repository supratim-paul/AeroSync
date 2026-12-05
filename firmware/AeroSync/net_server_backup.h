// WiFi, recovery hotspot, device web pages and sync with the local server.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include "config.h"
#include "safety.h"
#include "pages.h"

WebServer server(80);
DNSServer dns;
Preferences prefs;

static String wifiSsid, wifiPass, serverUrl;
static String trySsid, tryPass;
static bool trying = false, tryFromServer = false, tryJoined = false;
static unsigned long tryStart = 0, lastRetry = 0, offlineSince = 0, apCloseAt = 0, lastUpload = 0;
static bool apOn = false, mdnsOn = false, serverOK = false;
static uint32_t bootId = 0, sampleSeq = 0;
static String ackId = "", workingId = "", wifiResult = "";
static String portalStatus = "Waiting for details";

static String jsonEscape(const String& in) {
  String o;
  for (size_t i = 0; i < in.length(); i++) {
    char c = in[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 32) o += c;
  }
  return o;
}

static String alertText(uint8_t mask) {
  const char* names[HZ_COUNT] = {"FLAME", "CO", "GAS", "HOT", "ALCOHOL"};
  String s;
  for (int i = 0; i < HZ_COUNT; i++) if (mask & BIT_OF(i)) { s += names[i]; s += ' '; }
  s.trim();
  return s;
}

static const char* boolText(bool b) { return b ? "true" : "false"; }

String buildJson() {
  Snapshot d = snapshot();
  String j = "{";
  j += "\"boot\":" + String(bootId) + ",\"seq\":" + String(sampleSeq);
  j += ",\"temp\":" + (d.dhtOK ? String(d.temperature, 1) : String("null"));
  j += ",\"hum\":"  + (d.dhtOK ? String(d.humidity, 1)    : String("null"));
  j += ",\"co\":" + String(d.coRaw) + ",\"gas\":" + String(d.gasRaw);
  j += ",\"mq3\":" + (MQ3_INSTALLED ? String(d.alcRaw) : String("null"));
  j += ",\"coBase\":" + String(d.coBase) + ",\"gasBase\":" + String(d.gasBase) + ",\"mq3Base\":" + String(d.alcBase);
  j += ",\"baseline\":" + String(boolText(d.baselineSet));
  j += ",\"limit\":" + String(GAS_RISE_LIMIT) + ",\"mq3Limit\":" + String(MQ3_RISE_LIMIT);
  j += ",\"tempLimit\":" + String(TEMP_LIMIT_C, 1);
  j += ",\"flame\":" + String(boolText(d.flame));
  j += ",\"mask\":" + String(d.activeMask) + ",\"mutedMask\":" + String(d.mutedMask);
  j += ",\"hzSeq\":[";
  for (int i = 0; i < HZ_COUNT; i++) { if (i) j += ','; j += String(d.seq[i]); }
  j += "],\"alert\":" + String(boolText(d.activeMask != 0));
  j += ",\"alertText\":\"" + alertText(d.activeMask) + "\"";
  j += ",\"muted\":" + String(boolText(d.activeMask && !(d.activeMask & ~d.mutedMask)));
  j += ",\"warmup\":" + String(d.warmupLeft);
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"rssi\":" + (WiFi.status() == WL_CONNECTED ? String(WiFi.RSSI()) : String("null"));
  j += ",\"ssid\":\"" + jsonEscape(WiFi.SSID()) + "\"";
  j += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
  j += ",\"ack\":\"" + ackId + "\",\"wifiResult\":\"" + wifiResult + "\"}";
  return j;
}

// ---------------- WiFi changes with automatic rollback ----------------
static void startAp() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(SETUP_AP_SSID, SETUP_AP_PASS);
  dns.start(53, "*", WiFi.softAPIP());
  apOn = true;
  Serial.println("Setup hotspot open: " SETUP_AP_SSID "  http://192.168.4.1/wifi");
}

static void stopAp() {
  if (!apOn) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apOn = false;
}

static void connectTo(const String& s, const String& p) {
  WiFi.disconnect();
  WiFi.begin(s.c_str(), p.c_str());
}

static void beginTrial(const String& s, const String& p, bool fromServer) {
  trySsid = s; tryPass = p; tryFromServer = fromServer;
  trying = true; tryJoined = false; serverOK = false; tryStart = millis();
  portalStatus = "Connecting, please wait";
  connectTo(s, p);
}

static void finishTrial(bool ok) {
  trying = false;
  if (ok) {
    wifiSsid = trySsid; wifiPass = tryPass;
    prefs.putString("ssid", wifiSsid);
    prefs.putString("pass", wifiPass);
    portalStatus = "Connected. Device address: " + WiFi.localIP().toString();
    apCloseAt = millis() + 120000;
  } else {
    portalStatus = "Failed. Check the name and password. The previous network was restored.";
    connectTo(wifiSsid, wifiPass);
  }
  if (tryFromServer) { wifiResult = ok ? "ok" : "failed"; ackId = workingId; }
  trySsid = ""; tryPass = "";
}

static void wifiTick() {
  unsigned long now = millis();
  bool up = WiFi.status() == WL_CONNECTED;
  if (trying) {
    // Give the old link 2 s to drop before trusting the connected state
    if (up && now - tryStart > 2000 && WiFi.SSID() == trySsid) {
      tryJoined = true;
      // A change sent from the dashboard is kept only if the server also answers
      if (!tryFromServer || serverOK) { finishTrial(true); return; }
    }
    if (now - tryStart > (tryJoined ? 40000UL : 20000UL)) finishTrial(false);
    return;
  }
  if (up) {
    offlineSince = 0;
    if (!mdnsOn) {
      mdnsOn = MDNS.begin(MDNS_HOST);
      Serial.println("Device view: http://" + WiFi.localIP().toString());
    }
    if (apOn && apCloseAt == 0) apCloseAt = now + 120000;
    if (apOn && now > apCloseAt) stopAp();
    return;
  }
  mdnsOn = false; serverOK = false; apCloseAt = 0;
  if (offlineSince == 0) offlineSince = now;
  if (now - offlineSince > 45000) startAp();
  if (now - lastRetry > 30000) { lastRetry = now; connectTo(wifiSsid, wifiPass); }
}

// ---------------- Server sync ----------------
static String fromHex(const String& h) {
  String o;
  if (h == "-") return o;
  for (size_t i = 0; i + 1 < h.length(); i += 2)
    o += (char)strtol(h.substring(i, i + 2).c_str(), nullptr, 16);
  return o;
}

static String word_(const String& line, int n) {
  int start = 0;
  for (int i = 0; i < n; i++) {
    start = line.indexOf(' ', start);
    if (start < 0) return "";
    start++;
  }
  int end = line.indexOf(' ', start);
  return end < 0 ? line.substring(start) : line.substring(start, end);
}

// Reply format:  CMD <id> MUTE <mask> | CMD <id> RECAL | CMD <id> WIFI <hexSsid> <hexPass>
void runCommand(String reply) {
  reply.trim();
  if (!reply.startsWith("CMD ")) return;
  String id = word_(reply, 1), kind = word_(reply, 2);
  if (id == ackId || (trying && id == workingId)) return;     // already handled
  if (kind == "MUTE")       { requestMute((uint8_t)word_(reply, 3).toInt()); ackId = id; }
  else if (kind == "RECAL") { requestRecalibrate(); ackId = id; }
  else if (kind == "WIFI")  {
    String s = fromHex(word_(reply, 3)), p = fromHex(word_(reply, 4));
    if (s.length() == 0) return;
    workingId = id; wifiResult = "";
    beginTrial(s, p, true);
  }
}

static void syncServer() {
  if (WiFi.status() != WL_CONNECTED) { serverOK = false; return; }
  if (millis() - lastUpload < UPLOAD_MS) return;
  lastUpload = millis();
  sampleSeq++;
  WiFiClient client;
  HTTPClient http;
  http.setConnectTimeout(1500);
  http.setTimeout(2000);
  if (!http.begin(client, serverUrl + "/api/ingest")) { serverOK = false; return; }
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Key", DEVICE_KEY);
  int code = http.POST(buildJson());
  serverOK = (code == 200);
  String reply = serverOK ? http.getString() : String();
  http.end();
  if (serverOK) runCommand(reply);
  else Serial.printf("Server sync failed (%d)\n", code);
}

// ---------------- Device web pages ----------------
static void handleRoot() {
  if (apOn && server.client().localIP() == WiFi.softAPIP()) {
    server.send_P(200, "text/html", SETUP_PAGE);
    return;
  }
  server.send_P(200, "text/html", LOCAL_PAGE);
}

// Saving credentials needs the hotspot password, so others on the LAN cannot move the device
static void handleSave() {
  if (server.arg("key") != SETUP_AP_PASS) { server.send(403, "text/plain", "Wrong setup hotspot password."); return; }
  String s = server.arg("ssid"), p = server.arg("pass"), u = server.arg("server");
  if (s.length() < 1 || s.length() > 32 || p.length() > 63 || (p.length() > 0 && p.length() < 8)) {
    server.send(400, "text/plain", "Check the network name. A password needs 8 to 63 characters."); return;
  }
  if (u.length()) {
    if (!u.startsWith("http://")) { server.send(400, "text/plain", "Server address must start with http://"); return; }
    if (u.endsWith("/")) u.remove(u.length() - 1);
    serverUrl = u; prefs.putString("server", u);
  }
  beginTrial(s, p, false);
  server.send(200, "text/plain", portalStatus);
}

void netBegin() {
  bootId = esp_random();
  prefs.begin("aerosync", false);
  wifiSsid  = prefs.getString("ssid", DEFAULT_WIFI_SSID);
  wifiPass  = prefs.getString("pass", DEFAULT_WIFI_PASS);
  serverUrl = prefs.getString("server", DEFAULT_SERVER_URL);

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());

  server.on("/", handleRoot);
  server.on("/data",  []() { server.send(200, "application/json", buildJson()); });
  server.on("/mute",  []() { requestMuteToggle();  server.send(200, "text/plain", "ok"); });
  server.on("/recal", []() { requestRecalibrate(); server.send(200, "text/plain", "ok"); });
  server.on("/wifi",  []() { server.send_P(200, "text/html", SETUP_PAGE); });
  server.on("/wifi/save", HTTP_POST, handleSave);
  server.on("/wifi/status", []() { server.send(200, "text/plain", portalStatus); });
  server.onNotFound([]() {
    if (apOn) { server.sendHeader("Location", "http://192.168.4.1/wifi"); server.send(302, "text/plain", ""); }
    else server.send(404, "text/plain", "AeroSync: page not found. Open / for the device view.");
  });
  server.begin();
}

void netLoop() {
  if (apOn) dns.processNextRequest();
  server.handleClient();
  syncServer();
  wifiTick();
}
