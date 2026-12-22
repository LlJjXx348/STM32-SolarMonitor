/**
  ******************************************************************************
  * @file    mqtt_link.c
  * @brief   MQTT 通信（ESP-01S 保持出厂 AT 固件，STM32 自己跑 MQTT 客户端）
  *
  *  不需要给 ESP-01S 烧任何固件！链路：
  *    STM32(USART2 PA2/PA3) <-> ESP-01S(出厂 AT 固件) --WiFi--> MQTT Broker
  *
  *  流程（状态机，全部非阻塞，主循环不会被长等待卡住）：
  *    1) 探测 AT（先 115200，不行自动切 9600 再试）
  *    2) ATE0 -> AT+CWMODE=1 -> AT+CWJAP="热点","密码"
  *    3) AT+CIPMUX=0 -> AT+CIPMODE=0 -> AT+CIPSTART="TCP","broker",1883
  *    4) 发 MQTT CONNECT（clean session, keepalive 60s）
  *    5) 订阅 solar_ljx/cmd；每 500ms 发 PUBLISH 到 solar_ljx/telemetry（retain）
  *    6) 每 25s 发 PINGREQ 保活；断线自动重连
  *
  *  报文解析：ESP 用 +IPD,<len>:<data> 把收到的 TCP 数据送进来，
  *  再按 MQTT 报文格式取出 PUBLISH 的 payload 交给 process_command()。
  *
  *  USART2：PA2=TX -> ESP RX，PA3=RX <- ESP TX，8N1
  ******************************************************************************
  */
#include "mqtt_link.h"
#include "main.h"
#include "usart.h"
#include "delay.h"
#include "Modules.h"
#include "flash_store.h"
#include "app_usart.h"
#include <stdio.h>
#include <string.h>

/* app_main.c 里的全局状态 */
extern uint8_t mode;
extern uint8_t count_m;
extern uint8_t count_s;
extern uint8_t last_mode;

/* ============================== 接收环形缓冲区 ============================== */
#define RX_RING_SIZE    256
static volatile uint8_t  s_ring[RX_RING_SIZE];
static volatile uint16_t s_head = 0;
static volatile uint16_t s_tail = 0;

void MQTTLink_RxByte(uint8_t b)
{
    uint16_t next = (uint16_t)((s_head + 1) % RX_RING_SIZE);
    if(next != s_tail)
    {
        s_ring[s_head] = b;
        s_head = next;
    }
}

static int ring_pop(void)
{
    uint8_t b;
    if(s_head == s_tail)
    {
        return -1;
    }
    b = s_ring[s_tail];
    s_tail = (uint16_t)((s_tail + 1) % RX_RING_SIZE);
    return (int)b;
}

/* ============================== 遥测 JSON 组包（全整数，不依赖 %f） ============================== */
static void build_telemetry(char *out, int size)
{
    int t10 = (int)(sensorData.temp * 10.0f + ((sensorData.temp >= 0) ? 0.5f : -0.5f));
    const char *tsign = "";
    int v100 = (int)(sensorData.pv_voltage * 100.0f + 0.5f);
    int i100 = (int)(sensorData.pv_current * 100.0f + 0.5f);
    int p1000 = (int)(sensorData.pv_power * 1000.0f + 0.5f);
    int e10 = (int)(sensorData.pv_efficiency * 10.0f + 0.5f);
    int tt = (int)(Sensorthreshold.tempValue + 0.5f);
    int tv10 = (int)(Sensorthreshold.pv_voltageValue * 10.0f + 0.5f);
    int tc = (int)(Sensorthreshold.pv_currentValue + 0.5f);

    if(v100 < 0) v100 = 0;
    if(i100 < 0) i100 = 0;
    if(p1000 < 0) p1000 = 0;
    if(e10 < 0) e10 = 0;

    if(t10 < 0)
    {
        t10 = -t10;
        tsign = "-";
    }

    snprintf(out, size,
             "{\"T\":%s%d.%d,\"V\":%d.%02d,\"I\":%d.%02d,\"P\":%d.%03d,"
             "\"E\":%d.%d,\"M\":%u,\"R\":%u,\"B\":%u,\"L\":%u,"
             "\"TT\":%d,\"TV\":%d.%d,\"TC\":%d}",
             tsign, t10 / 10, t10 % 10,
             v100 / 100, v100 % 100,
             i100 / 100, i100 % 100,
             p1000 / 1000, p1000 % 1000,
             e10 / 10, e10 % 10,
             (unsigned)mode,
             (unsigned)driveData.RELAY_Flag,
             (unsigned)driveData.BEEP_Flag,
             (unsigned)driveData.LED_Flag,
             tt, tv10 / 10, tv10 % 10, tc);
}

