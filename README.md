# UNI-REMOTE · ESP32-S3 + CC1101 Sub-GHz 万能遥控器（按键版）

[![Release](https://img.shields.io/github/v/release/JOSHUA-01y/esp32-cc1101-remote)](https://github.com/JOSHUA-01y/esp32-cc1101-remote/releases)
[![License](https://img.shields.io/github/license/JOSHUA-01y/esp32-cc1101-remote)](LICENSE)
[![PlatformIO](https://img.shields.io/badge/build-PlatformIO-orange)](platformio.ini)

**不用手机。** 4 个按键 + 一块小屏，长按学习、短按发射，就是一个加强版的「对拷遥控器」。
码库存成 Flipper Zero / Bruce 的 `.sub` 格式，可以直接吃社区里上万条现成信号文件。

整套成本约 70–90 元。

> **直接下载固件**：[firmware.bin](https://github.com/JOSHUA-01y/esp32-cc1101-remote/releases/download/v1.0.0/firmware.bin)（1066 KB，烧到 `0x0`）
> **买什么**：[docs/bom.md](docs/bom.md) · **怎么验**：[docs/verify.md](docs/verify.md)

---

## 1. 操作

| 动作 | 效果 |
|---|---|
| **长按 KEYn**（1.2 秒） | 第 n 号槽位进入学习，屏幕显示 `LEARNING...` |
| 此时按一下原遥控器 | 抓到即存入第 n 号槽位，屏幕显示 `Sn LEARNED` |
| **短按 KEYn** | 发射第 n 号槽位的码 |
| **双击任意键** | 循环切换频点 315 / 433.92 / 868.35 / 915 |

学一次，以后按一下就开。断电不丢。

> 学习窗口 15 秒，超时自动退出；学习中途短按任意键可取消。

---

## 2. 屏幕

```
UNI 433.92M REC          ← 频点 + 监听状态
----------------
>1 A1B2C3D                ← 当前槽位(>) + 码值
 2 RAW 52                 ← 未解码的显示时序段数
 3 --
 4 --
----------------
hold=learn tap=send      ← 提示 / 操作结果
```

没接屏幕也能跑，状态走串口（`[LEARN] slot1 value=... bits=24`）。

---

## 3. 物料

### 必需件（缺一不可）

| # | 件 | 型号 / 规格 | 数量 | 参考价 | 搜索关键词 |
|---|---|---|---|---|---|
| 1 | 主控板 | **ESP32-S3-DevKitC-1，N8R2 或 N16R8**（必须 8MB Flash） | 1 | 30–45 | `ESP32-S3-DevKitC-1 N8R2` |
| 2 | 射频模块 | **CC1101，433MHz，带 SMA / IPEX 天线座** | 1 | 15–25 | `CC1101 无线模块 433M 带天线座` |
| 3 | 天线 | 433MHz 弹簧天线 或 SMA 小天线 | 1 | 5–10 | `433M 弹簧天线 SMA` |
| 4 | 屏幕 | **0.96" OLED，SSD1306，I2C 四针** | 1 | 8–12 | `0.96寸 OLED SSD1306 I2C 白色` |
| 5 | 按键 | 6×6×5mm 轻触开关 | 4 | 2 | `6*6*5 轻触按键` |
| 6 | 排线 | 杜邦线 母-母 20cm | 1 排 | 3 | `杜邦线 母对母 20cm` |
| 7 | 电源 | USB-C 线 + 5V 充电头 / 充电宝 | 1 | 一般已有 | — |

**小计 63–97 元。**

### 想做成手持设备（推荐加）

| # | 件 | 规格 | 参考价 | 关键词 |
|---|---|---|---|---|
| 8 | 电池 | 18650 2000mAh+ | 12–18 | `18650 锂电池` |
| 9 | 充电板 | TP4056 带保护，Type-C 口 | 2–4 | `TP4056 充电模块 Type-C` |
| 10 | 电池座 | 18650 单节带引线 | 2 | `18650 电池盒 带线` |
| 11 | 外壳 | 100×68×50mm 塑料盒 | 5–8 | `塑料防水盒 100*68*50` |
| 12 | 洞洞板 | 5×7cm 万用板 | 2 | `洞洞板 5*7` |
| 13 | 开关 | 船型 / 自锁按键 | 1 | `小型船型开关` |

### 进阶（按需）

| 件 | 用途 | 参考价 |
|---|---|---|
| CC1101 + PA（RFX2401C） | +20dBm，射程翻倍。**功放吃 5V，逻辑 3.3V，两路供电** | 35–50 |
| 有源蜂鸣器 3.3V | 按键 / 发射提示音 | 1 |
| RTL-SDR R820T2 | 看频谱验证发射 | 90–120 |
| 逻辑分析仪 8CH | 抓 SPI / GDO0 波形 | 25–40 |
| RC522 / PN532 | 读 13.56 门禁卡 | 8–25 |
| nRF24L01+PA | 补 2.4G 频段 | 15–25 |

> 完整清单（含六条避坑说明、采购建议、三套预算方案）见 **[docs/bom.md](docs/bom.md)**。

天线长度按频点裁：433MHz → 17.3cm，315MHz → 23.8cm（1/4 波长）。

---

## 4. 接线

**CC1101**

```
ESP32-S3          CC1101
GPIO12  ----------> SCK
GPIO13  ----------> MISO
GPIO11  ----------> MOSI
GPIO10  ----------> CSN
GPIO4   ----------> GDO0      ← 数据线，收发都靠它
3V3     ----------> VCC       ⚠ 3.3V，别接 5V
GND     ----------> GND
                    ANT → 天线
```

**OLED（SSD1306）**

```
GPIO8   ----------> SDA
GPIO9   ----------> SCL
3V3     ----------> VCC
GND     ----------> GND
```

**按键**（一端接 GPIO，另一端接 GND，内部上拉）

```
KEY1 → GPIO1    KEY2 → GPIO2
KEY3 → GPIO6    KEY4 → GPIO7
```

引脚都在 [src/ui.h](src/ui.h) 顶部，改了直接编。

---

## 5. 编译烧录

```bash
pip install -U platformio

cd D:\project\esp32-cc1101-remote
pio run -t upload
pio device monitor
```

首次会下载 espressif32 平台、CC1101 驱动、Adafruit SSD1306 库，几分钟。

**分区**：[partitions.csv](partitions.csv) 把 8MB 划成 `app 3MB + LittleFS 1.9MB`，够存上千个 `.sub`。板子是 4MB 的话把 app0 改 `0x1E0000`、spiffs 改 `0x100000`。

---

## 6. `.sub` 格式与社区码库

抓到的码存成标准 Flipper 格式：

```
Filetype: Flipper SubGhz Key File
Version: 1
Frequency: 433900000
Preset: Flipper SubGhz Setting Custom
Protocol: RAW
RAW_Data: 1400 -43400 350 -1050 1050 -350 ...
```

- `Frequency` 单位 Hz
- `RAW_Data` 交替高低电平时长（µs），**正数 = 高，负数 = 低**
- `Protocol` 不是 RAW 时走 `Key` / `Bit` / `TE` 编码发射（Princeton 类）

抓的、演的、导出的都是同一个格式，所以能直接用社区文件：

| 仓库 | 内容 |
|---|---|
| [Zero-Sploit/FlipperZero-Subghz-DB](https://github.com/Zero-Sploit/FlipperZero-Subghz-DB) | 13,717 个 `.sub`，721 个分类 |
| [UberGuidoZ/Flipper · Sub-GHz](https://github.com/UberGuidoZ/Flipper/tree/main/Sub-GHz) | 老牌整理，附格式说明 |
| [Flipper 官方格式文档](https://developer.flipper.net/flipperzero/doxygen/subghz_file_format.html) | 字段定义 |

**怎么把网上的 `.sub` 变成按键槽位**：文件改名为 `slot1.sub` ~ `slot4.sub`，通过网页上传（见第 11 节），或在电脑上直接往 LittleFS 里拷。之后按对应键就发射。

---

## 7. 为什么用「原始时序」而不是协议解码

常见做法是把码解成 `value + bits` 再用协议库重新编码，问题：

- 各家私有协议、位序、同步头长度都不一样，猜错就发不出去
- 一解码失败就彻底没救，用户只看到「抓到了但发不动」

本项目两套并行：

| 路径 | 用途 | 可靠性 |
|---|---|---|
| RAW 时序重放 | 发射 | 抓到什么发什么，1:1 还原 |
| 轻量解码 | 屏幕显示、暴力遍历 | 解不出也不影响发射 |

---

## 8. 参数调优

| 现象 | 处理 |
|---|---|
| 完全抓不到 | 先确认频点（315 和 433 差 100MHz，接错一点信号都没有） |
| 抓到了但发不动 | 加大重复次数：`doPlay(slotFile(i), 6)` → `10`；靠近到 1–3 米 |
| 偶发乱码 | 天线拉直、远离金属和手机；CC1101 的 VCC 并 100µF |
| 屏幕不亮 | 串口看 `[UI] no OLED (0x3C)`，查 SDA/SCL 和地址（有的模块是 0x3D） |
| 完全没反应 | 串口看 `[RF] CC1101 init done`，没这行就是 SPI 接线错 |

CC1101 最大 +10dBm（约 10mW），比原装遥控器弱。距离不够用带 PA 的模块（RFX2401C），可到 +20dBm。

---

## 9. 滚动码

同一个遥控器**按两次抓到的值不一样** → HCS301 / KeeLoq 滚动码，RAW 重放无效（接收机只认一次）。三条路：

1. **Jam + Replay**：第二路射频持续发噪声压住原遥控，同时截获它按下那一帧，在接收机收到原帧前抢先重放。窗口约 100ms，需要双路 CC1101 + 精确时序。
2. **接收机自学习**：很多控制器有「学习键」，按下后收任意码即登记。
3. **走有线侧**：控制器板上的 `OPEN` 干接点短接一下即开；或读卡器的韦根线（DATA0/DATA1）注入卡号。成功率远高于射频。

---

## 10. 文件结构

```
esp32-cc1101-remote/
├── platformio.ini
├── partitions.csv      8MB: app 3M + LittleFS 1.9M
├── README.md
└── src/
    ├── main.cpp        按键状态机 / 槽位 / .sub 读写 / 主循环
    ├── ui.h / ui.cpp   OLED 界面
    ├── rf.h / rf.cpp   CC1101 收发 + 边沿抓取引擎
    ├── web_ui.h        网页（可选，默认开着但日常不用）
    └── ble_bridge.h    NimBLE UART 桥（可选）
```

槽位文件：`/rf/slot1.sub` ~ `/rf/slot4.sub`。

| 函数 | 作用 |
|---|---|
| `scanKeys()` | 消抖 + 短按/长按/双击判定 |
| `onLong()` / `onShort()` | 学习 / 发射 / 切频 |
| `rf_poll()` | 静默 25ms 判定一帧结束 → 直方图找脉宽 → 对齐同步头 → 解码 |
| `rf_sendRawDur()` | 按时长数组逐段还原 |
| `saveSub()` / `parseSub()` | `.sub` 读写 |

---

## 11. 网页（可选，批量导入用）

日常不需要手机，但想一次性倒进几十个 `.sub` 时网页最快。

`-DENABLE_WEB=1`（默认）时设备会开一个 AP：

1. 手机连 `UNI-REMOTE / 12345678`
2. 开 `http://192.168.4.1`
3. 点「导入 .sub」多选上传，文件名改成 `slot1.sub` 之类就绑到按键

上传完不用再开网页，按键直接能用。嫌 AP 耗电就把 `-DENABLE_WEB` 改成 `0`。

BLE 桥同理，见 [src/ble_bridge.h](src/ble_bridge.h) 里的说明。

---

## 12. 怎么验证装好了

完整清单在 [docs/verify.md](docs/verify.md)，这里是要点。

**第一步，看芯片在不在线。** 固件启动会读 CC1101 的版本寄存器：

```
[RF] PARTNUM=0x00 VERSION=0x14
[RF] CC1101 online
```

- `VERSION=0x14` → SPI 全通，芯片正常
- `VERSION=0xFF` → SPI 没通，查 MISO/MOSI 有没有接反、有没有共地、CSN 对不对
- `VERSION=0x00` → 有回应但没配置好，查供电

**第二步，看屏幕和按键。** 出现 `[UI] OLED ready` 屏幕亮起；长按 KEY1 屏幕显示 `LEARNING...`，松手 15 秒后回 `TIMEOUT`，说明按键和屏幕联动正常。

**第三步，验证接收。** 拿任意一个 433MHz 遥控器，长按 KEY1 后按一下，串口打出：

```
[LEARN] slot1 value=12345678 bits=24 segs=52
```

看到这行 = 从天线到解码整条链路全通。一直 `TIMEOUT` 就是收不到，先查频点、天线、距离。

**第四步，验证发射。** 三种手段：

| 手段 | 成本 | 能证明什么 |
|---|---|---|
| 自环跳线：GPIO4 短接 GPIO15，开 `-DENABLE_LOOPBACK=1` | 一根杜邦线 | GPIO 上时序波形正确（证明不了射频） |
| 第二块 ESP32+CC1101 刷同一固件互收 | 一套硬件 | 射频双向都通（最靠谱） |
| RTL-SDR 在 433.92MHz 看瀑布图 | ~100 元 | 射频确实发出去、频率有没有偏 |

自环测试的通过标准是串口 `[RF] loopback edges=624 (expect ~624)`，误差 ±10% 以内。

---

## 13. FAQ

**Q：能存几个码？**
按键只有 4 个槽位。文件系统里能放上千个 `.sub`，网页可播放任意一个；要更多按键就改 `N_SLOTS` 和 `KEY_PINS` 数组。

**Q：槽位里放的是 RAW 还是编码码？**
自动判断：`RAW_Data` 走时序重放，`Key/Bit/TE` 走编码发射。

**Q：能同时收和发吗？**
不能。CC1101 是半双工，收发显式切换。

**Q：ESP32-S3 还是普通 ESP32？**
都能跑，S3 的 SRAM 更大、USB 直接烧录省一个 CH340。代码不用改。

**Q：电池能用多久？**
去掉 WiFi/BLE、只跑按键 + 偶尔发射，18650 能撑很久；AP 常开是主要耗电项。
