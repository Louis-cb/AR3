// ============================================================================
// pzddjs.cpp —— 原 MFC 工程 Ddjs.cpp 的弹道解算部分整体移植（约 3700 行）
//
// 逐函数对照表（左：原文件函数名 / 原始行号；右：本文件函数）：
//   BRE6DDbegin   第  400 行 → PzDdjs::bre6DdBegin()
//   BRE3DDbegin   第  486 行 → PzDdjs::bre3DdBegin()
//   BRC4DDbegin   第  562 行 → PzDdjs::brc4DdBegin()
//   BRC3DDbegin   第  687 行 → PzDdjs::brc3DdBegin()
//   BRC3DDJiSuan  第  813 行 → PzDdjs::brc3DdJiSuan()
//   BRC4DDJiSuan  第  905 行 → PzDdjs::brc4DdJiSuan()
//   ReadSGFile    第  997 行 → PzDdjs::readSgFile()
//   OnDDJiSuan    第 1258 行 → PzDdjs::computeByAmmo()
//   BRE6DDJiSuan  第 1601 行 → PzDdjs::bre6DdJiSuan()
//   BRE3DDJiSuan  第 1699 行 → PzDdjs::bre3DdJiSuan()
//   ReadDDJG      第 1787 行 → PzDdjs::readDdJg()
//   ReadFanSuan   第 2247 行 → PzDdjs::readFanSuan()
//   Onfile        第 2278 行 → PzDdjs::buildFile()
//   FileName      第 2346 行 → PzDdjs::fileName()
//   OnSendFile    第 2625 行 → PzDdjs::sendFile()
//   OnSendPaoData 第 2791 行 → PzDdjs::sendPaoData()   （任务书要求补上）
//   OnBUTTONSendDzDs 第 2827 行 → PzDdjs::sendDzDs()   （任务书要求补上）
//   slj           第 2717 行 → PzDdjs::slj()
//   OnDDJSMsg     第 3022 行 → PzDdjs::onDdJsMsg() / onCanResult()
//   BRE8DDJiSuan  第 3550 行 → PzDdjs::bre8DdJiSuan()
//   DealWithZBData 第 3626 行 → PzDdjs::dealWithZBData()
//   BLHtoShexiang 第 3773 行 → PzDdjs::blhToShexiang()
//   DDbegin       第 3848 行 → PzDdjs::ddBegin()
//   DDend         第 4061 行 → PzDdjs::ddEnd()
//   另外 OnDDbeginDll（第 371 行，原 XXXDDbegin 的分发）→ PzDdjs::computeBegin()
//
// 原来由窗口类做的三件事搬到了界面类 forms/Ddjs.cpp：
//   ListShow（第 2332 行，建列表 4 个列头）、LanguageChangeDDJS（第 3239 行）、
//   DeleteData（第 2856 行，清界面）、PreTranslateMessage（第 2976 行，H 键清结果列）。
// ============================================================================

#include "pzddjs.h"

#include "language.h"
#include "pzdata.h"
#include "pzddxz.h"
#include "pzpaths.h"
#include "pzprotocol.h"   // PzProtocol::rtsFile（原 dlg->RTSfile）
#include "pzutil.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

// ---------------------------------------------------------------------------
// 原工程里的几个全局常量/宏
// ---------------------------------------------------------------------------
namespace {

// 原 PzAppDlg.h：#define mil 6000.0
const double kMil = 6000.0;
// 原 StdAfx.h：#define rad2deg (45.0/atan(1))，原代码里当“弧度→度”的**除数**用，
// 所以这里也是一个常数（≈57.29577951308232），不能写成一个函数。
const double kRad2deg = 45.0 / std::atan(1.0);

// 数据目录里的文件名（原程序直接用相对文件名，依赖“工作目录=exe 目录”）
inline QString dataPath(const char *name)
{
    return pzDataFile(QString::fromLatin1(name));
}

// 原 DeleteFile(_T("xxx"))：文件不存在也算成功（原程序也没检查返回值）。
void deleteDataFile(const char *name)
{
    const QString path = dataPath(name);
    if (QFileInfo::exists(path)) {
        QFile::remove(path);
    }
}

// 原 fopen(name,"w+") + 若干 fprintf()。
// 原程序写出的内容全是数字与空白（都是 ASCII），所以这里按 Latin-1 落盘，
// 得到与原程序**逐字节相同**的文件。
bool writeDataFile(const char *name, const QByteArray &bytes)
{
    QFile f(dataPath(name));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const qint64 n = f.write(bytes);
    f.close();
    return n == static_cast<qint64>(bytes.size());
}

// 原 fopen(name,"r") + fscanf()：整文件读进来，再按空白切记号顺序取值。
// QByteArray::simplified() 把 \t\r\n 等空白折成单个空格，正好对应 fscanf 的“跳过空白”。
class PzScanner
{
public:
    explicit PzScanner(const QByteArray &raw)
        : m_tokens(raw.simplified().split(' ')), m_i(0), m_ok(true)
    {
        if (m_tokens.size() == 1 && m_tokens.at(0).isEmpty()) {
            m_tokens.clear();
        }
    }

    bool atEnd() const { return m_i >= m_tokens.size(); }
    bool ok() const { return m_ok; }

    int nextInt()
    {
        if (atEnd()) {
            m_ok = false;
            return 0;
        }
        bool good = false;
        const int v = m_tokens.at(m_i++).toInt(&good);
        if (!good) {
            m_ok = false;
        }
        return v;
    }

    double nextDouble()
    {
        if (atEnd()) {
            m_ok = false;
            return 0.0;
        }
        bool good = false;
        const double v = m_tokens.at(m_i++).toDouble(&good);
        if (!good) {
            m_ok = false;
        }
        return v;
    }

private:
    QList<QByteArray> m_tokens;
    int m_i;
    bool m_ok;
};

// 读整个文件；文件不存在/打不开返回 false（原程序不判断 fopen，会崩）。
bool readDataFile(const char *name, QByteArray *out)
{
    QFile f(dataPath(name));
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    *out = f.readAll();
    f.close();
    return true;
}

// 原 UnicodeToChar(CString, char[], n)：把界面文本转成窄字符。
// 弹道这里用到的全是数字串，Latin-1 与原来的 wcstombs 结果一致。
inline QByteArray narrow(const QString &s)
{
    return s.toLatin1();
}

// 原 CStringATL 的 atof()：只用在已经通过 strspn 校验过的数字串上。
inline double atofStr(const QByteArray &s)
{
    return std::atof(s.constData());
}

} // namespace

// ===========================================================================
// DDJS_IN / DDJS_OUT
// ===========================================================================
DDJS_IN::DDJS_IN()
    : danshu(0)
    , danzhong(QStringLiteral("0"))
    , yaozhong(QStringLiteral("0"))
    , yaowen(QStringLiteral("0.0"))
    , givenShejiao(0.0)
    , zhebihaiba(0.0)
    , zhebijuli(0.0)
    , mubiaoX(0)
    , mubiaoY(0)
    , mubiaoH(0)
    , zhendiX(0)
    , zhendiY(0)
    , zhendiH(0)
    , shexiang(QStringLiteral("0"))
    , juli(QStringLiteral("0"))
    , weidu(QStringLiteral("0"))
    , youKong(false)
    , tezhengdian(false)
    , jisuanxishu(false)
    , zhidingshejiao(false)
    , qxIndex(0)
    , tyleIndex(0)
    , danflag(0)
{
    std::memset(&ddin, 0, sizeof(ddin));
}

DDJS_OUT::DDJS_OUT()
    : mubiaoX(0)
    , mubiaoY(0)
    , mubiaoH(0)
    , zhendiX(0)
    , zhendiY(0)
    , zhendiH(0)
    , danNum(0)
    , enableMask(0)
    , enableValidMask(0)
    , listRebuilt(false)
{
}

// ===========================================================================
// 构造/析构
// ===========================================================================
PzDdjs::PzDdjs(QObject *parent)
    : QObject(parent)
    , m_danshu(0)
    , m_yaozhong(0.0)
    , m_danzhongliang(0.0)
    , m_yaowen(0.0)
    , m_givenShejiao(0.0)
    , m_zhebihaiba(0.0)
    , m_zhebijuli(0.0)
    , m_mubiaoH(0)
    , m_zhendiH(0)
    , m_mubiaoX(0)
    , m_mubiaoY(0)
    , m_zhendiX(0)
    , m_zhendiY(0)
    , m_listRebuilt(false)
{
    std::memset(&m_ddin, 0, sizeof(m_ddin));
    std::memset(&m_ddiniOut, 0, sizeof(m_ddiniOut));
    for (int i = 0; i < PzEnCount; ++i) {
        m_enable[i] = -1;   // 原程序里控件初始状态由 OnInitDialog 设定，这里“没动过”
    }
}

PzDdjs::~PzDdjs() = default;

// ===========================================================================
// 原 UpdateData(TRUE)：把界面上的值收进来。
// 对应原程序一次 UpdateData() 加上各处 GetDlgItem(...)->GetWindowText()/GetCheck()。
// ===========================================================================
void PzDdjs::setInput(const DDJS_IN &in)
{
    m_in = in;

    // 原 DoDataExchange 的 DDX_Text 成员
    m_danshu = m_in.danshu;
    m_strDanzhong = m_in.danzhong;
    m_danzhongliang = m_in.danzhong.toDouble();   // DDX_Text(double)
    m_strYaozhong = m_in.yaozhong;
    m_yaozhong = m_in.yaozhong.toDouble();
    m_strYaowen = m_in.yaowen;
    m_yaowen = m_in.yaowen.toDouble();
    m_givenShejiao = m_in.givenShejiao;
    m_zhebihaiba = m_in.zhebihaiba;
    m_zhebijuli = m_in.zhebijuli;
    m_mubiaoX = m_in.mubiaoX;
    m_mubiaoY = m_in.mubiaoY;
    m_mubiaoH = m_in.mubiaoH;
    m_zhendiX = m_in.zhendiX;
    m_zhendiY = m_in.zhendiY;
    m_zhendiH = m_in.zhendiH;
    // 原 UpdateData(TRUE) 也把 ddin（全局量）留给后面的函数用；
    // ddin 由界面类用 GetSharedData()/multiobjective.txt 组好后放进来。
    m_ddin = m_in.ddin;

    // 原全局 danflag（IDC_COMBO_danzhong 的 GetCurSel）
    ::danflag = m_in.danflag;
}

// ===========================================================================
// 原 UpdateData(FALSE)：整理成一份完整快照给界面。
// ===========================================================================
DDJS_OUT PzDdjs::output() const
{
    DDJS_OUT out;
    out.statusInfor = m_Static_Infor;
    out.shexiang = m_strshexiang;
    out.juli = m_strmubiao_x;
    out.weidu = m_strinit_weidu;
    out.danzhong = m_strDanzhong;
    out.yaozhong = m_strYaozhong;
    out.yaowen = m_strYaowen;
    out.outShejiao = m_out_shejiao;
    out.outShexiang = m_out_shexiang;
    out.outZuobiaobei = m_out_zuobiaobei;
    out.outBianwei = m_out_bianwei;
    out.outBianxing = m_out_bianxing;
    out.k1 = m_out_k1;
    out.k2 = m_out_k2;
    out.fai = m_out_fai;
    out.t = m_out_T;

    out.mubiaoX = m_mubiaoX;
    out.mubiaoY = m_mubiaoY;
    out.mubiaoH = m_mubiaoH;
    out.zhendiX = m_zhendiX;
    out.zhendiY = m_zhendiY;
    out.zhendiH = m_zhendiH;
    out.danNum = m_danshu;

    for (int i = 0; i < PzEnCount; ++i) {
        if (m_enable[i] < 0) {
            continue;
        }
        out.enableValidMask |= (1u << i);
        if (m_enable[i] > 0) {
            out.enableMask |= (1u << i);
        }
        m_enable[i] = -1;   // 上报过就清掉，下次只报“本次改过的”
    }
    out.fileList = m_fileList;
    out.listRebuilt = m_listRebuilt;
    m_listRebuilt = false;
    return out;
}

// 原 GetDlgItem(IDC_X)->EnableWindow(bEnable)
void PzDdjs::setEnable(int flag, bool on)
{
    if (flag < 0 || flag >= PzEnCount) {
        return;
    }
    m_enable[flag] = on ? 1 : 0;
}

bool PzDdjs::enabled(int flag) const
{
    if (flag < 0 || flag >= PzEnCount) {
        return false;
    }
    return m_enable[flag] > 0;
}

// 原 m_Static_Infor.Format(...) + UpdateData(FALSE)：
// 原程序这里还会把状态栏文字刷到 IDC_STATIC_Infor 并刷新界面，Qt 侧用信号。
void PzDdjs::setStatus(const QString &text)
{
    m_Static_Infor = text;
    emit statusMessage(text);   // 同时进提示栏（原程序状态栏/消息框）
    emit resultsReady();        // 原 UpdateData(FALSE)
}

// 出错返回：记下原因（给 computeBegin/computeByAmmo 的 QString *err）+ 提示 + 刷新
void PzDdjs::fail(const QString &text)
{
    if (m_errText.isEmpty()) {
        m_errText = text;
    }
    m_Static_Infor = text;
    emit statusMessage(text);
    emit resultsReady();
}

// 原 m_pList->SetItemText(row, 3, text)：行不存在时什么也不做（和 CListCtrl 一致）
void PzDdjs::setFileResult(int row, const QString &text)
{
    if (row < 0 || row >= m_fileList.size()) {
        return;
    }
    QStringList &line = m_fileList[row];
    while (line.size() < 4) {
        line.append(QString());
    }
    line[3] = text;
}

// ===========================================================================
// 原 ShellExecuteA(NULL,"open","xxx.exe",NULL,NULL,SW_HIDE)
//
// Qt 侧必须显式指定工作目录：这些 exe 内部用的是相对文件名（sg.dat / DDJG.dat /
// APZ370.dat / OutData_*.txt …），原程序靠“工作目录 = exe 目录”才能找到。
// 这里把工作目录设成数据目录（pzDataDir()），exe 也从这个目录里取。
//
// 测试开关：环境变量 PZ_DDJS_NO_EXEC=1 时不真起进程，只发一条提示后返回 true，
// 便于在没有对应 exe 的机器上跑通其余流程（外部计算结果文件可由桩程序/预置文件代替）。
// ===========================================================================
bool PzDdjs::exeDisabled()
{
    return !qEnvironmentVariable("PZ_DDJS_NO_EXEC").isEmpty();
}

