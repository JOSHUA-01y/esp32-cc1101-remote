#pragma once
/*
 * ui.h —— 本地 OLED 界面 + 按键
 * 不依赖手机: 4 个槽位, 短按发射 / 长按学习 / 双击切频
 */

#include <Arduino.h>

/* 按键 (INPUT_PULLUP, 按下为 LOW) */
#define PIN_KEY1   1
#define PIN_KEY2   2
#define PIN_KEY3   6
#define PIN_KEY4   7

/* OLED I2C */
#define PIN_SDA    8
#define PIN_SCL    9
#define OLED_ADDR  0x3C

#define N_SLOTS    4

struct SlotInfo {
  bool     used;
  uint32_t value;
  uint8_t  bits;
  uint16_t segs;      // RAW 段数
  float    freq;
};

void ui_begin();
bool ui_ok();

/* state: 0=空闲, 1=学习中(learnSlot 有效), 2=发射中 */
void ui_draw(const SlotInfo *slots, float freq, bool listening,
             int learnSlot, int activeSlot, const char *msg);
