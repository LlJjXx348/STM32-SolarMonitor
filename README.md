# STM32 太阳能发电监控系统

基于 STM32F103C8T6 的太阳能发电监控装置：采集光伏电压与温度，本地 OLED 显示 + 按键操作，通过 ESP-01S 以 MQTT 上报数据，手机/电脑网页看板可查看实时数据和曲线、远程控制继电器/蜂鸣器/LED、修改阈值；同时支持 VC-02 离线语音模块通过串口帧控制。

> 个人毕业设计项目，独立完成器件选型、原理图 / PCB（嘉立创 EDA）、焊接调试、嵌入式固件与网页看板。

## 功能

- **采集**：PA0 ADC 采集光伏电压（8 次平均滤波）；DS18B20 单总线测温（12 位，0.1℃）；电流由电压通道按原方案估算显示（非独立电流采样）。
- **本地交互**：0.96 寸 OLED（软件 I2C）多页面显示；4 个按键切换页面 / 模式 / 修改阈值；阈值写入片内 Flash，掉电保存。
- **控制**：自动 / 手动模式；继电器控制负载通断，超阈值时蜂鸣器报警、LED 指示。
- **无线通信**：ESP-01S 保持出厂 AT 固件，STM32 通过 USART2 发 AT 指令；在 STM32 内用非阻塞状态机实现 MQTT 客户端（CONNECT / SUBSCRIBE / PUBLISH / PINGREQ，解析 `+IPD`，断线重连）。
- **网页看板**：`dashboard/SolarMonitor_Dashboard.html` 通过 WebSocket 连接 MQTT Broker，显示实时指标、60 秒曲线、事件日志，并支持远程控制与阈值设置。
- **离线语音**：VC-02 模块 UART 输出 `AA 55 XX` 命令帧，USART1（PA9/PA10，9600 8N1）接收解析，可切换模式、控制继电器 / 蜂鸣器 / LED、调节阈值。

## 硬件组成

| 部分 | 器件 / 引脚 |
|---|---|
| 主控 | STM32F103C8T6，72MHz，Keil MDK + CubeMX HAL |
| 电压采集 | 电压传感器模块 → PA0 / ADC1_IN0 |
| 温度采集 | DS18B20 → PA1（单总线） |
| 显示 | 0.96 寸 OLED → PB6 / PB7（软件 I2C） |
| 执行与指示 | 继电器 PB1、蜂鸣器 PB8、LED PB0 |
| 按键 | KEY1~KEY4 → PB12~PB15（上拉输入） |
| WiFi | ESP-01S → USART2（PA2=TX，PA3=RX） |
| 离线语音 | VC-02 → USART1（PA9=TX，PA10=RX，9600 8N1） |
| 调试日志 | USART3（PB10=TX，PB11=RX，115200 8N1） |
| 存储 | 片内 Flash（阈值掉电保存） |

> 注：原设计语音走 USART3，但已打样主板实际将 VC-02 接在 PA9/PA10，因此固件将语音改到 USART1，调试打印改到 USART3。

![主控板原理图](hardware/images/schematic.png)

## 目录结构

```
Core/             STM32 应用与外设驱动（HAL）
  Src/main.c        程序入口
  Src/app_main.c    主循环、显示、按键、控制逻辑
  Src/mqtt_link.c   AT 指令 + MQTT 非阻塞状态机
  Src/voice.c       VC-02 语音帧解析（AA 55 XX）
  Src/Modules.c     传感器采集状态机、模式与阈值
  Src/ds18b20.c / oled.c / voltage.c / key.c / relay.c / beep.c / led.c / flash_store.c
  Src/app_usart.c   串口接收中断分发与 printf 重定向
  Src/usart.c       串口初始化与 GPIO 复用
Drivers/          STM32F1 HAL 库与 CMSIS（已去除不用的数学库）
Gizwits/ Utils/   早期接入机智云时保留的协议代码（当前默认走 MQTT，未启用）
MDK-ARM/          Keil 工程文件（SolarMonitor.uvprojx）
dashboard/        MQTT 网页看板（HTML + mqtt.min.js）
docs/             VC-02 语音命令表与接线说明
hardware/         嘉立创 EDA 原理图 + PCB 工程（stm32.eprj2）
```

## 快速开始

### 1. 打开与编译

1. 用 Keil MDK 打开 `MDK-ARM/SolarMonitor.uvprojx`（需已安装 STM32F1 器件包）。
2. 在 `Core/Inc/mqtt_link.h` 中把 `WIFI_SSID` / `WIFI_PASS` 改成自己的 **2.4G WiFi** 名称和密码（仓库中为占位符，不包含真实密码）。
3. 可选：修改 `MQTT_HOST`、`MQTT_PORT`、`MQTT_TOPIC_TELE`、`MQTT_TOPIC_CMD`；若修改主题，需同时改 `dashboard/SolarMonitor_Dashboard.html` 里的主题配置。
4. 编译并用 ST-Link 下载到主控板。

### 2. 看板

直接用浏览器打开 `dashboard/SolarMonitor_Dashboard.html`（`mqtt.min.js` 需放在同目录）。默认连接公共服务 `broker.emqx.io`（WebSocket 8084），等待设备上线后即可看到数据和曲线。

### 3. 语音控制

先喊唤醒词“你好小光”，再说命令词（如“打开继电器”）。完整命令表、HEX 帧和接线见 `docs/VC02语音命令表.md`。

## 开发中解决的问题

1. **只有 ST-Link、无法给 ESP 刷固件**：保留 ESP-01S 出厂 AT 固件，只把它当 WiFi + TCP 通道；在 STM32 端自行拼装 MQTT 二进制报文并解析 `+IPD`，用非阻塞状态机实现，避免等待模块回包时卡住 OLED 刷新和按键响应。
2. **语音有回应但执行器不动**：先用 USB-TTL 确认 VC-02 已正确输出 `AA 55 XX`，再查主控接收端；发现打样板实际走 PA9/PA10（USART1），而代码仍在 USART3 接收且 USART1 被 115200 调试打印占用。将语音改到 USART1 9600 并补 USART1 中断，调试口挪到 USART3 后解决。
3. **DS18B20 一直显示 0**：原读取流程未等待 750ms 转换完成，且单总线释放时序不正确；重写初始化 / 启动转换 / 读取流程与采集状态机，无传感器时显示 `--.-`。
4. **电流显示一直顶在上限**：原工程将 PA0 同一通道采样两次当作电压和电流，并限幅 50mA；按需求恢复原算法并将上限放宽到 100mA，OLED 电流改为 3 位整数显示。

## 说明与限制

- 电流为按电压换算的估算值，不是独立电流传感器测量值；若要真实测量，需增加采样电阻 + ADC 通道或 INA219 等电流检测器件。
- MQTT 使用公共 Broker 与明文 TCP（1883），仅用于课程设计 / 演示；实际产品应改用带鉴权的私有 Broker 或 TLS。
- 仓库不包含真实 WiFi 名称和密码；编译前请自行填写。

## License

仅用于学习与作品展示。
