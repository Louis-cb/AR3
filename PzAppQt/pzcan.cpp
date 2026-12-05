#include "pzcan.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include "pzpaths.h"

#include <QLibrary>
#include <QStringList>

#include <cstring>

#ifdef Q_OS_WIN
#  include <windows.h>
#  define PZ_WIN 1
#else
#  define PZ_WIN 0
#endif

// ============================================================================
// 实现说明
//
// 原工程是 VC6 编译、直接 #pragma comment(lib,"YchjCanApp.lib") 静态链接导入库，
// 调用 YCHJ_* 导出函数。Qt 版要考虑：
//   * 换编译器（MinGW/MSVC）、换位数（32/64）、换平台（Linux）都可能连不上库；
//   * 库文件可能根本没随程序发布。
// 因此改成**运行期加载**：用 QLibrary 打开 YchjCanApp.dll，再按名字取函数指针。
// 这样：
//   * 库不存在 → open() 返回 false 并给出明确原因，程序其它功能照常运行；
//   * 库存在但位数不合 → 给出“32 位库 / 64 位程序”的明确提示；
//   * 将来有 64 位库或 Linux 版 → 只改本文件，pzcan.h 的接口和上层代码都不用动。
//
// 导出名说明（Windows x86 的 __stdcall 修饰）：
//   头文件 YchjAppDll.h 里没有 extern "C"，DLL 里的导出名很可能是修饰过的
//   `_YCHJ_OpenCan@12` 这种形式；也可能厂家用了 .def 导出未修饰名。
//   所以这里两种名字都试一遍（见 kNames）。
// ============================================================================

namespace {

// 各导出函数的候选名字：未修饰名 + x86 __stdcall 修饰名
struct FuncNames
{
    const char *plain;
    const char *decorated;
};

const FuncNames kRegAddress   = { "YCHJ_RegAddress",   "_YCHJ_RegAddress@20"   };
const FuncNames kOpenCan      = { "YCHJ_OpenCan",      "_YCHJ_OpenCan@12"      };
const FuncNames kCloseCan     = { "YCHJ_CloseCan",     "_YCHJ_CloseCan@8"      };
const FuncNames kInitCan      = { "YCHJ_InitCan",      "_YCHJ_InitCan@16"      };
const FuncNames kStartCan     = { "YCHJ_StartCan",     "_YCHJ_StartCan@12"     };
const FuncNames kResetCan     = { "YCHJ_ResetCan",     "_YCHJ_ResetCan@12"     };
const FuncNames kSendString   = { "YCHJ_SendString",   "_YCHJ_SendString@12"   };
const FuncNames kReadCanStatus= { "YCHJ_ReadCanStatus", "_YCHJ_ReadCanStatus@16" };

#ifdef PZ_WIN
// 函数指针类型：与 YchjAppDll.h 的声明一一对应。
// 注意 ULONG& 在 ABI 上就是指针，所以用 ULONG* 。
typedef void  (__stdcall *PFN_RegAddress)(void *pWnd, DWORD canInd, DWORD addressInd,
                                          ULONG *accMode, ULONG *accMask);
typedef DWORD (__stdcall *PFN_OpenCan)(DWORD deviceType, DWORD deviceInd, DWORD reserved);
typedef DWORD (__stdcall *PFN_CloseCan)(DWORD deviceType, DWORD deviceInd);
typedef DWORD (__stdcall *PFN_InitCan)(DWORD deviceType, DWORD deviceInd, DWORD canInd,
                                       YCHJ_INIT_CONFIG *initConfig);
typedef DWORD (__stdcall *PFN_StartCan)(DWORD deviceType, DWORD deviceInd, DWORD canInd);
typedef DWORD (__stdcall *PFN_ResetCan)(DWORD deviceType, DWORD deviceInd, DWORD canInd);
typedef ULONG (__stdcall *PFN_SendString)(DWORD deviceType, DWORD deviceInd,
                                          const YCHJ_APP_OBJ *send);
typedef DWORD (__stdcall *PFN_ReadCanStatus)(DWORD deviceType, DWORD deviceInd, DWORD canInd,
                                             VCI_CAN_STATUS *canStatus);

// 接收消息的转发器：DLL 向隐藏窗口 PostMessage(WM_CANRECE_MESSAGE, 帧数组指针, 个数)
class PzCanNativeFilter : public QAbstractNativeEventFilter
{
public:
    PzCan *owner = nullptr;
    HWND hwnd = nullptr;

