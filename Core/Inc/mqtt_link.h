#ifndef __MQTT_LINK_H
#define __MQTT_LINK_H

#include "sys.h"

/* ================= 通信后端开关 =================
   USE_MQTT_MODE = 1 : MQTT 方案（默认）
        ESP-01S 保持出厂 AT 固件，不用烧录、不用 USB-TTL！
        STM32 用 AT 指令让 ESP 连 WiFi + 连 TCP 到 MQTT Broker，
        再由 STM32 自己收发 MQTT 报文（CONNECT/SUBSCRIBE/PUBLISH/PING）。
   USE_MQTT_MODE = 0 : 回到 lan.h 里选择的机智云(0) / 局域网 AT(1)

   同时打开里边的 wifi/mqtt 宏即可改热点与 broker（改完重烧 STM32）。
*/
#define USE_MQTT_MODE       1

/* ---------- WiFi（ESP8266 仅支持 2.4GHz） ---------- */
#define WIFI_SSID           "YOUR_WIFI_SSID"      /* 改成你的 2.4G WiFi 名称 */
#define WIFI_PASS           "YOUR_WIFI_PASSWORD"  /* 改成你的 WiFi 密码 */

/* ---------- MQTT Broker（TCP 1883，明文，无需 TLS） ---------- */
#define MQTT_HOST           "broker.emqx.io"
#define MQTT_PORT           1883
#define MQTT_CLIENT_ID      "SolarMonitor-STM32F103"

/* ---------- 主题前缀（要与 HTML 看板里设置的一致） ---------- */
#define MQTT_TOPIC_TELE     "solar_ljx/telemetry"
#define MQTT_TOPIC_CMD      "solar_ljx/cmd"

/* 遥测上报周期（毫秒） */
#define MQTT_TELEM_MS       500

/* USART2 接收中断里调用：收到的字节压进环形缓冲 */
void MQTTLink_RxByte(uint8_t b);

/* 上电初始化 */
void MQTTLink_Init(void);

/* 主循环轮询：AT 状态机 + 连接 MQTT + 收发遥测/指令 */
void MQTTLink_Loop(void);

#endif