/* ============================== 指令解析 ============================== */
static int parse_int(const char *s)
{
    int sign = 1;
    int v = 0;

    while(*s == ' ' || *s == '"') s++;
    if(*s == '-') { sign = -1; s++; }
    else if(*s == '+') { s++; }
    while(*s >= '0' && *s <= '9')
    {
        v = v * 10 + (*s - '0');
        s++;
    }
    return sign * v;
}

static int parse_x10(const char *s)
{
    int sign = 1;
    int a = 0;
    int f = 0;

    while(*s == ' ' || *s == '"') s++;
    if(*s == '-') { sign = -1; s++; }
    else if(*s == '+') { s++; }
    while(*s >= '0' && *s <= '9')
    {
        a = a * 10 + (*s - '0');
        s++;
    }
    if(*s == '.')
    {
        s++;
        if(*s >= '0' && *s <= '9') { f = (*s - '0') * 10; s++; }
        if(*s >= '0' && *s <= '9') { f += (*s - '0'); }
    }
    return sign * (a * 10 + f);
}

/* 把 {"R":1,"M":2} 规整成 R=1,M=2（原地修改） */
static void normalize_cmd(char *s)
{
    char *r = s;
    char *w = s;

    while(*r != '\0')
    {
        char ch = *r++;
        if(ch == '{' || ch == '}' || ch == '"' || ch == '\'' || ch == ' ')
        {
            continue;
        }
        if(ch == ':')
        {
            ch = '=';
        }
        *w++ = ch;
    }
    *w = '\0';
}

static void process_command(char *s)
{
    char *tok;

    normalize_cmd(s);
    tok = strtok(s, ",\r\n");

    while(tok != NULL)
    {
        char *eq = strchr(tok, '=');
        if(eq != NULL)
        {
            char kbuf[8];
            uint8_t klen = 0;
            char *p;
            char *v;

            *eq = '\0';
            for(p = tok; *p != '\0' && klen < sizeof(kbuf) - 1; p++)
            {
                char ch = *p;
                if(ch >= 'a' && ch <= 'z')
                {
                    ch = (char)(ch - 32);
                }
                kbuf[klen++] = ch;
            }
            kbuf[klen] = '\0';
            v = eq + 1;

            if(strcmp(kbuf, "M") == 0)
            {
                int m = parse_int(v);
                if(m == 1 && mode != AUTO_MODE)
                {
                    mode = AUTO_MODE;
                    printf("MQTT cmd: auto\r\n");
                }
                else if(m == 2 && mode != MANUAL_MODE)
                {
                    mode = MANUAL_MODE;
                    count_m = 1;
                    driveData.LED_Flag = 0;
                    driveData.BEEP_Flag = 0;
                    driveData.RELAY_Flag = 0;
                    printf("MQTT cmd: manual\r\n");
                }
            }
            else if(strcmp(kbuf, "R") == 0)
            {
                if(mode == MANUAL_MODE)
                {
                    driveData.RELAY_Flag = (parse_int(v) != 0) ? 1 : 0;
                }
                else
                {
                    printf("MQTT ERR: R needs manual mode (M=2)\r\n");
                }
            }
            else if(strcmp(kbuf, "B") == 0)
            {
                if(mode == MANUAL_MODE)
                {
                    driveData.BEEP_Flag = (parse_int(v) != 0) ? 1 : 0;
                }
                else
                {
                    printf("MQTT ERR: B needs manual mode (M=2)\r\n");
                }
            }
            else if(strcmp(kbuf, "L") == 0)
            {
                if(mode == MANUAL_MODE)
                {
                    driveData.LED_Flag = (parse_int(v) != 0) ? 1 : 0;
                }
                else
                {
                    printf("MQTT ERR: L needs manual mode (M=2)\r\n");
                }
            }
            else if(strcmp(kbuf, "TT") == 0)
            {
                int t = parse_int(v);
                if(t < 20) t = 20;
                if(t > 50) t = 50;
                Sensorthreshold.tempValue = (float)t;
                Threshold_Save();
            }
            else if(strcmp(kbuf, "TV") == 0)
            {
                int tv10 = parse_x10(v);
                if(tv10 < 10) tv10 = 10;
                if(tv10 > 50) tv10 = 50;
                tv10 = ((tv10 + 2) / 5) * 5;        /* 0.5V 步长对齐 */
                Sensorthreshold.pv_voltageValue = (float)tv10 / 10.0f;
                Threshold_Save();
            }
            else if(strcmp(kbuf, "TC") == 0)
            {
                int tc = parse_int(v);
                if(tc < 10) tc = 10;
                if(tc > 70) tc = 70;
                tc = ((tc + 2) / 5) * 5;            /* 5mA 步长对齐 */
                Sensorthreshold.pv_currentValue = (float)tc;
                Threshold_Save();
            }
        }
        tok = strtok(NULL, ",\r\n");
    }
}

