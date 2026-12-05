#ifndef PZPROTOCOL_H
#define PZPROTOCOL_H

// ============================================================================
// 原 CPzAppDlgDlg 里的「通信协议层」移植（PzAppDlgDlg.cpp 第 1211~9640 行）
//
// 原程序这个类把「界面」和「协议」混在一起，共 9640 行，其中约 7500 行是协议处理：
//   OnCanMsg / DealWithLength / DealWithCanMsg   收帧、拆帧、分字段入共享内存
//   DecodeFunc / parse0                          报文语义解析
//   BaoWenPanduan / OnComMsg / ReciveCom         自由报文 / 串口
//   RSMSG / OnSendMsg / ReWrite / RTSfile / SendCData   组帧发送
//   Jiao_Yan / Send_HuiZhi / Decide_If_Need / Fen_* / zihanshu* /
//   sendpeizhi / Send_Zuwang / Shezhi / qixiang  校验、回执、定长/变长分包
//   DisBw                                        报文内容翻译（已单独迁到 MsgDecode.cpp）
//
// Qt 版把这些统一放到 class PzProtocol 里，**按功能分成多个 .cpp 实现**，
// 声明集中在本文件，各 .cpp 只写自己那部分，互不干扰。
//
// 迁移原则（对应用户要求“原封不动”）：
//   1. 函数体逐行照抄：分支顺序、字节偏移、循环边界、magic 值、注释全部保留；
//   2. 只换掉平台/框架相关的东西：
//        CString  → QString（取字节序列时用 QByteArray + fromLocal8Bit）
//        WPARAM/LPARAM → int，unsigned char*/char* 原样保留
//        GetDlgItem/SetWindowText → 发信号（见各函数注释中标注的原控件 ID）
//        ::FindWindow + SendMessage → 直接调用/信号
//   3. 全局数据沿用 pzdata.h：pzSys() / pzSysConfig() / pzUseData() 对应原 sys / sysconfig / usedata。
//   4. 原来弹 AfxMessageBox 的地方 → 发 statusMessage 信号（由 MainWindow 接到提示栏）。
//   5. CAN 发送统一走 PzCan::instance().sendFrame()，不要直接调 DLL。
//
// ⚠️ 32/64 位说明：本层只做纯数据搬运，与 CAN 库的位数无关。
//    将来拿到 64 位 YchjCanApp.dll 后，只需要改 pzcan.cpp 里的加载/导出名，
//    pzprotocol.* 一行都不用动。
// ============================================================================

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVector>

#include "pzcan.h"      // YCHJ_APP_OBJ（原 YchjCanDef.h 的一帧结构）
#include "pztypes.h"

// ---------------------------------------------------------------------------
// 报文处理层要求界面刷新的“目标页”编码
//
// 原程序是 FindWindow(窗口名) + SendMessage(WM_xxx, wParam, lParam)：
//     "MainDlg"        → WM_INITPAGE / WM_SELFCHECK
//     "FireCtrlDlg"    → WM_FIREINFO
//     "GunInfoDlg"     → WM_GUNINFO
//     "InitSettingDlg" → WM_GDINFO / WM_GNSSMsg
//     "DdjsDlg"        → WM_DDJS
//     "AR3MapDlg"      → WM_MAPENDDH
// Qt 版没有窗口句柄，用 (页号 << 16) | 原 wParam 编码进 requestRefresh() 的 which，
// 由 MainWindow::onProtocolRefresh() 解码后转给对应界面。
// ---------------------------------------------------------------------------
enum PzRefreshPage
{
    PzPageMain     = 1,   // 原 "MainDlg"
    PzPageFireCtrl = 2,   // 原 "FireCtrlDlg"
    PzPageGunInfo  = 3,   // 原 "GunInfoDlg"
    PzPageInitSet  = 4,   // 原 "InitSettingDlg"
    PzPageDdjs     = 5,   // 原 "DdjsDlg"
    PzPageAr3Map   = 6,   // 原 "AR3MapDlg"
    PzPageStatus   = 7    // 原 "StatusDlg"
};

// which = (目标页 << 16) | 原 SendMessage 的 wParam
inline int pzRefresh(int page, int wParam)
{
    return (page << 16) | (wParam & 0xFFFF);
}

class PzProtocol : public QObject
{
    Q_OBJECT

public:
    static PzProtocol &instance();
    ~PzProtocol() override;

    // ---- 接收链路（原 PzAppDlgDlg.cpp 第 1211~2738 行）--------------------------
    // 原 OnCanMsg(WPARAM wp, LPARAM lp)：DLL 投递的一组帧（wp=数组首址，lp=帧数）
    void onCanMsg(const QVector<YCHJ_APP_OBJ> &frames);
    // 原 DealWithLength()：按命令字校验长度，返回 1 表示长度不合法
    int dealWithLength(unsigned char temp, unsigned char temp1, int len);
    // 原 DealWithCanMsg()：一帧一帧拆字段写进共享数据（约 1300 行）
    int dealWithCanMsg(const QVector<YCHJ_APP_OBJ> &frames);

    // ---- 报文语义解析（第 3327~4580 行）----------------------------------------
    // 原 DecodeFunc()：按 pmsg[6] 的报文代号解析整帧
    int decodeFunc(unsigned char *pmsg);
    // 原 parse0()：解析 0 号报文（系统校时）
    void parse0(unsigned char *pmsg);

    // ---- 自由报文 / 串口（第 760~3327 行）--------------------------------------
    // 原 BaoWenPanduan(flag)：把界面上的自由报文文本转成待发字节
    QString baoWenPanduan(int flag);
    // 原 ReciveCom(WPARAM wp, LPARAM lp)：串口收到数据（原 WM_COMM_RXCHAR）
    void reciveCom(const QByteArray &data);
    // 原 OnComMsg()：串口报文解析（WM_USER_COMMESSAGE）
    void onComMsg(unsigned char *buf, int len);
    // 原 Dispose()：处理后写共享内存 + 提示
    void dispose(unsigned char *buf, int len);

