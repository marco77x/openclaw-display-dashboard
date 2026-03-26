/*
 * OpenClaw Monitor - ESP32-S3 Display
 * Version: 1.0.0
 *
 * Screen 1: main OpenClaw metrics
 * Screen 2: agents status
 * Screen 3: cron jobs status
 *
 * Dependencies:
 * - TFT_eSPI
 * - ArduinoJson (v6)
 */

#include <TFT_eSPI.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <cstring>

// =========================
// User configuration
// =========================
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// OpenClaw base URL reachable from ESP32 in your LAN.
// In many setups the bridge exposes /health on port 8790.
// Example: http://192.168.1.100:8790
const char* OPENCLAW_BASE_URL = "http://192.168.1.100:8790";
// Agents fallback: local bridge exposing data.agents on /health
const char* OPENCLAW_BRIDGE_FALLBACK_URL = "http://192.168.1.100:8790";

// Endpoints:
// 1) metrics + agents: /health
// 2) agents fallback:  /agents (if JSON is available)
const char* OPENCLAW_HEALTH_PATH = "/health";
const char* OPENCLAW_STATUS_PATH = "/status";
const char* OPENCLAW_AGENTS_PATH = "/agents";

const char* NTP_SERVER = "pool.ntp.org";
const char* TZ_INFO = "CET-1CEST,M3.5.0/2,M10.5.0/3";
const char* DASHBOARD_VERSION = "1.0.0";

// Intervals
const unsigned long DATA_REFRESH_MS   = 10000;
const unsigned long CLOCK_REFRESH_MS  = 30000;
const unsigned long SCREEN_SWITCH_MS  = 7000;

// =========================
// Display + dati
// =========================
TFT_eSPI tft = TFT_eSPI();

struct MetricState {
  bool gatewayOnline = false;
  int  httpCode = 0;
  String version = "-";
  String node = "-";
  int jobsRunning = -1;
  int jobsPending = -1;
  int agentsOnline = -1;
  int cronRunsRecent = -1;
  int cronJobsUnique = -1;
  String cronLastJob = "-";
  String cronLastRunAt = "-";
  String cronLastStatus = "-";
  float cpu = -1.0f;
  float ram = -1.0f;
  String updatedAt = "-";
};

struct AgentState {
  String name;
  String status;
};

MetricState metrics;
static const int MAX_AGENTS = 8;
AgentState agents[MAX_AGENTS];
int agentCount = 0;

unsigned long lastDataRefresh  = 0;
unsigned long lastClockRefresh = 0;
unsigned long lastScreenSwitch = 0;
int currentScreen = 0;

// =========================
// Utility
// =========================
String makeUrl(const char* path) {
  String url = OPENCLAW_BASE_URL;
  url += path;
  return url;
}

String makeUrlFrom(const char* base, const char* path) {
  String url = base;
  url += path;
  return url;
}

bool isTruthy(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>();
  if (v.is<const char*>()) {
    String s = v.as<const char*>();
    s.toLowerCase();
    return (s == "ok" || s == "online" || s == "up" || s == "true" || s == "running" || s == "live" || s == "healthy" || s == "ready");
  }
  if (v.is<int>()) return v.as<int>() != 0;
  return false;
}

String toSafeString(JsonVariantConst v, const char* fallback = "-") {
  if (v.is<const char*>()) return String(v.as<const char*>());
  if (v.is<String>()) return v.as<String>();
  if (v.is<long>()) return String(v.as<long>());
  if (v.is<int>()) return String(v.as<int>());
  if (v.is<float>()) return String(v.as<float>(), 1);
  return String(fallback);
}

int toSafeInt(JsonVariantConst v, int fallback = -1) {
  if (v.is<int>()) return v.as<int>();
  if (v.is<long>()) return (int)v.as<long>();
  if (v.is<const char*>()) return atoi(v.as<const char*>());
  return fallback;
}

float toSafeFloat(JsonVariantConst v, float fallback = -1.0f) {
  if (v.is<float>()) return v.as<float>();
  if (v.is<double>()) return (float)v.as<double>();
  if (v.is<int>()) return (float)v.as<int>();
  if (v.is<const char*>()) return atof(v.as<const char*>());
  return fallback;
}

