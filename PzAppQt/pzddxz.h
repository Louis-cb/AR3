#ifndef PZDDXZ_H
#define PZDDXZ_H

#include <QObject>
#include <QString>

#include "pztypes.h"

// ============================================================================
// 本文件对应原 Ddxz.h（40 行）/ Ddxz.cpp（1828 行）：CDdxz 弹道射角修正类。
//
// 原程序的用法是“用完就删”的临时对象（Ddjs.cpp 第 3379~3381 行）：
//     dandxz = new CDdxz();                        ///弹道射角修正20101203
//     ddin = dandxz->GetSharedData(zdflagin);
//     delete dandxz;                               //2016-8-5
// 所以这里同样做成**可 new 的普通类**（不是单例）。唯一的结构性改动是基类：
// 原 CDdxz 是纯 C++ 类，靠 AfxMessageBox / FindWindow+SendMessage 跟界面打交道；
// Qt 版没有窗口对象，按任务的建议改为继承 QObject，把“提示/消息”改成信号：
//     statusMessage()   ← 原 AfxMessageBox(...)                  → 接 Ddjs::statusMessage
//     gunInfoMessage()  ← 原 FindWindow("GunInfoDlg")
//                          + SendMessage(WM_GUNINFO,16,1)         → 接 GunInfo::onGunInfoMsg
// 调用方（Ddjs）自己 connect 到这两个信号即可。
//
// 19 个接口（18 个方法 + 构造函数，Ddxz.h 第 16~36 行的原文顺序）的**名字、参数顺序、
// 返回类型与原 Ddxz.h 完全一致**，只按本工程统一规则
// 把原 `long` 换成 PZLONG（=int32_t）：原工程是 VC6/Win32，long 恒为 32 位；而
// Linux x86-64 / MinGW64 的 long 是 64 位，不换会让 `(long)Y/1000000` 取带号、
// `+10000000` 换半球偏移这些量算出不同结果（见 pztypes.h 顶部第 3 条说明）。
// 三个用到 long* 的方法（BRC3DdInit / BRC4DdInit / LLtoUTM）因此是 PZLONG*，
// 调用方必须传 PZLONG 变量（Ddjs 里 m_zhendiX/m_zhendiY 目前是 double 占位，
// 将来接 BRC3/BRC4 弹道时要换成 PZLONG，不然指针类型对不上）。
//
// 与原 Ddxz.cpp 第 11~17 行的文件级全局量：bre3iniout / brc3iniout / brc4iniout /
// ddcs / gv_be / bre3slj 在原程序里是**文件级全局量，不是 CDdxz 的成员**，所以
// new/delete 多次也不会丢。Qt 版保留成 pzddxz.cpp 里的文件级静态量，语义完全一致
// （尤其 bre3slj：在 BRE3DdInit 里算出，后面的 SendGdFile / MakeGdFile 还要用它，
// 而 Ddjs 每次调用都是 new 一个新的 CDdxz）。
//
// 弹道库（原 DDbeginDll.dll 导出的 DDbegin/DDend）：
// 原 Ddxz.cpp 本身**没有**调用 DDbegin/DDend（那两个调用在 Ddjs::DDbegin/DDend 里，
// 属于弹道解算模块），因此本文件没有“库未接入”的分支要处理；按任务要求仍然把唯一
// 入口集中放在下面 pzddlib 命名空间里，将来 Ddxz() 真正实现或别处要用时只改这里。
// ============================================================================

namespace pzddlib {

// ---------------------------------------------------------------------------
// 弹道库 DDbeginDll.dll 的**唯一**隔离入口（原工程 DDbeginDll.h 第 80/81 行）：
//     extern "C" __declspec(dllexport) DDiniOut DDbegin(DDIN ddin);
//     extern "C" __declspec(dllexport) void     DDend(DDIN ddin, DDiniOut ddout);
//
// 原调用点的写法（Ddjs::DDbegin / Ddjs::DDend 里）：
//     DDiniOut out = DDbegin(ddin);          // DDbeginDll.dll，尚未提供 Linux/64 位版本
//     DDend(ddin, ddiniOut);
//
// 现在没有 Linux / 64 位版本的库，所以：
//   * 这两个函数是**运行期唯一入口**，库到位后只改 pzddxz.cpp 里这两个函数体
//     （把 QLibrary 加载/导出名解析写进去，或者直接改成对 .so/.dll 的调用）；
//   * 调用点按“返回 false（失败）就 emit statusMessage("弹道库未接入") 并 return”处理；
//   * 不要在别处直接写 DDbegin(...) / DDend(...)。
// ---------------------------------------------------------------------------
bool callDDbegin(const DDIN &in, DDiniOut *out);              // 对应原 DDbegin(ddin)
void callDDend(const DDIN &in, const DDiniOut &iniout);       // 对应原 DDend(ddin, ddiniOut)

} // namespace pzddlib

