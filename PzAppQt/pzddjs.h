#ifndef PZDDJS_H
#define PZDDJS_H

// ============================================================================
// 本文件对应原 MFC 工程 Ddjs.cpp 的「弹道解算」部分（约 3700 行），
// 从 CDdjs 里整体剥离出来成为独立类 PzDdjs，由界面类 Ddjs 调用。
//
// 关键事实（已核实，不要被名字误导）：
//   * CDdjs::DDbegin() / DDend() 虽然名字像 DLL 接口，其实是**工程内自己实现**的
//     成员函数（原 Ddjs.cpp 第 3848 / 4062 行），Ddjs.h 里 #include "DDbeginDll.h"
//     是注释掉的，工程也没有链接任何 DD*.lib。所以这里**全部是可直接移植的源码**，
//     不需要任何外部 DLL。
//   * 真正的外部依赖只有 5 个 exe（都在 PzAppQt/data/ 里）：
//        SG.exe     — BRC3 弹道计算（写 DDJG.dat）
//        SG130.exe  — BRC4 弹道计算（写 DDJG.dat）
//        ZD130.exe  — BRE3A(FD140) 弹道计算（写 DDJG.dat + v.txt/weather.txt）
//        AR370.exe  — BRE6(FD220) 弹道计算（写 DDJG.dat + OutData_*.txt + ij.txt）
//        AR295.exe  — BRE8(FD280) 弹道计算（同上）
//     原程序用 ShellExecuteA(...,SW_HIDE) 起它们，靠“轮询结果文件”等它算完；
//     这里换成 QProcess::startDetached(exe, {}, pzDataDir())，工作目录显式设为数据目录，
//     这样 exe 里写死的相对文件名（sg.dat / DDJG.dat / *.dat）都能找到。
//
// 移植规则（只做了下面这些平台替换，函数体逐行照抄）：
//   CString/Format          → QString/QString::asprintf（宽度精度照抄）
//   GetDlgItem(IDC_X)->GetWindowText/GetCheck/GetCurSel
//                           → DDJS_IN（由界面类 Ddjs 组好传进来）
//   GetDlgItem(IDC_X)->SetWindowText/EnableWindow
//                           → DDJS_OUT（由界面类 Ddjs 读取并填 ui->IDC_X）
//   AfxMessageBox           → emit statusMessage(...)
//   FindWindow("StatusDlg")+SendMessage(WM_STATUS)
//                           → emit statusMessage(...)
//   ShellExecuteA(...)      → QProcess::startDetached(..., pzDataDir())
//   WinExec("notepad.exe …")→ 界面类用 QDesktopServices::openUrl()（本类不涉及）
//   fopen/fprintf/fscanf    → QFile + pzDataFile()，字节内容与原来完全一致
//   sys-> / sysconfig-> / usedata-
//                           → pzSys() / pzSysConfig() / pzUseData()
//   lang[n].MenuUnit[i][k]  → 界面类用 LanguageManager::entry()（本类不涉及）
//   Sleep(n)                → QThread::msleep(n)
//   XYtoBL / BLtoXY         → PzCoord::XYtoBL / PzCoord::BLtoXY
//   new CDdxz()/delete      → 栈上 PzDdxz 对象（PzDdxz 是普通类）
//   YCHJ_SendString(4,0,..) → PzDdxz 内部已改成 PzCan::instance().send()；
//                             本类只调 PzDdxz 的方法，不直接碰 CAN
//
// 与原程序的**有意差异**（都是“原程序会崩/未定义行为，这里给确定结果”）：
//   1. ReadDDJG / ReadFanSuan 里“等结果文件”的循环原来不看 fopen 是否为 NULL，
//      等满 100 秒还没文件时下一行 fscanf(NULL) 直接崩。这里等超时后
//      emit statusMessage("读取计算结果出错") 并返回 false。
//   2. m_out_k1/k2/fai/T 那 4 处 `Format(_T("%1.1f"),"")`（把字符串传给 %f，
//      是未定义行为，原程序实际显示随机值）改成空字符串——原意就是“制导弹不显示”。
//   3. 用 QFile 读写数据目录下的文件（原程序依赖“工作目录=exe 目录”）。
//   4. 起外部 exe 后仍是**同步**等待结果文件（和原程序一样阻塞界面），
//      超时时间与原程序一致：ReadDDJG=1000×100ms，ReadFanSuan=1000×100ms。
// ============================================================================

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "pztypes.h"