/* ============================== MQTT 报文字节工具 ============================== */
static uint16_t mqtt_encode_len(uint8_t *out, uint16_t len)
{
    uint16_t i = 0;
    do
    {
        uint8_t b = (uint8_t)(len & 0x7F);
        len >>= 7;
        if(len)
        {
            b |= 0x80;
        }
        out[i++] = b;
    } while(len);
    return i;
}

static uint16_t mqtt_build_connect(uint8_t *b)
{
    const char *cid = MQTT_CLIENT_ID;
    uint16_t cidlen = (uint16_t)strlen(cid);
    uint16_t rem = (uint16_t)(10 + 2 + cidlen);
    uint16_t i = 0;

    b[i++] = 0x10;                                  /* CONNECT */
    i = (uint16_t)(i + mqtt_encode_len(b + i, rem));
    b[i++] = 0x00; b[i++] = 0x04;                   /* Protocol Name: MQTT */
    b[i++] = 'M'; b[i++] = 'Q'; b[i++] = 'T'; b[i++] = 'T';
    b[i++] = 0x04;                                  /* Protocol Level 4 */
    b[i++] = 0x02;                                  /* Clean Session */
    b[i++] = 0x00; b[i++] = 60;                     /* Keep Alive 60s */
    b[i++] = (uint8_t)(cidlen >> 8);
    b[i++] = (uint8_t)(cidlen & 0xFF);
    memcpy(&b[i], cid, cidlen);
    i = (uint16_t)(i + cidlen);
    return i;
}

static uint16_t mqtt_build_subscribe(uint8_t *b, const char *topic)
{
    uint16_t tl = (uint16_t)strlen(topic);
    uint16_t rem = (uint16_t)(2 + 2 + tl + 1);
    uint16_t i = 0;

    b[i++] = 0x82;                                  /* SUBSCRIBE */
    i = (uint16_t)(i + mqtt_encode_len(b + i, rem));
    b[i++] = 0x00; b[i++] = 0x01;                   /* Packet Id = 1 */
    b[i++] = (uint8_t)(tl >> 8);
    b[i++] = (uint8_t)(tl & 0xFF);
    memcpy(&b[i], topic, tl);
    i = (uint16_t)(i + tl);
    b[i++] = 0x00;                                  /* 请求 QoS 0 */
    return i;
}