int PzDdjs::resultTimeoutMs()
{
    // 原程序 ReadDDJG / ReadFanSuan 都是 for(i=0;i<1000;i++){…;Sleep(100);} = 100 秒
    const QString env = qEnvironmentVariable("PZ_DDJS_RESULT_TIMEOUT_MS");
    if (!env.isEmpty()) {
        bool ok = false;
        const int v = env.toInt(&ok);
        if (ok && v >= 0) {
            return v;
        }
    }
    return 1000 * 100;
}

bool PzDdjs::startExe(const QString &exeName)
{
    if (exeDisabled()) {
        emit statusMessage(QStringLiteral("[PZ_DDJS_NO_EXEC] 跳过启动 %1").arg(exeName));
        return true;
    }
    const QString exe = pzDataFile(exeName);
    if (!QFileInfo::exists(exe)) {
        emit statusMessage(QStringLiteral("找不到外部计算程序 %1").arg(exe));
        return false;
    }
#ifdef Q_OS_WIN
    const bool ok = QProcess::startDetached(exe, QStringList(), pzDataDir());
#else
    // Linux/macOS：SG.exe / SG130.exe / ZD130.exe / AR370.exe / AR295.exe 都是
    // **32 位 Windows 控制台程序（PE32 / CONSOLE 子系统）**，不是 Linux 可执行文件。
    // 原厂没有 Linux 版，弹道算法也不在本工程源码里（原程序一直是"起外部程序 + 等结果文件"），
    // 所以这里用 Wine 代跑；若系统没装 Wine 就给出明确提示，不影响其它功能。
    //   Ubuntu 安装（32 位 PE 需要 32 位 Wine 库）：
    //     sudo dpkg --add-architecture i386
    //     sudo apt-get update && sudo apt-get install -y wine32 wine
    const QString wine = QStandardPaths::findExecutable(QStringLiteral("wine"));
    if (wine.isEmpty()) {
        emit statusMessage(QStringLiteral(
            "未安装 wine：Linux 下无法运行外部弹道程序 %1（它是 32 位 Windows 控制台程序）。"
            "请安装 wine（sudo dpkg --add-architecture i386 && sudo apt-get install wine32）").arg(exeName));
        return false;
    }
    const bool ok = QProcess::startDetached(wine, QStringList() << exe, pzDataDir());
#endif
    if (!ok) {
        emit statusMessage(QStringLiteral("启动 %1 失败").arg(exeName));
    }
    return ok;
}

// 原 ReadDDJG / ReadFanSuan 开头那段“轮询结果文件”的循环：
//     for(int i=0;i<1000;i++){ fp=fopen(name,"r"); if(fp!=NULL) break; else Sleep(100); }
// 这里改成 QElapsedTimer + QThread::msleep(100)，超时时间仍然是 1000×100ms = 100 秒。
// 与原程序不同的是：超时后返回 false 由调用方报错（原程序会 fscanf(NULL) 直接崩）。
bool PzDdjs::waitForResultFile(const QString &name)
{
    const QString path = pzDataFile(name);
    QElapsedTimer timer;
    timer.start();
    const int timeout = resultTimeoutMs();
    while (!QFileInfo::exists(path)) {
        if (timer.elapsed() >= timeout) {
            return false;
        }
        QThread::msleep(100);
    }
    return true;
}

// ===========================================================================
// 原 BRE6DDbegin()（原 Ddjs.cpp 第 400 行，第 401~481 行）
// 功能：bre6弹道前计算（BRE6 / FD220，以及 BRE8 / FD280）
// ===========================================================================
void PzDdjs::bre6DdBegin()
{
    m_ddin.flag = 1;   // 根据XYH计算    必须加
    //	int tyleflag=((CComboBox*)GetDlgItem(IDC_COMBO_tyle))->GetCurSel();//选择项
    /*	if (ddin.mubiaoNum==1&& tyleflag==2)//单目标
        {
            UpdateData();////必须加，否则下面的变量就无数据
            ddin.zhendiX=m_zhendiX;//阵地
            ...
        }*/   //2016-8-16 删除

    if (dealWithZBData(m_ddin) == 1)   // 阵地在国外，目标在国内
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("禁止射击!"));        // 显示
        } else {                                     // 英文
            fail(QStringLiteral("Fire prohibited!"));// 显示
        }
        return; //
    }
    m_ddiniOut = ddBegin(m_ddin);   // 计算炮目方向
    if (m_ddiniOut.x == 0)          // 计算炮目距离
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("距离为零！"));       // 显示
        } else {                                     // 英文
            fail(QStringLiteral("Distance is 0!"));  // 显示
        }
        return; //
    }
    //	m_shexiang=ddiniOut.shexiang*6400.0/360;
    m_strshexiang = QString::asprintf("%4.2lf", m_ddiniOut.shexiang * (kMil / 360)); // mil定义为6000

    //	m_mubiao_x=ddiniOut.x;
    m_strmubiao_x = QString::asprintf("%8.2lf", m_ddiniOut.x);   // 距离

    //	m_init_weidu=ddiniOut.weidu;
    m_strinit_weidu = QString::asprintf("%4.6lf", m_ddiniOut.weidu);   // 纬度

    m_mubiaoX = m_ddiniOut.multiX;   // 目标
    m_mubiaoY = m_ddiniOut.multiY;   // 目标
    m_mubiaoH = m_ddiniOut.multiH;   // 目标

    m_yaowen = pzSys()->yaowen.yao_temp / 10.0;   ////////2011-3-31
    if (m_yaowen < -40 || m_yaowen > 55)          // 药温范围判断
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            emit statusMessage(QStringLiteral("获取的药温超出范围[-40,55]，现赋值为20度"));
        } else {                                    // 英文
            emit statusMessage(QStringLiteral("Charge temperature error,now set it 20°"));
        }
        m_yaowen = 20;   // 赋值为20度
        m_strYaowen = QStringLiteral("20");
    }
    // 原 UpdateData(FALSE);//显示弹道预解算的结果在界面上  → emit resultsReady()
    setEnable(PzEnLookMet0, true);   //   2016-7-19 新加查看气象
    setEnable(PzEnDdjs, true);       // 显示按钮
    if (::danflag == 4)              // BRE8
    {
        m_strDanzhong = QStringLiteral("1236.0");
        m_danzhongliang = 1236.0;
        m_strYaozhong = QStringLiteral("694.0");
        m_yaozhong = 694.0;
        //	GetDlgItem(IDC_EDIT_yaowen)->SetWindowText(_T("20.0"));//药温
    } else   // BRE6
    {
        m_strDanzhong = QStringLiteral("1175.0");
        m_danzhongliang = 1175.0;
        m_strYaozhong = QStringLiteral("600.0");
        m_yaozhong = 600.0;
    }
    emit resultsReady();
}

// ===========================================================================
// 原 BRE3DDbegin()（原 Ddjs.cpp 第 486 行，第 487~556 行）
// 功能：BRE3A弹道前计算（FD140）
// ===========================================================================
void PzDdjs::bre3DdBegin()
{
    //	AfxMessageBox(_T("BRE3A弹道前计算"));
    /////////////////////小胡接口///////////////////////////////
    m_ddin.flag = 1;   // 根据XYH计算    必须加
    //	int tyleflag=((CComboBox*)GetDlgItem(IDC_COMBO_tyle))->GetCurSel();//选择项
    /*	if (ddin.mubiaoNum==1&& tyleflag==2)//单目标
        { ... }*///2016-8-16 删除

    if (dealWithZBData(m_ddin) == 1)   // 对我国构成威胁2014-11-12
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("禁止射击!"));        // 显示
        } else {                                     // 英文
            fail(QStringLiteral("Fire prohibited!"));// 显示
        }
        return;
    }
    {   // dandxz =new CDdxz();	///弹道射角修正20101203       //2016-8-5
        PzDdxz ddxz;
        connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
        connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
        m_ddiniOut = ddxz.BRE3DdInit(m_ddin);   // 计算炮目距离
    }   // delete dandxz;     //2016-8-5
    if (m_ddiniOut.x == 0)   // 距离为零
    {
        //		AfxMessageBox(_T("距离为零！"));//
        fail(QStringLiteral("距离为零！"));
        return;
    }
    //	m_shexiang=ddiniOut.shexiang;
    // 射向  处理第2位的四舍五入  2016-9-8修改  6000mil
    m_strshexiang = QString::asprintf("%.2lf", m_ddiniOut.shexiang + 0.005);

    //	m_mubiao_x=ddiniOut.x;
    m_strmubiao_x = QString::asprintf("%.2lf", m_ddiniOut.x);   // 距离

    //	m_init_weidu=ddiniOut.weidu;
    m_strinit_weidu = QString::asprintf("%.6lf", m_ddiniOut.weidu);   // 纬度

    m_mubiaoX = m_ddiniOut.multiX;   // 目标
    m_mubiaoY = m_ddiniOut.multiY;   // 目标
    m_mubiaoH = m_ddiniOut.multiH;   // 目标
    m_yaowen = pzSys()->yaowen.yao_temp / 10.0;   ////////2011-3-31药温
    if (m_yaowen < -40 || m_yaowen > 55)          // 药温
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            emit statusMessage(QStringLiteral("获取的药温超出范围[-40,55]，现赋值为20度"));
        } else {                                    // 中文
            emit statusMessage(QStringLiteral("Charge temperature error,now set it 20°"));
        }
        m_yaowen = 20;   // 赋值为20度
        m_strYaowen = QStringLiteral("20");
    }

    // 原 UpdateData(FALSE);//显示弹道预解算的结果在界面上
    setEnable(PzEnLookMet0, true);   //   2016-7-19 新加查看气象
    setEnable(PzEnDdjs, true);       ////显示按钮
    m_strDanzhong = QStringLiteral("812.0");   // 弹重
    m_danzhongliang = 812.0;
    m_strYaozhong = QStringLiteral("378.0");   // 药重
    m_yaozhong = 378.0;
    //	GetDlgItem(IDC_EDIT_yaowen)->SetWindowText(_T("20.0"));
    emit resultsReady();
}

// ===========================================================================
// 原 BRC4DDbegin()（原 Ddjs.cpp 第 562 行，第 563~681 行）
// 功能：BRC4弹道前计算  火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
// ===========================================================================
void PzDdjs::brc4DdBegin()
{
    QString str;
    //	AfxMessageBox(_T("BRC4弹道前计算"));
    ////////////小胡接口////////////////////////////////
    const int tyleflag = m_in.tyleIndex;   // 原 GetDlgItem(IDC_COMBO_tyle)->GetCurSel()
    if (tyleflag == 2)                     // 单目标
    {
        // 原 UpdateData()////必须加，否则下面的变量就无数据（已在 setInput 里做过）
        m_ddin.zhendiX = m_zhendiX;   // 阵地
        m_ddin.zhendiY = m_zhendiY;   // 阵地
        m_ddin.zhendiH = m_zhendiH;   // 阵地
        m_ddin.mubiaoX[0] = m_mubiaoX;// 目标
        m_ddin.mubiaoY[0] = m_mubiaoY;// 目标
        m_ddin.mubiaoH[0] = m_mubiaoH;// 目标
        m_ddin.danNum[0] = m_danshu;  // 弹数
    }
    /////2017-2-18 add    ///2017-9-25 XY正过来了
    if (m_ddin.zhendiY < 1000000 || m_ddin.zhendiY > 60833979)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入阵地坐标Y有误!Y[1000000,60833979]"));   // 范围
        } else {
            fail(QStringLiteral("Position_Y error! Y[1000000,60833979]"));   // 范围
        }
        return;
    }
    if (m_ddin.zhendiX < 0 || m_ddin.zhendiX > 9999999)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入阵地坐标X有误!X[0,9999999]"));   // 范围
        } else {
            fail(QStringLiteral("Position_X error!X[0,9999999]"));    // 范围
        }
        return;
    }
    if (m_ddin.mubiaoY[0] < 1000000 || m_ddin.mubiaoY[0] > 60833979
        || (static_cast<PZLONG>(m_ddin.mubiaoY[0]) % 1000000) > 833979)   // 2015-7-27 add
    {
        if ((pzSysConfig()->lang_flg - 1 == 0))   // flag_DDmubiao==0 ||
        {
            str = QStringLiteral("输入目标坐标Y有误！Y[1000000,60833979],非带号部分不大于833979");   // 范围
        } else {
            str = QStringLiteral("Target Y error! Y[1000000,60833979],other data <=833979");   // 范围
        }
        fail(str);
        return;
    }
    if (m_ddin.mubiaoX[0] < 0.0 || m_ddin.mubiaoX[0] > 9999999)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入目标坐标X有误!X[0,9999999]"));   // 范围
        } else {
            fail(QStringLiteral("Position_X error! X[0,9999999]"));   // 范围
        }
        return;
    }
    if (dealWithZBData(m_ddin) == 1)   // 对我国构成威胁2014-11-12
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("禁止射击!"));        // 显示
        } else {                                     // 英文
            fail(QStringLiteral("Fire prohibited!"));// 显示
        }
        return;
    }
    {   // dandxz =new CDdxz();	///弹道射角修正20101203   2016-8-5
        PzDdxz ddxz;
        connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
        connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
        m_ddiniOut = ddxz.BRC4DdInit(m_ddin, &m_zhendiX, &m_zhendiY);   // 距离
    }   // delete dandxz;//2016-8-5

    if (m_ddiniOut.x == 0)   // 距离为零
    {
        //	AfxMessageBox(_T("距离为零！"));
        fail(QStringLiteral("距离为零！"));
        return;
    }
    //	m_shexiang=ddiniOut.shexiang;
    m_strshexiang = QString::asprintf("%4.2lf", m_ddiniOut.shexiang);   // 射向

    //	m_mubiao_x=ddiniOut.x;
    m_strmubiao_x = QString::asprintf("%8.2lf", m_ddiniOut.x);   // 距离

    //	m_init_weidu=ddiniOut.weidu;
    m_strinit_weidu = QString::asprintf("%4.6lf", m_ddiniOut.weidu);   // 纬度
    m_mubiaoX = m_ddiniOut.multiX;   // 目标
    m_mubiaoY = m_ddiniOut.multiY;   // 目标
    m_mubiaoH = m_ddiniOut.multiH;   // 目标
    m_yaowen = pzSys()->yaowen.yao_temp / 10.0;   ////////2011-3-31药温
    if (m_yaowen < -40 || m_yaowen > 55)          // 药温
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            emit statusMessage(QStringLiteral("获取的药温超出范围[-40,55]，现赋值为20度"));
        } else {                                    // 中文
            emit statusMessage(QStringLiteral("Charge temperature error,now set it 20°"));
        }
        m_yaowen = 20;   // 赋值为20度
        m_strYaowen = QStringLiteral("20");
    }
    // 原 UpdateData(FALSE);//显示弹道预解算的结果在界面上
    setEnable(PzEnLookMet0, true);   //   2016-7-19 新加查看气象
    setEnable(PzEnDdjs, true);       // 设置按钮
    m_strDanzhong = QStringLiteral("812.0");   // 弹重
    m_danzhongliang = 812.0;
    m_strYaozhong = QStringLiteral("378.0");   // 药重
    m_yaozhong = 378.0;
    emit resultsReady();
}

