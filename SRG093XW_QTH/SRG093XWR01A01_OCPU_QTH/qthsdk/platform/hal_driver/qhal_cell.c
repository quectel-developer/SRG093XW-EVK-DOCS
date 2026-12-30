#include "qhal_cell.h"
#include "qhal_log.h"
#include "qhal_errorCode.h"

#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include <dirent.h>
#include <limits.h>
#include <unistd.h>

oprt_ret Qhal_cell_connect(quint8_t pdpcid, char *apn, char *username, char *password, Qhal_cell_connectCb_f cb)
{
    UNUSED(pdpcid);
    UNUSED(apn);
    UNUSED(username);
    UNUSED(password);
    UNUSED(cb);
    return OPRT_OK;
}

oprt_ret Qhal_cell_disconnect(quint8_t pdpcid)
{
    UNUSED(pdpcid);
    return OPRT_OK;
}

oprt_ret Qhal_cell_statusGet(quint8_t pdpcid)
{
    UNUSED(pdpcid);
    return OPRT_OK;
}

oprt_ret Qhal_cell_apnGet(quint8_t pdpcid, char apn[QHAL_CELL_APN_LEN+1], char username[QHAL_CELL_APN_USERNAME_LEN+1], char password[QHAL_CELL_APN_PASSWORD_LEN+1])
{
    UNUSED(pdpcid);
    UNUSED(apn);
    UNUSED(username);
    UNUSED(password);
    return OPRT_OK;
}

/* 0: 只有主cell, 1-QHAL_CELL_MAX_NEIGHBOR_NUM: 邻居cell数量 */
oprt_ret Qhal_cell_get_nwinfo(Qhal_cellServing_t *sinfo, Qhal_cellNeighbor_t (*ninfo)[QHAL_CELL_MAX_NEIGHBOR_NUM], quint32_t ncount)
{
    UNUSED(sinfo);
    UNUSED(ninfo);
    UNUSED(ncount);

    quint32_t cnt = 0;
    sinfo->rat = QHAL_CELL_LTE;
    sinfo->mcc = 460;
    sinfo->mnc = 0;
    sinfo->lac = 9866;
    sinfo->cellid = 115287107;
    sinfo->rsrp = 0;
    sinfo->rsrq = 0;
    sinfo->snr = 0;
    sinfo->rssi = -91;
    
    if(ncount > 0)
    {
        (*ninfo)[0].rat = QHAL_CELL_LTE;
        (*ninfo)[0].mcc = 460;
        (*ninfo)[0].mnc = 0;
        (*ninfo)[0].lac = 9866;
        (*ninfo)[0].cellid = 115258433;
        (*ninfo)[0].rssi = -102;
        cnt ++;
    }
    
    if(ncount > 1)
    {
        (*ninfo)[1].rat = QHAL_CELL_LTE;
        (*ninfo)[1].mcc = 460;
        (*ninfo)[1].mnc = 0;
        (*ninfo)[1].lac = 9866;
        (*ninfo)[1].cellid = 115287106;
        (*ninfo)[1].rssi = -92;
        cnt ++;
    }
    
    if(ncount > 2)
    {
        (*ninfo)[2].rat = QHAL_CELL_LTE;
        (*ninfo)[2].mcc = 460;
        (*ninfo)[2].mnc = 0;
        (*ninfo)[2].lac = 9866;
        (*ninfo)[2].cellid = 215665537;
        (*ninfo)[2].rssi = -98;
        cnt ++;
    }
    return cnt;
}

Qhal_cellPdpcid_t Qhal_cell_pdpRangeGet(void)
{
    Qhal_cellPdpcid_t pdp = {0, 0};
    return pdp;
}

