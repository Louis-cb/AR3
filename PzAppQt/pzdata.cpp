#include "pzdata.h"

#include <QByteArray>

#include <cstring>

// ---------------------------------------------------------------------------
// 原 StdAfx.cpp 第 9~30 行定义的那批全局设备数据，这里逐个照搬定义。
// 原文件的顺序：解算 / 装定 / 反馈 / 姿态角 / 药温 / 导航模式 / 惯导自检…/ 地面状态…
// ---------------------------------------------------------------------------
CAL_AZBL        jiesuan;            // 解算
INSTALL_AZBL    install;            // 装定
FEED_BACK       fankui;             // 反馈
POSE_CORNER     zitaijiao;          // 姿态角

YAO_WEN         yaowen;             // 药温
D_HANG          daohang;            // 导航模式
GD_SELFCHECK    gd_selfcheck;       // 惯导自检
GD_START        gd_start;           // 惯导启动
GD_FINDNORTH    gd_findnorth;       // 惯导寻北
GD_ANSWER       gd_answer;          // 惯导应答
NAVIG_RESULT    navig_result;       // 导航结果
GD_WC           gd_wc;              // 惯导误差
NAVIG_RESULT    navig_result_gnss;  // 导航结果（GNSS）
BRE_ZHUYUAN     bre_zhuyuan;
DM_ROCKET_SELECT dm_rocket_select;
DM_BRC_STATE    dm_brc_state;
DM_STATE        dm_state;
DM_BRE_STATE    dm_bre_state;
DM_SELFCHECK    dm_selfcheck;

// 原 StdAfx.cpp 第 30 行：unsigned char zhdh=0;
unsigned char zhdh = 0;

// 原 Ddjs.cpp 第 16/20 行定义，DDmubiao.cpp / InitSetting.cpp 用 extern 引用
int danflag = 0;
int zdflagGNSS = 0;

// 三个结构体加起来约 300 KB（SYSTEM_DATA 里 WEATHER130[30] 占大头），
// 放在单例的静态存储里即可，不需要真的共享内存。
PzDataStore::PzDataStore()
    : m_initialized(false)
{
    reset();
}

PzDataStore &PzDataStore::instance()
{
    static PzDataStore store;
    return store;
}

SYSTEM_DATA *PzDataStore::sys()
{
    return &m_sys;
}

SYSTEM_PUBLIC_DATA *PzDataStore::sysconfig()
{
    return &m_sysconfig;
}

SYSTEM_USE_DATA *PzDataStore::usedata()
{
    return &m_usedata;
}

int PzDataStore::langId() const
{
    // 原代码到处写 sysconfig->lang_flg-1，lang_flg=1 表示中文
    const int id = static_cast<int>(m_sysconfig.lang_flg) - 1;
    return (id < 0) ? 0 : id;
}

void PzDataStore::setLangId(int id)
{
    m_sysconfig.lang_flg = static_cast<char>(id + 1);
}

void PzDataStore::reset()
{    std::memset(&m_sys, 0, sizeof(m_sys));
    std::memset(&m_sysconfig, 0, sizeof(m_sysconfig));
    std::memset(&m_usedata, 0, sizeof(m_usedata));

    // 原 CPzAppDlgDlg::ReadIniFile() 读 Conf/Language.ini 的
    //   count / FlagID / PageNum
    // 之后：sysconfig->lang_flg = langFlag.flagID - 100;（现有 ini 里 FlagID=101，即中文）
    m_sysconfig.lang_flg = 1;

    // 原 InitSetting / OnInitDialog 里会按 Addr.add 填本车站号
    // （sysconfig->selfinfo.bzzhan = 连号*16 + 炮号），这里先清 0，
    // 由 PzAppDlgDlg 构造时按 Addr.add 写入。

    // 原程序系统配置默认值（InitSetting 未保存时，营0/连1 是“营指挥、配 1 个连”）
    m_sysconfig.system_config.YL_ID = 0;
    m_sysconfig.system_config.BTRY_NUM = 1;
    for (int i = 0; i < 6; ++i) {
        m_sysconfig.system_config.BTRY_Gun_Num[i] = (i == 0) ? 6 : 0;
    }
    m_sysconfig.system_config.metro = 0;

    m_initialized = true;
}