// ---------------------------------------------------------------------------
// 按钮/输入的使能位。原程序用 GetDlgItem(IDC_X)->EnableWindow(TRUE/FALSE)，
// 这里按“位”记录，DDJS_OUT::enableMask 交给界面类统一 setEnabled()。
// ---------------------------------------------------------------------------
enum PzDdjsEnable
{
    PzEnDdcsjs = 0,   // IDC_BUTTON_DDCSJS    弹道参数计算(P)
    PzEnLookMet0,     // IDC_Btn_LookMet0     查看气象报文(L)
    PzEnDdjs,         // IDC_BUTTON_DDJS      弹道解算(C)
    PzEnBuildFile,    // IDC_BUTTON_BuildFile 生成装定文件(B)
    PzEnSendFile,     // IDC_BUTTON_SendFile  发送装定数据(S)
    PzEnSendData,     // IDC_BUTTON_SendData  发送调炮数据(Q)
    PzEnSendDzDs,     // IDC_BUTTON_SendDzDs  发送弹种弹数(W)
    PzEnDanNum,       // IDC_EDIT_danNum      弹数
    PzEnCount
};

// ---------------------------------------------------------------------------
// 控件 → 计算：等价于原程序里的一次 UpdateData(TRUE) 加上各处
// GetDlgItem(IDC_X)->GetWindowText()/GetCheck()/GetCurSel()。
// 界面类 Ddjs 每次调用本类之前都重新填一遍（就像原程序每次先 UpdateData()）。
// ---------------------------------------------------------------------------
struct DDJS_IN
{
    DDJS_IN();

    // ---- 原 DoDataExchange 里的 DDX_Text 成员（UpdateData(TRUE) 读进来的值）----
    // 注意：弹重/药重/药温三项原程序既要当数用（m_danzhongliang/m_yaozhong/m_yaowen，
    // 是 double 型 DDX 成员），又会被 XXXDDbegin 用 SetWindowText("1236.0") 直接改显示，
    // 下一次 UpdateData(TRUE) 再读回来。所以这三项按“界面文本”收进来，本类内部再转成数，
    // 这样和原程序“控件 ↔ DDX 成员”的往返行为完全一致。
    int     danshu;          // m_danshu          IDC_EDIT_danNum
    QString danzhong;        // m_danzhongliang   IDC_EDIT_danzhong
    QString yaozhong;        // m_yaozhong        IDC_EDIT_yaozhong
    QString yaowen;          // m_yaowen          IDC_EDIT_yaowen
    double  givenShejiao;    // m_givenShejiao    IDC_EDIT_givenShejiao
    double  zhebihaiba;      // m_zhebihaiba      IDC_EDIT_zhebiGao
    double  zhebijuli;       // m_zhebijuli       IDC_EDIT_paozheJuLi
    PZLONG  mubiaoX;         // m_mubiaoX         IDC_EDIT_mubiaoX
    PZLONG  mubiaoY;         // m_mubiaoY         IDC_EDIT_mubiaoY
    int     mubiaoH;         // m_mubiaoH         IDC_EDIT_mubiaoH
    PZLONG  zhendiX;         // m_zhendiX         IDC_EDIT_zhendiX
    PZLONG  zhendiY;         // m_zhendiY         IDC_EDIT_zhendiY
    int     zhendiH;         // m_zhendiH         IDC_EDIT_zhendiH
    QString shexiang;        // m_strshexiang     IDC_EDIT_FangXiang
    QString juli;            // m_strmubiao_x     IDC_EDIT_JuLi
    QString weidu;           // m_strinit_weidu   IDC_EDIT_weidu

    // ---- 复选框 / 下拉框（原 GetCheck() / GetCurSel()）----
    bool    youKong;         // IDC_CHECK_YouKong
    bool    tezhengdian;     // IDC_CHECK_TeZhengDian
    bool    jisuanxishu;     // IDC_CHECK_K1K2
    bool    zhidingshejiao;  // IDC_CHECK_Shejiao（正算/反算标志）
    int     qxIndex;         // IDC_COMBO_QX     气象（0 标准 / 1 实际 / 2 自动）
    int     tyleIndex;       // IDC_COMBO_tyle   数据获取方式（0 空 / 1 自动 / 2 手动）
    int     danflag;         // 原全局 danflag   IDC_COMBO_danzhong 的 GetCurSel()

    // ---- 原全局 ddin（由 Ddjs 用 GetSharedData / multiobjective.txt 组好）----
    DDIN    ddin;