// ===========================================================================
// 原 BRC3DDbegin()（原 Ddjs.cpp 第 687 行，第 688~807 行）
// 功能：BRC3弹道前计算
// ===========================================================================
void PzDdjs::brc3DdBegin()
{
    QString str;
    ////////////////////////小胡接口////////////////////////////////
    const int tyleflag = m_in.tyleIndex;   // 原 GetDlgItem(IDC_COMBO_tyle)->GetCurSel()
    if (tyleflag == 2)                     // 单目标
    {
        // 原 UpdateData()////必须加，否则下面的变量就无数据（已在 setInput 里做过）
        m_ddin.zhendiX = m_zhendiX;   // 阵地
        m_ddin.zhendiY = m_zhendiY;   // 阵地
        m_ddin.zhendiH = m_zhendiH;   // 阵地
        m_ddin.mubiaoX[0] = m_mubiaoX;// 目标
        m_ddin.mubiaoY[0] = m_mubiaoY;// 目标
        m_ddin.mubiaoH[0] = m_mubiaoH;// 目标
        m_ddin.danNum[0] = m_danshu;  // 弹数
    }

    /////2017-2-18 add     ///2017-9-25 XY正过来了
    if (m_ddin.zhendiY < 1000000 || m_ddin.zhendiY > 60833979)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入阵地坐标Y有误!Y[1000000,60833979]"));   // 范围
        } else {
            fail(QStringLiteral("Position_Y error! Y[1000000,60833979]"));   // 范围
        }
        return;
    }
    if (m_ddin.zhendiX < 0.0 || m_ddin.zhendiX > 9999999)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入阵地坐标X有误!X[0,9999999]"));   // 范围
        } else {
            fail(QStringLiteral("Position_X error! X[0,9999999]"));   // 范围
        }
        return;
    }
    if (m_ddin.mubiaoY[0] < 1000000 || m_ddin.mubiaoY[0] > 60833979
        || (static_cast<PZLONG>(m_ddin.mubiaoY[0]) % 1000000) > 833979)   // 2015-7-27 add
    {
        if ((pzSysConfig()->lang_flg - 1 == 0))   // flag_DDmubiao==0 ||
        {
            str = QStringLiteral("输入目标坐标Y有误！Y[1000000,60833979],非带号部分不大于833979");   // 范围
        } else {
            str = QStringLiteral("Target Y error! Y[1000000,60833979],other data <=833979");   // 范围
        }
        fail(str);
        return;
    }
    if (m_ddin.mubiaoX[0] < 0.0 || m_ddin.mubiaoX[0] > 9999999)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            fail(QStringLiteral("输入目标坐标X有误!X[0,9999999]"));   // 范围
        } else {
            fail(QStringLiteral("Position_X error! X[0,9999999]"));   // 范围
        }
        return;
    }
    if (dealWithZBData(m_ddin) == 1)   // 对我国构成威胁2014-11-12
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("禁止射击!"));        // 显示
        } else {                                     // 英文
            fail(QStringLiteral("Fire prohibited!"));// 显示
        }
        return;
    }
    {   // dandxz =new CDdxz();	///弹道射角修正20101203  2016-8-5
        PzDdxz ddxz;
        connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
        connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
        m_ddiniOut = ddxz.BRC3DdInit(m_ddin, &m_zhendiX, &m_zhendiY);   // 距离
    }   // delete dandxz;
    if (m_ddiniOut.x == 0)
    {
        //	AfxMessageBox(_T("距离为零！"));
        fail(QStringLiteral("距离为零！"));
        return;
    }
    //	m_shexiang=ddiniOut.shexiang;
    m_strshexiang = QString::asprintf("%4.2lf", m_ddiniOut.shexiang);   // 射向

    //	m_mubiao_x=ddiniOut.x;
    m_strmubiao_x = QString::asprintf("%8.2lf", m_ddiniOut.x);   // 距离

    //	m_init_weidu=ddiniOut.weidu;
    m_mubiaoX = m_ddiniOut.multiX;   // 目标
    m_strinit_weidu = QString::asprintf("%4.6lf", m_ddiniOut.weidu);   // 纬度

    m_mubiaoY = m_ddiniOut.multiY;   // 目标
    m_mubiaoH = m_ddiniOut.multiH;   // 目标
    m_yaowen = pzSys()->yaowen.yao_temp / 10.0;   ////////2011-3-31
    if (m_yaowen < -40 || m_yaowen > 55)          // 药温
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            emit statusMessage(QStringLiteral("获取的药温超出范围[-40,55]，现赋值为20度"));
        } else {                                    // 中文
            emit statusMessage(QStringLiteral("Charge temperature error,now set it 20°"));
        }
        m_yaowen = 20;   // 赋值为20度
        m_strYaowen = QStringLiteral("20");
    }

    // 原 UpdateData(FALSE);//显示弹道预解算的结果在界面上
    setEnable(PzEnLookMet0, true);   //   2016-7-19 新加查看气象
    setEnable(PzEnDdjs, true);       // 设置
    m_strDanzhong = QStringLiteral("809.0");   // 弹重
    m_danzhongliang = 809.0;
    m_strYaozhong = QStringLiteral("333.0");   // 药重
    m_yaozhong = 333.0;
    emit resultsReady();
}

// ===========================================================================
// 原 OnDDbeginDll()（原 Ddjs.cpp 第 371 行，第 371~395 行）
// 功能：弹道前计算（**弹道参数计算(P)** 按钮）
// ===========================================================================
bool PzDdjs::computeBegin(int danflag, QString *err)
{
    ::danflag = danflag;   // 原 danflag=((CComboBox*)GetDlgItem(IDC_COMBO_danzhong))->GetCurSel();
    m_errText.clear();
    beginParameter(m_in.ddin);

    if (danflag == 3 || danflag == 4)   // BRE8和BRE6一样
    {
        bre6DdBegin();   // 弹道前计算
    } else if (danflag == 2)             // BRE3
    {
        bre3DdBegin();   // 弹道前计算
    } else if (danflag == 1)             // BRC4 火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
    {
        brc4DdBegin();   // 弹道前计算
    } else if (danflag == 0)             // BRC3 火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
    {
        brc3DdBegin();   // 弹道前计算
    } else   // 其他
    {
    }
    setEnable(PzEnDanNum, false);   // 原 GetDlgItem(IDC_EDIT_danNum)->EnableWindow(FALSE);
    // 原 m_editjuli.SetFocus();//设置焦点  → 界面类自己 setFocus
    emit resultsReady();
    if (err != nullptr) {
        *err = m_errText;
    }
    return m_errText.isEmpty();
}

// ===========================================================================
// 原 BRC3DDJiSuan()（原 Ddjs.cpp 第 813 行，第 814~900 行）
// 功能：BRC3弹道计算（起 SG.exe）
// ===========================================================================
void PzDdjs::brc3DdJiSuan()
{
    const int flag = m_in.zhidingshejiao ? 1 : 0;   // 正算反算标志（原 IDC_CHECK_Shejiao 的 GetCheck()）
    // 原 try { DeleteFile("DDJG.dat"); } catch(CException e) {...}
    // DeleteFile 不会抛 CException（返回 BOOL），原程序的 catch 是死代码，这里同样只删文件。
    deleteDataFile("DDJG.dat");

    if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
        setStatus(QStringLiteral("计算中..."));  // 计算
    } else {                                    // 英文
        setStatus(QStringLiteral("Calculating..."));
    }
    // 原 try { hProcess=ShellExecuteA(NULL,"open","SG.exe",NULL,NULL,SW_HIDE); }
    if (!startExe(QStringLiteral("SG.exe")))
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("计算出错！"));  // 计算
        } else {                                    // 英文
            setStatus(QStringLiteral("Calculate error"));
        }
        return;
    }
    if (flag == 0)   // 弹道计算正常
    {
        readDdJg();   // 正算结果
        //		GetDlgItem(IDC_BUTTON_BuildFile)->EnableWindow(FALSE);//灰显     已在ReadDDJG中处理
        //		GetDlgItem(IDC_BUTTON_SendFile)->EnableWindow(TRUE);//弹道计算完即可发送K1，K2，fai，T
    } else   // 弹道计算异常
    {
        if (m_givenShejiao > kMil || m_givenShejiao < 0)   // 指定射角
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("指定射角超界！"));   // 指定射角
            } else {                                        // 英文
                setStatus(QStringLiteral("Designate fire angle is over range!"));   // 指定射角
            }
            return;
        }
        //			ReadFanSuan();//反算结果BRC3没处理反算
    }
}

// ===========================================================================
// 原 BRC4DDJiSuan()（原 Ddjs.cpp 第 905 行，第 906~992 行）
// 功能：BRC4弹道计算（起 SG130.exe）
// ===========================================================================
void PzDdjs::brc4DdJiSuan()
{
    const int flag = m_in.zhidingshejiao ? 1 : 0;   // 正算反算标志
    // 原 try { DeleteFile("DDJG.dat"); } catch(CException e) {...}（同上，catch 是死代码）
    deleteDataFile("DDJG.dat");

    if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
        setStatus(QStringLiteral("计算中..."));  // 计算
    } else {                                    // 英文
        setStatus(QStringLiteral("Calculating..."));
    }
    // 原 try { hProcess=ShellExecuteA(NULL,"open","SG130.exe",NULL,NULL,SW_HIDE); }
    if (!startExe(QStringLiteral("SG130.exe")))
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("计算出错！"));  // 计算
        } else {                                    // 英文
            setStatus(QStringLiteral("Calculate error"));
        }
        return;
    }
    if (flag == 0)   // 弹道计算正常
    {
        readDdJg();   // 正算结果
        //		GetDlgItem(IDC_BUTTON_BuildFile)->EnableWindow(FALSE);//灰显 已在ReadDDJG中处理
        //		GetDlgItem(IDC_BUTTON_SendFile)->EnableWindow(TRUE);//弹道计算完即可发送K1，K2，fai，T
    } else   // 弹道计算异常
    {
        if (m_givenShejiao > kMil || m_givenShejiao < 0)   // 指定射角
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("指定射角超界！"));
            } else {                                    // 英文
                setStatus(QStringLiteral("Designate fire angle is over range!"));   // 指定射角
            }
            return;
        }
        //			ReadFanSuan();//反算结果BRC4没处理反算
    }
}

