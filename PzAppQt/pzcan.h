#ifndef PZCAN_H
#define PZCAN_H

// ============================================================================
// 原工程 CAN 通信接口移植（YchjCanDef.h + YchjAppDll.h）
//
// 原工程用的是广州远火（YCHJ）的 USB-CAN2 适配器，调用方式分两层：
//   1) YchjCanApp.dll 导出的 YCHJ_* 函数（见 YchjAppDll.h）；
//   2) 上层调 YCHJ_SendString(4, 0, pSend)，设备类型 4 = USBcan2，设备索引 0。
// 接收方向不是回调，而是由 DLL 向“注册过的窗口”PostMessage：
//   YCHJ_RegAddress(hWnd, CAN通道, 单体编号, AccMode, AccMask) 先注册，
//   之后收到帧时 DLL 给该窗口发 WM_CANRECE_MESSAGE(WM_USER+9999)，
//   wParam = 指向 YCHJ_APP_OBJ 数组的指针，lParam = 数组元素个数。
//   原程序 CPzAppDlgDlg::OnCanMsg 里就是
//       memcpy(&pBjmStu, (void*)wp, lp*sizeof(YCHJ_APP_OBJ));
//   只取第一帧。
//
// Qt 版的处理：
//   * 结构体、宏、函数签名与 VC6 工程**逐字一致**，这样原来写着
//     YCHJ_SendString(4,0,pSend) 的代码可以原样搬过来；
//   * 因为本工程要用 Qt（多平台、可能 64 位），不直接链接 YchjCanApp.lib，
//     而是运行期用 QLibrary 加载 YchjCanApp.dll（见 pzcan.cpp）；
//   * Windows 下内部创建一个隐藏的消息窗口来收 WM_CANRECE_MESSAGE，
//     再转成 Qt 信号 frameReceived()；
//   * Linux 下没有该库，open() 直接返回失败，接口保留（将来换 SocketCAN 时
//     只改 pzcan.cpp 里的实现，界面和上层逻辑不用动）。
//
// ⚠️ 重要限制（实测确认）：
//   本工程自带的三方库都是 **32 位**：
//       YchjCanApp.dll / YchjCanBjm.dll / ControlCAN.dll / WinIo.dll  → PE32 (x86)
//   而当前 Qt 工具链是 **64 位**（mingw73_64）。64 位进程无法加载 32 位 DLL，
//   所以在本机这套 kit 下 CAN 一定加载失败（open() 会给出明确提示）。
//   要让 CAN 真正可用，需满足其一：
//     a) 换 32 位 Qt 工具链（Qt 5.12.12 mingw73_32）重新构建本工程；
//     b) 向厂家索取 64 位版 YchjCanApp.dll；
//     c) 单独跑一个 32 位的小进程持有 CAN 库，用本地 socket/管道与 Qt 程序通信。
// ============================================================================

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVector>

#include <QtGlobal>

// ---------------------------------------------------------------- 原 YchjCanDef.h
// 下面这一段与原头文件逐字对应（只把 Windows 专有类型映射到 Qt 的固定宽度类型），
// 数值和结构体布局必须保持一致，否则与 DLL 的二进制接口对不上。
#define WM_CANRECE_MESSAGE  (0x0400 + 9999)   // 原 WM_USER+9999
#define WM_CANERROR_MESSAGE (0x0400 + 9998)   // 原 WM_USER+9998

#define PZ_CAN_MAXLEN 9600                    // 原 MAXLEN

// 接口卡类型定义（原文件第 8~34 行）
#define VCI_PCI5121     1
#define VCI_PCI9810     2
#define VCI_USBCAN1     3
#define VCI_USBCAN2     4     // ★ 本工程用的就是它
#define VCI_USBCAN2A    4
#define VCI_PCI9820     5
#define VCI_CAN232      6
#define VCI_PCI5110     7
#define VCI_CANLITE     8
#define VCI_ISA9620     9
#define VCI_ISA5420     10
#define VCI_PC104CAN    11
#define VCI_CANETUDP    12
#define VCI_CANETE      12
#define VCI_DNP9810     13
#define VCI_PCI9840     14
#define VCI_PC104CAN2   15
#define VCI_PCI9820I    16
#define VCI_CANETTCP    17
#define VCI_PEC9920     18
#define VCI_PCIE_9220   18
#define VCI_PCI5010U    19
#define VCI_USBCAN_E_U  20
#define VCI_USBCAN_2E_U 21
#define VCI_PCI5020U    22
#define VCI_EG20T_CAN   23
#define VCI_PCIE9221    24

