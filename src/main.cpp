/*
 * ============================================================
 *  UNI-REMOTE —— ESP32-S3 + CC1101 Sub-GHz 万能遥控器
 *  (本地按键版: 不需要手机)
 * ============================================================
 *  操作:
 *    短按 KEYn   -> 发射 n 号槽位
 *    长按 KEYn   -> 学习: 把下一帧收到的码写进 n 号槽位
 *    双击任意键  -> 循环切换频点 315 / 433.92 / 868.35 / 915
 *
 *  屏幕 (SSD1306 128x64, I2C 0x3C) 显示槽位 / 频点 / 状态。
 *  没接屏幕也能跑, 状态走串口。
 *
 *  可选:
 *    - 网页 UI (WiFi AP) 用来批量导入 .sub, 日常完全不需要
 *    - BLE 桥
 *
 *  接线 ESP32-S3 <-> CC1101:
 *    12 SCK  13 MISO  11 MOSI  10 CSN  4 GDO0
 *  接线 ESP32-S3 <-> SSD1306:
 *    8 SDA   9 SCL   3V3 VCC  GND GND
 *  按键: KEY1..4 = GPIO 1 / 2 / 6 / 7, 另一端接 GND
 * ============================================================
 */

#include <Arduino.h>
#include <LittleFS.h>
#include <stdlib.h>

#include "rf.h"
#include "ui.h"

#ifndef ENABLE_WEB
#define ENABLE_WEB 1
#endif
#ifndef ENABLE_BLE
#define ENABLE_BLE 0
#endif

#if ENABLE_WEB
#include <WiFi.h>
#include <WebServer.h>
#include "web_ui.h"
#endif
#if ENABLE_BLE
#include "ble_bridge.h"
#endif

/* ================= 配置 ================= */
#define AP_SSID    "UNI-REMOTE"
#define AP_PASS    "12345678"
#define RF_DIR     "/rf"
#define MAX_FILES  40
#define FNAME_LEN  56

#define LONG_MS    1200
#define DBL_MS     350
#define LEARN_TO   15000
#define MSG_MS     1500
#define ACTIVE_MS  1200

/* ================= 状态 ================= */
static RawCode  g_frame;
static uint16_t g_dur[RF_MAX_RAW];
static uint16_t g_len = 0;
static float    g_playFreq = 433.92f;

static SlotInfo g_slots[N_SLOTS];
static int      g_learnSlot  = -1;
static uint32_t g_learnStart = 0;
static int      g_activeSlot = -1;
static uint32_t g_activeUntil = 0;
static char     g_msg[24] = "";
static uint32_t g_msgUntil = 0;

static bool     g_listen = true;
static int      g_freqIdx = 1;
static const float FREQS[] = {315.00f, 433.92f, 868.35f, 915.00f};

static const uint8_t KEY_PINS[N_SLOTS] = {PIN_KEY1, PIN_KEY2, PIN_KEY3, PIN_KEY4};
static bool     kPrev[N_SLOTS];
static uint32_t kDown[N_SLOTS];
static bool     kLongFired[N_SLOTS];
static uint32_t kLastTap[N_SLOTS];

#if ENABLE_WEB
WebServer server(80);
struct FileInfo { char name[FNAME_LEN]; float freq; bool raw; uint32_t size; };
static FileInfo g_files[MAX_FILES];
static int      g_nfiles = 0;
static File     g_upFile;
#endif

/* ================= 工具 ================= */
static String slotFile(int i) {
  char b[24];
  snprintf(b, sizeof(b), "slot%u.sub", (unsigned)(i + 1));
  return String(b);
}
static String slotPath(int i) { return String(RF_DIR) + "/" + slotFile(i); }

static void setMsg(const char *m) {
  snprintf(g_msg, sizeof(g_msg), "%s", m);
  g_msgUntil = millis() + MSG_MS;
}

static uint16_t countTokens(const String &s) {
  uint16_t n = 0;
  bool in = false;
  for (int i = 0; i < (int)s.length(); i++) {
    char c = s[i];
    bool digit = (c >= '0' && c <= '9') || c == '-';
    if (digit && !in) n++;
    in = digit;
  }
  return n;
}