// ===========================================================================
// 原 ReadSGFile()（原 Ddjs.cpp 第 997 行，第 998~1253 行）
// 功能：组 sg.dat 给外部弹道程序。返回 1 是错误，0 是正确。
// ===========================================================================
BOOL PzDdjs::readSgFile()
{
    // 原 UpdateData();//这个语句必须加，否则出错 —— 已在 setInput() 里做过。
    int m_selqixiang, m_danzhong;
    BOOL shifouyoukong, tezhengdian, jisuanxishu, zhidingshejiao;

    shifouyoukong = m_in.youKong;         // 是否有控
    tezhengdian = m_in.tezhengdian;       // 特征点
    jisuanxishu = m_in.jisuanxishu;       // K1K2
    zhidingshejiao = m_in.zhidingshejiao; // 指定射角

    m_selqixiang = m_in.qxIndex;    // 气象（原 IDC_COMBO_QX）
    m_danzhong = ::danflag;         // 弹种（原 IDC_COMBO_danzhong，本函数里未再使用）

    // 原 GetDlgItem(IDC_EDIT_FangXiang)->GetWindowText(m_strshexiang);//射向
    //    GetDlgItem(IDC_EDIT_JuLi)->GetWindowText(m_strmubiao_x);//距离
    //    GetDlgItem(IDC_EDIT_weidu)->GetWindowText(m_strinit_weidu);//纬度
    // 界面传了文本就用界面的（等价于 UpdateData(TRUE) 之后再 GetWindowText）；
    // 直接调本类（例如自动化测试）时界面文本为空，就沿用上一次算出来的值。
    if (!m_in.shexiang.isEmpty()) {
        m_strshexiang = m_in.shexiang;
    }
    if (!m_in.juli.isEmpty()) {
        m_strmubiao_x = m_in.juli;
    }
    if (!m_in.weidu.isEmpty()) {
        m_strinit_weidu = m_in.weidu;
    }

    // 原 char shexiang[100],mubiao_x[100],weidu[100]; UnicodeToChar(...)
    const QByteArray shexiang = narrow(m_strshexiang);
    const QByteArray mubiao_x = narrow(m_strmubiao_x);
    const QByteArray weidu = narrow(m_strinit_weidu);

    if (::danflag == 1 || ::danflag == 2)   // BRC4,BRE3A   火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
    {
        if (m_danzhongliang > 817.5 || m_danzhongliang < 807.5)   ////范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("弹重超界！BRC4/FD140[807.5,817.5]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Rocket Weight is over range! BRC4/FD140 [807.5,817.5]"));
            }
            return 1;   // 返回
        }
        if (m_yaozhong > 380.0 || m_yaozhong < 376.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("药重超界！BRC4/FD140 [376.0,380.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Charge weight is over range! BRC4/FD140 [376.0,380.0]"));
            }
            return 1;   // 返回
        }
    }
    if (::danflag == 0)   // BRC3
    {
        if (m_danzhongliang > 809.0 || m_danzhongliang < 794.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("弹重超界！BRC3 [794.0,809.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Rocket Weight is over range! BRC3 [794.0,809.0]"));
            }
            return 1;   // 返回
        }
        if (m_yaozhong > 335.0 || m_yaozhong < 331.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("药重超界！BRC3 [331.0,335.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Charge weight is over range! BRC3 [331.0,335.0]"));
            }
            return 1;   // 返回
        }
    }
    if (::danflag == 3)   // BRE6
    {
        if (m_danzhongliang > 1175.0 || m_danzhongliang < 1165.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("弹重超界！FD220 [1165.0,1175]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Rocket Weight is over range!FD220[1165.0,1175]"));
            }
            return 1;   // 返回
        }
        if (m_yaozhong > 602.0 || m_yaozhong < 597.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("药重超界！FD220 [597.0,602.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Charge weight is over range!FD220 [597.0,602.0]"));
            }
            return 1;   // 返回
        }
    }
    if (::danflag == 4)   // BRE8
    {
        if (m_danzhongliang > 1240.0 || m_danzhongliang < 1230.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("弹重超界！FD280[1230.0,1240.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Rocket Weight is over range!FD280 [1230.0,1240.0]"));
            }
            return 1;   // 返回
        }
        if (m_yaozhong > 696.0 || m_yaozhong < 692.0)   // 范围
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                setStatus(QStringLiteral("药重超界！FD280 [692.0,696.0]"));   // 范围
            } else {                                    // 英文
                setStatus(QStringLiteral("Charge weight is over range! FD280[692.0,696.0]"));
            }
            return 1;   // 返回
        }
    }
    if (m_yaowen > 55.0 || m_yaowen < -40.0)   // 范围
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("药温超界！[-40.0,55.0]"));   // 范围
        } else {                                    // 英文
            setStatus(QStringLiteral("Charge temperature is over range! [-40.0,55.0]"));
        }
        return 1;   // 返回
    }
    ////////弹重，药重，药温定义的为数据类型，如果输入字符的话，系统自动提示“请键入一个数”，同时由于在初始时
    ////////CDdjs::CDdjs(...) 自动赋值为0.0，弹重药重不能为0，故提示超界，而药温为0可以弹道计算。
    ////////炮目距离，炮目方向，地理纬度定义为字符串类型,这三个数是计算出的，定义为字符串为了控制有效位数
    ////////处理纬度非数据的情况///////
    int len = m_strinit_weidu.length();   // 定义
    int result = static_cast<int>(std::strspn(weidu.constData(), " -1234567890."));   // 注意必须加上小数点，还得加空格，2012-8-14
    if (len != result)
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("纬度只能输入数据！"));
        } else {                                    // 英文
            setStatus(QStringLiteral("Only data can be inputted to latitude!"));
        }
        return 1;   // 返回
    }
    len = m_strmubiao_x.length();   // 长度
    result = static_cast<int>(std::strspn(mubiao_x.constData(), " 1234567890."));   // 注意必须加上小数点，还得加空格
    if (len != result)   // 长度
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("炮目距离只能输入数据！"));
        } else {                                    // 英文
            setStatus(QStringLiteral("Only data can be inputted to Gun-target direction!"));
        }
        return 1;   // 返回
    }
    len = m_strshexiang.length();   // 长度
    result = static_cast<int>(std::strspn(shexiang.constData(), " 1234567890."));   // 注意必须加上小数点，还得加空格
    if (len != result)   // 长度
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            setStatus(QStringLiteral("炮目方向只能输入数据！"));
        } else {                                    // 英文
            setStatus(QStringLiteral("Base deflection is data!"));
        }
        return 1;   // 返回
    }

    // 原 fpSg = fopen("sg.dat","w+");
    QByteArray sg;
    const double shexiang6400 = atofStr(shexiang) * 6400 / 6000;   // sg文件的基准射向是6400mil的，界面显示是6000mil

    if (::danflag == 3 || ::danflag == 4)   /// BRE6/加BRE8
    {
        sg += QString::asprintf("%6.2f  %8.2f %8.4f %d %3.5f %3.1f\n",
                                shexiang6400, atofStr(mubiao_x), m_ddiniOut.y, m_ddiniOut.gaodu,
                                atofStr(weidu), m_yaowen).toLatin1();   //mubiao_y ini_gaodu
    } else if (::danflag == 2)   // BRE3A
    {
        sg += QString::asprintf("%6.2f  %8.6f %d %d %3.5f %3.1f\n",
                                shexiang6400, atofStr(mubiao_x),
                                m_ddin.mubiaoH[0] - m_ddin.zhendiH, m_ddiniOut.gaodu,
                                atofStr(weidu), m_yaowen).toLatin1();   //mubiao_y ini_gaodu
    } else if (::danflag == 1)   // BRC4 火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
    {
        sg += QString::asprintf("%6.2f  %8.6f %d %d %3.5f %3.1f\n",
                                shexiang6400, atofStr(mubiao_x),
                                m_ddin.mubiaoH[0] - m_ddin.zhendiH, m_ddiniOut.gaodu,
                                atofStr(weidu), m_yaowen).toLatin1();   //简控弹
    } else if (::danflag == 0)   // BRC3 火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
    {
        sg += QString::asprintf("%6.2f  %8.6f %d %d %3.5f %3.1f\n",
                                shexiang6400, atofStr(mubiao_x),
                                m_ddin.mubiaoH[0] - m_ddin.zhendiH, m_ddiniOut.gaodu,
                                atofStr(weidu), m_yaowen).toLatin1();   //简控弹
    } else   // 其他
    {
        sg += QString::asprintf("%6.2f  %8.2f %8.4f %d %3.5f %3.1f\n",
                                atofStr(shexiang), atofStr(mubiao_x), m_ddiniOut.y, m_ddiniOut.gaodu,
                                atofStr(weidu), m_yaowen).toLatin1();   //mubiao_y ini_gaodu//简控弹
    }

    sg += QString::asprintf("%d %2d %2d %6.1f %8.1f %4d\n",
                            shifouyoukong, zhidingshejiao, m_selqixiang,
                            m_zhebihaiba, m_zhebijuli, tezhengdian).toLatin1();   //写入sg文件
    sg += QString::asprintf("%4.2f %4.2f \n", m_danzhongliang, m_yaozhong).toLatin1();   //写入sg文件
    sg += QString::asprintf("%4.7f %4d \n", m_givenShejiao, jisuanxishu).toLatin1();     //写入sg文件

    if (!writeDataFile("sg.dat", sg))   // 原 if (fpSg == NULL) { "sg.dat打开出错!" }
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
            fail(QStringLiteral("sg.dat打开出错!"));  // 输入文件
        } else {                                    // 英文
            fail(QStringLiteral("sg.dat file error!"));   // 输入文件
        }
        return 1;   // 返回
    }
    Q_UNUSED(m_danzhong)
    return 0;   // 返回
}

// ===========================================================================
// 原 OnDDJiSuan()（原 Ddjs.cpp 第 1258 行，第 1259~1595 行）
// 功能：**弹道解算(C)** 按钮 —— 先组 sg.dat，再按弹种检查气象/配置文件，最后分发。
// ===========================================================================
bool PzDdjs::computeByAmmo(int danflag, QString *err)
{
    ::danflag = danflag;
    m_errText.clear();
    setEnable(PzEnDdcsjs, false);   // 进入弹道计算后，弹道参数计算灰显
    if (1 == readSgFile())          // sg文件有误
    {
        if (err != nullptr) {
            *err = m_errText.isEmpty() ? m_Static_Infor : m_errText;
        }
        emit resultsReady();
        return false;
    }

    // 原 fpsg=fopen("sg.dat","r+"); if(fpsg==NULL){...} fclose(fpsg);
    {
        QFile fpsg(dataPath("sg.dat"));
        if (!fpsg.open(QIODevice::ReadOnly)) {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {   // 中文
                fail(QStringLiteral("sg.dat打开出错!"));  // sg文件
            } else {                                    // 英文
                fail(QStringLiteral("sg.dat file error!"));
            }
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        fpsg.close();
    }

    // 下面每个“打开配置文件”的检查，原程序都是 fopen 后立刻 fclose，只是确认文件在。
    // 这里用 QFileInfo::exists() 等价实现（打不开=不存在或没权限，与原 fopen 判断一致）。
    const auto checkFile = [this](const char *name, const char *zhMsg, const char *enMsg) -> bool {
        const QString path = dataPath(name);
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            f.close();
            return true;
        }
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QString::fromUtf8(zhMsg)
                                                : QString::fromUtf8(enMsg));
        return false;
    };

    int qxflag = m_in.qxIndex;   // 气象（原 ((CComboBox*)GetDlgItem(IDC_COMBO_QX))->GetCurSel()）
    switch (qxflag)              // 气象
    {
    case 1:
        if (!checkFile("met0.dat", "打开met0文件有误！", "met0.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        // 注意：原程序这里**没有 break**，case 1 会继续落到 case 2（照抄，不能加 break）
        // fall through
    case 2:   // 基地气象
        if (danflag == 3 || danflag == 4)   // 加BRE8
        {
            if (!checkFile("qixiang.txt", "打开qixiang文件有误！", "qixiang.txt file error!")) {
                if (err != nullptr) {
                    *err = m_errText;
                }
                return false;
            }
        } else if (danflag == 2)   // BRE3A弹种
        {
            if (!checkFile("meth.dat", "打开meth.dat文件有误！", "meth.dat file error!")) {
                if (err != nullptr) {
                    *err = m_errText;
                }
                return false;
            }
        } else if (danflag == 0 || danflag == 1)   // 简控弹
        {
            if (!checkFile("meth.dat", "打开meth.dat文件有误！", "meth.dat file error!")) {
                if (err != nullptr) {
                    *err = m_errText;
                }
                return false;
            }
            if (!checkFile("metd.dat", "打开metd.dat文件有误！", "metd.dat file error!")) {
                if (err != nullptr) {
                    *err = m_errText;
                }
                return false;
            }
        } else   // 其他
        {
        }
        // fall through
    default:   // 其他
        break;
    }

    if (danflag == 3)   // BRE6弹
    {
        if (!checkFile("APZ370.dat", "打开APZ370文件有误！", "APZ370.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        bre6DdJiSuan();   // BRE6弹道计算
    }
    if (danflag == 4)   // BRE8
    {
        if (!checkFile("APZ295.dat", "打开APZ295文件有误！", "APZ295.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        bre8DdJiSuan();   // BRE8弹道计算
    } else if (danflag == 2)   // BRE3A弹
    {
        if (!checkFile("APZ130ZD.dat", "打开APZ130ZD文件有误！", "APZ130ZD.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPD130ZD.dat", "打开FPD130ZD文件有误！", "FPD130ZD.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPN130ZD.dat", "打开FPN130ZD文件有误！", "FPN130ZD.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPH130ZD.dat", "打开FPH130ZD文件有误！", "FPH130ZD.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        bre3DdJiSuan();   // BRE3弹道计算
    } else if (danflag == 0)   // BRC3  2016-9-8 修改为0 ，以前为1
    {
        if (!checkFile("APZ.dat", "打开APZ文件有误！", "APZ.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPD.dat", "打开FPD文件有误！", "FPD.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPN.dat", "打开FPN文件有误！", "FPN.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPH.dat", "打开FPH文件有误！", "FPH.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        brc3DdJiSuan();   // BRC3弹道计算
    } else if (danflag == 1)   // BRC4   2016-9-8 修改为1 ，以前为0
    {
        if (!checkFile("APZ150.dat", "打开APZ150文件有误！", "APZ150.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPD150.dat", "打开FPD150文件有误！", "FPD150.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPN150.dat", "打开FPN150文件有误！", "FPN150.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        if (!checkFile("FPH150.dat", "打开FPH150文件有误！", "FPH150.dat file error!")) {
            if (err != nullptr) {
                *err = m_errText;
            }
            return false;
        }
        brc4DdJiSuan();
    } else
    {
    }

    emit resultsReady();
    if (err != nullptr) {
        *err = m_errText;
    }
    return m_errText.isEmpty();
}

// ===========================================================================
// 原 BRE6DDJiSuan()（原 Ddjs.cpp 第 1601 行，第 1602~1693 行）
// 功能：BRE6弹道计算（起 AR370.exe）
// ===========================================================================
void PzDdjs::bre6DdJiSuan()
{
    const int flag = m_in.zhidingshejiao ? 1 : 0;   // 正算反算标志
    // 原 try { DeleteFile... } catch(CException e) { return; }（删文件不会抛异常）
    deleteDataFile("DDJG.dat");
    deleteDataFile("OutData_time.txt");
    deleteDataFile("OutData_theta.txt");
    deleteDataFile("OutData_zuobiao.txt");
    for (int i = 0; i < 8; i++)
    {
        for (int j = 0; j < 8; j++)
        {
            const QByteArray a = QStringLiteral("%1%2.txt").arg(i).arg(j).toLatin1();
            deleteDataFile(a.constData());
        }
    }

    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        setStatus(QStringLiteral("计算中..."));
    } else {
        setStatus(QStringLiteral("Calculating..."));
    }
    // 原 try { hProcess=ShellExecuteA(NULL,"open","AR370.exe",NULL,NULL,SW_HIDE); }
    if (!startExe(QStringLiteral("AR370.exe")))   // SW_SHOW
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            setStatus(QStringLiteral("计算出错！"));
        } else {
            setStatus(QStringLiteral("Calculate error!"));
        }
        return;
    }
    if (flag == 0)
    {
        readDdJg();   // 正算结果
    } else
    {
        if (m_givenShejiao > kMil || m_givenShejiao < 0)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setStatus(QStringLiteral("指定射角超界！"));
            } else {
                setStatus(QStringLiteral("Designate fire angle is over range!"));
            }
            return;
        }
        readFanSuan();
    }
}

// ===========================================================================
// 原 BRE3DDJiSuan()（原 Ddjs.cpp 第 1699 行，第 1700~1780 行）
// 功能：BRE3A弹道计算（起 ZD130.exe）
// ===========================================================================
void PzDdjs::bre3DdJiSuan()
{
    const int flag = m_in.zhidingshejiao ? 1 : 0;   // 正算反算标志
    // 原 try { DeleteFile... } catch(CException e) { return; }
    deleteDataFile("DDJG.dat");
    deleteDataFile("v.txt");
    deleteDataFile("weather.txt");

    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        setStatus(QStringLiteral("计算中..."));
    } else {
        setStatus(QStringLiteral("Calculating..."));
    }
    // 原 try { hProcess=ShellExecuteA(NULL,"open","ZD130.exe",NULL,NULL,SW_HIDE); }
    if (!startExe(QStringLiteral("ZD130.exe")))   // SW_SHOW
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            setStatus(QStringLiteral("计算出错！"));
        } else {
            setStatus(QStringLiteral("Calculate error!"));
        }
        return;
    }
    if (flag == 0)
    {
        readDdJg();   // 正算结果
    } else
    {
        if (m_givenShejiao > kMil || m_givenShejiao < 0)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setStatus(QStringLiteral("指定射角超界！"));
            } else {
                setStatus(QStringLiteral("Designate fire angle is over range!"));
            }
            return;
        }
        //			ReadFanSuan();//反算结果BRE3A处理反算，把是否输出特征点选中，就有AUS文件了
    }
}

