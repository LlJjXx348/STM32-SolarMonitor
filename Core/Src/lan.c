/**
  ******************************************************************************
  * @file    lan.c
  * @brief   局域网通信（ESP-01S AT 固件，自建热点 + TCP 服务器）
  *
  *  手机连上 ESP-01S 的热点（SSID 见 lan.h）后，用任意 TCP 客户端 App
  *  连接 192.168.4.1:8080，每 500ms 会收到一行遥测：
  *    T=25.3,V=4.20,I=35.20,P=0.148,E=72.5,M=1,R=0,B=0,L=0,TT=30,TV=3.0,TC=30
  *  可发送指令（一行或多条逗号分隔）：
  *    M=1 自动模式   M=2 手动模式
  *    R=1/0 继电器  B=1/0 蜂鸣器  L=1/0 LED（仅手动模式下生效）
  *    TT=30 温度阈值   TV=3.0 电压阈值   TC=30 电流阈值
  *
  *  数据通道：USART2（PA2=TX -> ESP RX，PA3=RX <- ESP TX），115200 8N1
  ******************************************************************************
  */
#include "lan.h"
#include "main.h"
#include "usart.h"
#include "delay.h"
#include "Modules.h"
#include "flash_store.h"
#include <stdio.h>
#include <string.h>

#define STR_HELPER(x)   #x
#define STR(x)          STR_HELPER(x)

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

void LAN_UartRxByte(uint8_t b)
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

/* ============================== AT 应答与连接状态 ============================== */
#define RESP_BUF_SIZE   256
static char     s_resp[RESP_BUF_SIZE];
static uint16_t s_resp_len = 0;

static char    s_line[64];
static uint8_t s_line_len = 0;

static uint8_t s_lan_ready = 0;         /* ESP 已配置成 AP+TCP 服务器 */
static uint8_t s_client_connected = 0;  /* 手机已连上 TCP 8080 */

/* ============================== 手机指令缓冲 ============================== */
#define CMD_BUF_SIZE    128
static char            s_cmd[CMD_BUF_SIZE];
static uint16_t        s_cmd_len = 0;
static volatile uint8_t s_cmd_ready = 0;

/* ============================== 流解析状态机 ============================== */
/* 0=普通文本 1=匹配 "+IPD," 前缀 2=link id 3=数据长度 4=数据体 */
static const char IPD_TAG[] = "+IPD,";
static uint8_t  s_state = 0;
static char     s_pfx[8];
static uint8_t  s_pfx_len = 0;
static uint16_t s_ipd_len = 0;
static uint16_t s_ipd_got = 0;

static void resp_reset(void);
static void lan_pump(void);

static void resp_append(char c)
{
    if(s_resp_len >= RESP_BUF_SIZE - 1)
    {
        uint16_t keep = 64;
        memmove(s_resp, s_resp + (s_resp_len - keep), keep);
        s_resp_len = keep;
    }
    s_resp[s_resp_len++] = c;
    s_resp[s_resp_len] = '\0';
}

static void resp_reset(void)
{
    s_resp_len = 0;
    s_resp[0] = '\0';
}

/* 识别 "0,CONNECT\r\n" / "0,CLOSED\r\n" 这类连接状态行 */
static void check_conn_line(void)
{
    if(strncmp(s_line, "0,CONNECT", 9) == 0)
    {
        s_client_connected = 1;
    }
    else if(strncmp(s_line, "0,CLOSED", 8) == 0)
    {
        s_client_connected = 0;
    }
}

static void feed_normal(char c)
{
    resp_append(c);

    if(c == '\n')
    {
        s_line[s_line_len] = '\0';
        check_conn_line();
        s_line_len = 0;
    }
    else if(c != '\r')
    {
        if(s_line_len < sizeof(s_line) - 1)
        {
            s_line[s_line_len++] = c;
        }
        else
        {
            s_line_len = 0;     /* 行过长丢弃 */
        }
    }
}

static void parse_byte(char c)
{
    switch(s_state)
    {
        case 0:
            if(c == '+')
            {
                s_pfx[0] = '+';
                s_pfx_len = 1;
                s_state = 1;
            }
            else
            {
                feed_normal(c);
            }
            break;

        case 1:     /* 逐字匹配 "+IPD," */
            if(c == IPD_TAG[s_pfx_len])
            {
                s_pfx[s_pfx_len++] = c;
                if(s_pfx_len == 5)
                {
                    s_state = 2;
                }
            }
            else
            {
                uint8_t i;
                for(i = 0; i < s_pfx_len; i++)
                {
                    feed_normal(s_pfx[i]);
                }
                s_state = 0;
                parse_byte(c);      /* 当前字节可能是下一个 '+' */
            }
            break;

        case 2:     /* link id，丢掉直到 ',' */
            if(c == ',')
            {
                s_ipd_len = 0;
                s_state = 3;
            }
            break;

        case 3:     /* 数据长度，直到 ':' */
            if(c >= '0' && c <= '9')
            {
                if(s_ipd_len < 60000)
                {
                    s_ipd_len = (uint16_t)(s_ipd_len * 10 + (uint16_t)(c - '0'));
                }
            }
            else if(c == ':')
            {
                s_ipd_got = 0;
                s_cmd_len = 0;
                s_state = (s_ipd_len == 0) ? 0 : 4;
            }
            else
            {
                s_state = 0;
            }
            break;

        case 4:     /* 数据体 */
            if(s_cmd_len < CMD_BUF_SIZE - 1)
            {
                s_cmd[s_cmd_len++] = c;
            }
            s_ipd_got++;
            if(s_ipd_got >= s_ipd_len)
            {
                s_cmd[s_cmd_len] = '\0';
                s_cmd_ready = 1;
                s_state = 0;
            }
            break;

        default:
            s_state = 0;
            break;
    }
}