/* ================= .sub 写 ================= */
static bool saveSub(const String &path, const RawCode &c) {
  File f = LittleFS.open(path, "w");
  if (!f) return false;
  f.println("Filetype: Flipper SubGhz Key File");
  f.println("Version: 1");
  f.printf("Frequency: %lu\n", (unsigned long)c.freq10 * 100000UL);
  f.println("Preset: Flipper SubGhz Setting Custom");
  f.println("Protocol: RAW");
  String line = "RAW_Data: ";
  for (uint16_t i = 0; i < c.len; i++) {
    int32_t v = (i & 1) ? -(int32_t)c.dur[i] : (int32_t)c.dur[i];
    line += v;
    line += ' ';
    if (i % 12 == 11) { f.println(line); line = "RAW_Data: "; }
  }
  if (line.length() > 11) f.println(line);
  f.close();
  return true;
}

/* ================= .sub 读 ================= */
static bool parseSub(const String &path, uint32_t *key, uint8_t *bit, uint16_t *te) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  g_len = 0;
  g_playFreq = 433.92f;
  *key = 0; *bit = 0; *te = 350;

  int guard = 0;
  while (f.available() && guard++ < 2000) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (!line.length()) continue;

    if (line.startsWith("Frequency:")) {
      uint32_t hz = strtoul(line.c_str() + 10, nullptr, 10);
      if (hz > 100000000UL) g_playFreq = hz / 1000000.0f;
    } else if (line.startsWith("RAW_Data:")) {
      String d = line.substring(9);
      int p = 0;
      while (p < (int)d.length() && g_len < RF_MAX_RAW) {
        while (p < (int)d.length() && d[p] == ' ') p++;
        if (p >= (int)d.length()) break;
        bool neg = (d[p] == '-');
        if (neg) p++;
        long v = 0;
        while (p < (int)d.length() && d[p] >= '0' && d[p] <= '9') {
          v = v * 10 + (d[p] - '0');
          p++;
        }
        if (v <= 0) continue;
        if (v > 65535L) v = 65535L;
        g_dur[g_len++] = (uint16_t)v;
      }
    } else if (line.startsWith("Bit:")) {
      *bit = (uint8_t)line.substring(4).toInt();
    } else if (line.startsWith("Key:")) {
      *key = (uint32_t)strtoul(line.c_str() + 4, nullptr, 16);
    } else if (line.startsWith("TE:")) {
      *te = (uint16_t)line.substring(3).toInt();
    }
  }
  f.close();
  return (g_len > 4) || (*bit > 0 && *key > 0);
}

/* ================= 播放 ================= */
static String doPlay(const String &fn, int repeat) {
  String path = String(RF_DIR) + "/" + fn;
  if (!LittleFS.exists(path)) return "NO FILE";

  uint32_t key = 0;
  uint8_t  bit = 0;
  uint16_t te  = 350;
  if (!parseSub(path, &key, &bit, &te)) return "PARSE FAIL";

  if (g_len > 4) {
    rf_sendRawDur(g_dur, g_len, g_playFreq, repeat);
    return String("RAW ") + g_len + " SEG";
  }
  if (bit > 0 && bit <= 32) {
    rf_sendCode(key, bit, te, g_playFreq, repeat);
    return String("CODE ") + bit + "BIT";
  }
  return "NO DATA";
}

/* ================= 槽位 ================= */
static void loadSlotInfo(int i) {
  SlotInfo &s = g_slots[i];
  memset(&s, 0, sizeof(s));

  File f = LittleFS.open(slotPath(i), "r");
  if (!f) return;

  s.used = true;
  s.freq = 433.92f;

  uint16_t segs = 0;
  int guard = 0;
  while (f.available() && guard++ < 60) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.startsWith("Frequency:")) {
      uint32_t hz = strtoul(line.c_str() + 10, nullptr, 10);
      if (hz > 100000000UL) s.freq = hz / 1000000.0f;
    } else if (line.startsWith("Key:")) {
      s.value = (uint32_t)strtoul(line.c_str() + 4, nullptr, 16);
    } else if (line.startsWith("Bit:")) {
      s.bits = (uint8_t)line.substring(4).toInt();
    } else if (line.startsWith("RAW_Data:")) {
      segs += countTokens(line.substring(9));
    }
  }
  f.close();
  s.segs = segs;
}