/* 读 /sys/class/net/<iface>/address（形如 34:5a:60:ad:db:5e），整理成 12 位大写十六进制 */
static oprt_ret qhal_cell_readMac(const char *ifname, char imei[QHAL_CELL_IMEI_LEN + 1])
{
    char path[96];
    char line[32];
    FILE *fp = NULL;
    const char *p = NULL;
    quint32_t n = 0;

    snprintf(path, sizeof(path), "/sys/class/net/%s/address", ifname);
    fp = fopen(path, "r");
    if (NULL == fp)
    {
        return OPRT_NOT_FOUND;
    }
    if (NULL == fgets(line, sizeof(line), fp))
    {
        fclose(fp);
        return OPRT_NOT_FOUND;
    }
    fclose(fp);

    for (p = line; '\0' != *p; p++)
    {
        if (isxdigit((unsigned char)*p))
        {
            if (n >= 12)
            {
                break;
            }
            imei[n++] = (char)toupper((unsigned char)*p);
        }
    }
    if (n < 12)
    {
        return OPRT_NOT_FOUND;
    }
    imei[12] = '\0';
    return OPRT_OK;
}

/* 设备唯一标识取不到 SoC 序列号时的回退（见 Qhal_system_uuidGet）：取网卡 MAC。
 * 直接读 sysfs，不用 SIOCGIFCONF：后者只返回已配置 IPv4 的网卡，SDK 启动早期或
 * 重启后尚未配网时会取空。网卡顺序固定为先有线后无线、同类按名字排序，
 * 保证 dk 不随网卡配置顺序变化 */
oprt_ret Qhal_cell_imeiGet(char imei[QHAL_CELL_IMEI_LEN + 1])
{
    enum
    {
        QHAL_CELL_IFNAME_MAX = 16
    };
    const char *wired[QHAL_CELL_IFNAME_MAX];
    const char *wireless[QHAL_CELL_IFNAME_MAX];
    int wiredNum = 0;
    int wirelessNum = 0;
    DIR *dir = NULL;
    struct dirent *ent = NULL;
    int i = 0;
    int j = 0;
    int group = 0;
    oprt_ret rt = OPRT_NOT_FOUND;

    dir = opendir("/sys/class/net");
    if (NULL == dir)
    {
        Qhal_log_output("opendir /sys/class/net error\n");
        return OPRT_NOT_FOUND;
    }
    while (NULL != (ent = readdir(dir)))
    {
        char path[PATH_MAX];

        if ('.' == ent->d_name[0] || NULL != strchr(ent->d_name, ':'))
        {
            continue;
        }
        /* phy80211 存在即为无线网卡 */
        snprintf(path, sizeof(path), "/sys/class/net/%s/phy80211", ent->d_name);
        if (0 == access(path, F_OK))
        {
            if (wirelessNum < QHAL_CELL_IFNAME_MAX)
            {
                wireless[wirelessNum++] = ent->d_name;
            }
        }
        else
        {
            if (wiredNum < QHAL_CELL_IFNAME_MAX)
            {
                wired[wiredNum++] = ent->d_name;
            }
        }
    }
    closedir(dir);

    /* 同类网卡按名字排序，使选取结果与目录返回顺序无关 */
    for (group = 0; group < 2; group++)
    {
        const char **list = (0 == group) ? wired : wireless;
        int num = (0 == group) ? wiredNum : wirelessNum;

        for (i = 1; i < num; i++)
        {
            const char *key = list[i];

            for (j = i - 1; j >= 0 && strcmp(list[j], key) > 0; j--)
            {
                list[j + 1] = list[j];
            }
            list[j + 1] = key;
        }
    }

    for (group = 0; group < 2 && OPRT_OK != rt; group++)
    {
        const char **list = (0 == group) ? wired : wireless;
        int num = (0 == group) ? wiredNum : wirelessNum;

        for (i = 0; i < num && OPRT_OK != rt; i++)
        {
            rt = qhal_cell_readMac(list[i], imei);
            if (OPRT_OK == rt)
            {
                Qhal_log_output("Interface name:%s , Mac address : %s\n", list[i], imei);
            }
        }
    }
    return rt;
}