static void lan_pump(void)
{
    int b;
    while((b = ring_pop()) >= 0)
    {
        parse_byte((char)b);
    }
}

/* ============================== AT 指令收发 ============================== */
/* 等待应答里出现 token；返回 0=出现，-1=超时或 ERROR */
static int at_wait(const char *token, uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();

    for(;;)
    {
        lan_pump();
        if(strstr(s_resp, token) != NULL)
        {
            return 0;
        }
        if(strcmp(token, "ERROR") != 0 && strstr(s_resp, "ERROR") != NULL)
        {
            return -1;
        }
        if(strstr(s_resp, "SEND FAIL") != NULL)
        {
            return -1;
        }
        if((uint32_t)(HAL_GetTick() - t0) >= timeout_ms)
        {
            return -1;
        }
    }
}

/* 发送一条 AT 指令并等期望应答 */
static int at_cmd(const char *cmd, const char *expect, uint32_t timeout_ms)
{
    resp_reset();
    HAL_UART_Transmit(&huart2, (uint8_t *)cmd, (uint16_t)strlen(cmd), 200);
    return at_wait(expect, timeout_ms);
}

/* 通过已建立的 TCP 连接给手机发一行文本（\n 结尾） */
static int lan_send_line(const char *text)
{
    char hdr[40];
    int len = (int)strlen(text);

    if(len <= 0)
    {
        return 0;
    }
    if(len > 512)
    {
        len = 512;
    }

    snprintf(hdr, sizeof(hdr), "AT+CIPSEND=0,%d\r\n", len);
    resp_reset();
    HAL_UART_Transmit(&huart2, (uint8_t *)hdr, (uint16_t)strlen(hdr), 200);
    if(at_wait(">", 1000) != 0)
    {
        return -1;
    }

    HAL_UART_Transmit(&huart2, (uint8_t *)text, (uint16_t)len, 300);
    if(at_wait("SEND OK", 1000) != 0)
    {
        return -2;
    }
    return 0;
}

/* ============================== ESP-01S 初始化 ============================== */
static int lan_hw_init(void)
{
    uint8_t i;
    int ok;

    s_lan_ready = 0;
    s_client_connected = 0;
    s_cmd_ready = 0;
    s_cmd_len = 0;
    s_state = 0;
    s_pfx_len = 0;
    s_line_len = 0;
    resp_reset();

    delay_ms(200);

    /* 1. 探测 AT 固件（三次）。如果 ESP 里还是机智云 GAgent 固件，这里不会应答 */
    ok = 0;
    for(i = 0; i < 3; i++)
    {
        if(at_cmd("AT\r\n", "OK", 300) == 0)
        {
            ok = 1;
            break;
        }
        delay_ms(150);
    }
    if(!ok)
    {
        return -1;
    }

    at_cmd("ATE0\r\n", "OK", 300);               /* 关回显 */
    at_cmd("AT+CIPMODE=0\r\n", "OK", 500);       /* 普通（非透传）模式 */

    /* 2. SoftAP 模式 */
    at_cmd("AT+CWMODE=2\r\n", "OK", 1000);

    /* 3. 热点：SSID / 密码 / 信道 1 / WPA2-PSK */
    ok = 0;
    for(i = 0; i < 3; i++)
    {
        if(at_cmd("AT+CWSAP=\"" LAN_AP_SSID "\",\"" LAN_AP_PWD "\",1,3\r\n", "OK", 3000) == 0)
        {
            ok = 1;
            break;
        }
        delay_ms(200);
    }
    if(!ok)
    {
        return -2;
    }

    /* 4. 多连接 + TCP 服务器 */
    at_cmd("AT+CIPMUX=1\r\n", "OK", 1000);
    at_cmd("AT+CIPSERVER=0\r\n", "OK", 500);     /* 清掉可能残留的旧服务器 */
    at_cmd("AT+CIPSTO=0\r\n", "OK", 500);        /* 客户端空闲不断开 */

    ok = 0;
    for(i = 0; i < 3; i++)
    {
        if(at_cmd("AT+CIPSERVER=1," STR(LAN_TCP_PORT) "\r\n", "OK", 1000) == 0)
        {
            ok = 1;
            break;
        }
        delay_ms(200);
    }
    if(!ok)
    {
        return -3;
    }

    s_lan_ready = 1;
    return 0;
}