// ===========================================================================
// 原 BRE8DDJiSuan()（原 Ddjs.cpp 第 3550 行，第 3551~3620 行）
// 功能：BRE8弹道计算（起 AR295.exe）
// ===========================================================================
void PzDdjs::bre8DdJiSuan()
{
    // 原 try { DeleteFile... } catch(CException e) { return; }
    deleteDataFile("DDJG.dat");   // 删除
    deleteDataFile("OutData_time.txt");   // 删除
    deleteDataFile("OutData_theta.txt");  // 删除
    deleteDataFile("OutData_zuobiao.txt");// 删除
    for (int i = 0; i < 8; i++)
    {
        for (int j = 0; j < 8; j++)
        {
            const QByteArray a = QStringLiteral("%1%2.txt").arg(i).arg(j).toLatin1();
            deleteDataFile(a.constData());   // 删除
        }
    }

    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        setStatus(QStringLiteral("计算中..."));   // 显示
    } else {
        setStatus(QStringLiteral("Calculating..."));
    }
    // 原 try { hProcess=ShellExecuteA(NULL,"open","AR295.exe",NULL,NULL,SW_HIDE); }
    if (!startExe(QStringLiteral("AR295.exe")))   // SW_HIDESW_SHOW
    {
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            setStatus(QStringLiteral("计算出错！"));   // 显示
        } else {
            setStatus(QStringLiteral("Calculate error!"));
        }
        return;
    }
    readDdJg();   // 正算结果
}

// ===========================================================================
// 原 ReadDDJG()（原 Ddjs.cpp 第 1787 行，第 1788~2240 行）
// 功能：读取外部弹道程序算出来的 DDJG.dat，把射角/射向/坐标北/变位/变形/K1/K2/Φ/T
//       填进界面并写进共享数据（sys->Report_kl / bre_zhuyuan）。
// ===========================================================================
bool PzDdjs::readDdJg()
{
    double shejiao, shexiang, bianwei, zuobiaobei;
    double out_k1, out_k2, out_fai, out_T;
    int errorFlag;

    // 原 for(int i=0;i<1000;i++){ fpddjg=fopen("DDJG.dat","r"); if(fpddjg!=NULL) break; else Sleep(100); }
    if (!waitForResultFile(QStringLiteral("DDJG.dat")))
    {
        // 原程序这里会 fscanf(NULL) 崩掉；这里报错返回
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                : QStringLiteral("Read File error!"));
        return false;
    }
    QByteArray raw;
    if (!readDataFile("DDJG.dat", &raw))
    {
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                : QStringLiteral("Read File error!"));
        return false;
    }
    // 原 fscanf(fpddjg," %d%lf%lf %lf%lf%lf%lf ",&errorFlag,&shejiao,&shexiang,&out_k1,&out_k2,&out_fai,&out_T);
    {
        PzScanner sc(raw);
        errorFlag = sc.nextInt();
        shejiao = sc.nextDouble();
        shexiang = sc.nextDouble();
        out_k1 = sc.nextDouble();
        out_k2 = sc.nextDouble();
        out_fai = sc.nextDouble();
        out_T = sc.nextDouble();
        if (!sc.ok())   // 原程序不检查 fscanf 返回值（文件不完整时会用未初始化的值）
        {
            fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                    : QStringLiteral("Read File error!"));
            return false;
        }
    }
    shexiang = shexiang * 60 / 64;
    shejiao = shejiao * 60 / 64;
    if (shexiang >= kMil)
    {
        shexiang = shexiang - kMil;
    }

    if (errorFlag == 0)
    {
        if (::danflag == 3 || ::danflag == 4 || ::danflag == 2)   // 制导弹2016-9-19
        {
            setEnable(PzEnBuildFile, true);   // 灰显恢复正常
            setEnable(PzEnSendData, false);   // 弹道计算完即可发送调炮数据
            setEnable(PzEnSendDzDs, false);   // 弹道计算完即可发送弹种弹数
        } else   // 2016-9-19
        {
            setEnable(PzEnBuildFile, false);   // 灰显
            setEnable(PzEnSendData, true);     // 弹道计算完即可发送调炮数据
            setEnable(PzEnSendDzDs, true);     // 弹道计算完即可发送弹种弹数
        }
    } else
    {
        setEnable(PzEnBuildFile, false);
        setEnable(PzEnSendData, false);
        setEnable(PzEnSendDzDs, false);
        setEnable(PzEnSendFile, false);
    }

    switch (errorFlag)
    {
    case 0:
        // 原程序这里是一段 /* ... */ 整块注释，内容如下（改成 // 注释只为避免
        // “/* within comment” 警告，文字一字未改）：
        //   bre_zhuyuan.BiaoChi=shejiao;//*60/64
        //   bre_zhuyuan.FangXiang=(shexiang-slj(ddin.zhendiY, ddin.zhendiX));//*60/64
        //   bre_zhuyuan.HangXiangJiao=(mil-shexiang);//6000.0-(shexiang*60/64)

        // 原 XYtoBL(ddin.zhendiX,ddin.zhendiY,ddin.zhendiB,ddin.zhendiL);
        PzCoord::XYtoBL(m_ddin.zhendiX, m_ddin.zhendiY, &m_ddin.zhendiB, &m_ddin.zhendiL);

        zuobiaobei = shexiang - slj(m_ddin.zhendiB, m_ddin.zhendiL);
        if (zuobiaobei >= kMil)
        {
            zuobiaobei = zuobiaobei - kMil;
        }
        if (zuobiaobei < 0)
        {
            zuobiaobei = zuobiaobei + kMil;
        }

        m_out_shejiao = QString::asprintf("%6.1lf", shejiao);       //*60/64  //2017-1-21 %6.2改为%6.1位
        m_out_shexiang = QString::asprintf("%6.1lf", shexiang);     //*60/64  //2017-1-21 %6.2改为%6.1位
        m_out_zuobiaobei = QString::asprintf("%6.1lf", zuobiaobei); //*60/64  //2017-1-21 %6.2改为%6.1位
        ////////////////加小胡写的函数名/////////////////////////////////////
        {   // dandxz =new CDdxz();	///弹道射角修正20101203  2016-8-5
            PzDdxz ddxz;
            connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
            connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
            bianwei = shejiao + ddxz.gf_sjbw(m_danshu, shejiao);   //*60/64
            m_out_bianwei = QString::asprintf("%6.1f", bianwei);   //2017-1-21 %6.2改为%6.1位
            // 原：m_out_bianxing.Format(_T("%6.1f"),bianwei-dandxz->xz(danflag,m_danshu,bianwei));
            m_out_bianxing = QString::asprintf("%6.1f",
                                               bianwei - ddxz.xz(::danflag, m_danshu, bianwei));
        }   // delete dandxz;  //2016-8-5
        /////////////////////////////////////////////////////

        if (::danflag == 0 || ::danflag == 1)   // BRC3,BRC4     火控是0——BRC3，1——BRC4，指控协议相反0-BRC4，1——BRC3
        {
            m_out_k1 = QString::asprintf("%1.3f", out_k1);
            m_out_k2 = QString::asprintf("%1.3f", out_k2);
            m_out_fai = QString::asprintf("%1.1f", out_fai);
            m_out_T = QString::asprintf("%1.1f", out_T);
            pzSys()->Report_kl[0].EL_AZ.EL = shejiao;   //*60/64
        //	pzSys()->Report_kl[0].EL_AZ.AZ=(shexiang-slj(ddin.zhendiY, ddin.zhendiX));//*60/64
            pzSys()->Report_kl[0].EL_AZ.AZ = zuobiaobei;
            pzSys()->Report_kl[0].EL_AZ.K1 = out_k1;
            pzSys()->Report_kl[0].EL_AZ.K2 = out_k2;
            pzSys()->Report_kl[0].EL_AZ.count_valu = out_fai;
            pzSys()->Report_kl[0].EL_AZ.Open_time = out_T;
        } else if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            bre_zhuyuan.BiaoChi = shejiao;   //*60/64
        //	bre_zhuyuan.FangXiang=(shexiang-slj(ddin.zhendiY, ddin.zhendiX));//*60/64
            bre_zhuyuan.FangXiang = zuobiaobei;
            bre_zhuyuan.HangXiangJiao = (kMil - shexiang);   //6000.0-(shexiang*60/64)

            pzSys()->Report_kl[0].EL_AZ.EL = shejiao;   //*60/64
        //	pzSys()->Report_kl[0].EL_AZ.AZ=(shexiang-slj(ddin.zhendiY, ddin.zhendiX));//*60/64
            pzSys()->Report_kl[0].EL_AZ.AZ = zuobiaobei;
            // 原程序这四行写的是 Format(_T("%1.1f"),"")，把字符串传给 %f 是未定义行为
            // （实际显示随机值）。这里按原意给空串：制导弹不显示 K1/K2/Φ/T。
            m_out_k1 = QString();
            m_out_k2 = QString();
            m_out_fai = QString();
            m_out_T = QString();
        } else
        {
        }
        if ((pzSysConfig()->lang_flg - 1 == 0))
        {
            setStatus(QStringLiteral("计算完毕！"));
        } else
        {
            setStatus(QStringLiteral("Calculation finish!"));
        }
        break;
    default:
        // 原程序 case 1..60 与 default 全是“根据 errorFlag 给状态栏文字”，
        // 抽成 setResultText() 以免 500 行 switch 重复 4 次（文字与分支条件逐字照抄）。
        setResultText(errorFlag);
        break;
    }
    return (errorFlag == 0);
}