static uint16_t mqtt_build_publish(uint8_t *b, const char *topic, const char *payload)
{
    uint16_t tl = (uint16_t)strlen(topic);
    uint16_t pl = (uint16_t)strlen(payload);
    uint16_t rem = (uint16_t)(2 + tl + pl);
    uint16_t i = 0;

    b[i++] = 0x31;                                  /* PUBLISH QoS0 + Retain */
    i = (uint16_t)(i + mqtt_encode_len(b + i, rem));
    b[i++] = (uint8_t)(tl >> 8);
    b[i++] = (uint8_t)(tl & 0xFF);
    memcpy(&b[i], topic, tl);
    i = (uint16_t)(i + tl);
    memcpy(&b[i], payload, pl);
    i = (uint16_t)(i + pl);
    return i;
}

/* ============================== 解析 ESP 返回的字节流 ============================== */
static uint8_t ev_ok = 0;
static uint8_t ev_err = 0;
static uint8_t ev_fail = 0;
static uint8_t ev_prompt = 0;
static uint8_t ev_send_ok = 0;
static uint8_t ev_closed = 0;

static void clear_events(void)
{
    ev_ok = ev_err = ev_fail = ev_prompt = ev_send_ok = ev_closed = 0;
}

/* +IPD,<len>:<data> 解析状态 */
static uint8_t  s_ipd_state = 0;    /* 0=文本 1=读长度 2=读数据 */
static uint16_t s_ipd_len = 0;
static uint16_t s_ipd_left = 0;
static uint16_t s_ipd_pos = 0;
static uint8_t  s_ipd_buf[256];

static char     s_win[24];
static uint8_t  s_wlen = 0;

static void win_reset(void)
{
    s_wlen = 0;
    s_win[0] = '\0';
}

static uint32_t s_last_rx = 0;      /* 最近一次收到 broker 报文的时间（心跳检测用） */

/* 收到一条完整的 MQTT 报文（来自 +IPD 的数据部分） */
static void mqtt_on_incoming(uint8_t *p, uint16_t len)
{
    uint8_t type;
    uint16_t i;
    uint8_t digit;

    s_last_rx = delay_get_tick();
    if(len < 2) return;
    type = (uint8_t)(p[0] >> 4);
    i = 1;
    do
    {
        if(i >= len) return;
        digit = p[i++];
    } while(digit & 0x80);

    if(type == 3)                       /* PUBLISH */
    {
        uint16_t tl;
        uint8_t qos;
        uint16_t plen;
        char cmdbuf[160];

        if(i + 2 > len) return;
        tl = (uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]);
        i = (uint16_t)(i + 2);
        if(i + tl > len) return;
        qos = (uint8_t)((p[0] >> 1) & 0x03);
        i = (uint16_t)(i + tl);
        if(qos > 0)
        {
            if(i + 2 > len) return;
            i = (uint16_t)(i + 2);
        }
        if(i >= len) return;
        plen = (uint16_t)(len - i);
        if(plen > sizeof(cmdbuf) - 1) plen = sizeof(cmdbuf) - 1;
        memcpy(cmdbuf, &p[i], plen);
        cmdbuf[plen] = '\0';
        process_command(cmdbuf);
    }
}

