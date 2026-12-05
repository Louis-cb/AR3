#ifndef PZSERIAL_H
#define PZSERIAL_H

// ============================================================================
// 原工程串口通信接口移植
//
// 原程序除了 CAN，还开了一路**串口**：CPzAppDlgDlg::OnInitDialog() 里
//     m_mscomm1.SetCommPort(1);              // COM1
//     m_mscomm1.SetInBufferSize(1024);
//     m_mscomm1.SetOutBufferSize(1024);
//     m_mscomm1.SetPortOpen(true);
//     m_mscomm1.SetInputMode(1);             // 二进制
//     m_mscomm1.SetSettings("9600,n,8,1");
//     m_mscomm1.SetRThreshold(1);            // 收到 1 字节就触发
//     m_mscomm1.SetInputLen(0);              // 一次读全部
// 用的是 MFC 的 MSCOMM32.OCX（CWnd 包装，见 mscomm.h/.cpp）。
// 收到数据时触发 OnOnCommMscomm1() → ReciveCom(WM_COMM_RXCHAR) → 组包解析。
//
// Qt 版改用 QSerialPort（Qt 自带，Windows 走 COMx，Linux 走 /dev/ttySx），
// 参数与原程序一致（9600 8N1、收到数据即回调）。
//
// 说明：原程序这一路串口与 CAN 是并行的两条链路，报文格式相同（都走
// DealWithLength / OnComMsg 那套解析）。当前 Qt 版里 CAN 和串口都只移植到
// “收发接口”这一层，报文解析（DealWithCanMsg/OnComMsg，共约 2000 行）尚未迁移，
// 见移植报告第十三节的说明。
// ============================================================================

#include <QByteArray>
#include <QObject>
#include <QString>

class QSerialPort;

class PzSerial : public QObject
{
    Q_OBJECT

public:
    static PzSerial &instance();
    ~PzSerial() override;

    // 对应原 OnInitDialog() 里那段 MSComm 设置。
    // portName 为空时：Windows 用 "COM1"，其它平台用 "ttyS0"（原程序固定串口 1）。
    bool open(const QString &portName = QString(), int baudRate = 9600);
    void close();
    bool isOpen() const;
    QString lastError() const { return m_lastError; }

    // 对应原 m_mscomm1.SetOutput(...)：原程序发送串口数据的地方在 SendCData/OnSendMsg 里
    bool send(const QByteArray &data);

signals:
    // 对应原 OnOnCommMscomm1() → CMsgCtrl 的 WM_COMM_RXCHAR：
    // 每收到一批数据就发一次（原程序 RThreshold=1，但一次 Read 会拿到当前缓冲区全部）
    void dataReceived(const QByteArray &data);
    void errorText(const QString &text);

private slots:
    void onReadyRead();
    void onErrorOccurred();

private:
    PzSerial();
    PzSerial(const PzSerial &) = delete;
    PzSerial &operator=(const PzSerial &) = delete;

    QSerialPort *m_port;
    QString m_lastError;
};

#endif // PZSERIAL_H