// ===========================================================================
// 原 ReadDDJG() 里的 switch(errorFlag)：错误码 → 状态栏文字。
// 每一段的文字、中英文、以及“只有某个弹种才这么写”的条件都与原程序逐字一致。
// ===========================================================================
void PzDdjs::setResultText(int errorFlag)
{
    const bool zh = (pzSysConfig()->lang_flg - 1 == 0);

    switch (errorFlag)
    {
    case 1:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("基准射向超界！[0，6000]"));
            } else {
                setStatus(QStringLiteral("Base deflection is over range! [0，6000]"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 2:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                // 显示不下BRC4|BRE3A[50,150],BRC3[17,85],BRE6[95,240],BRE8[120,310]
                setStatus(QStringLiteral("射程超界"));
            } else {
                // BRC4|BRE3A[50,150],BRC3[20,70],BRE6[95,240],BRE8[120,310]
                setStatus(QStringLiteral("Distance is over range!"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    //case 3没有
    case 4:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("阵地海拔超界！[-200，5000]"));
            } else {
                setStatus(QStringLiteral("Position altitude is over range! [-200，5000]"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 5:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("纬度超界！[-90，90]"));
            } else {
                setStatus(QStringLiteral("Latitude is over range! [-90，90]"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 6:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("药温超界！[-40.0,55.0]"));
            } else {
                setStatus(QStringLiteral("Charge temperature is over range! [-40，55]"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 7:
        if (::danflag == 0 || ::danflag == 1)
        {
            if (zh) {
                setStatus(QStringLiteral("是否有控0或1！"));
            } else {
                setStatus(QStringLiteral("if Controlled,0 or 1!"));
            }
        } else   // BRE3A//BRE6//BRE8
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 8:
        if (::danflag == 2 || ::danflag == 3 || ::danflag == 4)   // BRE3A//BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("是否指定射角0或1！"));   //designate fire angle!
            } else {
                setStatus(QStringLiteral("if designate fire angle,0 or 1!"));
            }
        } else {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 9:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("指定射角超界！[0，6000]"));
            } else {
                setStatus(QStringLiteral("Designated fire angle is over range! [0，6000]"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 10:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("遮蔽物高超界！[0，5000)"));   //BRE3A==5000的返回
            } else {
                setStatus(QStringLiteral("Height of cover is over range! [0，5000)"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 12:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                //BRE3A>5000的返回，BRE6不起作用，弹道程序内设为定值了
                setStatus(QStringLiteral("遮蔽物高超界！（0，5000）"));
            } else {
                setStatus(QStringLiteral("Height of cover is over range! (0，5000）"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 13:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                // BRE6不起作用，弹道程序内设为定值了
                setStatus(QStringLiteral("炮遮距离超界！（0，35000）"));
            } else {
                setStatus(QStringLiteral("Range to Crest is over range!(0，35000)"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 15:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("气象站与阵地高差超界！[-200，300]"));
            } else {
                setStatus(QStringLiteral("Height difference of Met. station and Position altitude is over range! [-200，300]"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 17:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("气象条件0，1，或2!"));
            } else {
                setStatus(QStringLiteral("Met. condition 0,1 or 2!"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 18:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("弹重超界！"));
            } else {
                setStatus(QStringLiteral("Rocket Weight is over range!"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 19:
        if (::danflag == 3 || ::danflag == 4)   // BRE6//BRE8
        {
            if (zh) {
                setStatus(QStringLiteral("药重超界"));
            } else {
                setStatus(QStringLiteral("Charge weight is over range!"));
            }
        } else   // BRE3A
        {
            setStatus(QStringLiteral("calulate error"));
        }
        break;
    case 20:
        if (zh) {
            setStatus(QStringLiteral("SG文件不存在！"));
        } else {
            setStatus(QStringLiteral("SG.dat file error!"));
        }
        break;
    case 21:
        if (zh) {
            setStatus(QStringLiteral("met0气象文件不存在！"));
        } else {
            setStatus(QStringLiteral("met0.dat file error!"));
        }
        break;
    case 30:
        if (zh) {
            setStatus(QStringLiteral("是否输出弹道诸元0或1！"));
        } else {
            setStatus(QStringLiteral("if put out data 0 or 1!"));
        }
        break;
    case 60:
        if (zh) {
            setStatus(QStringLiteral("APZ文件不存在！"));
        } else {
            setStatus(QStringLiteral("APZ.dat file error!"));
        }
        break;
    default:
        if (zh) {
            // 2017-1-6 注：280弹道计算中加了个返回值=99，迭代计算时射角超出0,360度的范围。
            // 现在归到其他错误里面
            setStatus(QStringLiteral("其他错误！"));
        } else {
            setStatus(QStringLiteral("Other error!"));
        }
        break;
    }
}

// ===========================================================================
// 原 ReadFanSuan()（原 Ddjs.cpp 第 2247 行，第 2248~2272 行）
// 功能：读取反算结果 FanSuan.dat
// ===========================================================================
bool PzDdjs::readFanSuan()
{
    deleteDataFile("FanSuan.dat");
    // 原 for(int i=0;i<1000;i++){ fp=fopen("FanSuan.dat","r+"); if(fp!=NULL) break; else Sleep(100); }
    if (!waitForResultFile(QStringLiteral("FanSuan.dat")))
    {
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                : QStringLiteral("Read File error!"));
        return false;
    }
    QByteArray raw;
    if (!readDataFile("FanSuan.dat", &raw))
    {
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                : QStringLiteral("Read File error!"));
        return false;
    }
    PzScanner sc(raw);
    const double GivenJiao = sc.nextDouble();
    const double Gao = sc.nextDouble();
    const double shecheng = sc.nextDouble();
    const double YDShecheng = sc.nextDouble();
    const double wucha = sc.nextDouble();
    if (!sc.ok())
    {
        fail((pzSysConfig()->lang_flg - 1 == 0) ? QStringLiteral("读取计算结果出错！")
                                                : QStringLiteral("Read File error!"));
        return false;
    }
    // 原 str.Format(_T("指定射角为%lf；最大弹道高%lf；射程%lf；预定射程%lf；射程误差%lf"), ...)
    //     AfxMessageBox(str);
    emit statusMessage(QString::asprintf("指定射角为%lf；最大弹道高%lf；射程%lf；预定射程%lf；射程误差%lf",
                                         GivenJiao, Gao, shecheng, YDShecheng, wucha));
    setStatus(QStringLiteral("反算完毕！"));
    return true;
}

// ===========================================================================
// 原 Onfile()（原 Ddjs.cpp 第 2278 行，第 2279~2325 行）
// 功能：**生成装定文件(B)** 按钮
// ===========================================================================
bool PzDdjs::buildFile()
{
    setEnable(PzEnLookMet0, false);   // 设置灰显   2016-7-19 新加查看气象
    setEnable(PzEnDdjs, false);       // 进入生成文件按钮后，弹道计算灰显
    if (::danflag == 3 || ::danflag == 4)   // 加BRE8
    {
        ddEnd(m_ddin, m_ddiniOut);
    } else if (::danflag == 2)   // BRE3A
    {
        /////////////////小胡生成惯导文件/////////////
        // 原 GetDlgItem(IDC_EDIT_OutShexiang)->GetWindowText(str); shexiang=_variant_t(str);
        const double shexiang = m_in.outShexiang.toDouble();   /////////////////////////射向，真北的值
        PzDdxz ddxz;   /////弹道射角修正20101203  2016-8-5
        connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
        connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
        ddxz.MakeGdFile(m_ddin, shexiang,
                        static_cast<float>(navig_result.dingxiangjiao) / 1000.0 * 6000.0 / 360.0);
    } else
    {
    }
    fileName();
    //	GetDlgItem(IDC_BUTTON_SendFile)->EnableWindow(TRUE);
    setEnable(PzEnSendDzDs, true);
    setEnable(PzEnSendData, true);   // 2016-9-19
    //	GetDlgItem(IDC_BUTTON_DDCSJS)->EnableWindow(TRUE);//2015-8-19灰显，
    //	((CListCtrl*)GetDlgItem(IDC_LIST_ShowFile))->SetFocus();// 界面类自己 setFocus
    emit resultsReady();
    return true;
}

// ===========================================================================
// 原 FileName()（原 Ddjs.cpp 第 2346 行，第 2347~2579 行）
// 功能：重建“生成文件”列表框（4 列：弹种 / 编号 / 生成文件名 / 返回结果）
// ===========================================================================
void PzDdjs::fileName()
{
    setEnable(PzEnBuildFile, false);
    int i, j, k = 3;
    QString num;

    m_fileList.clear();   // 原 m_pList->DeleteAllItems();
    m_listRebuilt = true;

    // 原 CListCtrl::InsertItem(row, 弹种) + SetItemText(row,1,编号) + SetItemText(row,2,文件名)
    const auto addRow = [this](const QString &ammo, const QString &no, const QString &file) {
        m_fileList.append(QStringList() << ammo << no << file << QString());
    };

    num = QString::number(1);
    if (::danflag == 3 || ::danflag == 4)   // 加BRE8
    {
        const QString ammo = (::danflag == 3) ? QStringLiteral("FD220") : QStringLiteral("FD280");

        // ---- 第 1 行：倾角文件 ----
        {
            QFile fp(dataPath("OutData_theta.txt"));
            if (fp.open(QIODevice::ReadOnly)) {
                fp.close();
                addRow(ammo, num, QStringLiteral("OutData_theta.txt"));
            } else {
                if ((pzSysConfig()->lang_flg - 1 == 0)) {
                    addRow(ammo, num, QStringLiteral("倾角文件打开失败"));
                } else {
                    addRow(ammo, num, QStringLiteral("OutData_theta.txt file error!"));
                }
                emit resultsReady();
                return;
            }
        }

        // ---- 第 2 行：时间文件 ----
        num = QString::number(2);
        {
            QFile fp(dataPath("OutData_time.txt"));
            if (fp.open(QIODevice::ReadOnly)) {
                fp.close();
                addRow(ammo, num, QStringLiteral("OutData_time.txt"));
            } else {
                if (pzSysConfig()->lang_flg - 1 == 0) {
                    addRow(ammo, num, QStringLiteral("时间文件打开失败"));
                } else {
                    addRow(ammo, num, QStringLiteral("OutData_time.txt file error!"));
                }
                emit resultsReady();
                return;
            }
        }

        // ---- 之后每发一个坐标参数文件 NN.txt ----
        for (i = 0; i < m_ddin.mubiaoNum; i++)
        {
            for (j = 0; j < m_ddin.danNum[i]; j++)
            {
                num = QString::number(k);
                const QByteArray a = QStringLiteral("%1%2.txt").arg(i).arg(j).toLatin1();
                QFile fp(dataPath(a.constData()));
                if (fp.open(QIODevice::ReadOnly)) {
                    fp.close();
                    addRow(ammo, num, QString::fromLatin1(a));
                    k++;
                } else {
                    QString file;
                    if ((pzSysConfig()->lang_flg - 1 == 0)) {
                        file = QStringLiteral("坐标参数文件%1%2.txt打开失败").arg(i).arg(j);
                    } else {
                        file = QStringLiteral("%1%2.txt file error!").arg(i).arg(j);
                    }
                    addRow(ammo, num, file);
                    k++;
                    emit resultsReady();
                    return;
                }
            }
        }
    } else if (::danflag == 2)
    {
        const QString ammo = QStringLiteral("FD140");

        // ---- 第 1 行：速度文件 v.txt ----
        {
            QFile fp(dataPath("v.txt"));
            if (fp.open(QIODevice::ReadOnly)) {
                fp.close();
                addRow(ammo, num, QStringLiteral("v.txt"));
            } else {
                if ((pzSysConfig()->lang_flg - 1 == 0)) {
                    addRow(ammo, num, QStringLiteral("速度文件打开失败"));
                } else {
                    addRow(ammo, num, QStringLiteral("v.txt file error!"));
                }
                emit resultsReady();
                return;
            }
        }

        // ---- 第 2 行：气象文件 weather.txt ----
        num = QString::number(2);
        {
            QFile fp(dataPath("weather.txt"));
            if (fp.open(QIODevice::ReadOnly)) {
                fp.close();
                addRow(ammo, num, QStringLiteral("weather.txt"));
            } else {
                if ((pzSysConfig()->lang_flg - 1 == 0)) {
                    addRow(ammo, num, QStringLiteral("FD140气象文件打开失败"));
                } else {
                    addRow(ammo, num, QStringLiteral("FD140 weather.txt file error!"));
                }
                emit resultsReady();
                return;
            }
        }

        // ---- 之后每发一个惯导文件 gdNN.txt ----
        for (i = 0; i < m_ddin.mubiaoNum; i++)
        {
            for (j = 0; j < m_ddin.danNum[i]; j++)
            {
                num = QString::number(k);
                const QByteArray a = QStringLiteral("gd%1%2.txt").arg(i).arg(j).toLatin1();
                QFile fp(dataPath(a.constData()));
                if (fp.open(QIODevice::ReadOnly)) {
                    fp.close();
                    addRow(ammo, num, QString::fromLatin1(a));
                    k++;
                } else {
                    QString file;
                    if ((pzSysConfig()->lang_flg - 1 == 0)) {
                        file = QStringLiteral("惯导文件gd%1%2.txt打开失败").arg(i).arg(j);
                    } else {
                        file = QStringLiteral("gd%1%2.txt file error!").arg(i).arg(j);
                    }
                    addRow(ammo, num, file);
                    k++;
                    emit resultsReady();
                    return;
                }
            }
        }
    } else
    {
    }
    emit resultsReady();
}

// ===========================================================================
// 原 OnSendFile()（原 Ddjs.cpp 第 2625 行，第 2626~2709 行）
// 功能：**发送装定数据(S)** 按钮
//   danflag 3/4（制导弹）：RTSfile 把 OutData_theta/time + NN.txt 组帧发给地面发控；
//   danflag 2 （BRE3A）  ：发飞控文件（v.txt+weather.txt）和惯导文件 gdNN.txt；
//   danflag 1 （BRC4）   ：发 K1/K2/Φ/T（协议上是 BRC3 的 Cs）；
//   danflag 0 （BRC3）   ：发 K1/K2/Φ/T（协议上是 BRC4 的 Cs）。
// ===========================================================================
bool PzDdjs::sendFile()
{
    PzDdxz ddxz;   // 原 dandxz =new CDdxz();	///弹道射角修正20101203  2016-8-5
    connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
    connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);

    double shexiang;
    float csk1, csk2, csfai, cst;

    if (::danflag == 3 || ::danflag == 4)   // 加BRE8
    {
        setEnable(PzEnBuildFile, false);
        //	ysj->RTSfile(ddin.mubiaoNum,ddin.danNum);
        //  原 CPzAppDlgDlg* dlg=(CPzAppDlgDlg*)theApp.m_pMainWnd; dlg->RTSfile(...);
        //  协议层已平移到 PzProtocol::rtsFile()（单例）。
        PzProtocol::instance().rtsFile(m_ddin.mubiaoNum, m_ddin.danNum);
    } else if (::danflag == 2)
    {
        ///////////////小胡接口,发送v.txt,weather.txt,惯导文件///////////////////
        // 原 GetDlgItem(IDC_EDIT_OutShexiang)->GetWindowText(str); shexiang=_variant_t(str);
        shexiang = m_in.outShexiang.toDouble();   //////射向，真北的值
        ddxz.SendFkFile();
        QThread::msleep(500);   ///////2016-8-6 add
        ddxz.SendGdFile(m_ddin, shexiang,
                        static_cast<float>(navig_result.dingxiangjiao) / 1000.0 * kMil / 360.0);
    } else if (::danflag == 1)
    {
        //////////////////小胡接口，发送K1,K2,fai,T/////////////////
        csk1 = static_cast<float>(m_in.k1.toDouble());   // 原 IDC_K1
        csk2 = static_cast<float>(m_in.k2.toDouble());   // 原 IDC_Outk2
        csfai = static_cast<float>(m_in.fai.toDouble());// 原 IDC_FAI
        cst = static_cast<float>(m_in.t.toDouble());     // 原 IDC_T
        ddxz.SendBRC3Cs(csk1, csk2, csfai, cst);
    } else if (::danflag == 0)
    {
        //////////////////小胡接口，发送K1,K2,fai,T/////////////////
        csk1 = static_cast<float>(m_in.k1.toDouble());
        csk2 = static_cast<float>(m_in.k2.toDouble());
        csfai = static_cast<float>(m_in.fai.toDouble());
        cst = static_cast<float>(m_in.t.toDouble());
        ddxz.SendBRC4Cs(csk1, csk2, csfai, cst);
    } else
    {
    }

    QString mess;
    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        mess = QStringLiteral("弹道数据发送完成!");
    } else {
        mess = QStringLiteral("Send trajectory data finish!");
    }
    // 原 hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL) ::SendMessage(hWnd,WM_STATUS,...);
    emit statusMessage(mess);
    // delete dandxz;（栈对象自动析构）
    return true;
}

// ===========================================================================
// 原 OnSendPaoData()（原 Ddjs.cpp 第 2791 行，第 2792~2820 行）
// 功能：**发送调炮数据(Q)** 按钮 —— 把“变位/坐标北”发给火炮
// ===========================================================================
bool PzDdjs::sendPaoData()
{
    PzDdxz ddxz;   // 原 dandxz =new CDdxz();	///弹道射角修正20101203
    connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
    connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);

    float bc, fw;
    //	GetDlgItem(IDC_BUTTON_DDCSJS)->EnableWindow(TRUE);//2015-8-19 灰显，
    // 原 GetDlgItem(IDC_EDIT_bianxing)->GetWindowText(str); bc=_variant_t(str);
    bc = static_cast<float>(m_in.bianxing.toDouble());
    // 原 GetDlgItem(IDC_EDIT_zuobiaobei)->GetWindowText(str); fw=_variant_t(str);
    fw = static_cast<float>(m_in.zuobiaobei.toDouble());
    ddxz.SendDpData(bc, fw);
    // delete dandxz;（栈对象自动析构）

    QString mess;
    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        mess = QStringLiteral("调炮数据发送完成!");
    } else {
        mess = QStringLiteral("Send data of launcher laying finish!");
    }
    // 原 FindWindow("StatusDlg") + SendMessage(WM_STATUS, &mess, 0)
    emit statusMessage(mess);
    return true;
}

// ===========================================================================
// 原 OnBUTTONSendDzDs()（原 Ddjs.cpp 第 2827 行，第 2828~2848 行）
// 功能：**发送弹种弹数(W)** 按钮
// ===========================================================================
bool PzDdjs::sendDzDs()
{
    PzDdxz ddxz;   // 原 dandxz =new CDdxz();	///弹道射角修正20101203
    connect(&ddxz, &PzDdxz::statusMessage, this, &PzDdjs::statusMessage);
    connect(&ddxz, &PzDdxz::gunInfoMessage, this, &PzDdjs::gunInfoMessage);
    ddxz.SendDzDs(::danflag, m_danshu);
    // delete dandxz;

    QString mess;
    if ((pzSysConfig()->lang_flg - 1 == 0)) {
        mess = QStringLiteral("弹种弹数发送完成!");
    } else {
        mess = QStringLiteral("Send rocket type and quantity finish!");
    }
    // 原 FindWindow("StatusDlg") + SendMessage(WM_STATUS, &mess, 0)
    emit statusMessage(mess);

    setEnable(PzEnSendFile, true);
    emit resultsReady();
    return true;
}

// ===========================================================================
// 原 OnDDJSMsg(WPARAM wParam, LPARAM lParam)（原 Ddjs.cpp 第 3022 行，第 3023~3166 行）
// 功能：收到 CAN 回传的“文件接收结果”后填到列表框第 4 列；wParam=100 是语言切换。
// 原程序这条消息由 PzAppDlgDlg 收到 0x68/0x69/0x6b/0x6c/0x6d 报文后
//   FindWindow("DdjsDlg") + SendMessage(WM_DDJS, 类型, 序号) 投递过来。
// ===========================================================================
void PzDdjs::onDdJsMsg(int wParam, int lParam)
{
    QString str;
    switch (wParam)
    {
    case 0:
        if (0 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0))
            {
                // 这个针对BRE3A的，V.txt和weather.txt发送时整合成一个文件了，对于两个文件只有一个回复
                setFileResult(0, QStringLiteral("飞控文件接收正确"));
                setFileResult(1, QStringLiteral("飞控文件接收正确"));
            } else
            {
                setFileResult(0, QStringLiteral("Receive OK!"));
                setFileResult(1, QStringLiteral("Receive OK!"));
            }
        } else if (1 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0))
            {
                setFileResult(0, QStringLiteral("飞控文件接收错误"));
                setFileResult(1, QStringLiteral("飞控文件接收错误"));
            } else
            {
                setFileResult(0, QStringLiteral("Receive error!"));
                setFileResult(1, QStringLiteral("Receive error!"));
            }
        } else
        {
            return;
        }
        break;
    case 1:
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            str = QStringLiteral("第%1个惯导参数文件接收正常").arg(lParam);
        } else {
            str = QStringLiteral("Receive OK!");
        }
        setFileResult(2 + lParam - 1, str);
        break;
    case 2:
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            str = QStringLiteral("第%1个惯导参数文件接收错误").arg(lParam);
        } else {
            str = QStringLiteral("Receive error!");
        }
        setFileResult(2 + lParam - 1, str);
        break;
    case 3:
        if (0 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setFileResult(1, QStringLiteral("时间文件接收正确"));
            } else {
                setFileResult(1, QStringLiteral("Receive OK!"));
            }
        } else if (1 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setFileResult(1, QStringLiteral("时间文件接收错误"));
            } else {
                setFileResult(1, QStringLiteral("Receive error!"));
            }
        } else
        {
            return;
        }
        break;
    case 4:
        if (0 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setFileResult(0, QStringLiteral("倾角文件接收正确"));
            } else {
                setFileResult(0, QStringLiteral("Receive OK!"));
            }
        } else if (1 == lParam)
        {
            if ((pzSysConfig()->lang_flg - 1 == 0)) {
                setFileResult(0, QStringLiteral("倾角文件接收错误"));
            } else {
                setFileResult(0, QStringLiteral("Receive error!"));
            }
        } else
        {
            return;
        }
        break;
    case 5:
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            str = QStringLiteral("第%1个坐标参数文件接收正常").arg(lParam);
        } else {
            str = QStringLiteral("Receive OK!");
        }
        setFileResult(2 + lParam - 1, str);
        break;
    case 6:
        if ((pzSysConfig()->lang_flg - 1 == 0)) {
            str = QStringLiteral("第%1个坐标参数文件接收错误").arg(lParam);
        } else {
            str = QStringLiteral("Receive error!");
        }
        setFileResult(2 + lParam - 1, str);
        break;
    case 100:
        // 原 LanguageChangeDDJS(lParam)：纯界面刷新，由 forms/Ddjs.cpp 的 retranslate()
        // 统一处理（F9 走 LanguageManager），本类没有控件要改。
        break;
    default:
        break;
    }
    emit resultsReady();
}

