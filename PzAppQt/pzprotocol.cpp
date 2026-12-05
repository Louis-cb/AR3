#include "pzprotocol.h"

#include "pzcan.h"
#include "pzdata.h"
#include "pzutil.h"

#include <QMutex>

// ============================================================================
// PzProtocol 的“外壳”：单例、共享缓冲区初始化、以及**留给各分块 .cpp 的公共约定**。
//
// 具体协议函数按功能分散在下列文件里实现（每个文件只写自己那部分）：
//   pzcanparse.cpp  onCanMsg / dealWithLength / dealWithCanMsg
//   pzdecode.cpp    decodeFunc / parse0 / hexToUnicodeString / unicodeStringToHex
//   pzmsgflow.cpp   baoWenPanduan / reciveCom / onComMsg / dispose / insert*
//   pzresend.cpp    rsmsg / onSendMsg / reWrite / rtsFile / sendCData
//   pztxframe.cpp   jiaoYan / sendHuiZhi / decideIfNeed / fen* / zihanshu* /
//                   sendPeiZhi / sendZuwang / shezhi / qixiang / dealWith*
//
// 各函数体都按原 PzAppDlgDlg.cpp 逐行平移，只把 CString/GetDlgItem/FindWindow
// 这类 MFC 专有写法换掉（对应关系见 pzprotocol.h 顶部说明）。
// ============================================================================

PzProtocol &PzProtocol::instance()
{
    static PzProtocol protocol;
    return protocol;
}

PzProtocol::PzProtocol()
{
    // 共享缓冲区清零（对应原 CPzAppDlgDlg 构造时 point=0、HaveData=0 等初始化）
    memset(CANRecBuf, 0, sizeof(CANRecBuf));
    memset(CANChlBuf, 0, sizeof(CANChlBuf));
    CANRecHead = 0;
    CANRecTail = 0;
    CANChlCount = 0;
    CANChlFlag = 0;
    CANChlCode = 0;
    CANTmpBuf = 0;
}

PzProtocol::~PzProtocol() = default;

// ---------------------------------------------------------------------------
// 下面两个是“收帧入口”，把 PzCan 的原始帧交给协议层。
// 原程序是 DLL 直接 PostMessage 到窗口，再由 OnCanMsg 处理；
// Qt 版由 MainWindow 接 PzCan::frameReceived，再转发到这里。
// 具体实现在 pzcanparse.cpp（与 dealWithLength/dealWithCanMsg 放一起）。
// ---------------------------------------------------------------------------