static void stream_byte(uint8_t b)
{
    /* --- 正在接收 +IPD 数据 --- */
    if(s_ipd_state == 2)
    {
        if(s_ipd_pos < sizeof(s_ipd_buf))
        {
            s_ipd_buf[s_ipd_pos++] = b;
        }
        s_ipd_left--;
        if(s_ipd_left == 0)
        {
            s_ipd_state = 0;
            mqtt_on_incoming(s_ipd_buf, s_ipd_pos);
            s_ipd_pos = 0;
        }
        return;
    }
    if(s_ipd_state == 1)
    {
        if(b >= '0' && b <= '9')
        {
            s_ipd_len = (uint16_t)(s_ipd_len * 10 + (b - '0'));
            return;
        }
        if(b == ':')
        {
            s_ipd_left = s_ipd_len;
            s_ipd_len = 0;
            s_ipd_pos = 0;
            s_ipd_state = (s_ipd_left > 0) ? 2 : 0;
            return;
        }
        s_ipd_state = 0;
        s_ipd_len = 0;
        /* 不是标准 +IPD，继续当普通文本处理当前字节 */
    }

    if(b == '>')                        /* CIPSEND 的输入提示符 */
    {
        ev_prompt = 1;
        win_reset();
        return;
    }

    if(s_wlen < sizeof(s_win) - 1)
    {
        s_win[s_wlen++] = (char)b;
    }
    else
    {
        memmove(s_win, s_win + 1, sizeof(s_win) - 2);
        s_win[sizeof(s_win) - 2] = (char)b;
    }
    s_win[s_wlen] = '\0';

    if(strstr(s_win, "+IPD,"))
    {
        win_reset();
        s_ipd_state = 1;
        s_ipd_len = 0;
        return;
    }
    if(strstr(s_win, "SEND OK"))
    {
        ev_send_ok = 1;
        ev_ok = 1;
        win_reset();
        return;
    }
    if(strstr(s_win, "ERROR"))
    {
        ev_err = 1;
        win_reset();
        return;
    }
    if(strstr(s_win, "FAIL"))
    {
        ev_fail = 1;
        win_reset();
        return;
    }
    if(strstr(s_win, "CLOSED"))
    {
        ev_closed = 1;
        win_reset();
        return;
    }
    if(strstr(s_win, "OK"))
    {
        ev_ok = 1;
        win_reset();
        return;
    }
}

/* ============================== AT+CIPSEND 两段式发送 ============================== */
static uint8_t  s_tx_state = 0;     /* 0=空闲 1=等 > 2=等 SEND OK */
static int8_t   s_tx_result = 0;    /* 0=进行中 1=成功 -1=失败 */
static uint8_t  s_tx_buf[256];
static uint16_t s_tx_len = 0;
static uint32_t s_tx_tick = 0;

static void at_send_cmd(const char *cmd)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)cmd, (uint16_t)strlen(cmd), 200);
}

static void at_send_packet(const uint8_t *pkt, uint16_t len)
{
    char cmd[32];
    int n;

    if(len > sizeof(s_tx_buf)) len = sizeof(s_tx_buf);
    memcpy(s_tx_buf, pkt, len);
    s_tx_len = len;
    s_tx_result = 0;
    ev_prompt = 0;
    ev_send_ok = 0;
    ev_err = 0;
    s_tx_tick = delay_get_tick();
    s_tx_state = 1;

    n = snprintf(cmd, sizeof(cmd), "AT+CIPSEND=%u\r\n", (unsigned)len);
    if(n > 0)
    {
        HAL_UART_Transmit(&huart2, (uint8_t *)cmd, (uint16_t)n, 100);
    }
}

/* ============================== 连接状态机 ============================== */
enum
{
    L_PROBE = 0,
    L_ECHO,
    L_MODE,
    L_JOIN,
    L_MUX,
    L_CIPMODE,
    L_CIPSTART,
    L_MQTT,
    L_ONLINE,
    L_BACKOFF
};

static uint8_t  s_state = L_PROBE;
static uint8_t  s_cmd_sent = 0;
static uint32_t s_deadline = 0;
static uint32_t s_backoff_tick = 0;
static uint8_t  s_next_state = L_PROBE;

static uint8_t  s_probe_idx = 0;              /* 0 试 115200，1 试 9600 */
static const uint32_t s_bauds[2] = { 115200, 9600 };

/* 在线期计时 */
static uint8_t  s_need_sub = 1;
static uint32_t s_last_pub = 0;
static uint32_t s_last_ping = 0;

static uint8_t  s_build[256];

static void set_state(uint8_t st)
{
    s_state = st;
    s_cmd_sent = 0;
    clear_events();
}

