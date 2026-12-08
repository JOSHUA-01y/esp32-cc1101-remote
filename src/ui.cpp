#include "ui.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

static Adafruit_SSD1306 disp(128, 64, &Wire, -1);
static bool s_ok = false;

bool ui_ok() { return s_ok; }

void ui_begin() {
  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);

  /* 地址确认过再 begin, 免得没接屏反复超时 */
  Wire.beginTransmission(OLED_ADDR);
  if (Wire.endTransmission() != 0) {
    s_ok = false;
    Serial.println("[UI] no OLED (0x3C), running headless");
    return;
  }
  s_ok = disp.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (!s_ok) { Serial.println("[UI] SSD1306 init failed"); return; }

  disp.clearDisplay();
  disp.setTextColor(SSD1306_WHITE);
  disp.setTextSize(1);
  disp.setCursor(0, 24);
  disp.print("  UNI-REMOTE");
  disp.setCursor(0, 38);
  disp.print("  ESP32-S3 + CC1101");
  disp.display();
  Serial.println("[UI] OLED ready");
}

static void row(int y, const char *s) {
  disp.setCursor(0, y);
  disp.print(s);
}

void ui_draw(const SlotInfo *slots, float freq, bool listening,
             int learnSlot, int activeSlot, const char *msg) {
  if (!s_ok) return;

  disp.clearDisplay();
  disp.setTextSize(1);

  /* 标题行 */
  char buf[32];
  snprintf(buf, sizeof(buf), "UNI %.2fM %s", freq, listening ? "REC" : "   ");
  row(0, buf);
  disp.drawFastHLine(0, 10, 128, SSD1306_WHITE);

  /* 4 个槽位 */
  for (int i = 0; i < N_SLOTS; i++) {
    int y = 13 + i * 10;
    const SlotInfo &s = slots[i];

    if (learnSlot == i) {
      row(y, ">");
      disp.setCursor(8, y);
      disp.print("LEARNING...");
      continue;
    }

    bool hi = (activeSlot == i);
    disp.setCursor(0, y);
    disp.print(hi ? '>' : ' ');
    disp.print(i + 1);
    disp.print(' ');

    if (!s.used) {
      disp.print("--");
    } else if (s.bits > 0) {
      char t[20];
      snprintf(t, sizeof(t), "%0*X", (s.bits + 3) / 4, s.value);
      disp.print(t);
    } else {
      char t[20];
      snprintf(t, sizeof(t), "RAW %u", s.segs);
      disp.print(t);
    }
  }

  disp.drawFastHLine(0, 54, 128, SSD1306_WHITE);

  /* 底部提示 / 消息 */
  if (msg && msg[0]) {
    row(56, msg);
  } else {
    row(56, "hold=learn tap=send");
  }

  disp.display();
}