String prettyPct(float value) {
  if (value < 0) return "-";
  return String(value, 1) + "%";
}

String prettyInt(int value) {
  if (value < 0) return "-";
  return String(value);
}

String clipText(const String& value, int maxLen) {
  if ((int)value.length() <= maxLen) return value;
  return value.substring(0, maxLen - 1) + ".";
}

String shortIsoTime(const String& raw) {
  if (raw == "-" || raw.length() < 10) return raw;
  int tPos = raw.indexOf('T');
  if (tPos > 0 && raw.length() >= tPos + 6) {
    String hhmm = raw.substring(tPos + 1, tPos + 6);
    String ddmm = raw.substring(8, 10) + "/" + raw.substring(5, 7);
    return hhmm + " " + ddmm;
  }
  return clipText(raw, 14);
}

uint16_t statusColor(const String& statusRaw) {
  String s = statusRaw;
  s.toLowerCase();
  if (s == "ok" || s == "online" || s == "up" || s == "running" || s == "healthy") return TFT_GREEN;
  if (s == "idle" || s == "unknown" || s == "warning") return TFT_YELLOW;
  if (s == "offline" || s == "down" || s == "error" || s == "failed") return TFT_RED;
  return TFT_LIGHTGREY;
}

void drawOpenClawLogo(int x, int y, float scale = 1.0f) {
  uint16_t red      = tft.color565(235, 58, 66);
  uint16_t redDark  = tft.color565(190, 35, 45);
  uint16_t redLight = tft.color565(255, 95, 105);
  uint16_t cyan     = tft.color565(65, 220, 245);

  int r = (int)(11 * scale);
  int bx = x + (int)(20 * scale);
  int by = y + (int)(14 * scale);

  tft.drawLine(x + (int)(13 * scale), y + (int)(4 * scale), x + (int)(10 * scale), y + (int)(1 * scale), redDark);
  tft.drawLine(x + (int)(14 * scale), y + (int)(4 * scale), x + (int)(11 * scale), y + (int)(1 * scale), redDark);
  tft.drawLine(x + (int)(27 * scale), y + (int)(4 * scale), x + (int)(30 * scale), y + (int)(1 * scale), redDark);
  tft.drawLine(x + (int)(26 * scale), y + (int)(4 * scale), x + (int)(29 * scale), y + (int)(1 * scale), redDark);

  tft.fillCircle(bx, by, r, red);
  tft.fillCircle(x + (int)(6 * scale), y + (int)(16 * scale), (int)(4 * scale), red);
  tft.fillCircle(x + (int)(34 * scale), y + (int)(14 * scale), (int)(4 * scale), red);

  tft.fillRect(x + (int)(17 * scale), y + (int)(24 * scale), (int)(3 * scale), (int)(5 * scale), redDark);
  tft.fillRect(x + (int)(22 * scale), y + (int)(24 * scale), (int)(3 * scale), (int)(5 * scale), redDark);

  tft.fillCircle(x + (int)(16 * scale), y + (int)(10 * scale), (int)(4 * scale), redLight);

  tft.fillCircle(x + (int)(16 * scale), y + (int)(11 * scale), (int)(2 * scale), cyan);
  tft.fillCircle(x + (int)(25 * scale), y + (int)(11 * scale), (int)(2 * scale), cyan);
  tft.fillCircle(x + (int)(16 * scale), y + (int)(11 * scale), (int)(1 * scale), TFT_BLACK);
  tft.fillCircle(x + (int)(25 * scale), y + (int)(11 * scale), (int)(1 * scale), TFT_BLACK);
}

void drawClock() {
  struct tm t;
  tft.fillRect(tft.width() - 64, 4, 60, 16, TFT_BLACK);
  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.setTextSize(1);

  if (getLocalTime(&t)) {
    char buf[6];
    sprintf(buf, "%02d:%02d", t.tm_hour, t.tm_min);
    tft.drawString(buf, tft.width() - 6, 8);
  } else {
    tft.drawString("--:--", tft.width() - 6, 8);
  }

  tft.setTextDatum(TL_DATUM);
}