static void enter_backoff(uint8_t next, uint32_t ms)
{
    s_next_state = next;
    s_backoff_tick = delay_get_tick() + ms;
    s_state = L_BACKOFF;
    s_cmd_sent = 0;
    clear_events();
}

static void uart2_set_baud(uint32_t baud)
{
    HAL_UART_Abort(&huart2);
    huart2.Init.BaudRate = baud;
    HAL_UART_Init(&huart2);
    AppUsart2_ReArm();
}

/* 处理 MQTT CONNECT/SUBSCRIBE 的发送结果（两段式收发，非阻塞） */
static void tx_step(uint32_t now)
{
    if(s_tx_state == 1)
    {
        if(ev_prompt)
        {
            ev_prompt = 0;
            HAL_UART_Transmit(&huart2, s_tx_buf, s_tx_len, 200);
            s_tx_state = 2;
            s_tx_tick = now;
        }
        else if(now - s_tx_tick > 1000)
        {
            s_tx_state = 0;
            s_tx_result = -1;
            printf("MQTT: CIPSEND no prompt\r\n");
        }
    }
    else if(s_tx_state == 2)
    {
        if(ev_send_ok)
        {
            ev_send_ok = 0;
            ev_err = 0;
            s_tx_state = 0;
            s_tx_result = 1;
        }
        else if(ev_err)
        {
            ev_err = 0;
            s_tx_state = 0;
            s_tx_result = -1;
            printf("MQTT: SEND ERROR\r\n");
        }
        else if(now - s_tx_tick > 2000)
        {
            s_tx_state = 0;
            s_tx_result = -1;
            printf("MQTT: SEND timeout\r\n");
        }
    }
}

/* ============================== 对外接口 ============================== */
void MQTTLink_Init(void)
{
    win_reset();
    s_ipd_state = 0;
    s_tx_state = 0;
    s_probe_idx = 0;
    s_state = L_PROBE;
    s_cmd_sent = 0;
    clear_events();
    printf("MQTT via ESP AT (PA2/PA3, try 115200/9600)\r\n");
}