static void loadAllSlots() {
  for (int i = 0; i < N_SLOTS; i++) loadSlotInfo(i);
}

/* ================= 动作 ================= */
static void onShort(int i) {
  uint32_t now = millis();

  /* 双击: 切频点 */
  if (kLastTap[i] && now - kLastTap[i] < DBL_MS) {
    kLastTap[i] = 0;
    g_freqIdx = (g_freqIdx + 1) % 4;
    rf_setFrequency(FREQS[g_freqIdx]);
    char m[24];
    snprintf(m, sizeof(m), "FREQ %.2f", FREQS[g_freqIdx]);
    setMsg(m);
    return;
  }
  kLastTap[i] = now;

  /* 学习模式下短按 = 取消 */
  if (g_learnSlot >= 0) {
    g_learnSlot = -1;
    setMsg("CANCEL");
    return;
  }

  if (!g_slots[i].used) { setMsg("SLOT EMPTY"); return; }

  doPlay(slotFile(i), 6);
  g_activeSlot  = i;
  g_activeUntil = millis() + ACTIVE_MS;
  setMsg("SENT");
}

static void onLong(int i) {
  g_learnSlot  = i;
  g_learnStart = millis();
  setMsg("");
  Serial.printf("[UI] learn slot %d\n", i + 1);
}

static void scanKeys() {
  uint32_t now = millis();
  for (int i = 0; i < N_SLOTS; i++) {
    bool cur = (digitalRead(KEY_PINS[i]) == LOW);

    if (cur && !kPrev[i]) {              /* 按下 */
      kDown[i] = now;
      kLongFired[i] = false;
    }
    if (cur && !kLongFired[i] && now - kDown[i] >= LONG_MS) {
      kLongFired[i] = true;
      onLong(i);
    }
    if (!cur && kPrev[i]) {              /* 松开 */
      if (!kLongFired[i] && now - kDown[i] >= 30) onShort(i);
    }
    kPrev[i] = cur;
  }
}

/* ================= 抓帧处理 ================= */
static void handleFrame() {
  RawCode &c = g_frame;

  if (g_learnSlot >= 0) {
    if (saveSub(slotPath(g_learnSlot), c)) {
      loadSlotInfo(g_learnSlot);
      char m[24];
      snprintf(m, sizeof(m), "S%d LEARNED", g_learnSlot + 1);
      setMsg(m);
      Serial.printf("[LEARN] slot%d value=%lu bits=%u segs=%u\n",
                    g_learnSlot + 1, c.value, c.bits, c.len);
    } else {
      setMsg("WRITE FAIL");
    }
    g_learnSlot = -1;
    return;
  }

#if ENABLE_WEB
  char fn[FNAME_LEN];
  if (c.bits > 0) {
    snprintf(fn, sizeof(fn), "%.2f_%lu_%u_%u.sub",
             c.freq10 / 10.0f, (unsigned long)c.value, c.bits, c.base);
  } else {
    snprintf(fn, sizeof(fn), "%.2f_raw_%u.sub", c.freq10 / 10.0f, c.len);
  }
  String path = String(RF_DIR) + "/" + fn;
  if (!LittleFS.exists(path) && saveSub(path, c)) {
    Serial.printf("[CAP] %s\n", fn);
  }
#else
  Serial.printf("[CAP] value=%lu bits=%u segs=%u\n", c.value, c.bits, c.len);
#endif
}

/* ================= 界面刷新 ================= */
static uint32_t g_lastDraw = 0;

static void uiTick() {
  uint32_t now = millis();

  if (g_learnSlot >= 0 && now - g_learnStart > LEARN_TO) {
    g_learnSlot = -1;
    setMsg("TIMEOUT");
  }
  if (g_activeSlot >= 0 && now > g_activeUntil) g_activeSlot = -1;
  if (g_msg[0] && now > g_msgUntil) g_msg[0] = 0;

  if (now - g_lastDraw < 180) return;
  g_lastDraw = now;
  ui_draw(g_slots, rf_frequency(), g_listen, g_learnSlot, g_activeSlot, g_msg);
}