    // ---- 组帧发送（第 4803~5294、7104~9167 行）---------------------------------
    // 原 RSMSG(WPARAM wp, LPARAM lp)：惯导命令帧 0xA0~0xA6
    void rsmsg(int wp, int lp);
    // 原 OnSendMsg(WPARAM wp, LPARAM lp)：各属性页要求发报文（0~7）
    void onSendMsg(int wp, int lp);
    // 原 ReWrite(CString *src)：把报文重新写回通信（插入共享内存按钮）
    void reWrite(const QString &src);
    // 原 RTSfile(num, dan[10])：读、转化、发送小云生成的文件
    void rtsFile(int num, int dan[10]);
    // 原 SendCData(char *str, int len)：按长度发送字符串
    void sendCData(const char *str, int len);

    // ---- 校验 / 回执 / 分包（第 7735~8596 行）----------------------------------
    char jiaoYan(unsigned char jishu);
    void sendHuiZhi(unsigned char bwnum, int address, char jiaoyan);
    int decideIfNeed();
    int fenDingChang(int lian, int len, int begin);
    int fenDingChang1(int lian, int len, int begin);
    int fenFdingChang(int lian, int len, int begin, int xxx);
    int fen18FdingChang();
    int fen27DingChang(int lian, int len, int begin);
    int fen61DingChang();
    int fen62FdingChang();
    int zihanshu1(int pt);
    int zihanshu2(int pt);
    int zihanshu3(int pt);
    void sendPeiZhi(int select);
    void sendZuwang(unsigned char jishu, int address);
    void shezhi();
    void qixiang();

    // ---- 字段翻译（第 9167~9640 行，DisBw 已单独在 MsgDecode.cpp）--------------
    QString dealWithWCQK(unsigned char buf, const QString &str, int langID);
    QString dealWithZYFS(unsigned char buf, const QString &str, int langID);
    QString dealWithMBXZ(unsigned char buf, const QString &str, int langID);
    QString dealWithZhenDi(unsigned char buf, const QString &str, int langID);
    int dealWithBianHao(const QString &str1, const QString &str2, unsigned char buf);
    int dealWithBW2(const QString &str, unsigned char *buf);
    int dealWithTime(const QString &str, unsigned char *buf, int flag);

    // ---- 共享数据入库（原 PzAppDlgDlg.cpp 第 4580~4802 行）----------------------
    // 原程序这 8 个 Insert* 是 CPzAppDlgDlg 的成员，把解析出来的记录插进共享内存的
    // TARGET/PRE_POSITION/SafeArea_DATA/… 数组并维护 sys->id_num 的计数。
    // 由 pzmsgflow.cpp 实现；decodeFunc 等直接调用。
    void insertTarget(TARGET myTar);
    void insertSafe(SafeArea_DATA mySafe);
    void insertJzd(JZDOT_DATA myJzd);
    void insertBzd(BZDOT_DATA myBzd);
    void insertPrepos(PRE_POSITION myPrePos);
    void insertGunUnit(MY_POSITION myPos);
    void insertZBD(ZBD_DATA myZbd);
    void insertTrans(POS_ZY_KL myPoszy);

    // ---- 共享缓冲区（原类成员，收帧重组用）------------------------------------
    // 原：unsigned char CANRecBuf[XlzdBufLen]; CANChlBuf[XlzdBufLen];  + 头尾指针
    static const int kCanBufLen = 9600;   // 原 XlzdBufLen

    unsigned char CANTmpBuf = 0;
    unsigned char CANRecBuf[kCanBufLen] = { 0 };
    unsigned char CANChlBuf[kCanBufLen] = { 0 };
    int CANRecHead = 0;
    int CANRecTail = 0;
    int CANChlCount = 0;
    int CANChlFlag = 0;
    int CANChlCode = 0;

    // ---- 串口接收缓冲区（原 PzAppDlgDlg.h 第 114~122 行）------------------------
    // 这些原来都是 CPzAppDlgDlg 的私有成员，被 jiaoYan/decideIfNeed/qixiang/Fen_*/ReciveCom
    // 等多个函数共用。**全工程只有这一处定义**，各分块 .cpp 实现 PzProtocol 的成员函数时
    // 直接写名字即可（等价于 this->xxx），不要另外 extern 或定义，否则会重复定义。
    unsigned char iii = 0;        // 处理缓存区内的数据
    char HaveData = 0;
    char Int = 0;
    char jishubao = 0;
    unsigned char combuf[4][600] = { { 0 } };
    unsigned char ReceBuf[MAXBUF] = { 0 };    // MAXBUF = 2400（pztypes.h）
    unsigned char tempbuf[MAXBUF] = { 0 };
    unsigned point = 0;
    unsigned int att = 8;
    unsigned int jishuzuwang = 0;
    unsigned int alllen = 0;

signals:
    // 原程序里各处 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)；
    // 现在统一发这个信号，由 MainWindow 接到提示栏（30 秒自动清空）。
    void statusMessage(const QString &text);
    // 原程序里主界面刷新（WM_INITPAGE / WM_SELFCHECK / WM_BTNMSG 等）也由本层触发，
    // 这里透出成一个“要刷新了”的信号，由 MainWindow 转给对应界面。
    void requestRefresh(int which, int param);

private:
    PzProtocol();
    PzProtocol(const PzProtocol &) = delete;
    PzProtocol &operator=(const PzProtocol &) = delete;
};

#endif // PZPROTOCOL_H