// 原 OnDDJSMsg 的 CAN 入口：data[0]=wParam（消息类型），data[1]=lParam（序号）
void PzDdjs::onCanResult(const unsigned char *data, int len)
{
    if (data == nullptr || len < 2) {
        return;
    }
    onDdJsMsg(static_cast<int>(data[0]), static_cast<int>(data[1]));
}

// ===========================================================================
// 原 DealWithZBData(DDIN ddin)（原 Ddjs.cpp 第 3626 行，第 3627~3672 行）
// 功能：坐标处理——阵地在国内返回 0；目标落在中国领土（china.dat 里的矩形范围）返回 1
//       （构成威胁，禁止射击）；没有数据文件返回 2。
// 注意：原函数是**按值传参**，里面算出来的 ddin.zhendiB/zhendiL 不会传回调用者。
// ===========================================================================
int PzDdjs::dealWithZBData(DDIN ddin)
{
    int num_data = 0;
    double data[100][4];

    QByteArray raw;
    if (!readDataFile("china.dat", &raw))   // 原 fpzb=fopen("china.dat","r"); if(fpzb==NULL) return 2;
    {
        //	printf("china.dat文件不存在\n");
        return 2;
    }
    PzScanner sc(raw);
    num_data = sc.nextInt();   // 个数
    if (num_data > 100) {
        num_data = 100;        // 原程序不校验，data[100][4] 会越界；这里按数组容量截断
    }

    for (int i = 0; i < num_data; i++)
    {
        data[i][0] = sc.nextDouble();
        data[i][1] = sc.nextDouble();
        data[i][2] = sc.nextDouble();
        data[i][3] = sc.nextDouble();
        //	ysj->XYtoBL(ddin.zhendiY,ddin.zhendiX,ddin.zhendiB,ddin.zhendiL);//阵地坐标
        //	ddin.zhendiB=ddin.zhendiB*180/PI;//换成度
        //	ddin.zhendiL=ddin.zhendiL*180/PI;//换成度
        PzCoord::XYtoBL(ddin.zhendiX, ddin.zhendiY,
                        &ddin.zhendiB, &ddin.zhendiL);   // 阵地坐标

        if (ddin.zhendiL <= data[i][0] && ddin.zhendiL >= data[i][1]
            && ddin.zhendiB >= data[i][2] && ddin.zhendiB <= data[i][3])
        {
            return 0;   // 判断范围，阵地在国内
        }
    }

    for (int j = 0; j < ddin.mubiaoNum; j++)
    {
        //	ysj->XYtoBL(ddin.mubiaoY[j],ddin.mubiaoX[j],ddin.mubiaoB[j],ddin.mubiaoL[j]);//目标
        PzCoord::XYtoBL(ddin.mubiaoX[j], ddin.mubiaoY[j],
                        &ddin.mubiaoB[j], &ddin.mubiaoL[j]);   // 目标
        for (int i = 0; i < num_data; i++)
        {
            if (ddin.mubiaoL[j] <= data[i][0] && ddin.mubiaoL[j] >= data[i][1]
                && ddin.mubiaoB[j] >= data[i][2] && ddin.mubiaoB[j] <= data[i][3])
            {
                return 1;   // 目标在国内
            }
        }
    }
    return 0;
}

// ===========================================================================
// 原 BLHtoShexiang(DDiniIn, double&, double&, double&, double&)
// （原 Ddjs.cpp 第 3773 行，第 3774~3846 行）
// 功能：阵地/目标经纬高 → 基准射向（度）+ 发射坐标系目标 x/y/z
// ===========================================================================
void PzDdjs::blhToShexiang(const DDiniIn &ddiniIn, double &ini_shexiang,
                           double &mubiao_x, double &mubiao_y, double &mubiao_z)
{
    const double g0 = 9.78034 * (1 + 0.00528001 * std::sin(ddiniIn.ini_weidu / kRad2deg)
                                                    * std::sin(ddiniIn.ini_weidu / kRad2deg));
    const double r0 = 6356766 * std::sqrt(9.80665 / g0);   // 原程序算了但没用到，照抄
    Q_UNUSED(g0)
    Q_UNUSED(r0)
    double L0, B0, H0, L, B, H;
    double ae, be, e2;
    double N0, N;
    double xyz40[3], xyz4[3], AB[3];

    B0 = ddiniIn.ini_weidu / kRad2deg;
    L0 = ddiniIn.ini_jingdu / kRad2deg;
    H0 = ddiniIn.ini_gaodu;

    B = ddiniIn.mubiao_weidu / kRad2deg;
    L = ddiniIn.mubiao_jingdu / kRad2deg;
    H = ddiniIn.mubiao_gaodu;

    ae = 6378137;
    be = 6356752.31;
    e2 = (ae * ae - be * be) / ae / ae;
    N0 = ae / std::sqrt(1 - e2 * std::sin(B0) * std::sin(B0));

    xyz40[0] = (N0 + H0) * std::cos(B0) * std::cos(L0);
    xyz40[1] = (N0 + H0) * std::cos(B0) * std::sin(L0);
    xyz40[2] = ((N0 * (1 - e2)) + H0) * std::sin(B0);

    N = ae / std::sqrt(1.e0 - e2 * std::sin(B) * std::sin(B));

    xyz4[0] = (N + H) * std::cos(B) * std::cos(L);
    xyz4[1] = (N + H) * std::cos(B) * std::sin(L);
    xyz4[2] = ((N * (1 - e2)) + H) * std::sin(B);
    AB[0] = xyz4[0] - xyz40[0];
    AB[1] = xyz4[1] - xyz40[1];
    AB[2] = xyz4[2] - xyz40[2];
    double xyz_dbt[3];
    xyz_dbt[0] = -std::sin(L0) * AB[0]          + std::cos(L0) * AB[1];
    xyz_dbt[1] = -std::cos(L0) * std::sin(B0) * AB[0] - std::sin(L0) * std::sin(B0) * AB[1]
                 + std::cos(B0) * AB[2];
    xyz_dbt[2] = std::cos(L0) * std::cos(B0) * AB[0] + std::sin(L0) * std::cos(B0) * AB[1]
                 + std::sin(B0) * AB[2];
    double A0;
    double pi;
    pi = std::atan(1.) * 4.0;
    A0 = std::atan(xyz_dbt[0] / xyz_dbt[1]);
    // 原程序这一段是不带花括号的嵌套 if/else（-Wdangling-else），语义如下；
    // 加上花括号后行为完全相同，只是消除告警。
    if (A0 > 0)
    {
        if (xyz_dbt[0] < 0)
        {
            A0 = A0 + pi;
        }
        else
        {
            A0 = A0;
        }
    }
    else if (A0 < 0)
    {
        if (xyz_dbt[0] < 0)
        {
            A0 = A0 + 2 * pi;
        }
        else
        {
            A0 = A0 + pi;
        }
    }
    double A[3][3];
    A[0][0] = -std::sin(L0) * std::sin(A0) - std::cos(L0) * std::sin(B0) * std::cos(A0);
    A[0][1] = std::cos(L0) * std::sin(A0) - std::sin(L0) * std::sin(B0) * std::cos(A0);
    A[0][2] = std::cos(B0) * std::cos(A0);
    A[1][0] = std::cos(L0) * std::cos(B0);
    A[1][1] = std::sin(L0) * std::cos(B0);
    A[1][2] = std::sin(B0);
    A[2][0] = -std::sin(L0) * std::cos(A0) + std::cos(L0) * std::sin(B0) * std::sin(A0);
    A[2][1] = std::cos(L0) * std::cos(A0) + std::sin(L0) * std::sin(B0) * std::sin(A0);
    A[2][2] = -std::cos(B0) * std::sin(A0);
    double xyz[3];
    xyz[0] = A[0][0] * AB[0] + A[0][1] * AB[1] + A[0][2] * AB[2];
    xyz[1] = A[1][0] * AB[0] + A[1][1] * AB[1] + A[1][2] * AB[2];
    xyz[2] = A[2][0] * AB[0] + A[2][1] * AB[1] + A[2][2] * AB[2];
    ini_shexiang = (kRad2deg) * (A0);
    mubiao_x = xyz[0];
    mubiao_y = xyz[1];
    mubiao_z = xyz[2];
    //	printf("\n%f\t%f\t%f\t%f\n",mubiao_x,mubiao_y,mubiao_z,ini_shexiang);//ini_shexiang*160/9
}

// ===========================================================================
// 原 slj(double B, double L)（原 Ddjs.cpp 第 2712 行，第 2713~2783 行）
// 功能：收敛角，返回 6000mil 制的结果。
// 前半段（第 2719~2759 行）在原程序里是整段注释掉的，这里同样保留成注释。
// ===========================================================================
double PzDdjs::slj(double B, double L)
{
    /*	double g,r,rh,x1,y1;
        ...（原文件第 2719~2759 行整段注释，内容与 6000mil 版公式等价，未启用）... */
    double g, rh;           // r,,x1,y1
    double l, w, bf, t, c, e, h, q, m;   // ,n,k1,k2,k3,k4,u,v

    rh = 180.0 / 3.1415926;
    l = L - (static_cast<int>(L / 6) * 6 + 3);
    w = (l / rh);

    bf = B;

    t = std::tan(bf / rh);
    c = std::cos(bf / rh);
    // 	e=0.006738525415*c*c;	// BJ54
    e = 0.006739496775479 * c * c;   // CGCS2000

    h = t * t;
    q = 1 + e;
    w = w * c;
    m = w * w;

    g = (t * w * (1 + m * ((q + e) * q / 3 + m * (2 - h) / 15))) * rh;
    //  g=g*16.6666667;//6000mil
    g = g * kMil / 360;   // 17.7777778=6400mil/360°
    return (g);           // mil
}

// ===========================================================================
// 原 beginParameter()：原 4 个 XXXDDbegin 的公共部分（记 ddin、清上一次的 ddiniOut）
// 原程序里 ddin/ddiniOut 是文件级全局量，这里改成成员。
// ===========================================================================
void PzDdjs::beginParameter(const DDIN &ddin)
{
    m_ddin = ddin;
    std::memset(&m_ddiniOut, 0, sizeof(m_ddiniOut));   // 原 DDbegin 里 memset(&ddiniOut,0,...)
}