// CAN 错误码（原文件第 36~51 行）
#define ERR_CAN_OVERFLOW      0x0001   // CAN 控制器内部 FIFO 溢出
#define ERR_CAN_ERRALARM      0x0002
#define ERR_CAN_PASSIVE       0x0004
#define ERR_CAN_LOSE          0x0008
#define ERR_CAN_BUSERR        0x0010
#define ERR_CAN_BUSOFF        0x0020
#define ERR_DEVICEOPENED      0x0100
#define ERR_DEVICEOPEN        0x0200
#define ERR_DEVICENOTOPEN     0x0400
#define ERR_BUFFEROVERFLOW    0x0800
#define ERR_DEVICENOTEXIST    0x1000
#define ERR_LOADKERNELDLL     0x2000
#define ERR_CMDFAILED         0x4000
#define ERR_BUFFERCREATE     0x8000

#define STATUS_OK   1
#define STATUS_ERR  0

// 1. 接口卡信息（原 _VCI_BOARD_INFO）
typedef struct _VCI_BOARD_INFO
{
    quint16 hw_Version;
    quint16 fw_Version;
    quint16 dr_Version;
    quint16 in_Version;
    quint16 irq_Num;
    quint8  can_Num;
    char    str_Serial_Num[20];
    char    str_hw_Type[40];
    quint16 Reserved[4];
} VCI_BOARD_INFO;

// 2. CAN 信息帧（原 _VCI_CAN_OBJ）
typedef struct _VCI_CAN_OBJ
{
    quint32 ID;
    quint32 TimeStamp;
    quint8  TimeFlag;
    quint8  SendType;
    quint8  RemoteFlag;   // 是否是远程帧
    quint8  ExternFlag;   // 是否是扩展帧
    quint8  DataLen;
    quint8  Data[8];
    quint8  Reserved[3];
} VCI_CAN_OBJ;

// 3. CAN 控制器状态（原 _VCI_CAN_STATUS）
typedef struct _VCI_CAN_STATUS
{
    quint8  ErrInterrupt;
    quint8  regMode;
    quint8  regStatus;
    quint8  regALCapture;
    quint8  regECCapture;
    quint8  regEWLimit;
    quint8  regRECounter;
    quint8  regTECounter;
    quint32 Reserved;
} VCI_CAN_STATUS;

// 4. 错误信息（原 _VCI_ERR_INFO）
typedef struct _VCI_ERR_INFO
{
    quint32 ErrCode;
    quint8  Passive_ErrData[3];
    quint8  ArLost_ErrData;
} VCI_ERR_INFO;

// 5. 初始化 CAN（原 _VCI_INIT_CONFIG）
typedef struct _VCI_INIT_CONFIG
{
    quint32 AccCode;
    quint32 AccMask;
    quint32 Reserved;
    quint8  Filter;
    quint8  Timing0;
    quint8  Timing1;
    quint8  Mode;
} VCI_INIT_CONFIG;

// 6. 传输控制层（原 _YCHJ_APP_OBJ）—— 这是本工程真正用的“一帧”结构。
//    Data 长度按 MAXLEN=9600 开，与 DLL 的内存布局必须一致。
typedef struct _YCHJ_APP_OBJ
{
    quint32 CANInd;              // CAN 端口序号：0-自动判断 1-第1路 2-第2路
    quint8  Level;               // 优先级
    quint8  Source;              // 源设备
    quint8  Aim[8];              // 目的设备（按下标对应：Aim[2]=火控机, Aim[3]=地面发控, Aim[4]=惯导, Aim[5]=GNSS…）
    quint32 DataLen;             // 数据长度
    quint8  Data[PZ_CAN_MAXLEN]; // 数据
} YCHJ_APP_OBJ;

