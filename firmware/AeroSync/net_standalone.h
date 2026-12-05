// Standalone AeroSync dashboard server. Serves the original dashboard from LittleFS.
#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <math.h>
#include "config.h"
#include "safety.h"

WebServer server(80);
DNSServer dns;
Preferences prefs;
static String wifiSsid, wifiPass;
static bool apOn=false, mdnsOn=false;
static unsigned long lastSample=0, lastSeen=0;
static uint32_t bootId=0, sampleSeq=0;
static const int HISTORY_N=360; // 12 minutes at 2-second sampling
struct Hist { uint64_t t; float temp,hum; int mq2,mq3,mq7; uint8_t mask; };
static Hist hist[HISTORY_N];
static int histHead=0,histCount=0;
static uint32_t hzSeqPrev[HZ_COUNT]={0};
static String eventsJson="[]";
static uint64_t eventStarted[HZ_COUNT]={0};
static uint64_t clockMs(){ time_t t=time(nullptr); return t>1700000000 ? (uint64_t)t*1000ULL : (uint64_t)millis(); }
static const char* hzName[HZ_COUNT]={"Flame detected","Carbon monoxide (MQ7)","Gas or smoke (MQ2)","High temperature","Alcohol or vapour (MQ3)"};
static const char* hzKey[HZ_COUNT]={"flame","co","gas","temp","mq3"};
static const char* hzUnit[HZ_COUNT]={"","counts","counts","°C","counts"};
static String liveEvents(){
  Snapshot d=snapshot(); StaticJsonDocument<2200> doc; JsonArray a=doc.to<JsonArray>();
  for(int i=0;i<HZ_COUNT;i++) if(d.activeMask & BIT_OF(i)){
    if(!eventStarted[i]) eventStarted[i]=clockMs();
    JsonObject e=a.createNestedObject(); e["hazard"]=hzKey[i];e["name"]=hzName[i];
    e["started"]=eventStarted[i];e["ended"]=nullptr;e["value"]=i==0?1:(i==1?d.coRaw:i==2?d.gasRaw:i==3?d.temperature:d.alcRaw);
    e["peak"]=e["value"];e["silenced"]=(d.mutedMask&BIT_OF(i))?clockMs():0;
    e["end_reason"]=nullptr;e["boot"]=bootId;e["hseq"]=d.seq[i];e["unit"]=hzUnit[i];
  } else eventStarted[i]=0;
  String out;serializeJson(doc,out);return out;
}