void drawHeader() {
  tft.fillRect(0, 0, tft.width(), 34, TFT_BLACK);
  drawOpenClawLogo(6, 2, 1.0f);

  tft.setTextColor(TFT_RED, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(48, 7);
  tft.print("OpenClaw");

  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.setCursor(48, 19);
  tft.print(String("S3 Monitor v") + DASHBOARD_VERSION);

  drawClock();
  tft.drawLine(0, 34, tft.width(), 34, TFT_RED);
}

void drawFooter() {
  tft.drawLine(0, tft.height() - 14, tft.width(), tft.height() - 14, TFT_DARKGREY);
  tft.fillRect(0, tft.height() - 13, tft.width(), 13, TFT_BLACK);
  tft.setTextSize(1);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.setCursor(6, tft.height() - 11);

  String gw = metrics.gatewayOnline ? "GW:ONLINE" : "GW:OFFLINE";
  String ip = WiFi.isConnected() ? WiFi.localIP().toString() : "no-wifi";
  tft.print(gw + "  " + ip);
}

void clearBody() {
  tft.fillRect(0, 36, tft.width(), tft.height() - 52, TFT_BLACK);
}

void drawMetricRow(int x, int y, const char* label, const String& value, uint16_t valueColor = TFT_WHITE) {
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.setCursor(x, y);
  tft.print(label);

  tft.setTextColor(valueColor, TFT_BLACK);
  tft.setCursor(110, y);
  tft.print(value);
}

void drawScreenMetrics() {
  int y = 42;

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setCursor(8, y);
  tft.print("Main Metrics");
  y += 14;

  drawMetricRow(8, y, "Gateway", metrics.gatewayOnline ? "ONLINE" : "OFFLINE", metrics.gatewayOnline ? TFT_GREEN : TFT_RED);
  y += 12;

  drawMetricRow(8, y, "HTTP", String(metrics.httpCode));
  y += 12;

  drawMetricRow(8, y, "Version", clipText(metrics.version, 12));
  y += 12;

  drawMetricRow(8, y, "Node", metrics.node);
  y += 12;

  drawMetricRow(8, y, "Jobs run", prettyInt(metrics.jobsRunning));
  y += 12;

  drawMetricRow(8, y, "Jobs pend", prettyInt(metrics.jobsPending));
  y += 12;

  drawMetricRow(8, y, "Agents on", prettyInt(metrics.agentsOnline));
  y += 12;

  drawMetricRow(8, y, "Cron runs", prettyInt(metrics.cronRunsRecent));
  y += 12;

  drawMetricRow(8, y, "Cron jobs", prettyInt(metrics.cronJobsUnique));
  y += 12;

  drawMetricRow(8, y, "CPU", prettyPct(metrics.cpu));
  y += 12;

  drawMetricRow(8, y, "RAM", prettyPct(metrics.ram));
}

void drawAgentRow(int x, int y, const String& name, const String& status) {
  uint16_t c = statusColor(status);
  tft.fillCircle(x, y + 4, 3, c);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setCursor(x + 10, y);
  tft.print(name);

  tft.setTextColor(c, TFT_BLACK);
  tft.setCursor(118, y);
  tft.print(status);
}

void drawScreenAgents() {
  int y = 42;

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setCursor(8, y);
  tft.print("Agents Status");
  y += 14;

  if (agentCount == 0) {
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setCursor(8, y);
    tft.print("No agents available");
    y += 14;
    tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    tft.setCursor(8, y);
    tft.print("Check /agents endpoint");
    return;
  }

  for (int i = 0; i < agentCount && i < 7; i++) {
    drawAgentRow(12, y, agents[i].name, agents[i].status);
    y += 13;
  }
}

void drawScreenCron() {
  int y = 42;

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setCursor(8, y);
  tft.print("Cron Jobs");
  y += 14;

  drawMetricRow(8, y, "Gateway", metrics.gatewayOnline ? "ONLINE" : "OFFLINE", metrics.gatewayOnline ? TFT_GREEN : TFT_RED);
  y += 12;

  drawMetricRow(8, y, "Recent runs", prettyInt(metrics.cronRunsRecent));
  y += 12;

  drawMetricRow(8, y, "Unique jobs", prettyInt(metrics.cronJobsUnique));
  y += 12;

  drawMetricRow(8, y, "Last job", clipText(metrics.cronLastJob, 12));
  y += 12;

  drawMetricRow(8, y, "Last run", shortIsoTime(metrics.cronLastRunAt));
  y += 12;

  drawMetricRow(8, y, "Result", clipText(metrics.cronLastStatus, 12), statusColor(metrics.cronLastStatus));
  y += 12;

  drawMetricRow(8, y, "Queue", prettyInt(metrics.jobsPending));
}

void drawCurrentScreen() {
  clearBody();
  if (currentScreen == 0) {
    drawScreenMetrics();
  } else if (currentScreen == 1) {
    drawScreenAgents();
  } else {
    drawScreenCron();
  }
  drawFooter();
}

void connectWiFi() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(1);
  tft.setCursor(10, 60);
  tft.print("Connecting WiFi");

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 40) {
    delay(500);
    tft.print(".");
    attempts++;
  }

  tft.fillRect(10, 74, 220, 16, TFT_BLACK);
  tft.setCursor(10, 74);
  if (WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.print("WiFi OK: ");
    tft.print(WiFi.localIP());
  } else {
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.print("WiFi not connected");
  }
}