/* ================= Web (可选) ================= */
#if ENABLE_WEB
static String jsonEsc(const char *p) {
  String o;
  for (; *p; p++) {
    char ch = *p;
    if (ch == '"' || ch == '\\') { o += '\\'; o += ch; }
    else if ((uint8_t)ch >= 0x20) o += ch;
  }
  return o;
}

static String sanitizeName(String n) {
  int sl = n.lastIndexOf('/');  if (sl >= 0) n = n.substring(sl + 1);
  int bs = n.lastIndexOf('\\'); if (bs >= 0) n = n.substring(bs + 1);
  String o;
  for (int i = 0; i < (int)n.length(); i++) {
    char c = n[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') o += c;
  }
  if (!o.endsWith(".sub")) o += ".sub";
  if (o.length() > FNAME_LEN - 1) o = o.substring(0, FNAME_LEN - 1);
  return o;
}

static void scanFiles() {
  g_nfiles = 0;
  File dir = LittleFS.open(RF_DIR);
  if (!dir || !dir.isDirectory()) return;

  File e = dir.openNextFile();
  while (e && g_nfiles < MAX_FILES) {
    if (!e.isDirectory()) {
      String n = e.name();
      int sl = n.lastIndexOf('/');
      if (sl >= 0) n = n.substring(sl + 1);
      if (n.endsWith(".sub")) {
        FileInfo &fi = g_files[g_nfiles];
        snprintf(fi.name, sizeof(fi.name), "%s", n.c_str());
        fi.size = e.size();
        fi.freq = 433.92f;
        fi.raw  = true;
        int guard = 0;
        while (e.available() && guard++ < 12) {
          String line = e.readStringUntil('\n');
          line.trim();
          if (line.startsWith("Frequency:")) {
            uint32_t hz = strtoul(line.c_str() + 10, nullptr, 10);
            if (hz > 100000000UL) fi.freq = hz / 1000000.0f;
          } else if (line.startsWith("Protocol:")) {
            String p = line.substring(9); p.trim();
            fi.raw = p.equalsIgnoreCase("RAW");
            if (!fi.raw) break;
          }
        }
        g_nfiles++;
      }
    }
    e = dir.openNextFile();
  }
  dir.close();
}

static String stateJson() {
  String s;
  s.reserve(2400);
  s += "{\"freq\":";      s += String(rf_frequency(), 2);
  s += ",\"listening\":"; s += (g_listen ? "true" : "false");
  s += ",\"n\":";         s += g_nfiles;
  s += ",\"files\":[";
  for (int i = 0; i < g_nfiles; i++) {
    if (i) s += ',';
    s += "{\"id\":";      s += i;
    s += ",\"name\":\"";  s += jsonEsc(g_files[i].name); s += "\"";
    s += ",\"freq\":";    s += String(g_files[i].freq, 2);
    s += ",\"raw\":";     s += (g_files[i].raw ? "true" : "false");
    s += ",\"size\":";    s += g_files[i].size;
    s += "}";
  }
  s += "]}";
  return s;
}

static void hRoot()  { server.send_P(200, "text/html; charset=utf-8", PAGE_HTML); }
static void hState() { server.send(200, "application/json", stateJson()); }

static void hFreq() {
  if (server.hasArg("f")) {
    float f = server.arg("f").toFloat();
    if (f > 280.0f && f < 1000.0f) rf_setFrequency(f);
  }
  server.send(200, "application/json", stateJson());
}

static void hListen() {
  g_listen = (server.arg("on") != "0");
  server.send(200, "application/json", stateJson());
}

static void hPlay() {
  String fn = server.arg("f");
  if (!fn.length()) { server.send(400, "text/plain", "need f"); return; }
  server.send(200, "text/plain", doPlay(fn, 6));
}

static void hBrute() {
  String fn = server.arg("f");
  if (!fn.length()) { server.send(400, "text/plain", "need f"); return; }
  uint32_t key = 0; uint8_t bit = 0; uint16_t te = 350;
  if (!parseSub(String(RF_DIR) + "/" + fn, &key, &bit, &te)) {
    server.send(200, "text/plain", "PARSE FAIL"); return;
  }
  if (bit == 0 || bit > 32) { server.send(200, "text/plain", "NO CODE INFO"); return; }
  uint32_t base = key & ~0xFFUL;
  for (uint32_t i = 0; i < 256; i++) {
    rf_sendCode(base | i, bit, te, g_playFreq, 3);
    delay(35);
  }
  server.send(200, "text/plain", String("BRUTE DONE 0x") + String(base, HEX));
}

static void hDelete() {
  String fn = server.arg("f");
  String path = String(RF_DIR) + "/" + fn;
  if (!LittleFS.exists(path)) { server.send(404, "text/plain", "404"); return; }
  LittleFS.remove(path);
  scanFiles();
  loadAllSlots();
  server.send(200, "text/plain", "deleted");
}

static void hDownload() {
  String fn = server.arg("f");
  File f = LittleFS.open(String(RF_DIR) + "/" + fn, "r");
  if (!f) { server.send(404, "text/plain", "404"); return; }
  server.sendHeader("Content-Disposition", "attachment; filename=" + fn);
  server.streamFile(f, "application/octet-stream");
  f.close();
}

static void hUploadDone() {
  bool ok = (g_upFile && g_upFile.size() > 0);
  if (g_upFile) g_upFile.close();
  scanFiles();
  loadAllSlots();
  server.send(200, "text/plain", ok ? "ok" : "empty");
}

static void hUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    String fn = sanitizeName(up.filename);
    String path = String(RF_DIR) + "/" + fn;
    if (LittleFS.exists(path)) LittleFS.remove(path);
    g_upFile = LittleFS.open(path, "w");
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (g_upFile) g_upFile.write(up.buf, up.currentSize);
  } else if (up.status == UPLOAD_FILE_END) {
    if (g_upFile) g_upFile.close();
  }
}
#endif /* ENABLE_WEB */