    bool nativeEventFilter(const QByteArray &eventType, void *message, long *result) override
    {
        Q_UNUSED(eventType)
        Q_UNUSED(result)
        MSG *msg = static_cast<MSG *>(message);
        if ((msg == nullptr) || (msg->message != WM_CANRECE_MESSAGE)) {
            return false;
        }
        if ((hwnd != nullptr) && (msg->hwnd != hwnd)) {
            return false;
        }
        // 原 CPzAppDlgDlg::OnCanMsg() 的取数方式：
        //   memcpy(&pBjmStu, (void*)wp, lp*sizeof(YCHJ_APP_OBJ));   // 只取第一帧
        const int count = static_cast<int>(msg->lParam);
        if ((count > 0) && (msg->wParam != 0) && (owner != nullptr)) {
            const YCHJ_APP_OBJ *first =
                reinterpret_cast<const YCHJ_APP_OBJ *>(msg->wParam);
            emit owner->frameReceived(*first);
        }
        // 原程序没有把消息继续往下传，这里同样“吃掉”
        return true;
    }
};
#endif // PZ_WIN

// 读取 PE 头判断 DLL 位数，用于把“加载失败”翻译成人能看懂的原因
QString peArchitectureText(const QString &path)
{
    QFileInfo fi(path);
    if (!fi.exists()) {
        return QStringLiteral("文件不存在");
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return QStringLiteral("无法读取");
    }
    const QByteArray head = f.read(0x400);
    f.close();
    if (head.size() < 0x40 || head.at(0) != 'M' || head.at(1) != 'Z') {
        return QStringLiteral("不是有效的 PE 文件");
    }
    const quint32 peOffset = static_cast<quint32>(
        static_cast<quint8>(head.at(0x3C)) | (static_cast<quint8>(head.at(0x3D)) << 8)
        | (static_cast<quint8>(head.at(0x3E)) << 16) | (static_cast<quint8>(head.at(0x3F)) << 24));
    if (peOffset + 6 >= static_cast<quint32>(head.size())) {
        return QStringLiteral("PE 头越界");
    }
    const quint16 machine = static_cast<quint16>(
        static_cast<quint8>(head.at(peOffset + 4))
        | (static_cast<quint8>(head.at(peOffset + 5)) << 8));
    switch (machine) {
    case 0x014c: return QStringLiteral("32 位 (x86)");
    case 0x8664: return QStringLiteral("64 位 (x64)");
    case 0x01c0: return QStringLiteral("ARM");
    case 0xaa64: return QStringLiteral("ARM64");
    default:     return QStringLiteral("未知架构 (0x%1)").arg(machine, 4, 16, QLatin1Char('0'));
    }
}

} // namespace

// -------------------------------------------------------------------------- Impl
struct PzCan::Impl
{
    QLibrary lib;
    QString libPath;
#ifdef PZ_WIN
    PFN_RegAddress    regAddress = nullptr;
    PFN_OpenCan       openCan = nullptr;
    PFN_CloseCan      closeCan = nullptr;
    PFN_InitCan       initCan = nullptr;
    PFN_StartCan      startCan = nullptr;
    PFN_ResetCan      resetCan = nullptr;
    PFN_SendString    sendString = nullptr;
    PFN_ReadCanStatus readCanStatus = nullptr;

    HWND msgWnd = nullptr;
    PzCanNativeFilter *filter = nullptr;
#endif
};

// -------------------------------------------------------------------------- 单例
PzCan &PzCan::instance()
{
    static PzCan can;
    return can;
}

PzCan::PzCan()
    : d(new Impl)
    , m_open(false)
{
}

