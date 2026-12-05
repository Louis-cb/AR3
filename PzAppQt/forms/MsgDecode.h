#ifndef MSGDECODE_H
#define MSGDECODE_H

#include <QByteArray>
#include <QString>

// 报文解析模块：移植原 CPzAppDlgDlg::DisBw()（PzAppDlgDlg.cpp 第 5326 行起）。
//
// 原函数把共享内存里的十六进制报文按第 7 个字节（pmsg[6]）的报文代号分支，
// 逐字段拼成给人看的中文/英文文本，返回给报文处理界面的“报文内容”框显示。
// 这里保持同样的分支结构和字段偏移，只把 CString 换成 QString、把界面消息
// （FindWindow + SendMessage）换成返回值。
namespace PzMsg {

// 解析报文。rawText 为报文原始内容（十六进制字符串，允许空格/换行分隔）；
// flag：0 接收报文，1 发送报文（影响自由报文长度计算与部分偏移）；
// langId：0 中文，1 英文（与原 lang[][].MenuUnit[][langID] 的列号一致）。
QString decode(const QString &rawText, int flag, int langId);

// 直接按字节解析（CAN 模块收到帧后可直接调用）。
QString decodeBytes(const QByteArray &bytes, int flag, int langId);

} // namespace PzMsg

#endif // MSGDECODE_H
