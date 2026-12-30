/**
 * @file    main_demo.c
 * @brief   SRG093XWR01A01_OCPU_QTH（QTH SDK 2.35.0）试用示例：假数据上行 + 云端命令响应
 *
 * 功能：
 *   1) 连云：Qth_devInit -> configSetProductInfo/Server -> configSetEventCb -> devStart
 *   2) 每 5s 用 Qth_dmpSendTtlv(QTH_DPCMD_TSL_EVENT) 上报一组"假数据"（开关/亮度/温度）
 *   3) 每 10s 用 Qth_dmpSendHex(QTH_DPCMD_PASS_EVENT) 发一条透传假数据（设备调试页可见）
 *   4) 云端透传下发（QTH_DPCMD_PASS_WRITE，bus 主题）按命令改变状态并回 ACK：
 *        on / off           -> 开关状态改变
 *        bright=<0-100>     -> 亮度改变
 *        其它字符串         -> 原样回 "ACK:<内容>"
 *   5) 云端 TSL 属性写（QTH_DPCMD_TSL_WRITE）按数据点 ID 改变状态并立即回报
 *
 * 编译：make DEMO     产物：.output/qth_linux.bin
 * 运行：./.output/qth_linux.bin
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include "qth_config.h"
#include "qth_dev.h"
#include "qth_dmpSend.h"
#include "qth_cmdId.h"
#include "qth_errorCode.h"
#include "quos_log.h"
#include "quos_ttlv.h"
#include "qhal_thread.h"
#include "qhal_system.h"

#define DEMO_LOG LL_DBG
/* 产品信息：与控制台在线设备一致（qdp11A6Y67E452F1421F） */
#define DEMO_PK "p11A6Y"
#define DEMO_PS "NGZqUUk1THg5MHBF"

/* 物模型数据点 ID（需与平台 TSL 定义一致；当前产品未配物模型，仅作示例） */
#define DEMO_DP_SWITCH 1 /* bool  开关 */
#define DEMO_DP_BRIGHT 2 /* int   亮度 */
#define DEMO_DP_TEMP 3   /* float 温度 */

static volatile sig_atomic_t g_terminate = 0;
static volatile qbool g_dmpReady = FALSE;
static volatile qbool g_needReport = FALSE;
static volatile qbool g_ackPending = FALSE;
static qbool g_switch = FALSE;
static qint64_t g_bright = 50;
static double g_temp = 25.5;
static quint16_t g_pkgId = 0;
static char g_ackBuf[128] = {0};

static void demo_sigHandler(int sig)
{
    g_terminate = sig;
}

/* 上行 TSL 假数据（开关/亮度/温度） */
static void demo_reportTsl(void)
{
    void *ttlvHead = NULL;
    oprt_ret ret;

    Quos_ttlvAddIdBool(&ttlvHead, DEMO_DP_SWITCH, g_switch);
    Quos_ttlvAddIdInt(&ttlvHead, DEMO_DP_BRIGHT, g_bright);
    Quos_ttlvAddIdFloat(&ttlvHead, DEMO_DP_TEMP, g_temp);

    ret = Qth_dmpSendTtlv(QTH_SEND_AT_LEAST_ONCE, QTH_DPCMD_TSL_EVENT, g_pkgId++, ttlvHead, NULL);
    Quos_logPrintf(DEMO_LOG, LL_INFO, "report tsl ret:%d switch:%d bright:%lld temp:%.2f",
                   (int)ret, g_switch, (long long)g_bright, g_temp);
    Quos_ttlvFree(&ttlvHead);
}

/* 上行透传（设备调试页"上行数据"可见） */
static void demo_sendRaw(const char *text)
{
    oprt_ret ret;

    ret = Qth_dmpSendHex(QTH_SEND_AT_LEAST_ONCE, QTH_DPCMD_PASS_EVENT, g_pkgId++,
                         (quint8_t *)text, (quint16_t)strlen(text), NULL);
    Quos_logPrintf(DEMO_LOG, LL_INFO, "send raw ret:%d payload:%s", (int)ret, text);
}

/* 设备/网络事件回调 */
static void demo_devEventCb(Qth_devEvent_e event, oprt_ret result)
{
    Quos_logPrintf(DEMO_LOG, LL_INFO, "dev event:%d result:%d", (int)event, (int)result);
    if (QTH_DEV_EVENT_DMP_CONNECT == event)
    {
        g_dmpReady = (OPRT_OK == result) ? TRUE : FALSE;
    }
}