    // ---- 发送类按钮要读的界面文本（原 GetDlgItem(IDC_X)->GetWindowText）----
    QString outShexiang;     // IDC_EDIT_OutShexiang（真北射向）  OnSendFile/Onfile 用
    QString k1;              // IDC_K1
    QString k2;              // IDC_Outk2
    QString fai;             // IDC_FAI
    QString t;               // IDC_T
    QString bianxing;        // IDC_EDIT_bianxing   调炮数据发送用
    QString zuobiaobei;      // IDC_EDIT_zuobiaobei 调炮数据发送用
};

// ---------------------------------------------------------------------------
// 计算 → 控件：等价于原程序里的 UpdateData(FALSE) 加上各处
// GetDlgItem(IDC_X)->SetWindowText()/EnableWindow()。
// 界面类 Ddjs 在 resultsReady() 里整份取回并刷新界面。
// ---------------------------------------------------------------------------
struct DDJS_OUT
{
    DDJS_OUT();

    QString statusInfor;      // IDC_STATIC_Infor     原 m_Static_Infor
    QString shexiang;         // IDC_EDIT_FangXiang   原 m_strshexiang
    QString juli;             // IDC_EDIT_JuLi        原 m_strmubiao_x
    QString weidu;            // IDC_EDIT_weidu       原 m_strinit_weidu
    QString danzhong;         // IDC_EDIT_danzhong    （BRE6/BRE3/BRC3/BRC4 各自的弹重）
    QString yaozhong;         // IDC_EDIT_yaozhong    （同上）
    QString yaowen;           // IDC_EDIT_yaowen      原 m_yaowen（药温）
    QString outShejiao;       // IDC_EDIT_OutShejiao  原 m_out_shejiao
    QString outShexiang;      // IDC_EDIT_OutShexiang 原 m_out_shexiang
    QString outZuobiaobei;    // IDC_EDIT_zuobiaobei  原 m_out_zuobiaobei
    QString outBianwei;       // IDC_EDIT_bianwei     原 m_out_bianwei
    QString outBianxing;      // IDC_EDIT_bianxing    原 m_out_bianxing
    QString k1;               // IDC_K1               原 m_out_k1
    QString k2;               // IDC_Outk2            原 m_out_k2
    QString fai;              // IDC_FAI              原 m_out_fai
    QString t;                // IDC_T                原 m_out_T

    // 原 UpdateData(FALSE) 也会把 m_mubiaoX/Y/H、m_zhendiX/Y/H、m_danshu 写回控件
    PZLONG  mubiaoX;
    PZLONG  mubiaoY;
    int     mubiaoH;
    PZLONG  zhendiX;
    PZLONG  zhendiY;
    int     zhendiH;
    int     danNum;

    quint32 enableMask;                    // 本次被改过的按钮里，应该是“可用”的那些
    quint32 enableValidMask;               // 本次被改过的按钮（一位=一个 PzDdjsEnable）
    QVector<QStringList> fileList;         // IDC_LIST_ShowFile 的行（每行 4 列）
    bool    listRebuilt;                   // 本次是否重建过文件列表
};

// ---------------------------------------------------------------------------
// 原 CDdjs 的弹道解算部分。方法名按“原函数名去掉 MFC 前缀”的方式重命名，
// 注释里保留原函数名与原始行号，便于逐行对照。
// ---------------------------------------------------------------------------
class PzDdjs : public QObject
{
    Q_OBJECT

public:
    explicit PzDdjs(QObject *parent = nullptr);
    ~PzDdjs() override;

    // 原 UpdateData(TRUE)：把界面上的值收进来（同时把 danflag 写进全局 ::danflag，
    // 因为原程序多个界面共用这个全局量、DDmubiao 也读写它）。
    void setInput(const DDJS_IN &in);
    const DDJS_IN &input() const { return m_in; }

    // 原 UpdateData(FALSE)：把计算结果整理成一份完整快照，由界面类刷新控件。
    DDJS_OUT output() const;

    // 计算出来的中间数据（测试/其它界面要用）
    const DDIN &ddin() const { return m_ddin; }
    const DDiniOut &ddiniOut() const { return m_ddiniOut; }

    // =====================================================================
    // 任务书规定的公共接口
    // =====================================================================

    // 原 BRE6DDbegin/BRE3DDbegin/BRC4DDbegin/BRC3DDbegin 的公共部分：
    // 记下本次使用的 ddin，并把上一次的 ddiniOut 清零。
    void beginParameter(const DDIN &ddin);

