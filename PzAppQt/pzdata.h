#ifndef PZDATA_H
#define PZDATA_H

#include "pztypes.h"

// 原工程用三个共享内存对象在各界面之间传数据（SFMMem.h 里的 CSFMServer）：
//   CSFMServer m_SFMS  (NULL,"sys",      sizeof(SYSTEM_DATA));
//   CSFMServer m_SFMS1 (NULL,"sysconfig",sizeof(SYSTEM_PUBLIC_DATA));
//   CSFMServer m_SFMS2 (NULL,"sysdata",  sizeof(SYSTEM_USE_DATA));
// 全局指针 sys / sysconfig / usedata 指向这三块内存，所有界面直接读写。
//
// Qt 版是单进程应用，不需要真的共享内存，用同一个进程内的单例替代即可，
// 数据布局保持不变（结构体就是 pztypes.h 里那三个），
// 这样从原代码照抄 `sys->target[i]` 这类语句时逻辑完全一致。
class PzDataStore
{
public:
    static PzDataStore &instance();

    SYSTEM_DATA        *sys();       // 原全局 sys
    SYSTEM_PUBLIC_DATA *sysconfig(); // 原全局 sysconfig
    SYSTEM_USE_DATA    *usedata();   // 原全局 usedata

    // 语言序号，等价于原代码里的 sysconfig->lang_flg - 1：
    // 0 = 中文，1 = 英文。LanguageManager 是唯一的写入方。
    int langId() const;
    void setLangId(int id);   // 内部存成 lang_flg = id + 1，和原程序一致

    // 恢复成“刚启动、什么都没收到”的状态。原程序由共享内存全零 + OnInitDialog 里
    // 的几个赋值得到，这里集中实现，便于调试时重置。
    void reset();

private:
    PzDataStore();
    PzDataStore(const PzDataStore &) = delete;
    PzDataStore &operator=(const PzDataStore &) = delete;

    SYSTEM_DATA        m_sys;
    SYSTEM_PUBLIC_DATA m_sysconfig;
    SYSTEM_USE_DATA    m_usedata;
    bool m_initialized;
};

// 让移植过来的代码写起来和原工程一致：原代码 sys->xxx，这里 pzSys()->xxx
inline SYSTEM_DATA *pzSys() { return PzDataStore::instance().sys(); }
inline SYSTEM_PUBLIC_DATA *pzSysConfig() { return PzDataStore::instance().sysconfig(); }
inline SYSTEM_USE_DATA *pzUseData() { return PzDataStore::instance().usedata(); }
inline int pzLangId() { return PzDataStore::instance().langId(); }

// ---------------------------------------------------------------------------
// 原 StdAfx.cpp 里定义的一批全局设备数据。
// 原程序的写法就是「StdAfx.h 里 extern、StdAfx.cpp 里定义」，各界面直接读写，
// 这里照搬同样的做法（定义在 pzdata.cpp），所以从原代码抄过来的
// `navig_result.GDNAVIGX`、`gd_wc.lcxs` 这类语句**一个字都不用改**。
// ---------------------------------------------------------------------------
extern CAL_AZBL      jiesuan;            // 解算
extern INSTALL_AZBL  install;            // 装定
extern FEED_BACK     fankui;             // 反馈
extern POSE_CORNER   zitaijiao;          // 姿态角
extern YAO_WEN       yaowen;             // 药温
extern D_HANG        daohang;            // 导航模式

extern GD_SELFCHECK  gd_selfcheck;       // 惯导自检
extern GD_START      gd_start;           // 惯导启动
extern GD_FINDNORTH  gd_findnorth;       // 惯导寻北
extern GD_ANSWER     gd_answer;          // 惯导应答
extern NAVIG_RESULT  navig_result;       // 导航结果：惯导数据
extern NAVIG_RESULT  navig_result_gnss;  // 导航结果：GNSS（用于阵地坐标选择）
extern GD_WC         gd_wc;              // 惯导误差

extern BRE_ZHUYUAN   bre_zhuyuan;        // 制导火箭助元
extern DM_ROCKET_SELECT dm_rocket_select;// 选弹情况
extern DM_BRC_STATE  dm_brc_state;       // 地面状态（简化控制弹）
extern DM_BRE_STATE  dm_bre_state;       // 地面状态（制导弹）
extern DM_STATE      dm_state;           // 地面发控状态
extern DM_SELFCHECK  dm_selfcheck;       // 地面自检

extern unsigned char zhdh;   // 制导方式：0 组合导航 / 1 纯惯导
// 原代码分布在不同文件里、但被其它界面 extern 使用的两个“界面间传参”全局量：
//   danflag     当前弹种（0 BRC3、1 BRC4、2 FD140(BRE3)、3 FD220(BRE6)、4 FD280(BRE8)）
//   zdflagGNSS  阵地坐标来源（0 GNSS 获取、1 惯导获取、2 手动）
// 原程序在 Ddjs.cpp 里定义、被 DDmubiao.cpp / InitSetting.cpp 用 extern 引用。
extern int danflag;
extern int zdflagGNSS;

#endif // PZDATA_H
