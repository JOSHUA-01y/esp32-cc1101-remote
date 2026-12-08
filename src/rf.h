/*
 * rf.h —— CC1101 OOK 原始时序收发引擎
 *
 * 设计取舍:
 *   不做"协议解码 -> 协议重新编码"的重放, 而是直接记录 GDO0 上的原始高低电平时长,
 *   重放时逐段还原。好处是任何私有协议都能 1:1 复现, 不依赖协议库的猜测;
 *   同时并行跑一个轻量解码器, 只用来估算 value / bits, 供暴力遍历和显示用。
 *
 *   时序格式与 Flipper Zero / Bruce 的 .sub RAW_Data 完全一致
 *   (正数 = 高电平 us, 负数 = 低电平 us, 交替), 可直接互导社区码库。
 */

#pragma once
#include <Arduino.h>

/* ---------------- 引脚 (按需修改) ---------------- */
#define PIN_SCK    12
#define PIN_MISO   13
#define PIN_MOSI   11
#define PIN_CSN    10
#define PIN_GDO0    4

/* ---------------- 容量 ---------------- */
#define RF_MAX_EDGES  1024   // 单次抓取的边沿上限
#define RF_MAX_RAW     512   // 单条码保存的时序段数上限 (与 .sub 对齐)

/* 自环检测: 用一根跳线把 GDO0 和 PIN_LOOPBACK 短接,
 * 发射后统计该脚边沿数, 就能单机证明"波形真的输出了"。
 * 需要额外跳线, 默认关闭。 */
#ifndef ENABLE_LOOPBACK
#define ENABLE_LOOPBACK 0
#endif
#define PIN_LOOPBACK   15

struct RawCode {
  uint16_t dur[RF_MAX_RAW];   // 交替 高/低 电平持续 us, dur[0] 为高电平
  uint16_t len;               // 有效段数
  uint32_t value;             // 解码估算值
  uint8_t  bits;              // 解码估算位数 (0 = 未能解码, 只能 RAW 重放)
  uint16_t base;              // 基础脉宽 us (EV1527 常见 300~400)
  uint16_t freq10;            // 频率 x10, 433.92 -> 4339
};

void  rf_begin();
bool  rf_selftest();                    // 读 PARTNUM/VERSION, 确认芯片在线
void  rf_rx();                          // 切接收
void  rf_tx();                          // 切发射
void  rf_setFrequency(float mhz);
float rf_frequency();
void  rf_clearCapture();

/* 有新的一帧就返回 true 并填充 out */
bool  rf_poll(RawCode *out);

/* 原始时序重放 (首选, 1:1 还原) */
void  rf_sendRawDur(const uint16_t *dur, uint16_t len, float mhz, int repeat);
void  rf_sendRaw(const RawCode &c, int repeat);

/* 编码发射 (暴力遍历 / Princeton 类 .sub 用): 同步 4T+124T */
void  rf_sendCode(uint32_t value, uint8_t bits, uint16_t base, float mhz, int repeat);