    // 原 CDdjs::DDbegin(DDIN ddin)（原 Ddjs.cpp 第 3848 行，第 3848~4060 行）：
    // 弹道起始诸元计算（XYH→BLH、坐标校核、发射坐标系 XYZ、基准射向…）。
    DDiniOut ddBegin(const DDIN &ddin);

    // 原 CDdjs::DDend(DDIN ddin, DDiniOut ddout)（原 Ddjs.cpp 第 4062 行，第 4062~4152 行）：
    // 写惯导文件 NN.txt（阵地经纬高 + 初始姿态 + 目标经纬高 + 发射系 XYZ）。
    void ddEnd(const DDIN &ddin, const DDiniOut &out);

    // 原 CDdjs::OnDDbeginDll()（原 Ddjs.cpp 第 371 行，第 371~395 行）：
    // **弹道参数计算(P)** 按钮 —— 按 danflag 分发到 4 个 XXXDDbegin。
    bool computeBegin(int danflag, QString *err = nullptr);

    // 原 CDdjs::OnDDJiSuan()（原 Ddjs.cpp 第 1258 行，第 1258~1595 行）：
    // **弹道解算(C)** 按钮 —— ReadSGFile 写 sg.dat，按 danflag 校核气象/配置文件，
    // 分发到 5 个 XXXDDJiSuan。返回 false 时 err 给出原因（同时 emit statusMessage）。
    bool computeByAmmo(int danflag, QString *err = nullptr);

    // 原 CDdjs::Onfile()（原 Ddjs.cpp 第 2278 行，第 2278~2325 行）：
    // **生成装定文件(B)** —— 制导弹调 DDend() 生成 NN.txt，BRE3A 生成惯导文件 gdNN.txt，
    // 然后 FileName() 重建“生成文件”列表框。
    bool buildFile();

    // 原 CDdjs::OnSendFile()（原 Ddjs.cpp 第 2625 行，第 2625~2709 行）：
    // **发送装定数据(S)**。
    bool sendFile();

    // 原 CDdjs::OnSendPaoData()（原 Ddjs.cpp 第 2791 行，第 2791~2820 行）：
    // **发送调炮数据(Q)**。
    bool sendPaoData();

    // 原 CDdjs::OnBUTTONSendDzDs()（原 Ddjs.cpp 第 2827 行，第 2827~2848 行）：
    // **发送弹种弹数(W)**。
    bool sendDzDs();

    // 原 CDdjs::OnDDJSMsg(WPARAM wParam, LPARAM lParam)（原 Ddjs.cpp 第 3022 行）：
    // 本函数是“消息本体”，参数含义与原程序完全一致。
    //   wParam：0 飞控文件 / 1 惯导参数文件 / 2 同上错误 / 3 时间文件 / 4 倾角文件 /
    //           5 坐标参数文件 / 6 同上错误 / 100 语言切换
    //   lParam：序号（第几发）
    void onDdJsMsg(int wParam, int lParam);

    // CAN 回传入口：把“2 字节消息”转成 onDdJsMsg(wParam,lParam)：
    //   data[0] = 原 SendMessage 的 wParam，data[1] = 原 lParam（len<2 时忽略）。
    // 原程序这条链是 PzAppDlgDlg 里收到 0x68/0x69/0x6b/0x6c/0x6d 后
    // FindWindow("DdjsDlg")+SendMessage(WM_DDJS,类型,序号) 投递过来的。
    void onCanResult(const unsigned char *data, int len);

    // 某些测试/演示场景希望不起外部 exe（PZ_DDJS_NO_EXEC=1），或缩短等结果文件的超时
    // （PZ_DDJS_RESULT_TIMEOUT_MS=毫秒）。两个开关默认关闭，行为与原程序一致。
    static bool exeDisabled();
    static int resultTimeoutMs();

signals:
    // 原 AfxMessageBox(...) 与 FindWindow("StatusDlg")+SendMessage(WM_STATUS,...)
    void statusMessage(const QString &text);
    // 原 UpdateData(FALSE) + 各 SetWindowText/EnableWindow：算完了，界面来取 output()
    void resultsReady();
    // 原 SendDpData() 末尾给 GunInfoDlg 发 WM_GUNINFO(16,1)（PzDdxz 透出来的）
    void gunInfoMessage(int wParam, int lParam);

private:
    // ---------------------------------------------------------------- 原 XXXDDbegin
    void bre6DdBegin();     // 原 BRE6DDbegin  （第 400 行，86 行）
    void bre3DdBegin();     // 原 BRE3DDbegin  （第 486 行，76 行）
    void brc4DdBegin();     // 原 BRC4DDbegin  （第 562 行，125 行）
    void brc3DdBegin();     // 原 BRC3DDbegin  （第 687 行，126 行）