bool fetchJson(const String& url, DynamicJsonDocument& doc, int& outHttpCode) {
  HTTPClient http;
  http.setTimeout(4500);
  http.begin(url);

  int httpCode = http.GET();
  outHttpCode = httpCode;

  if (httpCode <= 0) {
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.printf("[OpenClaw] JSON parse fail (%s): %s\n", url.c_str(), err.c_str());
    return false;
  }

  return true;
}

void parseHealth(DynamicJsonDocument& doc, int httpCode) {
  JsonVariantConst root = doc.as<JsonVariantConst>();
  JsonVariantConst source = root;
  if (root["data"].is<JsonObjectConst>()) {
    source = root["data"];
  }

  metrics.httpCode = httpCode;
  metrics.gatewayOnline = (httpCode >= 200 && httpCode < 300);

  if (root.isNull()) return;

  if (root["ok"].isNull() == false) metrics.gatewayOnline = isTruthy(root["ok"]);
  if (root["status"].isNull() == false) metrics.gatewayOnline = isTruthy(root["status"]);
  if (source["ok"].isNull() == false) metrics.gatewayOnline = isTruthy(source["ok"]);
  if (source["status"].isNull() == false) metrics.gatewayOnline = isTruthy(source["status"]);

  metrics.version = toSafeString(source["version"], metrics.version.c_str());
  metrics.node = toSafeString(source["node"], metrics.node.c_str());

  if (source["metrics"].is<JsonObjectConst>()) {
    JsonObjectConst m = source["metrics"].as<JsonObjectConst>();
    metrics.jobsRunning = toSafeInt(m["jobs_running"], metrics.jobsRunning);
    metrics.jobsPending = toSafeInt(m["jobs_pending"], metrics.jobsPending);
    metrics.agentsOnline = toSafeInt(m["agents_online"], metrics.agentsOnline);
    metrics.cpu = toSafeFloat(m["cpu"], metrics.cpu);
    metrics.ram = toSafeFloat(m["ram"], metrics.ram);
  }

  metrics.jobsRunning = toSafeInt(source["jobs_running"], metrics.jobsRunning);
  metrics.jobsPending = toSafeInt(source["jobs_pending"], metrics.jobsPending);
  metrics.agentsOnline = toSafeInt(source["agents_online"], metrics.agentsOnline);
  metrics.cpu = toSafeFloat(source["cpu"], metrics.cpu);
  metrics.ram = toSafeFloat(source["ram"], metrics.ram);
  metrics.updatedAt = toSafeString(source["updated_at"], metrics.updatedAt.c_str());

  // Bridge 8790: fallback metrics from /health
  if (source["sessions"].is<JsonObjectConst>()) {
    metrics.jobsRunning = toSafeInt(source["sessions"]["count"], metrics.jobsRunning);
  }
  if (source["agents"].is<JsonArrayConst>() && metrics.agentsOnline < 0) {
    metrics.agentsOnline = source["agents"].as<JsonArrayConst>().size();
  }
}

