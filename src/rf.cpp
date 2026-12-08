#include "rf.h"
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <math.h>

/* ============ 内部状态 ============ */
static float s_freq = 433.92f;

static volatile uint32_t s_edges[RF_MAX_EDGES];
static volatile uint16_t s_cnt  = 0;
static volatile uint32_t s_last = 0;

static uint32_t s_snap[RF_MAX_EDGES];
static uint32_t s_dur[RF_MAX_EDGES];

/* ============ 边沿中断 ============ */
static void IRAM_ATTR rf_isr() {
  uint32_t t = micros();
  uint16_t i = s_cnt;
  if (i < RF_MAX_EDGES) {
    s_edges[i] = t;
    s_cnt = i + 1;
  }
  s_last = t;
}

/* ============ 初始化 ============ */
/* 读 CC1101 的 PARTNUM(0x30) / VERSION(0x31) 确认芯片真的在 SPI 上 */
bool rf_selftest() {
  byte part = ELECHOUSE_cc1101.SpiReadReg(0x30);
  byte ver  = ELECHOUSE_cc1101.SpiReadStatus(0x31);
  Serial.printf("[RF] PARTNUM=0x%02X VERSION=0x%02X\n", part, ver);
  if (ver == 0x00 || ver == 0xFF) {
    Serial.println("[RF] !! CC1101 not responding: check SPI wiring / 3V3 / CSN");
    return false;
  }
  Serial.println("[RF] CC1101 online");
  return true;
}

void rf_begin() {
  ELECHOUSE_cc1101.setSpiPin(PIN_SCK, PIN_MISO, PIN_MOSI, PIN_CSN);
  ELECHOUSE_cc1101.Init();
  /* IOCFG0 = 0x0D: 异步串行模式下 GDO0 作数据线 (RX 输出 / TX 输入) */
  ELECHOUSE_cc1101.setGDO0(0x0D);
  ELECHOUSE_cc1101.setModulation(2);   /* 2 = ASK / OOK */
  ELECHOUSE_cc1101.setRxBW(325);
  ELECHOUSE_cc1101.setPA(10);
  rf_selftest();
  rf_rx();
  Serial.println("[RF] init done");
}

/* ============ 模式切换 ============ */
void rf_rx() {
  detachInterrupt(digitalPinToInterrupt(PIN_GDO0));
  ELECHOUSE_cc1101.setMHZ(s_freq);
  ELECHOUSE_cc1101.setModulation(2);
  ELECHOUSE_cc1101.setRxBW(325);
  ELECHOUSE_cc1101.SetRx();
  pinMode(PIN_GDO0, INPUT);
  noInterrupts();
  s_cnt = 0;
  interrupts();
  s_last = micros();
  attachInterrupt(digitalPinToInterrupt(PIN_GDO0), rf_isr, CHANGE);
}

void rf_tx() {
  detachInterrupt(digitalPinToInterrupt(PIN_GDO0));
  ELECHOUSE_cc1101.setMHZ(s_freq);
  ELECHOUSE_cc1101.setModulation(2);
  ELECHOUSE_cc1101.setPA(10);
  ELECHOUSE_cc1101.SetTx();
  pinMode(PIN_GDO0, OUTPUT);
  digitalWrite(PIN_GDO0, LOW);
}

void rf_setFrequency(float mhz) {
  s_freq = mhz;
  rf_rx();
}

float rf_frequency() { return s_freq; }

void rf_clearCapture() {
  noInterrupts();
  s_cnt = 0;
  interrupts();
  s_last = micros();
}