// ===========================================================================
// 原 DDbegin(DDIN ddin)（原 Ddjs.cpp 第 3848 行，第 3849~4060 行）
// 功能：弹道起始诸元计算（**核心**）—— 坐标校核、XY↔BLH 换算、多目标求平均、
//       发射坐标系 XYZ、基准射向、阵地纬度/高度。
// ===========================================================================
DDiniOut PzDdjs::ddBegin(const DDIN &ddinIn)
{
    // flag=1用XYH计算;=0用BLH计算
    int i;
    double sum_weidu = 0, sum_jingdu = 0, sum_gaodu = 0;
    DDIN ddin = ddinIn;   // 原函数是按值传参
    DDiniOut ddiniOut;
    std::memset(&ddiniOut, 0, sizeof(ddiniOut));   // 初始化结构体

    const bool zh = (pzSysConfig()->lang_flg - 1 == 0);

    if (ddin.flag != 0 && ddin.flag != 1)
    {
        if (zh) {
            fail(QStringLiteral("计算标识ddin.flag只能取0，1"));
        } else {
            fail(QStringLiteral("ddin.flag=0  or ddin.flag=1"));
        }
        return ddiniOut;
    }
    if (ddin.mubiaoNum < 1 || ddin.mubiaoNum > 8)
    {
        if (zh) {
            fail(QStringLiteral("最多打击目标为8个!"));
        } else {
            fail(QStringLiteral("Target_Num[1,8]"));
        }
        return ddiniOut;
    }
    if (ddin.zhendiY < 1000000 || ddin.zhendiY > 60833979)
    {
        if (zh) {
            // 范围
            fail(QStringLiteral("阵地Y坐标超界,[1000000,60833979],非带号部分不大于833979!"));
        } else {
            fail(QStringLiteral("Position_Y error!Y[1000000,60833979]"));   // 范围
        }
        return ddiniOut;
    }
    if (ddin.zhendiX < 0.0 || ddin.zhendiX > 9999999)
    {
        if (zh) {
            fail(QStringLiteral("阵地X坐标超界!范围[0,9999999]"));
        } else {
            fail(QStringLiteral("Position_X error! X[0,9999999]"));   // 范围
        }
        return ddiniOut;
    }
    if (ddin.zhendiH < -200 || ddin.zhendiH > 5000)
    {
        if (zh) {   // 范围
            fail(QStringLiteral("阵地H坐标超界!范围[-200,5000]!"));   // 范围
        } else {
            fail(QStringLiteral("H is over range![-200,5000]"));      // 范围
        }
        return ddiniOut;
    }
    for (i = 0; i < ddin.mubiaoNum; i++)
    {
        QString str;
        if (ddin.mubiaoY[i] < 1000000 || ddin.mubiaoY[i] > 60833979)
        {
            if (zh)   // flag_DDmubiao==0 ||
            {
                str = QStringLiteral("第%1个目标Y坐标超界！Y[1000000,60833979],非带号部分不大于833979")
                          .arg(i + 1);   // 范围
            } else {
                str = QStringLiteral("Target_%1 Y error! Y[1000000,60833979],other data <=833979")
                          .arg(i + 1);   // 范围
            }
            fail(str);
            return ddiniOut;
        }
        if (ddin.mubiaoX[i] < 0.0 || ddin.mubiaoX[i] > 9999999)
        {
            if (zh)   // flag_DDmubiao==0 ||
            {
                str = QStringLiteral("第%1个目标X坐标超界！X[0,9999999]").arg(i + 1);   // 范围
            } else {
                str = QStringLiteral("Target_%1 X error! X[0,9999999]").arg(i + 1);   // 范围
            }
            fail(str);
            return ddiniOut;
        }
        if (ddin.mubiaoH[i] < -200 || ddin.mubiaoH[i] > 5000)
        {
            if (zh)   // flag_DDmubiao==0 ||
            {
                str = QStringLiteral("第%1个目标H坐标超界！H[-200,5000]").arg(i + 1);   // 范围
            } else {
                str = QStringLiteral("Target_%1 H error! H[-200,5000]").arg(i + 1);   // 范围
            }
            fail(str);
            return ddiniOut;
        }
        if (ddin.danNum[i] < 1 || ddin.danNum[i] > 8)
        {
            if (zh) {
                str = QStringLiteral("第%1个目标使用弹数超界！FD220/FD280[1,8]").arg(i + 1);   // 范围
            } else {
                str = QStringLiteral("Target_%1 Rocket_Num error! FD220/FD280[1,8]").arg(i + 1);   // 范围
            }
            fail(str);
            return ddiniOut;
        }
    }
    /*	try
        {
        }
        catch (CException e)
        {
            e.ReportError();
        }*/
    DDiniIn ddiniIn;
    std::memset(&ddiniIn, 0, sizeof(ddiniIn));   // 初始化结构体
    if (ddin.flag == 0)   ////flag=1用XYH计算;=0用BLH计算
    {
        ddiniIn.ini_weidu = ddin.zhendiB;
        ddiniIn.ini_jingdu = ddin.zhendiL;
        ddiniIn.ini_gaodu = ddin.zhendiGao;

        for (i = 0; i < ddin.mubiaoNum; i++)
        {
            ddiniIn.mubiao_weidu = ddin.mubiaoB[i];
            ddiniIn.mubiao_jingdu = ddin.mubiaoL[i];
            ddiniIn.mubiao_gaodu = ddin.mubiaoHGao[i];
            blhToShexiang(ddiniIn, ddiniOut.multi_sx[i], ddiniOut.multi_x[i],
                          ddiniOut.multi_y[i], ddiniOut.multi_z[i]);
            sum_weidu = sum_weidu + ddiniIn.mubiao_weidu;     // 用来求平均目标
            sum_jingdu = sum_jingdu + ddiniIn.mubiao_jingdu;  // 用来求平均目标
            sum_gaodu = sum_gaodu + ddiniIn.mubiao_gaodu;     // 用来求平均目标
        }
    } else
    {
        ddiniIn.ini_X = ddin.zhendiX;
        ddiniIn.ini_Y = ddin.zhendiY;
        ddiniIn.ini_H = ddin.zhendiH;

        // 原 XYtoBL(ddiniIn.ini_X,ddiniIn.ini_Y,ddiniIn.ini_weidu,ddiniIn.ini_jingdu);//注意XY,7,8
        PzCoord::XYtoBL(ddiniIn.ini_X, ddiniIn.ini_Y,
                        &ddiniIn.ini_weidu, &ddiniIn.ini_jingdu);

        ddiniIn.ini_gaodu = ddiniIn.ini_H;

        for (i = 0; i < ddin.mubiaoNum; i++)
        {
            ddiniIn.mubiao_X = ddin.mubiaoX[i];
            ddiniIn.mubiao_Y = ddin.mubiaoY[i];
            ddiniIn.mubiao_H = ddin.mubiaoH[i];
            // 原 XYtoBL(...,ddiniIn.mubiao_weidu,ddiniIn.mubiao_jingdu);//注意XY,7,8,5位
            PzCoord::XYtoBL(ddiniIn.mubiao_X, ddiniIn.mubiao_Y,
                            &ddiniIn.mubiao_weidu, &ddiniIn.mubiao_jingdu);

            ddiniIn.mubiao_gaodu = ddiniIn.mubiao_H;

            sum_weidu = sum_weidu + ddiniIn.mubiao_weidu;     // 用来求平均目标
            sum_jingdu = sum_jingdu + ddiniIn.mubiao_jingdu;  // 用来求平均目标
            sum_gaodu = sum_gaodu + ddiniIn.mubiao_gaodu;     // 用来求平均目标

            blhToShexiang(ddiniIn, ddiniOut.multi_sx[i], ddiniOut.multi_x[i],
                          ddiniOut.multi_y[i], ddiniOut.multi_z[i]);
        }
    }
    // 根据系统所要求，新的处理多目标方法2010-11-22
    if (ddin.mubiaoNum > 1)
    {
        ddiniIn.mubiao_weidu = sum_weidu / ddin.mubiaoNum;
        ddiniIn.mubiao_jingdu = sum_jingdu / ddin.mubiaoNum;
        ddiniIn.mubiao_gaodu = static_cast<int>(sum_gaodu / ddin.mubiaoNum);
        blhToShexiang(ddiniIn, ddiniOut.shexiang, ddiniOut.x, ddiniOut.y, ddiniOut.z);
        double X, Y;
        PzCoord::BLtoXY(ddiniIn.mubiao_weidu, ddiniIn.mubiao_jingdu, &X, &Y);
        ddiniOut.multiX = static_cast<PZLONG>(X + 0.5);   // 处理四舍五入
        /*	if(ddiniIn.mubiao_weidu>0)/////2017-2-17处理南纬度问题 2019-9-25 delete XY都是正数
            {
                ddiniOut.multiY=(long)(Y+0.5);//处理四舍五入
            }
            else
            {
                ddiniOut.multiY=(long)(Y-0.5);//处理四舍五入
            }*/
        ddiniOut.multiY = static_cast<PZLONG>(Y + 0.5);   // 处理四舍五入
        ddiniOut.multiH = ddiniIn.mubiao_gaodu;
    } else
    {
        ddiniOut.shexiang = ddiniOut.multi_sx[0];
        ddiniOut.x = ddiniOut.multi_x[0];
        ddiniOut.y = ddiniOut.multi_y[0];
        ddiniOut.z = ddiniOut.multi_z[0];
        ddiniOut.multiX = ddin.mubiaoX[0];
        ddiniOut.multiY = ddin.mubiaoY[0];
        ddiniOut.multiH = ddin.mubiaoH[0];
    }
    ddiniOut.weidu = ddiniIn.ini_weidu;
    ddiniOut.gaodu = ddiniIn.ini_gaodu;
    return ddiniOut;
}

// ===========================================================================
// 原 DDend(DDIN ddin, DDiniOut ddout)（原 Ddjs.cpp 第 4062 行，第 4063~4152 行）
// 功能：写惯导文件 NN.txt：
//   阵地经度/纬度/高度、初始航向角/俯仰角/滚转角（取自 OutData_zuobiao.txt）、
//   目标经度/纬度/高度、发射系 X/Y/Z，末尾 3 个空行。
// 原程序用 fopen(...,"w+") 且**不检查返回值**（失败会崩）；这里检查并提示。
// ===========================================================================
void PzDdjs::ddEnd(const DDIN &ddinIn, const DDiniOut &ddout)
{
    int i;
    double num[3];
    DDIN ddin = ddinIn;   // 原函数是按值传参

    // 原 fp1=fopen("OutData_zuobiao.txt","r+"); if(fp1==NULL){AfxMessageBox("OutData_zuobiao文件打开失败！");return;}
    {
        QByteArray raw;
        if (!readDataFile("OutData_zuobiao.txt", &raw))
        {
            fail(QStringLiteral("OutData_zuobiao文件打开失败！"));
            return;
        }
        // 原 fscanf(fp1,"%lf%lf%lf",&num[0],&num[1],&num[2]);
        // 射向，射角，0    单位：度   ；即初始航向角，初始俯仰角，初始滚转角
        PzScanner sc(raw);
        num[0] = sc.nextDouble();
        num[1] = sc.nextDouble();
        num[2] = sc.nextDouble();
        if (!sc.ok())
        {
            fail(QStringLiteral("OutData_zuobiao文件打开失败！"));
            return;
        }
    }

    // 原 str.Format(_T("%d%d.txt"),i,j) + UnicodeToChar(str, cFilename, 7) + fopen(cFilename,"w+")
    // 文件名就是 "%d%d.txt"（i、j 各一位，所以原程序的 char cFilename[7] 刚好装得下）。
    if (ddin.flag == 0)
    {
        //	yun(ddin,ddout);
        for (int m = 0; m < ddin.mubiaoNum; m++)
        {
            for (int j = 0; j < ddin.danNum[m]; j++)
            {
                QByteArray out;
                out += QString::asprintf("%6.6lf\n", ddin.zhendiL);   // 阵地经度
                out += QString::asprintf("%6.6lf\n", ddin.zhendiB);   // 阵地纬度
                out += QString::asprintf("%d\n", ddin.zhendiGao);     // 阵地高度

                out += QString::asprintf("%6.3lf\n", num[0]);   // 初始航向角
                out += QString::asprintf("%6.3lf\n", num[1]);   // 初始俯仰角
                out += QString::asprintf("%6.3lf\n", num[2]);   // 初始滚转角=0

                out += QString::asprintf("%6.6lf\n", ddin.mubiaoL[m]);   // 目标经度
                out += QString::asprintf("%6.6lf\n", ddin.mubiaoB[m]);   // 目标纬度
                out += QString::asprintf("%d\n", ddin.mubiaoHGao[m]);    // 目标高度

                out += QString::asprintf("%6.2lf\n", ddout.multi_x[m]);   // 发射系X
                out += QString::asprintf("%6.2lf\n", ddout.multi_y[m]);   // 发射系Y
                out += QString::asprintf("%6.2lf\n", ddout.multi_z[m]);   // 发射系Z
                out += "\n";
                out += "\n";
                out += "\n";

                const QByteArray name = QStringLiteral("%1%2.txt").arg(m).arg(j).toLatin1();
                if (!writeDataFile(name.constData(), out)) {
                    emit statusMessage(QStringLiteral("%1 写入失败").arg(QString::fromLatin1(name)));
                }
            }
        }
    } else   // if(ddin.flag==1)
    {
        PzCoord::XYtoBL(ddin.zhendiX, ddin.zhendiY, &ddin.zhendiB, &ddin.zhendiL);
        ddin.zhendiGao = ddin.zhendiH;
        for (i = 0; i < ddin.mubiaoNum; i++)
        {
            PzCoord::XYtoBL(ddin.mubiaoX[i], ddin.mubiaoY[i],
                            &ddin.mubiaoB[i], &ddin.mubiaoL[i]);
            ddin.mubiaoHGao[i] = ddin.mubiaoH[i];
        }
        //	yun(ddin,ddout);
        for (int m = 0; m < ddin.mubiaoNum; m++)
        {
            for (int j = 0; j < ddin.danNum[m]; j++)
            {
                QByteArray out;
                out += QString::asprintf("%6.6lf\n", ddin.zhendiL);   // 阵地经度
                out += QString::asprintf("%6.6lf\n", ddin.zhendiB);   // 阵地纬度
                out += QString::asprintf("%d\n", ddin.zhendiGao);     // 阵地高度

                out += QString::asprintf("%6.3lf\n", num[0]);   // 初始航向角
                out += QString::asprintf("%6.3lf\n", num[1]);   // 初始俯仰角
                out += QString::asprintf("%6.3lf\n", num[2]);   // 初始滚转角=0

                out += QString::asprintf("%6.6lf\n", ddin.mubiaoL[m]);   // 目标经度
                out += QString::asprintf("%6.6lf\n", ddin.mubiaoB[m]);   // 目标纬度
                out += QString::asprintf("%d\n", ddin.mubiaoHGao[m]);    // 目标高度

                out += QString::asprintf("%6.2lf\n", ddout.multi_x[m]);   // 发射系X
                out += QString::asprintf("%6.2lf\n", ddout.multi_y[m]);   // 发射系Y
                out += QString::asprintf("%6.2lf\n", ddout.multi_z[m]);   // 发射系Z
                out += "\n";
                out += "\n";
                out += "\n";

                const QByteArray name = QStringLiteral("%1%2.txt").arg(m).arg(j).toLatin1();
                if (!writeDataFile(name.constData(), out)) {
                    emit statusMessage(QStringLiteral("%1 写入失败").arg(QString::fromLatin1(name)));
                }
            }
        }
    }
    emit resultsReady();
}