void parseStatus(DynamicJsonDocument& doc) {
  JsonVariantConst root = doc.as<JsonVariantConst>();
  if (root.isNull()) return;

  JsonVariantConst source = root;
  if (root["data"].is<JsonObjectConst>()) {
    source = root["data"];
  }

  metrics.version = toSafeString(source["runtimeVersion"], metrics.version.c_str());
  if (metrics.version == "-" || metrics.version.length() == 0) {
    metrics.version = toSafeString(source["gateway"]["self"]["version"], metrics.version.c_str());
  }
  metrics.node = toSafeString(source["os"]["label"], metrics.node.c_str());

  metrics.ram = toSafeFloat(source["memory"]["percentUsed"], metrics.ram);
  metrics.cpu = toSafeFloat(source["memory"]["cpuPercent"], metrics.cpu);
  metrics.jobsRunning = toSafeInt(source["sessions"]["count"], metrics.jobsRunning);
  if (source["queuedSystemEvents"].is<JsonArrayConst>()) {
    metrics.jobsPending = source["queuedSystemEvents"].as<JsonArrayConst>().size();
  }

  metrics.cronRunsRecent = 0;
  metrics.cronJobsUnique = 0;
  metrics.cronLastJob = "-";
  metrics.cronLastRunAt = "-";
  metrics.cronLastStatus = "-";

  String uniqueCronIds[24];
  int uniqueCount = 0;

  JsonArrayConst recent = source["sessions"]["recent"].as<JsonArrayConst>();
  for (JsonVariantConst item : recent) {
    String key = toSafeString(item["key"], "");
    int pos = key.indexOf(":cron:");
    if (pos < 0) continue;

    metrics.cronRunsRecent++;

    int start = pos + 6;
    int end = key.indexOf(':', start);
    if (end < 0) end = key.length();
    String cronId = key.substring(start, end);
    if (cronId.length() == 0) continue;

    if (metrics.cronLastJob == "-") {
      metrics.cronLastJob = cronId;
      metrics.cronLastStatus = toSafeString(item["status"], "-");
      if (metrics.cronLastStatus == "-") metrics.cronLastStatus = toSafeString(item["state"], "-");

      String ts = toSafeString(item["updatedAt"], "-");
      if (ts == "-") ts = toSafeString(item["endedAt"], "-");
      if (ts == "-") ts = toSafeString(item["startedAt"], "-");
      if (ts == "-") ts = toSafeString(item["createdAt"], "-");
      if (ts == "-") ts = toSafeString(item["ts"], "-");
      metrics.cronLastRunAt = ts;
    }

    bool found = false;
    for (int i = 0; i < uniqueCount; i++) {
      if (uniqueCronIds[i] == cronId) {
        found = true;
        break;
      }
    }
    if (!found && uniqueCount < 24) {
      uniqueCronIds[uniqueCount++] = cronId;
    }
  }

  metrics.cronJobsUnique = uniqueCount;
}