/* ================= BLE (可选) ================= */
#if ENABLE_BLE
static String execCmd(String line) {
  line.trim();
  if (!line.length()) return "";
  String up = line;
  up.toUpperCase();
  if (up.startsWith("LIST")) return "SEE WEB";
  if (up.startsWith("PLAY")) {
    String fn = line.substring(4); fn.trim();
    return doPlay(fn, 6);
  }
  if (up.startsWith("CAP")) {
    g_listen = (line.substring(3).toInt() != 0);
    return String("listen ") + (g_listen ? "on" : "off");
  }
  return "ERR: LIST | PLAY <file> | CAP 0|1";
}

static void handleBle() {
  String line;
  while (ble_pop(line)) {
    String r = execCmd(line);
    if (r.length()) ble_send(r);
  }
}
#endif

/* ================= setup / loop ================= */
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== UNI-REMOTE (keypad edition) ===");

  for (int i = 0; i < N_SLOTS; i++) {
    pinMode(KEY_PINS[i], INPUT_PULLUP);
    kPrev[i] = false;
    kLongFired[i] = false;
    kLastTap[i] = 0;
  }

  if (!LittleFS.begin(true)) Serial.println("[FS] mount failed");
  else {
    if (!LittleFS.exists(RF_DIR)) LittleFS.mkdir(RF_DIR);
    loadAllSlots();
  }

  ui_begin();
  rf_begin();

#if ENABLE_WEB
  scanFiles();
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setSleep(false);
  Serial.printf("[NET] AP %s / %s  http://%s\n",
                AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str());

  server.on("/",           hRoot);
  server.on("/api/state",  hState);
  server.on("/api/freq",   hFreq);
  server.on("/api/listen", hListen);
  server.on("/api/play",   hPlay);
  server.on("/api/brute",  hBrute);
  server.on("/api/delete", hDelete);
  server.on("/api/dl",     hDownload);
  server.on("/upload", HTTP_POST, hUploadDone, hUpload);
  server.begin();
#endif

#if ENABLE_BLE
  ble_begin("UNI-REMOTE");
#endif

  setMsg("READY");
  Serial.println("[SYS] ready");
}

void loop() {
  scanKeys();

  if (rf_poll(&g_frame)) handleFrame();

  uiTick();

#if ENABLE_WEB
  server.handleClient();
#endif
#if ENABLE_BLE
  handleBle();
#endif
}