/* ============ 抓取 + 解析 ============ */
bool rf_poll(RawCode *out) {
  if (s_cnt == 0) return false;
  if ((uint32_t)(micros() - s_last) < 25000UL) return false;   /* 帧还没收完 */

  noInterrupts();
  uint16_t n = s_cnt;
  if (n > RF_MAX_EDGES) n = RF_MAX_EDGES;
  for (uint16_t i = 0; i < n; i++) s_snap[i] = s_edges[i];
  s_cnt = 0;
  interrupts();

  if (n < 24) return false;

  /* 边沿 -> 时长 */
  uint16_t m = 0;
  for (uint16_t i = 0; i + 1 < n; i++) {
    uint32_t dt = s_snap[i + 1] - s_snap[i];
    if (dt > 60000UL) dt = 60000UL;      /* 限幅: 长空闲 */
    s_dur[m++] = dt;
  }
  if (m < 20) return false;

  /* 基础脉宽: 直方图找最常见的短脉冲 (桶宽 80us, 计数>=6), 再取桶内均值 */
  uint16_t hist[32];
  memset(hist, 0, sizeof(hist));
  for (uint16_t i = 0; i < m; i++) {
    uint32_t d = s_dur[i];
    if (d >= 80 && d < 2640) {
      uint16_t b = (uint16_t)((d - 80) / 80);
      if (b < 32) hist[b]++;
    }
  }
  uint32_t base = 0;
  for (uint16_t b = 0; b < 32; b++) {
    if (hist[b] >= 6) {
      uint32_t lo = 80u + b * 80u, hi = lo + 80u;
      uint32_t sum = 0;
      uint16_t cnt = 0;
      for (uint16_t i = 0; i < m; i++) {
        if (s_dur[i] >= lo && s_dur[i] < hi) { sum += s_dur[i]; cnt++; }
      }
      if (cnt) base = sum / cnt;
      break;
    }
  }
  if (base < 100 || base > 2000) return false;

  /* 对齐: 找同步头 (2T~8T 的高电平紧跟 >20T 的低电平), 保证 dur[0] 是高电平 */
  uint16_t off = 0;
  bool synced = false;
  for (uint16_t k = 0; k + 1 < m; k++) {
    if (s_dur[k] >= base * 2 && s_dur[k] <= base * 8 && s_dur[k + 1] > base * 20) {
      off = k;
      synced = true;
      break;
    }
  }
  if (!synced && s_dur[0] > base * 10) off = 1;   /* 兜底: 首段是长空闲 */
  if (off + 12 >= m) return false;

  /* 帧尾: 下一个长间隔之前, 去掉后续重复帧 */
  uint16_t end = m;
  for (uint16_t i = off + 2; i + 1 < m; i++) {
    if (s_dur[i + 1] > base * 20) { end = i + 2; break; }
  }
  if (end > m) end = m;
  if (end <= off + 10) end = m;

  uint16_t len = end - off;
  if (len > RF_MAX_RAW) len = RF_MAX_RAW;

  /* 轻量解码: 短高+长低 = 0, 长高+短低 = 1 */
  uint32_t v = 0;
  uint8_t  bits = 0;
  for (uint16_t i = off; i + 1 < (uint16_t)(off + len) && bits < 32; i += 2) {
    uint32_t a = s_dur[i];
    uint32_t b = s_dur[i + 1];
    if (a > base * 2 && b > base * 2) continue;        /* 同步头 */
    if (a <= base * 2 && b > base * 2)      { v = (v << 1);       bits++; }
    else if (a > base * 2 && b <= base * 2) { v = (v << 1) | 1;   bits++; }
  }

  memset(out, 0, sizeof(RawCode));
  out->len    = len;
  out->value  = v;
  out->bits   = bits;
  out->base   = (uint16_t)base;
  out->freq10 = (uint16_t)lroundf(s_freq * 10.0f);
  for (uint16_t i = 0; i < len; i++) {
    uint32_t d = s_dur[off + i];
    out->dur[i] = (uint16_t)(d > 65535UL ? 65535UL : d);
  }
  return true;
}

/* ============ 发射 ============ */
#if ENABLE_LOOPBACK
static volatile uint32_t s_lb = 0;
static void IRAM_ATTR lb_isr() { s_lb++; }
#endif

void rf_sendRawDur(const uint16_t *dur, uint16_t len, float mhz, int repeat) {
  if (len == 0 || dur == nullptr) return;
  s_freq = mhz;
  rf_tx();

#if ENABLE_LOOPBACK
  pinMode(PIN_LOOPBACK, INPUT_PULLDOWN);
  s_lb = 0;
  attachInterrupt(digitalPinToInterrupt(PIN_LOOPBACK), lb_isr, CHANGE);
#endif

  for (int r = 0; r < repeat; r++) {
    for (uint16_t i = 0; i < len; i++) {
      digitalWrite(PIN_GDO0, (i & 1) ? LOW : HIGH);
      delayMicroseconds(dur[i]);
    }
    digitalWrite(PIN_GDO0, LOW);
    delay(8);
  }

#if ENABLE_LOOPBACK
  detachInterrupt(digitalPinToInterrupt(PIN_LOOPBACK));
  Serial.printf("[RF] loopback edges=%u (expect ~%u)\n",
                (unsigned)s_lb, (unsigned)(len * repeat * 2));
#endif

  rf_rx();
  Serial.printf("[RF] raw sent %dx (%u segs @ %.2fMHz)\n", repeat, len, mhz);
}

void rf_sendRaw(const RawCode &c, int repeat) {
  rf_sendRawDur(c.dur, c.len, c.freq10 / 10.0f, repeat);
}

void rf_sendCode(uint32_t value, uint8_t bits, uint16_t base, float mhz, int repeat) {
  if (bits == 0 || bits > 32 || base < 100) return;
  s_freq = mhz;
  rf_tx();
  uint32_t b = base;
  for (int r = 0; r < repeat; r++) {
    /* 同步头: 4T 高 + 124T 低 (EV1527 / Princeton 风格) */
    digitalWrite(PIN_GDO0, HIGH); delayMicroseconds(b * 4);
    digitalWrite(PIN_GDO0, LOW);  delayMicroseconds(b * 124);
    for (int i = (int)bits - 1; i >= 0; i--) {
      if ((value >> i) & 1UL) {
        digitalWrite(PIN_GDO0, HIGH); delayMicroseconds(b * 3);
        digitalWrite(PIN_GDO0, LOW);  delayMicroseconds(b);
      } else {
        digitalWrite(PIN_GDO0, HIGH); delayMicroseconds(b);
        digitalWrite(PIN_GDO0, LOW);  delayMicroseconds(b * 3);
      }
    }
    digitalWrite(PIN_GDO0, LOW);
    delay(8);
  }
  rf_rx();
}