void MQTTLink_Loop(void)
{
    int c;
    uint32_t now = delay_get_tick();
    uint16_t n;

    /* 1) 消化串口收到的字节 */
    while((c = ring_pop()) >= 0)
    {
        stream_byte((uint8_t)c);
    }

    /* 2) CIPSEND 两段式发送状态机 */
    tx_step(now);

    /* 3) 连接主状态机 */
    switch(s_state)
    {
        case L_PROBE:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 400;
            }
            else if(ev_ok)
            {
                printf("ESP AT OK @%u\r\n", (unsigned)s_bauds[s_probe_idx]);
                set_state(L_ECHO);
            }
            else if(now > s_deadline)
            {
                if(s_probe_idx == 0)
                {
                    s_probe_idx = 1;
                    uart2_set_baud(s_bauds[1]);
                    set_state(L_PROBE);
                }
                else
                {
                    printf("ESP no AT response, retry...\r\n");
                    s_probe_idx = 0;
                    uart2_set_baud(s_bauds[0]);
                    enter_backoff(L_PROBE, 3000);
                }
            }
            break;

        case L_ECHO:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("ATE0\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 500;
            }
            else if(ev_ok || ev_err || now > s_deadline)
            {
                set_state(L_MODE);
            }
            break;

        case L_MODE:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT+CWMODE=1\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 1000;
            }
            else if(ev_ok)
            {
                set_state(L_JOIN);
            }
            else if(ev_err || now > s_deadline)
            {
                enter_backoff(L_MODE, 1000);
            }
            break;

        case L_JOIN:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT+CWJAP=\"" WIFI_SSID "\",\"" WIFI_PASS "\"\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 20000;
            }
            else if(ev_ok)
            {
                printf("WiFi joined: %s\r\n", WIFI_SSID);
                set_state(L_MUX);
            }
            else if(ev_fail || ev_err)
            {
                printf("WiFi join FAIL, retry 5s\r\n");
                enter_backoff(L_JOIN, 5000);
            }
            else if(now > s_deadline)
            {
                printf("WiFi join timeout, retry\r\n");
                enter_backoff(L_JOIN, 3000);
            }
            break;

        case L_MUX:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT+CIPMUX=0\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 1000;
            }
            else if(ev_ok || ev_err || now > s_deadline)
            {
                set_state(L_CIPMODE);
            }
            break;

        case L_CIPMODE:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT+CIPMODE=0\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 1000;
            }
            else if(ev_ok || ev_err || now > s_deadline)
            {
                set_state(L_CIPSTART);
            }
            break;

        case L_CIPSTART:
            if(!s_cmd_sent)
            {
                clear_events();
                at_send_cmd("AT+CIPSTART=\"TCP\",\"" MQTT_HOST "\",1883\r\n");
                s_cmd_sent = 1;
                s_deadline = now + 8000;
            }
            else if(ev_ok)
            {
                printf("TCP connected: %s:1883\r\n", MQTT_HOST);
                set_state(L_MQTT);
            }
            else if(ev_err || ev_fail || ev_closed)
            {
                printf("CIPSTART failed, rejoin\r\n");
                enter_backoff(L_MODE, 2000);
            }
            else if(now > s_deadline)
            {
                printf("CIPSTART timeout\r\n");
                enter_backoff(L_MODE, 2000);
            }
            break;

        case L_MQTT:
            if(!s_cmd_sent)
            {
                n = mqtt_build_connect(s_build);
                at_send_packet(s_build, n);
                s_cmd_sent = 1;
                s_deadline = now + 3000;
            }
            else if(s_tx_state == 0)
            {
                if(s_tx_result == 1)
                {
                    printf("MQTT CONNECT sent, online\r\n");
                    s_need_sub = 1;
                    s_last_pub = now - MQTT_TELEM_MS;   /* 立刻发第一帧遥测 */
                    s_last_ping = now;
                    s_last_rx = now;
                    set_state(L_ONLINE);
                }
                else if(s_tx_result == -1 || now > s_deadline)
                {
                    printf("MQTT CONNECT failed\r\n");
                    enter_backoff(L_CIPSTART, 1500);
                }
            }
            break;

        case L_ONLINE:
            if(ev_closed)
            {
                ev_closed = 0;
                printf("TCP closed by peer\r\n");
                enter_backoff(L_CIPSTART, 1000);
                break;
            }
            if(s_tx_state != 0)
            {
                break;                              /* 正在发一包，等它结束 */
            }
            if(s_tx_result == -1)
            {
                s_tx_result = 0;
                printf("MQTT tx failed, reconnect\r\n");
                enter_backoff(L_CIPSTART, 1000);
                break;
            }
            if(s_tx_result == 1)
            {
                s_tx_result = 0;
            }

            if(s_need_sub)
            {
                n = mqtt_build_subscribe(s_build, MQTT_TOPIC_CMD);
                at_send_packet(s_build, n);
                s_need_sub = 0;
                break;
            }

            if(now - s_last_pub >= MQTT_TELEM_MS)
            {
                char json[200];
                build_telemetry(json, sizeof(json));
                n = mqtt_build_publish(s_build, MQTT_TOPIC_TELE, json);
                at_send_packet(s_build, n);
                s_last_pub = now;
                break;
            }

            if(now - s_last_ping >= 25000)
            {
                s_build[0] = 0xC0;                  /* PINGREQ */
                s_build[1] = 0x00;
                at_send_packet(s_build, 2);
                s_last_ping = now;
                break;
            }

            /* 超过 75s 没收到 broker 任何报文（PINGRESP等），判定链路已死 */
            if(now - s_last_rx > 75000)
            {
                printf("MQTT heartbeat lost, reconnect\r\n");
                enter_backoff(L_CIPSTART, 1000);
            }
            break;

        case L_BACKOFF:
            if((int32_t)(now - s_backoff_tick) >= 0)
            {
                set_state(s_next_state);
            }
            break;

        default:
            set_state(L_PROBE);
            break;
    }
}