PzCan::~PzCan()
{
    close();
    unloadLibrary();
    delete d;
}

bool PzCan::isAvailable() const
{
    return d->lib.isLoaded();
}

QString PzCan::lastError() const
{
    return m_lastError;
}

// 按候选名解析一个导出函数；两种名字都失败时返回 nullptr
template <typename T>
static T resolveOne(QLibrary &lib, const FuncNames &names)
{
    T fn = reinterpret_cast<T>(lib.resolve(names.plain));
    if (fn == nullptr) {
        fn = reinterpret_cast<T>(lib.resolve(names.decorated));
    }
    return fn;
}

bool PzCan::loadLibrary()
{
    if (d->lib.isLoaded()) {
        return true;
    }

    // 查找顺序：exe 同级 → exe 同级 bin → 源码/数据目录 → 原工程根目录
    QStringList candidates;
    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << appDir + QStringLiteral("/YchjCanApp.dll")
               << appDir + QStringLiteral("/bin/YchjCanApp.dll")
               << QDir::currentPath() + QStringLiteral("/YchjCanApp.dll")
               // 数据目录里也放了一份（原工程把 DLL 放在 exe 同级，Qt 版把数据/依赖统一放 data）
               << pzDataDir() + QStringLiteral("/YchjCanApp.dll")
               << pzDataDir() + QStringLiteral("/AR3hh/YchjCanApp.dll");
    // 原工程根目录（本工程由 PzAppDlg 移植而来，库就放在那里）
    QDir up(appDir);
    for (int i = 0; i < 6; ++i) {
        if (!up.cdUp()) {
            break;
        }
        candidates << up.absolutePath() + QStringLiteral("/YchjCanApp.dll");
    }

    QString tried;
    for (const QString &path : candidates) {
        if (!QFileInfo::exists(path)) {
            continue;
        }
        tried = path;
        d->lib.setFileName(path);
        if (d->lib.load()) {
            d->libPath = path;
            break;
        }
        const QString cap = d->lib.errorString();
        m_lastError = QStringLiteral("加载 %1 失败：%2").arg(path, cap);
        if (PZ_WIN) {
            // 最常见的两种原因：位数不匹配、缺 VC 运行库
            const QString arch = peArchitectureText(path);
            const QString self = QStringLiteral("%1 位").arg(sizeof(void *) * 8);
            if (!arch.contains(QStringLiteral("位")) || !arch.contains(self.left(2))) {
                m_lastError += QStringLiteral("\n该库是 %1，当前程序是 %2，位数不一致（64 位进程不能加载 32 位 DLL）")
                                   .arg(arch, self);
            }
        }
        d->lib.unload();
    }

    if (!d->lib.isLoaded()) {
        if (tried.isEmpty()) {
            m_lastError = QStringLiteral("找不到 YchjCanApp.dll（已查找 exe 同级目录与上级目录）");
        } else if (m_lastError.isEmpty()) {
            m_lastError = QStringLiteral("加载 %1 失败").arg(tried);
        }
        return false;
    }

#ifdef PZ_WIN
    d->regAddress    = resolveOne<PFN_RegAddress>(d->lib, kRegAddress);
    d->openCan       = resolveOne<PFN_OpenCan>(d->lib, kOpenCan);
    d->closeCan      = resolveOne<PFN_CloseCan>(d->lib, kCloseCan);
    d->initCan       = resolveOne<PFN_InitCan>(d->lib, kInitCan);
    d->startCan      = resolveOne<PFN_StartCan>(d->lib, kStartCan);
    d->resetCan      = resolveOne<PFN_ResetCan>(d->lib, kResetCan);
    d->sendString    = resolveOne<PFN_SendString>(d->lib, kSendString);
    d->readCanStatus = resolveOne<PFN_ReadCanStatus>(d->lib, kReadCanStatus);

    if ((d->openCan == nullptr) || (d->sendString == nullptr)) {
        m_lastError = QStringLiteral("YchjCanApp.dll 已加载，但找不到 YCHJ_OpenCan / YCHJ_SendString 导出函数"
                                     "（导出名未修饰或修饰形式不匹配）");
        return false;
    }

    // 创建隐藏消息窗口，用来接收 DLL 投递的 WM_CANRECE_MESSAGE。
    // 原程序是直接把接收窗口（CPzAppDlgDlg）的 CWnd* 传给 YCHJ_RegAddress。
    d->msgWnd = ::CreateWindowExW(0, L"STATIC", L"PzCanMsgWnd", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (d->msgWnd == nullptr) {
        m_lastError = QStringLiteral("创建 CAN 接收消息窗口失败（GetLastError=%1）")
                          .arg(::GetLastError());
        return false;
    }
    d->filter = new PzCanNativeFilter;
    d->filter->owner = this;
    d->filter->hwnd = d->msgWnd;
    QCoreApplication::instance()->installNativeEventFilter(d->filter);
#endif

    return true;
}

void PzCan::unloadLibrary()
{
#ifdef PZ_WIN
    if (d->filter != nullptr) {
        if (QCoreApplication::instance() != nullptr) {
            QCoreApplication::instance()->removeNativeEventFilter(d->filter);
        }
        delete d->filter;
        d->filter = nullptr;
    }
    if (d->msgWnd != nullptr) {
        ::DestroyWindow(d->msgWnd);
        d->msgWnd = nullptr;
    }
#endif
    if (d->lib.isLoaded()) {
        d->lib.unload();
    }
}

// -------------------------------------------------------------------------- 打开/关闭
bool PzCan::open(quint32 deviceType, quint32 deviceIndex)
{
    if (m_open) {
        return true;
    }
    if (!loadLibrary()) {
        emit errorText(m_lastError);
        return false;
    }

#if PZ_WIN
    // ---- 以下流程与原 CPzAppDlgDlg::OpenCanPort()（PzAppDlgDlg.cpp 第 1112 行）逐行对应 ----
    // 1) 注册编解码地址（原 AccModeCan0/AccMaskCan0/AccModeCan1/AccMaskCan1 都是局部 0）
    ULONG accModeCan0 = 0;
    ULONG accMaskCan0 = 0;
    ULONG accModeCan1 = 0;
    ULONG accMaskCan1 = 0;
    if (d->regAddress != nullptr) {
        d->regAddress(reinterpret_cast<void *>(d->msgWnd), 0, 0, &accModeCan0, &accMaskCan0);
        d->regAddress(reinterpret_cast<void *>(d->msgWnd), 1, 0, &accModeCan1, &accMaskCan1);
    }

    // 2) 打开设备：设备类型 4 = USBcan2，索引 0
    if (d->openCan(deviceType, deviceIndex, 0) == 0) {
        m_lastError = QStringLiteral("打开CAN设备失败");
        emit errorText(m_lastError);
        return false;
    }

    // 3) 初始化并启动两路 CAN：Filter=1、Timing0=0x00、Timing1=0x1C（=125kbps）、Mode=0
    for (quint32 ch = 0; ch < 2; ++ch) {
        YCHJ_INIT_CONFIG cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.AccCode = (ch == 0) ? accModeCan0 : accModeCan1;
        cfg.AccMask = (ch == 0) ? accMaskCan0 : accMaskCan1;
        cfg.Filter = 1;
        cfg.Timing0 = 0x00;
        cfg.Timing1 = 0x1C;
        cfg.Mode = 0;
        if (d->initCan(deviceType, deviceIndex, ch, &cfg) == 0) {
            m_lastError = (ch == 0) ? QStringLiteral("初始化第0路CAN失败")
                                    : QStringLiteral("初始化第1路CAN失败");
            emit errorText(m_lastError);
            d->closeCan(deviceType, deviceIndex);
            return false;
        }
        if (d->startCan(deviceType, deviceIndex, ch) == 0) {
            m_lastError = (ch == 0) ? QStringLiteral("启动第0路CAN失败")
                                    : QStringLiteral("启动第1路CAN失败");
            emit errorText(m_lastError);
            d->closeCan(deviceType, deviceIndex);
            return false;
        }
    }

    m_deviceType = deviceType;
    m_deviceIndex = deviceIndex;
    m_open = true;
    m_lastError.clear();
    return true;
#else
    // Linux：原库是 Windows DLL，这里没有对应实现。
    // 将来接 SocketCAN 时在 pzcan.cpp 里实现 open/send，界面代码不用改。
    Q_UNUSED(deviceType)
    Q_UNUSED(deviceIndex)
    m_lastError = QStringLiteral("当前平台没有 YchjCanApp 库：Linux 下需改用 SocketCAN"
                                 "（或厂家提供的 Linux 版 CAN 库），见 pzcan.h 顶部说明");
    emit errorText(m_lastError);
    return false;
#endif
}

void PzCan::close()
{
#if PZ_WIN
    if (m_open && (d->closeCan != nullptr)) {
        // 原 CMenuDlg::OnExit()：YCHJ_CloseCan(4, 0);
        d->closeCan(m_deviceType, m_deviceIndex);
    }
#endif
    m_open = false;
}

bool PzCan::initChannel(quint32 canIndex, const YCHJ_INIT_CONFIG &cfg)
{
#if PZ_WIN
    if ((d->initCan == nullptr) || !m_open) {
        return false;
    }
    YCHJ_INIT_CONFIG copy = cfg;
    return d->initCan(m_deviceType, m_deviceIndex, canIndex, &copy) != 0;
#else
    Q_UNUSED(canIndex)
    Q_UNUSED(cfg)
    return false;
#endif
}

bool PzCan::startChannel(quint32 canIndex)
{
#if PZ_WIN
    if ((d->startCan == nullptr) || !m_open) {
        return false;
    }
    return d->startCan(m_deviceType, m_deviceIndex, canIndex) != 0;
#else
    Q_UNUSED(canIndex)
    return false;
#endif
}

bool PzCan::resetChannel(quint32 canIndex)
{
#if PZ_WIN
    if ((d->resetCan == nullptr) || !m_open) {
        return false;
    }
    return d->resetCan(m_deviceType, m_deviceIndex, canIndex) != 0;
#else
    Q_UNUSED(canIndex)
    return false;
#endif
}

// -------------------------------------------------------------------------- 发送
bool PzCan::send(const YCHJ_APP_OBJ &obj)
{
#if PZ_WIN
    if (!m_open || (d->sendString == nullptr)) {
        m_lastError = QStringLiteral("CAN 未打开，发送被忽略");
        return false;
    }
    // 原程序：if(YCHJ_SendString(4,0,pSend)!=1) AfxMessageBox("send data error!");
    // 返回值 = 实际发送成功的帧数，1 表示成功。
    const ULONG sent = d->sendString(m_deviceType, m_deviceIndex, &obj);
    if (sent != 1) {
        m_lastError = QStringLiteral("send data error!");
        return false;
    }
    return true;
#else
    Q_UNUSED(obj)
    m_lastError = QStringLiteral("当前平台无 CAN 支持");
    return false;
#endif
}

bool PzCan::sendFrame(int aimIndex, const QByteArray &data, quint8 level, quint8 source)
{
    YCHJ_APP_OBJ obj;
    memset(&obj, 0, sizeof(obj));
    obj.CANInd = 0;      // 0 = 自动判断（原程序所有发送都是 CANInd=0）
    obj.Level = level;   // 原程序基本都是 0；个别地方注释里写作 3
    obj.Source = source; // 原程序都是 0
    if ((aimIndex >= 0) && (aimIndex < 8)) {
        obj.Aim[aimIndex] = 1;   // 原程序用“对应下标置 1”表示目的设备
    }
    const int len = qMin(data.size(), PZ_CAN_MAXLEN);
    obj.DataLen = static_cast<quint32>(len);
    if (len > 0) {
        memcpy(obj.Data, data.constData(), static_cast<size_t>(len));
    }
    return send(obj);
}