static String jsonDevice() {
  Snapshot d=snapshot();
  StaticJsonDocument<1200> doc;
  doc["boot"]=bootId; doc["seq"]=sampleSeq;
  if(d.dhtOK){doc["temp"]=d.temperature;doc["hum"]=d.humidity;}else{doc["temp"]=nullptr;doc["hum"]=nullptr;}
  doc["co"]=d.coRaw; doc["gas"]=d.gasRaw;
#if MQ3_INSTALLED
  doc["mq3"]=d.alcRaw;
#else
  doc["mq3"]=nullptr;
#endif
  doc["coBase"]=d.coBase; doc["gasBase"]=d.gasBase; doc["mq3Base"]=d.alcBase;
  doc["baseline"]=d.baselineSet; doc["limit"]=GAS_RISE_LIMIT; doc["mq3Limit"]=MQ3_RISE_LIMIT;
  doc["tempLimit"]=TEMP_LIMIT_C; doc["flame"]=d.flame; doc["mask"]=d.activeMask;
  doc["mutedMask"]=d.mutedMask; JsonArray seq=doc.createNestedArray("hzSeq");
  for(int i=0;i<HZ_COUNT;i++) seq.add(d.seq[i]);
  doc["alert"]=d.activeMask!=0; doc["alertText"]="";
  doc["muted"]=d.activeMask && !(d.activeMask & ~d.mutedMask);
  doc["warmup"]=d.warmupLeft; doc["uptime"]=millis()/1000;
  doc["rssi"]=WiFi.status()==WL_CONNECTED?WiFi.RSSI():0;
  doc["ssid"]=WiFi.status()==WL_CONNECTED?WiFi.SSID():wifiSsid;
  doc["ip"]=WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():"192.168.4.1";
  doc["ack"]=""; doc["wifiResult"]="";
  String out; serializeJson(doc,out); return out;
}
static void saveSample(){
  if(millis()-lastSample<2000)return;
  lastSample=millis(); sampleSeq++;
  Snapshot d=snapshot(); Hist &h=hist[histHead];
  h.t=clockMs(); h.temp=d.dhtOK?d.temperature:NAN; h.hum=d.dhtOK?d.humidity:NAN;
  h.mq2=d.gasRaw; h.mq3=d.alcRaw; h.mq7=d.coRaw; h.mask=d.activeMask;
  histHead=(histHead+1)%HISTORY_N; if(histCount<HISTORY_N)histCount++;
}
static String mime(String p){
  if(p.endsWith(".html"))return "text/html; charset=utf-8";
  if(p.endsWith(".css"))return "text/css";
  if(p.endsWith(".js"))return "application/javascript";
  if(p.endsWith(".svg"))return "image/svg+xml";
  if(p.endsWith(".ttf"))return "font/ttf";
  if(p.endsWith(".png"))return "image/png";
  return "application/octet-stream";
}
static void serveFile(String path){
  if(path=="/")path="/index.html";
  if(path.indexOf("..")>=0){server.send(400,"text/plain","Bad path");return;}
  if(!LittleFS.exists(path)){server.send(404,"text/plain","Not found");return;}
  File f=LittleFS.open(path,"r"); server.streamFile(f,mime(path)); f.close();
}
static void apiLive(){
  Snapshot d=snapshot();
  String device=jsonDevice();
  StaticJsonDocument<3000> doc;
  doc["online"]=WiFi.status()==WL_CONNECTED || apOn;
  doc["lastUpdate"]=clockMs();
  doc["serverTime"]=clockMs();
  StaticJsonDocument<1200> dd; deserializeJson(dd,device);
  doc["device"]=dd.as<JsonObject>();
  StaticJsonDocument<2200> ev; deserializeJson(ev,liveEvents()); doc["events"]=ev.as<JsonArray>();
  doc["database"]["ok"]=true; doc["database"]["error"]="";
  doc["command"]=nullptr;
  String out; serializeJson(doc,out); server.send(200,"application/json",out);
}
static void apiHistory(){
  String range=server.arg("range");
  uint32_t span=range=="live"?300000:range=="24h"?86400000:range=="7d"?604800000:3600000;
  uint32_t bucket=range=="live"?2000:range=="24h"?600000:range=="7d"?3600000:30000;
  uint64_t now=clockMs(), start=now>span?now-span:0;
  StaticJsonDocument<18000> doc;
  doc["range"]=range; doc["start"]=start; doc["end"]=now; doc["bucket"]=bucket;
  doc["oldest"]=histCount?hist[(histHead-histCount+HISTORY_N)%HISTORY_N].t:0;
  JsonArray points=doc.createNestedArray("points");
  // Retain most recent sample per bucket; averages are approximated by bucket samples.
  uint64_t lastBucket=UINT64_MAX; JsonObject p;
  for(int n=0;n<histCount;n++){
    Hist &h=hist[(histHead-histCount+n+HISTORY_N)%HISTORY_N];
    if(h.t<start)continue;
    uint64_t b=(h.t/bucket)*bucket;
    if(b!=lastBucket){p=points.createNestedObject();p["t"]=b;p["n"]=0;lastBucket=b;}
    if(isnan(h.temp))p["temp"]=nullptr;else p["temp"]=h.temp; if(isnan(h.hum))p["hum"]=nullptr;else p["hum"]=h.hum;
    p["mq2"]=h.mq2;p["mq3"]=h.mq3;p["mq7"]=h.mq7;
    p["temp_max"]=h.temp;p["mq2_max"]=h.mq2;p["mq3_max"]=h.mq3;p["mq7_max"]=h.mq7;p["flame"]=(h.mask&1);p["n"]=1;
  }
  StaticJsonDocument<2200> ev; deserializeJson(ev,liveEvents()); doc["events"]=ev.as<JsonArray>();
  String out; serializeJson(doc,out); server.send(200,"application/json",out);
}
static void apiCheck(){
  Snapshot d=snapshot(); StaticJsonDocument<2500> doc;
  doc["checkedAt"]=millis();doc["samples"]=histCount;
  JsonArray a=doc.createNestedArray("sensors");
  auto add=[&](const char*k,const char*n,const char*s,const char*detail){JsonObject x=a.createNestedObject();x["key"]=k;x["name"]=n;x["state"]=s;x["detail"]=detail;};
  add("dht","DHT22 temperature and humidity",d.dhtOK?"ok":"fault",d.dhtOK?"Temperature and humidity readings are responding.":"No valid reading. Check power and data wire.");
  add("mq2","MQ2 gas and smoke",d.gasRaw<20||d.gasRaw>4075?"fault":d.warmupLeft?"check":"ok","Check analog signal and wiring.");
#if MQ3_INSTALLED
  add("mq3","MQ3 alcohol and vapour",d.alcRaw<20||d.alcRaw>4075?"fault":d.warmupLeft?"check":"ok","Check analog signal and wiring.");
#else
  add("mq3","MQ3 alcohol and vapour","check","MQ3 is disabled in config.h.");
#endif
  add("mq7","MQ7 carbon monoxide",d.coRaw<20||d.coRaw>4075?"fault":d.warmupLeft?"check":"ok","Check analog signal and wiring.");
  add("flame","Flame sensor","manual","Cannot self-test; test carefully with a small flame.");
  String out;serializeJson(doc,out);server.send(200,"application/json",out);
}
static bool pinOK(){return server.arg("plain").length()>=0;}
static void postJson(){
  StaticJsonDocument<1024> doc; if(deserializeJson(doc,server.arg("plain"))){server.send(400,"application/json","{\"message\":\"Invalid JSON\"}");return;}
  String path=server.uri(), msg="Command accepted"; int code=200;
  if(path=="/api/mute"){
    int mask=doc["mask"]|0;if(mask<1||mask>31){code=400;msg="Invalid alert mask.";}else requestMute(mask);
  }else if(path=="/api/recalibrate"){
    if(String((const char*)(doc["pin"]|""))!=DASHBOARD_PIN){code=403;msg="Wrong dashboard PIN.";}else requestRecalibrate();
  }else if(path=="/api/wifi"){
    if(String((const char*)(doc["pin"]|""))!=DASHBOARD_PIN){code=403;msg="Wrong dashboard PIN.";}
    else {String s=doc["ssid"]|"",p=doc["password"]|"";if(!s.length()||s.length()>32||(p.length()&&p.length()<8)||p.length()>63){code=400;msg="Check network name and password.";}else{prefs.putString("ssid",s);prefs.putString("pass",p);wifiSsid=s;wifiPass=p;WiFi.disconnect();WiFi.begin(s.c_str(),p.c_str());msg="WiFi credentials saved. Reconnecting; dashboard may briefly disconnect.";}}
  }else{code=404;msg="Not found.";}
  StaticJsonDocument<256> out;out["message"]=msg;String body;serializeJson(out,body);server.send(code,"application/json",body);
}
void netBegin(){
  bootId=esp_random(); prefs.begin("aerosync",false);
  wifiSsid=prefs.getString("ssid",DEFAULT_WIFI_SSID);wifiPass=prefs.getString("pass",DEFAULT_WIFI_PASS);
  LittleFS.begin(true);
  WiFi.persistent(false);WiFi.mode(WIFI_STA);WiFi.begin(wifiSsid.c_str(),wifiPass.c_str());
  configTime(0,0,"pool.ntp.org","time.nist.gov");
  server.on("/api/live",HTTP_GET,apiLive);server.on("/api/history",HTTP_GET,apiHistory);server.on("/api/check",HTTP_GET,apiCheck);
  server.on("/api/mute",HTTP_POST,postJson);server.on("/api/recalibrate",HTTP_POST,postJson);server.on("/api/wifi",HTTP_POST,postJson);
  server.on("/api/export.csv",HTTP_GET,[](){
    String out="time,temp_c,humidity_pct,mq2,mq3,mq7,flame,hazard_mask\n";
    for(int n=0;n<histCount;n++){Hist &h=hist[(histHead-histCount+n+HISTORY_N)%HISTORY_N];
      out+=String((unsigned long)(h.t/1000))+",";
      out+=isnan(h.temp)?"":String(h.temp,1);out+=",";
      out+=isnan(h.hum)?"":String(h.hum,1);out+=",";
      out+=String(h.mq2)+","+String(h.mq3)+","+String(h.mq7)+","+String((h.mask&1)?1:0)+","+String(h.mask)+"\n";
    }
    server.sendHeader("Content-Disposition","attachment; filename=\"AeroSync-readings.csv\"");
    server.send(200,"text/csv",out);
  });
  server.onNotFound([](){if(server.uri().startsWith("/api/")){server.send(404,"application/json","{\"message\":\"Not found\"}");return;}serveFile(server.uri());});
  server.begin();
}
void netLoop(){
  server.handleClient();saveSample();
  if(WiFi.status()==WL_CONNECTED&&!mdnsOn){mdnsOn=MDNS.begin(MDNS_HOST);Serial.println("AeroSync dashboard: http://"+WiFi.localIP().toString());}
  if(WiFi.status()!=WL_CONNECTED&&!apOn){WiFi.mode(WIFI_AP_STA);WiFi.softAP(SETUP_AP_SSID,SETUP_AP_PASS);dns.start(53,"*",WiFi.softAPIP());apOn=true;Serial.println("AeroSync setup hotspot: http://192.168.4.1");}
  if(apOn)dns.processNextRequest();
}