    // ---------------------------------------------------------------- 原 XXXDDJiSuan
    void brc3DdJiSuan();    // 原 BRC3DDJiSuan  （第 813 行，92 行）
    void brc4DdJiSuan();    // 原 BRC4DDJiSuan  （第 905 行，92 行）
    void bre6DdJiSuan();    // 原 BRE6DDJiSuan  （第 1601 行，98 行）
    void bre3DdJiSuan();    // 原 BRE3DDJiSuan  （第 1699 行，88 行）
    void bre8DdJiSuan();    // 原 BRE8DDJiSuan  （第 3550 行，76 行）

    BOOL readSgFile();      // 原 ReadSGFile     （第 997 行，261 行）
    bool readDdJg();        // 原 ReadDDJG      （第 1787 行，459 行）
    bool readFanSuan();     // 原 ReadFanSuan   （第 2247 行，26 行）
    void fileName();        // 原 FileName      （第 2346 行，239 行）
    int  dealWithZBData(DDIN ddin);   // 原 DealWithZBData（第 3626 行，53 行）

    // 原 BLHtoShexiang（第 3773 行，74 行）：经纬高 → 基准射向 + 发射系 XYZ
    void blhToShexiang(const DDiniIn &ddiniIn, double &ini_shexiang,
                       double &mubiao_x, double &mubiao_y, double &mubiao_z);
    // 原 CDdjs::slj（第 2712 行，72 行）：收敛角（6000mil 制）
    double slj(double B, double L);

    // ---------------------------------------------------------------- 内部辅助
    void setResultText(int errorFlag);        // 原 ReadDDJG 里的 switch(errorFlag)
    void setEnable(int flag, bool on);        // 原 GetDlgItem(...)->EnableWindow(...)
    bool enabled(int flag) const;
    void setStatus(const QString &text);      // 原 m_Static_Infor.Format(...) + UpdateData(FALSE)
    void fail(const QString &text);           // 出错返回：记原因 + 提示 + 刷新
    void setFileResult(int row, const QString &text);   // 原 m_pList->SetItemText(row,3,text)
    bool startExe(const QString &exeName);    // 原 ShellExecuteA(...,SW_HIDE)
    bool waitForResultFile(const QString &name);   // 原 for(1000){fopen;Sleep(100);}

    DDJS_IN   m_in;
    DDIN      m_ddin;
    DDiniOut  m_ddiniOut;

    // 原 CDdjs 的成员变量（名字照抄，类型按 pztypes.h 的规则把 long→PZLONG）
    int     m_danshu;
    double  m_yaozhong;
    double  m_danzhongliang;
    double  m_yaowen;
    double  m_givenShejiao;
    double  m_zhebihaiba;
    double  m_zhebijuli;
    int     m_mubiaoH;
    int     m_zhendiH;
    PZLONG  m_mubiaoX;
    PZLONG  m_mubiaoY;
    PZLONG  m_zhendiX;
    PZLONG  m_zhendiY;
    QString m_Static_Infor;
    QString m_strshexiang;
    QString m_strmubiao_x;
    QString m_strinit_weidu;
    QString m_out_shejiao;
    QString m_out_shexiang;
    QString m_out_zuobiaobei;
    QString m_out_bianwei;
    QString m_out_bianxing;
    QString m_out_k1;
    QString m_out_k2;
    QString m_out_fai;
    QString m_out_T;

    // 原 GetDlgItem(IDC_EDIT_danzhong/yaozhong/yaowen)->SetWindowText(...) 的内容
    QString m_strDanzhong;
    QString m_strYaozhong;
    QString m_strYaowen;

    // 原 GetDlgItem(IDC_X)->EnableWindow()：-1=本次没动过，0=置灰，1=可用。
    // 取回 output() 之后清回 -1，保证每次只上报“本次真正改过的”按钮，
    // 不会把界面类（Ddjs::resetForAmmoType 等）自己维护的使能状态冲掉。
    mutable signed char m_enable[PzEnCount];
    QVector<QStringList> m_fileList;   // 原 m_pList
    mutable bool m_listRebuilt;        // 原 m_pList->DeleteAllItems() 是否发生过
    QString m_errText;                 // 最近一次失败原因（computeBegin/computeByAmmo 用）

    Q_DISABLE_COPY(PzDdjs)
};

#endif // PZDDJS_H
