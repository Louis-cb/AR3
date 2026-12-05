#include "pzserial.h"

#include <QSerialPort>
#include <QSerialPortInfo>

// ============================================================================
// 实现：QSerialPort 参数与原程序的 MSComm 设置一一对应
//   SetCommPort(1)        → 端口名 COM1（Windows）/ ttyS0（Linux）
//   SetSettings("9600,n,8,1") → 9600 / 8 数据位 / 无校验 / 1 停止位
//   SetInBufferSize(1024) → readBufferSize 1024
//   SetOutBufferSize(1024)→ 系统写缓冲（Qt 无直接对应，发送前 flush 即可）
//   SetRThreshold(1)      → readyRead 一有字节就触发
//   SetInputLen(0)        → readyRead 里 readAll()
//   SetInputMode(1)       → 按二进制处理（QByteArray 本身就是二进制）
// ============================================================================

PzSerial &PzSerial::instance()
{
    static PzSerial serial;
    return serial;
}

PzSerial::PzSerial()
    : m_port(new QSerialPort(this))
{
    connect(m_port, &QSerialPort::readyRead, this, &PzSerial::onReadyRead);
    connect(m_port, &QSerialPort::errorOccurred, this, &PzSerial::onErrorOccurred);
}

PzSerial::~PzSerial()
{
    close();
}

bool PzSerial::open(const QString &portName, int baudRate)
{
    if (m_port->isOpen()) {
        return true;
    }

    QString name = portName;
    if (name.isEmpty()) {
#ifdef Q_OS_WIN
        name = QStringLiteral("COM1");          // 原程序 SetCommPort(1)
#else
        name = QStringLiteral("ttyS0");         // Linux 下串口 1 通常是 ttyS0
#endif
    }

    m_port->setPortName(name);
    m_port->setBaudRate(baudRate);              // 原 9600
    m_port->setDataBits(QSerialPort::Data8);    // 原 8
    m_port->setParity(QSerialPort::NoParity);   // 原 n
    m_port->setStopBits(QSerialPort::OneStop);  // 原 1
    m_port->setFlowControl(QSerialPort::NoFlowControl);
    m_port->setReadBufferSize(1024);            // 原 SetInBufferSize(1024)

    if (!m_port->open(QIODevice::ReadWrite)) {
        m_lastError = QStringLiteral("打开串口 %1 失败：%2").arg(name, m_port->errorString());
        emit errorText(m_lastError);
        return false;
    }
    m_port->clear();
    m_lastError.clear();
    return true;
}

void PzSerial::close()
{
    if (m_port->isOpen()) {
        m_port->close();
    }
}

bool PzSerial::isOpen() const
{
    return m_port->isOpen();
}

bool PzSerial::send(const QByteArray &data)
{
    if (!m_port->isOpen()) {
        m_lastError = QStringLiteral("串口未打开，发送被忽略");
        return false;
    }
    const qint64 written = m_port->write(data);
    if (written != data.size()) {
        m_lastError = QStringLiteral("串口发送失败：%1").arg(m_port->errorString());
        return false;
    }
    m_port->flush();
    return true;
}

void PzSerial::onReadyRead()
{
    // 原程序 SetInputLen(0)：一次把缓冲区里的数据全读出来
    const QByteArray data = m_port->readAll();
    if (!data.isEmpty()) {
        emit dataReceived(data);
    }
}

void PzSerial::onErrorOccurred()
{
    if (m_port->error() == QSerialPort::NoError) {
        return;
    }
    m_lastError = m_port->errorString();
    emit errorText(m_lastError);
}