/* ============================== 组包 / 指令解析 ============================== */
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

    if(t10 < 0)
    {
        t10 = -t10;
        tsign = "-";
    }

    snprintf(out, size,
             "T=%s%d.%d,V=%d.%02d,I=%d.%02d,P=%d.%03d,E=%d.%d,M=%u,R=%u,B=%u,L=%u,TT=%d,TV=%d.%d,TC=%d\n",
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

/* 简单整数解析（避免依赖 atoi 的其它行为） */
static int parse_int(const char *s)
{
    int sign = 1;
    int v = 0;

    while(*s == ' ') s++;
    if(*s == '-') { sign = -1; s++; }
    else if(*s == '+') { s++; }
    while(*s >= '0' && *s <= '9')
    {
        v = v * 10 + (*s - '0');
        s++;
    }
    return sign * v;
}

/* 解析 "3.0" -> 30（十分之一单位） */
static int parse_x10(const char *s)
{
    int sign = 1;
    int a = 0;
    int f = 0;

    while(*s == ' ') s++;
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

/* 处理手机发来的一行指令（原地修改，需传入可写缓冲区） */
static void process_command(char *s)
{
    char *tok = strtok(s, ",\r\n");

    while(tok != NULL)
    {
        char *eq;
        char *p;
        while(*tok == ' ')
        {
            tok++;
        }
        eq = strchr(tok, '=');
        if(eq != NULL)
        {
            char kbuf[8];
            uint8_t klen = 0;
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
                }
                else if(m == 2 && mode != MANUAL_MODE)
                {
                    mode = MANUAL_MODE;
                    count_m = 1;
                    driveData.LED_Flag = 0;
                    driveData.BEEP_Flag = 0;
                    driveData.RELAY_Flag = 0;
                }
            }
            else if(strcmp(kbuf, "R") == 0)
            {
                if(mode == MANUAL_MODE) driveData.RELAY_Flag = (parse_int(v) != 0) ? 1 : 0;
                else lan_send_line("ERR=need_mode_2\n");
            }
            else if(strcmp(kbuf, "B") == 0)
            {
                if(mode == MANUAL_MODE) driveData.BEEP_Flag = (parse_int(v) != 0) ? 1 : 0;
                else lan_send_line("ERR=need_mode_2\n");
            }
            else if(strcmp(kbuf, "L") == 0)
            {
                if(mode == MANUAL_MODE) driveData.LED_Flag = (parse_int(v) != 0) ? 1 : 0;
                else lan_send_line("ERR=need_mode_2\n");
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

/* ============================== 对外接口 ============================== */
void LAN_Init(void)
{
    int ret = lan_hw_init();

    if(ret == 0)
    {
        printf("LAN ready: AP=%s PWD=%s TCP=192.168.4.1:%d\r\n",
               LAN_AP_SSID, LAN_AP_PWD, (int)LAN_TCP_PORT);
    }
    else
    {
        /* -1: ESP 没有 AT 应答（固件不是 AT / 接线反 / 未供电）
           -2: AT+CWSAP 失败    -3: AT+CIPSERVER 失败 */
        printf("LAN init failed (%d), will retry\r\n", ret);
    }
}

void LAN_Loop(void)
{
    static uint32_t s_last_retry = 0;
    static uint32_t s_last_tx = 0;
    static uint8_t  s_fail_cnt = 0;
    uint32_t now;

    lan_pump();

    /* 手机指令：先拷到局部缓冲再解析，避免发送回复时被新 +IPD 覆盖 */
    if(s_cmd_ready)
    {
        char local[CMD_BUF_SIZE];
        s_cmd_ready = 0;
        strcpy(local, s_cmd);
        process_command(local);
    }

    now = HAL_GetTick();

    /* ESP 尚未初始化成功：每 3 秒重试一次 */
    if(!s_lan_ready)
    {
        if((uint32_t)(now - s_last_retry) >= 3000)
        {
            s_last_retry = now;
            if(lan_hw_init() == 0)
            {
                printf("LAN ready: AP=%s PWD=%s TCP=192.168.4.1:%d\r\n",
                       LAN_AP_SSID, LAN_AP_PWD, (int)LAN_TCP_PORT);
            }
        }
        return;
    }

    /* 手机在线时按周期发遥测 */
    if(s_client_connected && (uint32_t)(now - s_last_tx) >= LAN_TELEM_MS)
    {
        char payload[160];
        s_last_tx = now;
        build_telemetry(payload, sizeof(payload));
        if(lan_send_line(payload) == 0)
        {
            s_fail_cnt = 0;
        }
        else if(++s_fail_cnt >= 3)
        {
            s_fail_cnt = 0;
            s_client_connected = 0;
            printf("LAN: link lost, restart tcp server\r\n");
            at_cmd("AT+CIPSERVER=0\r\n", "OK", 500);
            at_cmd("AT+CIPSERVER=1," STR(LAN_TCP_PORT) "\r\n", "OK", 1000);
        }
    }
}
