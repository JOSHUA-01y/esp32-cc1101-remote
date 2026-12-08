#pragma once
/*
 * ble_bridge.h —— BLE UART 桥 (Nordic UART Service)
 *
 * 用 NimBLE-Arduino 实现 (比内置 Bluedroid 省 ~40KB RAM, ESP32-S3 上更稳)。
 * 启用方法:
 *   1) platformio.ini 的 lib_deps 里加:  h2zero/NimBLE-Arduino@^1.4.3
 *   2) build_flags 里把 -DENABLE_BLE=0 改成 1
 *
 * 手机端用 nRF Connect / 任意 BLE 串口工具连接即可收发文本命令。
 *   RX 特征 (写入, 6E400002)  <- 手机发命令
 *   TX 特征 (通知, 6E400003)  -> 设备回结果
 */

#include <Arduino.h>
#include <NimBLEDevice.h>

#define BLE_SVC_UUID "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_RX_UUID  "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_TX_UUID  "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

#define BLE_QMAX 4

static NimBLEServer         *g_bleSrv = nullptr;
static NimBLECharacteristic *g_bleTx  = nullptr;
static NimBLECharacteristic *g_bleRx  = nullptr;
static bool                  g_bleOn  = false;

static String g_bleQ[BLE_QMAX];
static volatile int g_bleQHead = 0, g_bleQTail = 0;

static void ble_push(const String &s) {
  int next = (g_bleQTail + 1) % BLE_QMAX;
  if (next == g_bleQHead) return;          /* 队列满就丢 */
  g_bleQ[g_bleQTail] = s;
  g_bleQTail = next;
}

static bool ble_pop(String &out) {
  if (g_bleQHead == g_bleQTail) return false;
  out = g_bleQ[g_bleQHead];
  g_bleQHead = (g_bleQHead + 1) % BLE_QMAX;
  return true;
}

static void ble_send(const String &s) {
  if (!g_bleOn || !g_bleTx) return;
  String t = s + "\n";
  const size_t CH = 18;
  for (size_t i = 0; i < t.length(); i += CH) {
    String part = t.substring(i, i + CH);
    g_bleTx->setValue((uint8_t *)part.c_str(), part.length());
    g_bleTx->notify();
    delay(15);
  }
}

class BleRxCallback : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic *ch) override {
    NimBLEAttValue v = ch->getValue();
    String s((const char *)v.data(), v.length());
    s.trim();
    if (s.length()) ble_push(s);
  }
};

class BleSrvCallback : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer *) override { g_bleOn = true;  Serial.println("[BLE] connected"); }
  void onDisconnect(NimBLEServer *s) override {
    g_bleOn = false;
    Serial.println("[BLE] disconnected, re-advertising");
    NimBLEDevice::startAdvertising();
  }
};

static void ble_begin(const char *name) {
  NimBLEDevice::init(name);
  g_bleSrv = NimBLEDevice::createServer();
  g_bleSrv->setCallbacks(new BleSrvCallback());

  NimBLEService *svc = g_bleSrv->createService(BLE_SVC_UUID);

  g_bleTx = svc->createCharacteristic(BLE_TX_UUID, NIMBLE_PROPERTY::NOTIFY);

  g_bleRx = svc->createCharacteristic(BLE_RX_UUID,
              NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR);
  g_bleRx->setCallbacks(new BleRxCallback());

  svc->start();

  NimBLEAdvertising *adv = NimBLEDevice::getAdvertising();
  adv->addServiceUUID(BLE_SVC_UUID);
  adv->setScanResponse(true);
  NimBLEDevice::startAdvertising();
  Serial.printf("[BLE] advertising as %s\n", name);
}
