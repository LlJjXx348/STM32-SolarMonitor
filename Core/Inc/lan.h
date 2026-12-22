#ifndef __LAN_H
#define __LAN_H

#include "sys.h"

/* ================= 通信后端选择 =================
   0 = 机智云原版模式（默认，与原版 69 工程一致）：
       ESP-01S 刷机智云 GAgent 固件，USART2 波特率 9600；
       上电默认一键配网，按住 KEY4 上电显示“一键配网”，KEY3 为“热点配网”。
   1 = 局域网模式（备用）：ESP-01S 用安信可 AT 固件，自建热点 + TCP 服务器，
       USART2 波特率 115200。
   两模式切换时，Core/Src/usart.c 与 SolarMonitor.ioc 里 USART2 的波特率要一起改。
*/
#define USE_LAN_MODE    0

/* ESP-01S 自建热点（手机连这个 WiFi） */
#define LAN_AP_SSID     "SolarMonitor"
#define LAN_AP_PWD      "12345678"      /* WPA2 密码至少 8 位 */

/* TCP 服务器端口：手机连 192.168.4.1:8080 */
#define LAN_TCP_PORT    8080

/* 遥测上报周期（毫秒） */
#define LAN_TELEM_MS    500

/* USART2 接收中断里调用：把收到的字节压进环形缓冲 */
void LAN_UartRxByte(uint8_t b);

/* 上电初始化（配置 ESP-01S 为 AP + TCP 服务器，失败会在主循环里自动重试） */
void LAN_Init(void);

/* 主循环轮询：解析指令、按周期发送遥测 */
void LAN_Loop(void);

#endif