/* 云端透传下发：按文本命令改变状态 */
static void demo_transRecvCb(quint8_t *value, quint32_t valLen)
{
    char cmd[96] = {0};
    quint32_t n = (valLen < sizeof(cmd) - 1) ? valLen : (quint32_t)(sizeof(cmd) - 1);

    if (NULL != value && 0 != valLen)
    {
        memcpy(cmd, value, n);
    }
    Quos_logHexDump(DEMO_LOG, LL_INFO, "recv trans", value, valLen);

    if (0 == strcmp(cmd, "on"))
    {
        g_switch = TRUE;
        snprintf(g_ackBuf, sizeof(g_ackBuf), "ACK:switch=on");
    }
    else if (0 == strcmp(cmd, "off"))
    {
        g_switch = FALSE;
        snprintf(g_ackBuf, sizeof(g_ackBuf), "ACK:switch=off");
    }
    else if (0 == strncmp(cmd, "bright=", 7))
    {
        qint64_t v = atoi(cmd + 7);
        g_bright = (v < 0) ? 0 : ((v > 100) ? 100 : v);
        snprintf(g_ackBuf, sizeof(g_ackBuf), "ACK:bright=%lld", (long long)g_bright);
    }
    else
    {
        snprintf(g_ackBuf, sizeof(g_ackBuf), "ACK:%s", cmd);
    }
    Quos_logPrintf(DEMO_LOG, LL_INFO, "downlink trans cmd:[%s] -> %s", cmd, g_ackBuf);
    g_ackPending = TRUE;
    g_needReport = TRUE;
}

/* 云端 TSL 属性写：按数据点 ID 改变状态 */
static void demo_ttlvRecvCb(void *ttlvHead)
{
    qbool bVal = FALSE;
    qint64_t iVal = 0;
    double fVal = 0;

    Quos_ttlvHeadPrintf(ttlvHead);
    if (TRUE == Quos_ttlvGetIdBool(ttlvHead, DEMO_DP_SWITCH, &bVal))
    {
        g_switch = bVal;
        Quos_logPrintf(DEMO_LOG, LL_INFO, "downlink switch:%d", g_switch);
    }
    if (TRUE == Quos_ttlvGetIdInt(ttlvHead, DEMO_DP_BRIGHT, &iVal))
    {
        g_bright = iVal;
        Quos_logPrintf(DEMO_LOG, LL_INFO, "downlink bright:%lld", (long long)g_bright);
    }
    if (TRUE == Quos_ttlvGetIdFloat(ttlvHead, DEMO_DP_TEMP, &fVal))
    {
        Quos_logPrintf(DEMO_LOG, LL_INFO, "downlink temp:%.2f (read only)", fVal);
    }
    g_needReport = TRUE;
}

static Qhal_threadRet_t demo_main(void *arg)
{
    Qth_eventCb_t eventCb = {0};
    oprt_ret ret;
    quint32_t tick = 0;
    char fakeRaw[96];

    (void)arg;
    ret = Qth_devInit();
    if (OPRT_OK != ret)
    {
        Quos_logPrintf(DEMO_LOG, LL_ERR, "Qth_devInit failed:%d", (int)ret);
        QHAL_THREAD_END;
    }
    Qth_configSetProductInfo(DEMO_PK, DEMO_PS);
    Qth_configSetServer(QTH_DEFAULT_SERVERURL_TLS, NULL);

    eventCb.devEventCb = demo_devEventCb;
    eventCb.ttlvRecvCb = demo_ttlvRecvCb;
    eventCb.transRecvCb = demo_transRecvCb;
    Qth_configSetEventCb(eventCb);

    ret = Qth_devStart();
    Quos_logPrintf(DEMO_LOG, LL_INFO, "Qth_devStart ret:%d", (int)ret);

    while (!g_terminate)
    {
        if (TRUE == g_dmpReady && (0 == (tick % 5) || TRUE == g_needReport))
        {
            g_needReport = FALSE;
            g_temp += 0.1;
            demo_reportTsl();
        }
        /* 透传上行：每 10s 一条假数据 */
        if (TRUE == g_dmpReady && (0 == (tick % 10)))
        {
            snprintf(fakeRaw, sizeof(fakeRaw), "FAKE sw=%d bright=%lld temp=%.1f",
                     g_switch, (long long)g_bright, g_temp);
            demo_sendRaw(fakeRaw);
        }
        /* 收到云端命令的回执，走透传上行 */
        if (TRUE == g_dmpReady && TRUE == g_ackPending)
        {
            g_ackPending = FALSE;
            demo_sendRaw(g_ackBuf);
        }
        tick++;
        Qhal_system_sleepMs(1000);
    }
    Qth_devStop();
    QHAL_THREAD_END;
}

int main(void)
{
    Qhal_thread_t thread;

    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, demo_sigHandler);
    signal(SIGTERM, demo_sigHandler);

    if (OPRT_OK != Qhal_thread_create(&thread, "qth_demo", 8 * 1024, QHAL_THREAD_PRIO_MID, demo_main, NULL))
    {
        printf("create qth_demo thread failed\n");
        return -1;
    }
    while (!g_terminate)
    {
        sleep(1);
    }
    printf("qth_demo exit\n");
    return 0;
}