// 7. 远火初始化 CAN（原 _YCHJ_INIT_CONFIG，与 VCI_INIT_CONFIG 同布局）
typedef struct _YCHJ_INIT_CONFIG
{
    quint32 AccCode;
    quint32 AccMask;
    quint32 Reserved;
    quint8  Filter;
    quint8  Timing0;
    quint8  Timing1;
    quint8  Mode;
} YCHJ_INIT_CONFIG;

// ---------------------------------------------------------------- Qt 封装
//
// 用法（与原程序的调用顺序一一对应）：
//     PzCan &can = PzCan::instance();
//     if (can.open()) { ... }                 // 对应 OpenCanPort()
//     YCHJ_APP_OBJ obj; memset(...); ...;     // 组帧，字段含义见各处注释
//     can.send(obj);                          // 对应 YCHJ_SendString(4,0,obj)
//
// 接收：connect(&can, &PzCan::frameReceived, ...) 拿到一帧 YCHJ_APP_OBJ。
class PzCan : public QObject
{
    Q_OBJECT

public:
    static PzCan &instance();
    ~PzCan() override;

    // 库是否可用（YchjCanApp.dll 是否加载成功）。
    // 不可用时 open() 会返回 false，并通过 lastError() 给出原因。
    bool isAvailable() const;
    // 最近一次失败的原因（中文），供界面提示
    QString lastError() const;

    // 对应原 CPzAppDlgDlg::OpenCanPort()（PzAppDlgDlg.cpp 第 1112 行）：
    //   YCHJ_RegAddress(this,0,0,…) / YCHJ_RegAddress(this,1,0,…)
    //   YCHJ_OpenCan(4,0,0)
    //   第 0 路：YCHJ_InitCan(4,0,0,Filter=1,Timing0=0x00,Timing1=0x1C,Mode=0) + StartCan
    //   第 1 路：同上，CANInd=1
    // 参数默认值就是原程序写死的 4（USBcan2）/ 0。
    bool open(quint32 deviceType = VCI_USBCAN2, quint32 deviceIndex = 0);
    // 对应原 YCHJ_CloseCan(4, 0)（MenuDlg::OnExit 里退出前调用）
    void close();
    bool isOpen() const { return m_open; }

    // 对应原 YCHJ_SendString(4, 0, pSend)：返回值 1 表示成功。
    // 原程序所有的“发命令”都走它（自检 0x30/0xA9F0/0xA0/0x4000…、取药温 0x47、
    // 取 GNSS 坐标 0xA9F8、惯导命令 0xA0~0xA6、发送诸元/装定数据等）。
    bool send(const YCHJ_APP_OBJ &obj);
    // 便捷版：按原程序的写法组装 Aim/Data 后发送。
    //   aimIndex：目的设备下标（2 火控机 / 3 地面发控 / 4 惯导 / 5 GNSS），-1 表示不设
    //   data    ：数据段
    bool sendFrame(int aimIndex, const QByteArray &data, quint8 level = 0, quint8 source = 0);

    // 对应原 YCHJ_InitCan / YCHJ_StartCan / YCHJ_ResetCan（一般由 open() 内部调用）
    bool initChannel(quint32 canIndex, const YCHJ_INIT_CONFIG &cfg);
    bool startChannel(quint32 canIndex);
    bool resetChannel(quint32 canIndex);

signals:
    // 收到一帧（对应原 WM_CANRECE_MESSAGE → CPzAppDlgDlg::OnCanMsg）
    void frameReceived(const YCHJ_APP_OBJ &frame);
    // 库/设备错误、加载失败等需要提示给用户的信息
    void errorText(const QString &text);

private:
    PzCan();
    PzCan(const PzCan &) = delete;
    PzCan &operator=(const PzCan &) = delete;

    bool loadLibrary();
    void unloadLibrary();

    struct Impl;          // 平台相关的实现细节（Windows 隐藏消息窗口 / 函数指针）
    Impl *d;
    bool m_open;
    QString m_lastError;
    // 原程序的设备类型/索引是写死的 4/0（USBcan2 第 0 台），open() 时可覆盖
    quint32 m_deviceType = VCI_USBCAN2;
    quint32 m_deviceIndex = 0;
};

#endif // PZCAN_H