void parseAgents(DynamicJsonDocument& doc) {
  agentCount = 0;

  JsonVariantConst root = doc.as<JsonVariantConst>();
  JsonVariantConst source = root;
  if (root["data"].is<JsonObjectConst>()) {
    source = root["data"];
  }

  JsonArrayConst arr;

  if (source.is<JsonArrayConst>()) {
    arr = source.as<JsonArrayConst>();
  } else if (source["agents"].is<JsonArrayConst>()) {
    arr = source["agents"].as<JsonArrayConst>();
  } else if (source["agents"]["agents"].is<JsonArrayConst>()) {
    arr = source["agents"]["agents"].as<JsonArrayConst>();
  } else {
    return;
  }

  for (JsonVariantConst item : arr) {
    if (agentCount >= MAX_AGENTS) break;

    String name = toSafeString(item["name"], "agent");
    if (name == "-") name = toSafeString(item["id"], "agent");
    if (name == "-") name = toSafeString(item["agentId"], "agent");

    String status = toSafeString(item["status"], "unknown");
    if (status == "-") status = toSafeString(item["state"], "unknown");
    if (status == "-" || status == "unknown") {
      int sess = toSafeInt(item["sessions"]["count"], -1);
      bool hb = isTruthy(item["heartbeat"]["enabled"]);
      if (sess > 0) status = "active";
      else if (hb) status = "hb_on";
      else status = "idle";
    }

    agents[agentCount].name = name;
    agents[agentCount].status = status;
    agentCount++;
  }

  if (metrics.agentsOnline < 0 && agentCount > 0) {
    metrics.agentsOnline = agentCount;
  }
}

void refreshData() {
  if (!WiFi.isConnected()) {
    metrics.gatewayOnline = false;
    metrics.httpCode = 0;
    agentCount = 0;
    return;
  }

  DynamicJsonDocument healthDoc(65536);
  DynamicJsonDocument statusDoc(65536);
  DynamicJsonDocument agentsDoc(65536);

  int healthCode = 0;
  bool gotHealth = fetchJson(makeUrl(OPENCLAW_HEALTH_PATH), healthDoc, healthCode);

  if (gotHealth) {
    parseHealth(healthDoc, healthCode);
    parseAgents(healthDoc);
  } else {
    metrics.httpCode = healthCode;
    metrics.gatewayOnline = false;
  }

  int statusCode = 0;
  bool gotStatus = fetchJson(makeUrl(OPENCLAW_STATUS_PATH), statusDoc, statusCode);
  if (gotStatus) {
    parseStatus(statusDoc);
    parseAgents(statusDoc);
    if (metrics.httpCode <= 0) metrics.httpCode = statusCode;
  }

  if (agentCount == 0 && strcmp(OPENCLAW_AGENTS_PATH, OPENCLAW_HEALTH_PATH) != 0) {
    int agentsCode = 0;
    bool gotAgents = fetchJson(makeUrl(OPENCLAW_AGENTS_PATH), agentsDoc, agentsCode);
    if (gotAgents) {
      parseAgents(agentsDoc);
    }
  }

  if (agentCount == 0) {
    int fallbackCode = 0;
    bool gotFallback = fetchJson(makeUrlFrom(OPENCLAW_BRIDGE_FALLBACK_URL, OPENCLAW_HEALTH_PATH), agentsDoc, fallbackCode);
    if (gotFallback) {
      parseAgents(agentsDoc);
      if (metrics.httpCode <= 0) metrics.httpCode = fallbackCode;
      if (fallbackCode >= 200 && fallbackCode < 300) metrics.gatewayOnline = true;
    }
  }

  Serial.printf("[OpenClaw] health=%d agents=%d online=%d\n", metrics.httpCode, agentCount, metrics.gatewayOnline ? 1 : 0);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

#ifdef TFT_BL
  pinMode(TFT_BL, OUTPUT);
  digitalWrite(TFT_BL, HIGH);
#endif

  connectWiFi();
  configTzTime(TZ_INFO, NTP_SERVER);

  delay(700);
  drawHeader();
  refreshData();
  drawCurrentScreen();

  unsigned long now = millis();
  lastDataRefresh = now;
  lastClockRefresh = now;
  lastScreenSwitch = now;
}

void loop() {
  unsigned long now = millis();

  if (now - lastDataRefresh >= DATA_REFRESH_MS) {
    refreshData();
    drawCurrentScreen();
    lastDataRefresh = now;
  }

  if (now - lastClockRefresh >= CLOCK_REFRESH_MS) {
    drawClock();
    lastClockRefresh = now;
  }

  if (now - lastScreenSwitch >= SCREEN_SWITCH_MS) {
    currentScreen = (currentScreen + 1) % 3;
    drawCurrentScreen();
    lastScreenSwitch = now;
  }

  delay(60);
}