// 对应原 class CDdxz（Ddxz.h 第 13~38 行）。方法声明顺序与原头文件一致。
class PzDdxz : public QObject
{
    Q_OBJECT

public:
    // 原 CDdxz::CDdxz()（原 Ddxz.cpp 第 31 行）：空实现。
    // 多了 QObject 的 parent 参数，只是为了 Qt 的对象树惯例，语义不变。
    explicit PzDdxz(QObject *parent = nullptr);
    // 原 CDdxz::~CDdxz()（原 Ddxz.cpp 第 34 行）：空实现。
    ~PzDdxz() override;

    // 原 Ddxz.h 第 16~35 行声明的 19 项（18 个方法 + 构造函数），名字/参数顺序保持不变。
    double slj(double B, double L);                                     // 收敛角（6000mil 制）
    void SendDzDs(int danzhong, int danshu);                            // 发送弹种弹数（0x17）
    double xz(int l, int n, double f);                                  // 火箭炮弹性变形修正
    void Ddxz();                                                        // 对弹道进行变位变形修正计算
    double gf_sjbw(int n, double f);                                    // 射击变位修正
    void SendDpData(float bc, float fw);                                // 发送调炮数据（0x16）
    DDiniOut BRE3DdInit(DDIN bre3in);                                   // BRE3 弹道数据赋值
    DDiniOut BRC3DdInit(DDIN brc3in, PZLONG *zdx, PZLONG *zdy);         // BRC3 弹道数据赋值
    DDiniOut BRC4DdInit(DDIN brc4in, PZLONG *zdx, PZLONG *zdy);         // BRC4 弹道数据赋值
    void LLtoUTM(double Lat, double Long, double LL0,
                 PZLONG *UTMNorthing, PZLONG *UTMEasting);              // 经纬度 → XY（用于跨带计算）
    void sljjs(double x, double y, double *weidu, double *slj2);        // 收敛角（另一套公式）
    void SendFkFile();                                                  // BRE3 发送飞控文件（weather.txt + v.txt）
    void SendGdFile(DDIN bre3in, double ddshexiang, double gddxj);       // BRE3 发送惯导文件
    void MakeGdFile(DDIN bre3in, double ddshexiang, double gddxj);       // BRE3 生成惯导文件（gd%d%d.txt）
    DDIN GetSharedData(int zdflagin);                                   // 自动获取数据（阵地/目标/弹数）
    int by84(PZLONG X1, PZLONG Y1, PZLONG X2, PZLONG Y2);               // 跨带换算，结果放 gv_be[4]
    void SendBRC3Cs(float csk1, float csk2, float csfai, float cst);    // BRC3 发送 0x24~0x27
    void SendBRC4Cs(float csk1, float csk2, float csfai, float cst);    // BRC4 发送 0x24~0x27

signals:
    // 原程序里所有 AfxMessageBox(_T("...")) / AfxMessageBox(CString)：
    //   "send data error!"、"send v.txt error!"、"send bre3_gd data error!"、
    //   "无GNSS获取的阵地数据"、"无报文数据!"、"惯导定向角…" 等等。
    // Qt 版没有窗口对象，统一交给调用方（Ddjs）显示到提示栏。
    void statusMessage(const QString &text);

    // 原 SendDpData() 末尾的
    //     hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));
    //     if(hWnd!=NULL) { pWnd = CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GUNINFO, 16, 1); }
    // 即“通知火炮信息界面刷新装定方位/表尺”。Qt 版用信号代替窗口消息，
    // 接 GunInfo::onGunInfoMsg(wParam, lParam) 即可（本处 wParam=16、lParam=1）。
    void gunInfoMessage(int wParam, int lParam);

private:
    Q_DISABLE_COPY(PzDdxz)
};

#endif // PZDDXZ_H
