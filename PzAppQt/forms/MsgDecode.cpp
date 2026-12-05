#include "MsgDecode.h"
#include "pzpaths.h"

#include <QFile>
#include <QStringList>

#include <cstring>

// ---------------------------------------------------------------------------
// 原 PzAppDlgDlg.cpp 顶部的协议小端联合体（原样保留字段布局）
// ---------------------------------------------------------------------------
namespace {

union TWOINT
{
    unsigned char y2[2];
    unsigned short y1;
};

union FOURLONG
{
    unsigned char b[4];
    long a;
};

union FOURFLOAT
{
    unsigned char b[4];
    float a;
};

// 原程序里的 union AZBL：同一段内存按 4 个字节或 float 解释（表尺/方向/K1/K2/Φ/T）
union AZBL
{
    unsigned char d[4];
    float c;
};

// 原 PzAppDlgDlg.cpp 第 55~62 行的查表数组（GBK 源码中文已转成 UTF-8 字面量）
const char *const kDzlx[] = { "BRC4", "BRC3", "FD140", "FD220", "FD280" };

// ---------------------------------------------------------------------------
// 语言表：原程序 language lang[12]，每页 70 个单元、每单元 5 种语言。
// 数据来自 Conf/Language.ini，段名顺序即页号（[mainpage] 为 0，[MessageData] 为 11）。
// 原程序用 GetPrivateProfileString 读取，这里手工解析以保留 GBK 编码和段顺序。
// ---------------------------------------------------------------------------
struct PzLangPage
{
    QString unit[70][5];
};

const char *const kSectionNames[12] = {
    "mainpage", "mainmenu", "InitSetting", "GunInfo", "MsgCtrl", "DDJS",
    "FireCtrl", "StatusDlg", "EditMsgPage", "QueryData", "QueryData2", "MessageData"
};

PzLangPage g_langPages[12];
bool g_langLoaded = false;

void loadLanguageTable()
{
    if (g_langLoaded) {
        return;
    }
    g_langLoaded = true;

    QFile file(pzDataFile(QStringLiteral("Conf/Language.ini")));
    if (!file.open(QIODevice::ReadOnly)) {
        return;   // 文件缺失时所有标签为空，与原程序 GetPrivateProfileString 取不到值的表现一致
    }
    const QString content = QString::fromLocal8Bit(file.readAll());
    file.close();

    int page = -1;
    const QStringList lines = content.split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('['))) {
            // 段名（原文件里 [StatusDlg] 后面带制表符，trimmed 已处理）
            const QString name = line.mid(1, line.indexOf(QLatin1Char(']')) - 1).trimmed();
            page = -1;
            for (int i = 0; i < 12; ++i) {
                if (name.compare(QString::fromLatin1(kSectionNames[i]), Qt::CaseInsensitive) == 0) {
                    page = i;
                    break;
                }
            }
            continue;
        }
        if (page < 0) {
            continue;   // [count] 等配置段不参与语言表
        }
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) {
            continue;
        }
        const QString key = line.left(eq).trimmed();
        if (!key.startsWith(QStringLiteral("Unit"))) {
            continue;
        }
        const int index = key.mid(4).toInt();
        if (index < 0 || index >= 70) {
            continue;
        }
        // 值形如 "火炮当前状态,Current State of Gun,State,State,State"
        const QStringList values = line.mid(eq + 1).split(QLatin1Char(','));
        for (int col = 0; col < values.size() && col < 5; ++col) {
            g_langPages[page].unit[index][col] = values.at(col).trimmed();
        }
    }
}

// 取某一页某一单元的文案；越界或未加载时返回空串（与原未初始化 CString 一致）
QString pzUnit(int page, int index, int langId)
{
    loadLanguageTable();
    if (page < 0 || page >= 12 || index < 0 || index >= 70 || langId < 0 || langId >= 5) {
        return QString();
    }
    return g_langPages[page].unit[index][langId];
}

// 报文解析页（原 lang[11]）
inline QString MU(int index, int langId) { return pzUnit(11, index, langId); }
// 数据库显示页（原 lang[9]，用于目标/阵地/保障点等字段名）
inline QString QU(int index, int langId) { return pzUnit(9, index, langId); }

// ---------------------------------------------------------------------------
// 原名/辅助函数移植
// ---------------------------------------------------------------------------

// 对应原 CPzAppDlgDlg::DealWithMBXZ()：目标性质代号转文字
QString dealWithMBXZ(unsigned char buf, const QString &label, int langId)
{
    QString value;
    switch (buf) {
    case 0:  value = QU(3, langId);  break;   // 炮兵阵地
    case 1:  value = QU(4, langId);  break;   // 导弹阵地
    case 2:  value = QU(5, langId);  break;   // 集结及地域行军
    case 3:  value = QU(6, langId);  break;   // 集群装甲目标
    case 4:  value = QU(7, langId);  break;   // 指挥机构
    case 5:  value = QU(8, langId);  break;   // 通信枢纽
    case 6:  value = QU(9, langId);  break;   // 军用机场
    case 7:  value = QU(10, langId); break;   // 防空兵阵地
    case 8:  value = QU(11, langId); break;   // 后勤保障基地
    case 9:  value = QU(12, langId); break;   // 交通枢纽
    case 10: value = QU(13, langId); break;   // 电信中心
    case 11: value = QU(14, langId); break;   // 发电厂和电力设施
    case 12: value = QU(15, langId); break;   // 石油化工厂
    case 13: value = QU(16, langId); break;   // 其它
    default: value = QStringLiteral("error"); break;
    }
    return label + QLatin1Char(':') + value + QStringLiteral("\r\n");
}

// 对应原 CPzAppDlgDlg::DealWithTime()：校时/时标越界检查。
// 原函数越界时把提示送到状态栏并返回 1；这里把提示写进 error 供调用方附加到结果后面。
int dealWithTime(const QString &label, const unsigned char *buf, int flag, QString *error)
{
    TWOINT year;
    year.y2[0] = buf[0];
    year.y2[1] = buf[1];

    QString mess;
    if (year.y1 < 2000 || year.y1 > 2099) {
        mess = QStringLiteral("年份超界!");
    } else if (buf[2] < 1 || buf[2] > 12) {
        mess = QStringLiteral("月份超界!");
    } else if (buf[3] < 1 || buf[3] > 31) {
        mess = QStringLiteral("日超界!");
    } else if (buf[4] > 23) {
        mess = QStringLiteral("时超界!");
    } else if (buf[5] > 59) {
        mess = QStringLiteral("分超界!");
    } else if (buf[6] > 59) {
        mess = QStringLiteral("秒超界!");
    } else if (flag == 1 && buf[7] > 99) {
        mess = QStringLiteral("延迟时间超界!");
    }

    if (!mess.isEmpty()) {
        if (error) {
            *error = label + QLatin1Char(':') + mess + QStringLiteral("\r\n");
        }
        return 1;
    }
    return 0;
}

// 拼一行“标签:值\r\n”。原程序用 CString::Format("%s:%d")，但 Qt 的 QString::asprintf
// 会把 %s 参数按 UTF-8 解释，而 qPrintable 输出的是本地 GBK，会乱码，所以统一用 arg。
inline QString pzLine(const QString &label, const QString &value)
{
    return label + QLatin1Char(':') + value + QStringLiteral("\r\n");
}

// 取任意页的文案（原 lang[page].MenuUnit[index][langID]）
inline QString LU(int page, int index, int langId) { return pzUnit(page, index, langId); }

// 对应原 CPzAppDlgDlg::DealWithZhenDi()：阵地类型（0 发射/1 技术/2 机动/3 其他）
QString dealWithZhenDi(unsigned char buf, const QString &label, int langId)
{
    QString value;
    switch (buf) {
    case 0: value = LU(10, 7, langId); break;
    case 1: value = LU(10, 8, langId); break;
    case 2: value = LU(10, 9, langId); break;
    case 3: value = LU(10, 10, langId); break;
    default: value = QStringLiteral("error"); break;
    }
    return label + QLatin1Char(':') + value + QStringLiteral("\r\n");
}

// 对应原 DealWithBianHao()：编号 0~99 范围检查，超界时把提示追加到结果并返回 1
int dealWithBianHao(const QString &label1, const QString &label2, unsigned char buf, QString *error)
{
    if (buf > 99) {
        if (error) {
            *error = label1 + QLatin1Char(':') + label2 + QStringLiteral("超界!\r\n");
        }
        return 1;
    }
    return 0;
}

// 对应原 DealWithZYFS()：诸元方式（0 炮/1 连/2 营）
QString dealWithZYFS(unsigned char buf, const QString &label, int langId)
{
    QString value;
    switch (buf) {
    case 0: value = LU(10, 47, langId); break;
    case 1: value = LU(10, 48, langId); break;
    case 2: value = LU(10, 49, langId); break;
    default: value = QStringLiteral("error"); break;
    }
    return label + QLatin1Char(':') + value + QStringLiteral("\r\n");
}

// 对应原 DealWithWCQK()：完成任务情况（装填好/准备好/放列完毕/发射完毕/探测完毕/尚未完成）
QString dealWithWCQK(unsigned char buf, const QString &label, int langId)
{
    const int index = (buf <= 5) ? (52 + buf) : -1;
    const QString value = (index >= 0) ? LU(8, index, langId) : QStringLiteral("error");
    return label + QLatin1Char(' ') + value + QStringLiteral("\r\n");
}

// 读 Addr.add 得到本车单位号：(连号<<4)|炮号，与原 DisBw 里 fopen/fscanf 的写法等价
unsigned char readDanWei()
{
    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return 0;
    }
    const QStringList parts =
        QString::fromLocal8Bit(file.readAll()).trimmed().split(QLatin1Char('-'));
    file.close();
    if (parts.size() < 3) {
        return 0;
    }
    const int liandw = parts.at(1).toInt();
    const int paodw = parts.at(2).toInt();
    return static_cast<unsigned char>(((liandw << 4) | paodw) & 0xFF);
}

// 对应原 mytranfer->CharToUnicode()：定长 GBK 字符数组转文字（去掉补位空格/0）
QString gbkText(const unsigned char *data, int len)
{
    QByteArray buf(reinterpret_cast<const char *>(data), len);
    const int nul = buf.indexOf('\0');
    if (nul >= 0) {
        buf.truncate(nul);
    }
    return QString::fromLocal8Bit(buf).trimmed();
}

// “标签 值\r\n”（原 Format("%s %4.1f") 这类空格分隔的写法）
inline QString pzSpace(const QString &label, const QString &value)
{
    return label + QLatin1Char(' ') + value + QStringLiteral("\r\n");
}

// 浮点统一格式化：precision 对应原 %3.1f/%1.3f/%4.2f 的小数位数
inline QString pzFloat(float value, int precision)
{
    return QString::number(static_cast<double>(value), 'f', precision);
}

// 把 "AA 0B 1C" / "AA0B1C" 形式的十六进制文本转成字节数组
QByteArray parseHexText(const QString &text)
{
    QString digits;
    digits.reserve(text.size());
    for (QChar ch : text) {
        if (ch.isDigit() || (ch.toLower() >= QLatin1Char('a') && ch.toLower() <= QLatin1Char('f'))) {
            digits.append(ch.toLower());
        }
    }
    if (digits.size() % 2 != 0) {
        digits.prepend(QLatin1Char('0'));
    }
    QByteArray bytes;
    bytes.reserve(digits.size() / 2);
    for (int i = 0; i + 1 < digits.size(); i += 2) {
        bytes.append(static_cast<char>(digits.mid(i, 2).toUShort(nullptr, 16) & 0xFF));
    }
    return bytes;
}

} // namespace

namespace PzMsg {

// 报文解析主函数：对应原 CPzAppDlgDlg::DisBw(CString *src, int flag, int langID)。
// 分支按 pmsg[6]（报文代号）选择，字段偏移与原文完全一致。
QString decodeBytes(const QByteArray &bytes, int flag, int langId)
{
    if (bytes.size() < 19) {
        return QStringLiteral("报文长度不足，无法解析\r\n");
    }
    const unsigned char *pmsg = reinterpret_cast<const unsigned char *>(bytes.constData());

    QString ret;
    QString temp;
    int i = 0;
    TWOINT year;
    FOURLONG juli;

    switch (pmsg[6]) {
    case 0x00: {   // 系统对时
        unsigned char buffer[10] = { 0 };
        memcpy(buffer, pmsg + 8, 8);
        QString error;
        if (dealWithTime(MU(1, langId), buffer, 1, &error) == 1) {
            return ret + error;
        }
        year.y2[0] = pmsg[8];
        year.y2[1] = pmsg[9];

        ret = MU(0, langId) + QLatin1Char(':') + MU(1, langId) + QStringLiteral("\r\n");
        if (pmsg[7] == 0) {          // 人工校时
            temp = MU(2, langId) + QLatin1Char(':') + MU(5, langId) + QStringLiteral("\r\n");
        } else if (pmsg[7] == 1) {   // GPS
            temp = MU(2, langId) + QLatin1Char(':') + MU(6, langId) + QStringLiteral("\r\n");
        } else {
            temp = MU(2, langId) + QStringLiteral(":error\r\n");
        }
        ret += temp;
        temp = pzLine(MU(3, langId),
                      QStringLiteral("%1-%2-%3 %4:%5:%6").arg(year.y1).arg(pmsg[10]).arg(pmsg[11])
                          .arg(pmsg[12]).arg(pmsg[13]).arg(pmsg[14]));
        ret += temp;
        temp = pzLine(MU(4, langId), QString::number(pmsg[15]));
        ret += temp;
        break;
    }

    case 0x02: {   // 指挥员规定
        // 原 DealWithBW2 只做越界检查并弹状态栏，这里保留检查但不再中断显示
        TWOINT shejie;
        ret = MU(0, langId) + QLatin1Char(':') + MU(7, langId) + QStringLiteral("\r\n");
        if (pmsg[7] == 0) {          // 防御
            temp = MU(8, langId) + QLatin1Char(':') + MU(9, langId) + QStringLiteral("\r\n");
        } else if (pmsg[7] == 1) {   // 进攻
            temp = MU(8, langId) + QLatin1Char(':') + MU(10, langId) + QStringLiteral("\r\n");
        } else {
            temp = MU(8, langId) + QStringLiteral(":error\r\n");
        }
        ret += temp;
        if (pmsg[8] < 5) {
            temp = MU(11, langId) + QLatin1Char(':') + QString::fromUtf8(kDzlx[pmsg[8]])
                   + QStringLiteral("\r\n");
        } else {
            temp = MU(11, langId) + QStringLiteral(":error\r\n");
        }
        ret += temp;
        year.y2[0] = pmsg[9];
        year.y2[1] = pmsg[10];
        temp = pzLine(MU(12, langId), QString::number(year.y1));
        ret += temp;
        year.y2[0] = pmsg[11];
        year.y2[1] = pmsg[12];
        temp = pzLine(MU(13, langId), QString::number(year.y1));
        ret += temp;
        shejie.y2[0] = pmsg[13];
        shejie.y2[1] = pmsg[14];
        float jingdu = shejie.y1;
        jingdu = jingdu / 10;
        temp = pzLine(MU(14, langId), QString::number(jingdu, 'f', 1));
        ret += temp;
        shejie.y2[0] = pmsg[15];
        shejie.y2[1] = pmsg[16];
        jingdu = shejie.y1;
        jingdu = jingdu / 10;
        temp = pzLine(MU(15, langId), QString::number(jingdu, 'f', 1));
        ret += temp;
        juli.b[0] = pmsg[17];
        juli.b[1] = pmsg[18];
        juli.b[2] = pmsg[19];
        juli.b[3] = pmsg[20];
        temp = pzLine(MU(16, langId), QString::number(juli.a));
        ret += temp;
        juli.b[0] = pmsg[21];
        juli.b[1] = pmsg[22];
        juli.b[2] = pmsg[23];
        juli.b[3] = pmsg[24];
        temp = pzLine(MU(17, langId), QString::number(juli.a));
        ret += temp;
        if (pmsg[25] == 0) {         // 84 坐标
            temp = MU(18, langId) + QLatin1Char(':') + MU(19, langId) + QStringLiteral("\r\n");
        } else if (pmsg[25] == 1) {  // 54 坐标
            temp = MU(18, langId) + QLatin1Char(':') + MU(20, langId) + QStringLiteral("\r\n");
        } else {
            temp = MU(18, langId) + QStringLiteral(":error\r\n");
        }
        ret += temp;
        break;
    }

    case 0x03:   // 接替指挥通报
        ret = MU(0, langId) + QLatin1Char(':') + MU(21, langId) + QStringLiteral("\r\n");
        temp = pzLine(MU(21, langId), QString::number(pmsg[7] >> 4));
        ret += temp;
        break;

    case 0x04:   // 越级指挥通报
        ret = MU(0, langId) + QLatin1Char(':') + MU(23, langId) + QStringLiteral("\r\n");
        temp = pzLine(MU(24, langId),
                      QStringLiteral("%1 %2").arg(pmsg[7] >> 4).arg(MU(26, langId)));
        ret += temp;
        temp = pzLine(MU(25, langId),
                      QStringLiteral("%1 %2").arg(pmsg[8] & 0x0f).arg(MU(27, langId)));
        ret += temp;
        break;

    case 0x06: {   // 自由报文（内容为 GBK 文本）
        ret = MU(0, langId) + QLatin1Char(':') + MU(28, langId) + QStringLiteral("\r\n");
        int len = 0;
        if (flag == 0) {
            len = (pmsg[2] | (pmsg[3] << 8)) - 6;    // 接收报文
            if (len < 0) len = 0;
            if (len > bytes.size() - 7) len = bytes.size() - 7;
            temp = QString::fromLocal8Bit(reinterpret_cast<const char *>(pmsg + 7), len);
        } else {
            len = (pmsg[2] | (pmsg[3] << 8)) - 10;   // 发送报文
            if (len < 0) len = 0;
            if (len > bytes.size() - 11) len = bytes.size() - 11;
            temp = QString::fromLocal8Bit(reinterpret_cast<const char *>(pmsg + 11), len);
        }
        ret += MU(29, langId) + QStringLiteral("\r\n");
        ret += temp + QStringLiteral("\r\n");
        ret += QStringLiteral("       \r\n");
        break;
    }

    case 0x09:   // 通报目标（XY 已交换，只影响界面显示）
        ret = MU(0, langId) + QLatin1Char(':') + MU(30, langId) + QStringLiteral("\r\n");
        temp = pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += temp;
        ret += QStringLiteral("       \r\n");
        for (i = 0; i < pmsg[7]; ++i) {
            const int base = 8 + 29 * i;
            if (base + 28 >= bytes.size()) {
                break;   // 长度不足时停止，避免越界（原程序报文由协议保证长度）
            }
            // 目标编号：第 1 字节为字母（A/B...），后 3 个字节是数字字符，格式 %x
            temp = pzLine(QU(1, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[base]))
                              .arg(pmsg[base + 1] - '0', 0, 16)
                              .arg(pmsg[base + 2] - '0', 0, 16)
                              .arg(pmsg[base + 3] - '0', 0, 16));
            ret += temp;
            temp = dealWithMBXZ(pmsg[base + 4], QU(2, langId), langId);
            ret += temp;

            unsigned char buffer[10] = { 0 };
            memcpy(buffer, pmsg + base + 5, 7);
            QString error;
            if (dealWithTime(MU(30, langId) + QStringLiteral("--") + QU(21, langId),
                             buffer, 0, &error) == 1) {
                return ret + error;
            }

            year.y2[0] = pmsg[base + 5];
            year.y2[1] = pmsg[base + 6];
            temp = pzLine(QU(21, langId),
                          QStringLiteral("%1-%2-%3 %4:%5:%6").arg(year.y1).arg(pmsg[base + 7])
                              .arg(pmsg[base + 8]).arg(pmsg[base + 9]).arg(pmsg[base + 10])
                              .arg(pmsg[base + 11]));
            ret += temp;
            juli.b[0] = pmsg[base + 12];
            juli.b[1] = pmsg[base + 13];
            juli.b[2] = pmsg[base + 14];
            juli.b[3] = pmsg[base + 15];
            temp = pzLine(MU(32, langId), QStringLiteral("X:%1").arg(juli.a));
            ret += temp;
            juli.b[0] = pmsg[base + 16];
            juli.b[1] = pmsg[base + 17];
            juli.b[2] = pmsg[base + 18];
            juli.b[3] = pmsg[base + 19];
            temp = pzLine(MU(32, langId), QStringLiteral("Y:%1").arg(juli.a));
            ret += temp;
            year.y2[0] = pmsg[base + 20];
            year.y2[1] = pmsg[base + 21];
            temp = pzLine(MU(32, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += temp;
            year.y2[0] = pmsg[base + 22];
            year.y2[1] = pmsg[base + 23];
            temp = pzLine(QU(17, langId), QString::number(year.y1));
            ret += temp;
            year.y2[0] = pmsg[base + 24];
            year.y2[1] = pmsg[base + 25];
            temp = pzLine(QU(18, langId), QString::number(year.y1));
            ret += temp;
            year.y2[0] = pmsg[base + 26];
            year.y2[1] = pmsg[base + 27];
            temp = pzLine(QU(19, langId), QString::number(year.y1));
            ret += temp;

            const unsigned char zhyx = pmsg[base + 28];
            if (zhyx == 0) {
                temp = QU(22, langId) + QLatin1Char(':') + QU(23, langId) + QStringLiteral("\r\n");
            } else if (zhyx == 1) {
                temp = QU(22, langId) + QLatin1Char(':') + QU(24, langId) + QStringLiteral("\r\n");
            } else if (zhyx == 2) {
                temp = QU(22, langId) + QLatin1Char(':') + QU(25, langId) + QStringLiteral("\r\n");
            } else {
                temp = QU(22, langId) + QStringLiteral(":error\r\n");
            }
            ret += temp;
            ret += QStringLiteral("       \r\n");
        }
        break;

    case 0x10: {   // 阵地坐标（XY 已交换，仅界面显示）
        const unsigned char danwei = readDanWei();
        ret = MU(0, langId) + QLatin1Char(':') + LU(10, 0, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 12;
            if (base + 12 >= bytes.size()) {
                break;
            }
            ret += dealWithZhenDi(pmsg[base], LU(10, 1, langId), langId);
            QString error;
            if (dealWithBianHao(LU(10, 0, langId), LU(10, 2, langId), pmsg[base + 1], &error) == 1) {
                return ret + error;
            }
            ret += pzLine(LU(10, 2, langId), QString::number(pmsg[base + 1]));

            juli.b[0] = pmsg[base + 2];
            juli.b[1] = pmsg[base + 3];
            juli.b[2] = pmsg[base + 4];
            juli.b[3] = pmsg[base + 5];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[base + 6];
            juli.b[1] = pmsg[base + 7];
            juli.b[2] = pmsg[base + 8];
            juli.b[3] = pmsg[base + 9];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[base + 10];
            year.y2[1] = pmsg[base + 11];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("H:%1").arg(year.y1));

            ret += pzSpace(LU(10, 3, langId),
                           QStringLiteral("%1 %2 %3 %4")
                               .arg(pmsg[base + 12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[base + 12] & 0x0f)
                               .arg(MU(27, langId)));
            ret += QStringLiteral("       \r\n");
            if (danwei != pmsg[base + 12]) {
                ret += QStringLiteral("clew:") + LU(10, 3, langId) + QStringLiteral(" error\r\n");
            }
        }
        break;
    }

    case 0x11: {   // 校正点坐标（只显示属于本车的校正点）
        const unsigned char danwei = readDanWei();
        ret = MU(0, langId) + QLatin1Char(':') + MU(33, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 12;
            if (base + 12 >= bytes.size()) {
                break;
            }
            if (danwei != pmsg[base + 1]) {
                continue;
            }
            ret += pzLine(LU(9, 41, langId), QString::number(pmsg[base]));
            ret += pzSpace(LU(10, 3, langId),
                           QStringLiteral("%1 %2 %3 %4")
                               .arg(pmsg[base + 1] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[base + 1] & 0x0f)
                               .arg(MU(27, langId)));
            juli.b[0] = pmsg[base + 2];
            juli.b[1] = pmsg[base + 3];
            juli.b[2] = pmsg[base + 4];
            juli.b[3] = pmsg[base + 5];
            ret += pzSpace(MU(33, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[base + 6];
            juli.b[1] = pmsg[base + 7];
            juli.b[2] = pmsg[base + 8];
            juli.b[3] = pmsg[base + 9];
            ret += pzSpace(MU(33, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[base + 10];
            year.y2[1] = pmsg[base + 11];
            ret += pzSpace(MU(33, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += QStringLiteral("       \r\n");
        }
        break;
    }

    case 0x12: {   // 安全区（每个区 112 字节，内含 11 字节的角点）
        ret = MU(0, langId) + QLatin1Char(':') + MU(34, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 112;
            if (base + 112 >= bytes.size()) {
                break;
            }
            QString error;
            if (dealWithBianHao(MU(34, langId), LU(9, 34, langId), pmsg[base], &error) == 1) {
                return ret + error;
            }
            ret += pzLine(LU(9, 34, langId), QString::number(pmsg[base]));
            ret += pzLine(LU(9, 35, langId), QString::number(pmsg[base + 1]));
            for (int j = 0; j < pmsg[base + 1]; ++j) {
                const int p = base + 2 + j * 11;
                if (p + 11 >= bytes.size()) {
                    break;
                }
                ret += pzLine(MU(35, langId), QString::number(pmsg[p]));
                juli.b[0] = pmsg[p + 1];
                juli.b[1] = pmsg[p + 2];
                juli.b[2] = pmsg[p + 3];
                juli.b[3] = pmsg[p + 4];
                ret += pzSpace(MU(34, langId), QStringLiteral("X:%1").arg(juli.a));
                juli.b[0] = pmsg[p + 5];
                juli.b[1] = pmsg[p + 6];
                juli.b[2] = pmsg[p + 7];
                juli.b[3] = pmsg[p + 8];
                ret += pzSpace(MU(34, langId), QStringLiteral("Y:%1").arg(juli.a));
                year.y2[0] = pmsg[p + 9];
                year.y2[1] = pmsg[p + 10];
                ret += pzSpace(MU(34, langId), QStringLiteral("H:%1").arg(year.y1));
            }
            ret += QStringLiteral("       \r\n");
        }
        break;
    }

    case 0x13: {   // 通报遮蔽顶（每点 22 字节）
        ret = MU(0, langId) + QLatin1Char(':') + MU(36, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 22;
            if (base + 22 >= bytes.size()) {
                break;
            }
            QString error;
            if (dealWithBianHao(MU(36, langId), LU(9, 36, langId), pmsg[base], &error) == 1) {
                return ret + error;
            }
            ret += pzLine(LU(9, 36, langId), QString::number(pmsg[base]));
            ret += pzLine(LU(9, 37, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[base + 1]))
                              .arg(pmsg[base + 2] - '0', 0, 16)
                              .arg(pmsg[base + 3] - '0', 0, 16)
                              .arg(pmsg[base + 4] - '0', 0, 16));
            ret += pzLine(LU(9, 38, langId), QString::number(pmsg[base + 5]));
            juli.b[0] = pmsg[base + 6];
            juli.b[1] = pmsg[base + 7];
            juli.b[2] = pmsg[base + 8];
            juli.b[3] = pmsg[base + 9];
            ret += pzLine(LU(9, 39, langId), QString::number(juli.a));
            year.y2[0] = pmsg[base + 10];
            year.y2[1] = pmsg[base + 11];
            ret += pzLine(LU(9, 40, langId), QString::number(year.y1));
            juli.b[0] = pmsg[base + 12];
            juli.b[1] = pmsg[base + 13];
            juli.b[2] = pmsg[base + 14];
            juli.b[3] = pmsg[base + 15];
            ret += pzSpace(MU(37, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[base + 16];
            juli.b[1] = pmsg[base + 17];
            juli.b[2] = pmsg[base + 18];
            juli.b[3] = pmsg[base + 19];
            ret += pzSpace(MU(37, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[base + 20];
            year.y2[1] = pmsg[base + 21];
            ret += pzSpace(MU(37, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += QStringLiteral("       \r\n");
        }
        break;
    }

    case 0x14: {   // 保障点（每点 31 字节，末尾 20 字节是地名）
        ret = MU(0, langId) + QLatin1Char(':') + MU(38, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 31;
            if (base + 31 >= bytes.size()) {
                break;
            }
            QString kind;
            switch (pmsg[base]) {
            case 0: kind = LU(10, 11, langId); break;   // 弹药补给点
            case 1: kind = LU(10, 12, langId); break;   // 油料补给点
            case 2: kind = LU(10, 13, langId); break;   // 维修分队
            case 3: kind = LU(10, 14, langId); break;   // 气象保障分队
            default: kind = QStringLiteral("error"); break;
            }
            ret += pzLine(MU(38, langId), kind);
            juli.b[0] = pmsg[base + 1];
            juli.b[1] = pmsg[base + 2];
            juli.b[2] = pmsg[base + 3];
            juli.b[3] = pmsg[base + 4];
            ret += pzSpace(MU(39, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[base + 5];
            juli.b[1] = pmsg[base + 6];
            juli.b[2] = pmsg[base + 7];
            juli.b[3] = pmsg[base + 8];
            ret += pzSpace(MU(39, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[base + 9];
            year.y2[1] = pmsg[base + 10];
            ret += pzSpace(MU(39, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += pzLine(LU(9, 44, langId), gbkText(pmsg + base + 11, 20));
            ret += QStringLiteral("       \r\n");
        }
        break;
    }

    case 0x15: {   // 命令报告报文：只报告“上报的报文类别”
        ret = MU(0, langId) + QLatin1Char(':') + MU(40, langId) + QStringLiteral("\r\n");
        int index = -1;
        switch (pmsg[7]) {
        case 0: index = 42; break;   // 上报分队状况
        case 1: index = 43; break;   // 上报弹药条件
        case 2: index = 44; break;   // 上报气象通报
        case 3: index = 45; break;   // 报告瞄准点分划
        case 4: index = 46; break;   // 上报开始诸元
        case 5: index = 47; break;   // 上报完成任务情况
        case 6: index = 48; break;   // 上报当前位置
        default: break;
        }
        ret += pzLine(MU(41, langId),
                      index >= 0 ? MU(index, langId) : QStringLiteral("error"));
        break;
    }

    case 0x16: {   // 计划内射击口令（每条 40 字节，只解析本车的）
        const unsigned char danwei = readDanWei();
        ret = MU(0, langId) + QLatin1Char(':') + MU(49, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 40;
            if (base + 40 >= bytes.size()) {
                break;
            }
            if (danwei != pmsg[base + 1]) {
                continue;
            }
            const unsigned char zyfs = pmsg[base] & 0x0f;
            ret += dealWithZYFS(zyfs, LU(10, 16, langId), langId);
            ret += pzLine(LU(10, 18, langId),
                          QStringLiteral("%1 %2 %3 %4")
                              .arg(pmsg[base + 1] >> 4)
                              .arg(MU(26, langId))
                              .arg(pmsg[base + 1] & 0x0f)
                              .arg(MU(27, langId)));
            ret += dealWithZhenDi(pmsg[base + 2], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 20, langId), QString::number(pmsg[base + 3]));
            ret += pzLine(MU(50, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[base + 4]))
                              .arg(pmsg[base + 5] - '0', 0, 16)
                              .arg(pmsg[base + 6] - '0', 0, 16)
                              .arg(pmsg[base + 7] - '0', 0, 16));
            ret += pzLine(LU(10, 42, langId), QString::fromUtf8(kDzlx[pmsg[base + 8]]));
            ret += pzLine(LU(10, 43, langId), QString::number(pmsg[base + 9]));
            if (pmsg[base + 10] == 0) {
                ret += pzLine(LU(10, 44, langId), LU(8, 20, langId));   // 车内
            } else if (pmsg[base + 10] == 1) {
                ret += pzLine(LU(10, 44, langId), LU(8, 21, langId));   // 车外
            } else {
                ret += pzLine(LU(10, 44, langId), QStringLiteral("error"));
            }
            if (pmsg[base + 11] == 0) {          // 按指挥信号放
                ret += pzLine(LU(10, 45, langId), LU(8, 22, langId));
            } else if (pmsg[base + 11] == 1) {   // 按射击时间放
                ret += pzLine(LU(10, 45, langId), LU(8, 23, langId));
                ret += pzSpace(MU(51, langId),
                               QStringLiteral("%1 %2 %3 %4 %5 %6")
                                   .arg(pmsg[base + 12])
                                   .arg(LU(8, 62, langId))
                                   .arg(pmsg[base + 13])
                                   .arg(LU(8, 63, langId))
                                   .arg(pmsg[base + 14])
                                   .arg(LU(8, 64, langId)));
            }
            if (zyfs == 1 || zyfs == 2) {   // 连/营射击才带诸元
                AZBL azbl;
                azbl.d[0] = pmsg[base + 16];
                azbl.d[1] = pmsg[base + 17];
                azbl.d[2] = pmsg[base + 18];
                azbl.d[3] = pmsg[base + 19];
                ret += pzSpace(LU(8, 17, langId), pzFloat(azbl.c, 1));   // 表尺
                azbl.d[0] = pmsg[base + 20];
                azbl.d[1] = pmsg[base + 21];
                azbl.d[2] = pmsg[base + 22];
                azbl.d[3] = pmsg[base + 23];
                ret += pzSpace(LU(8, 26, langId), pzFloat(azbl.c, 1));   // 方向
                azbl.d[0] = pmsg[base + 24];
                azbl.d[1] = pmsg[base + 25];
                azbl.d[2] = pmsg[base + 26];
                azbl.d[3] = pmsg[base + 27];
                ret += pzSpace(LU(8, 27, langId), pzFloat(azbl.c, 3));   // K1
                azbl.d[0] = pmsg[base + 28];
                azbl.d[1] = pmsg[base + 29];
                azbl.d[2] = pmsg[base + 30];
                azbl.d[3] = pmsg[base + 31];
                ret += pzSpace(LU(8, 28, langId), pzFloat(azbl.c, 3));   // K2
                azbl.d[0] = pmsg[base + 32];
                azbl.d[1] = pmsg[base + 33];
                azbl.d[2] = pmsg[base + 34];
                azbl.d[3] = pmsg[base + 35];
                ret += pzSpace(LU(8, 29, langId), pzFloat(azbl.c, 1));   // Φ
                azbl.d[0] = pmsg[base + 36];
                azbl.d[1] = pmsg[base + 37];
                azbl.d[2] = pmsg[base + 38];
                azbl.d[3] = pmsg[base + 39];
                ret += pzSpace(LU(8, 30, langId), pzFloat(azbl.c, 1));   // T
                ret += QStringLiteral("       \r\n");
            }
        }
        break;
    }

    case 0x17: {   // 计划外射击口令（每条 55 字节，先本车诸元，再附加转移数据）
        const unsigned char danwei = readDanWei();
        ret = MU(0, langId) + QLatin1Char(':') + MU(52, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 55;
            if (base + 55 >= bytes.size()) {
                break;
            }
            if (danwei == pmsg[base + 1]) {
                const unsigned char zyfs = pmsg[base] & 0x0f;
                ret += dealWithZYFS(zyfs, LU(10, 16, langId), langId);
                ret += pzLine(LU(10, 18, langId),
                              QStringLiteral("%1 %2 %3 %4")
                                  .arg(pmsg[base + 1] >> 4)
                                  .arg(MU(26, langId))
                                  .arg(pmsg[base + 1] & 0x0f)
                                  .arg(MU(27, langId)));
                ret += dealWithZhenDi(pmsg[base + 2], LU(10, 19, langId), langId);
                ret += pzLine(LU(10, 20, langId), QString::number(pmsg[base + 3]));
                ret += pzLine(MU(50, langId),
                              QStringLiteral("%1%2%3%4")
                                  .arg(static_cast<char>(pmsg[base + 4]))
                                  .arg(pmsg[base + 5] - '0', 0, 16)
                                  .arg(pmsg[base + 6] - '0', 0, 16)
                                  .arg(pmsg[base + 7] - '0', 0, 16));
                ret += dealWithMBXZ(pmsg[base + 8], LU(9, 2, langId), langId);
                juli.b[0] = pmsg[base + 9];
                juli.b[1] = pmsg[base + 10];
                juli.b[2] = pmsg[base + 11];
                juli.b[3] = pmsg[base + 12];
                ret += pzSpace(MU(32, langId), QStringLiteral("X:%1").arg(juli.a));
                juli.b[0] = pmsg[base + 13];
                juli.b[1] = pmsg[base + 14];
                juli.b[2] = pmsg[base + 15];
                juli.b[3] = pmsg[base + 16];
                ret += pzSpace(MU(32, langId), QStringLiteral("Y:%1").arg(juli.a));
                year.y2[0] = pmsg[base + 17];
                year.y2[1] = pmsg[base + 18];
                ret += pzSpace(MU(32, langId), QStringLiteral("H:%1").arg(year.y1));
                year.y2[0] = pmsg[base + 19];
                year.y2[1] = pmsg[base + 20];
                ret += pzLine(LU(9, 17, langId), QString::number(year.y1));
                year.y2[0] = pmsg[base + 21];
                year.y2[1] = pmsg[base + 22];
                ret += pzLine(LU(9, 18, langId), QString::number(year.y1));
                ret += pzLine(LU(10, 42, langId), QString::fromUtf8(kDzlx[pmsg[base + 23]]));
                ret += pzLine(LU(10, 43, langId), QString::number(pmsg[base + 24]));
                if (pmsg[base + 25] == 0) {
                    ret += pzLine(LU(10, 44, langId), LU(8, 20, langId));
                } else if (pmsg[base + 25] == 1) {
                    ret += pzLine(LU(10, 44, langId), LU(8, 21, langId));
                }
                if (pmsg[base + 26] == 0) {
                    ret += pzLine(LU(10, 45, langId), LU(8, 22, langId));
                } else if (pmsg[base + 26] == 1) {
                    ret += pzLine(LU(10, 45, langId), LU(8, 23, langId));
                    ret += pzSpace(MU(51, langId),
                                   QStringLiteral("%1 %2 %3 %4 %5 %6")
                                       .arg(pmsg[base + 27])
                                       .arg(LU(8, 62, langId))
                                       .arg(pmsg[base + 28])
                                       .arg(LU(8, 63, langId))
                                       .arg(pmsg[base + 29])
                                       .arg(LU(8, 64, langId)));
                }
                if (zyfs == 1 || zyfs == 2) {
                    AZBL azbl;
                    azbl.d[0] = pmsg[base + 31];
                    azbl.d[1] = pmsg[base + 32];
                    azbl.d[2] = pmsg[base + 33];
                    azbl.d[3] = pmsg[base + 34];
                    ret += pzSpace(LU(8, 17, langId), pzFloat(azbl.c, 1));
                    azbl.d[0] = pmsg[base + 35];
                    azbl.d[1] = pmsg[base + 36];
                    azbl.d[2] = pmsg[base + 37];
                    azbl.d[3] = pmsg[base + 38];
                    ret += pzSpace(LU(8, 26, langId), pzFloat(azbl.c, 1));
                    azbl.d[0] = pmsg[base + 39];
                    azbl.d[1] = pmsg[base + 40];
                    azbl.d[2] = pmsg[base + 41];
                    azbl.d[3] = pmsg[base + 42];
                    ret += pzSpace(LU(8, 27, langId), pzFloat(azbl.c, 3));
                    azbl.d[0] = pmsg[base + 43];
                    azbl.d[1] = pmsg[base + 44];
                    azbl.d[2] = pmsg[base + 45];
                    azbl.d[3] = pmsg[base + 46];
                    ret += pzSpace(LU(8, 28, langId), pzFloat(azbl.c, 3));
                    azbl.d[0] = pmsg[base + 47];
                    azbl.d[1] = pmsg[base + 48];
                    azbl.d[2] = pmsg[base + 49];
                    azbl.d[3] = pmsg[base + 50];
                    ret += pzSpace(LU(8, 29, langId), pzFloat(azbl.c, 1));
                    azbl.d[0] = pmsg[base + 51];
                    azbl.d[1] = pmsg[base + 52];
                    azbl.d[2] = pmsg[base + 53];
                    azbl.d[3] = pmsg[base + 54];
                    ret += pzSpace(LU(8, 30, langId), pzFloat(azbl.c, 1));
                    ret += QStringLiteral("       \r\n");
                }
            }
            // 最大组数/转移阵地信息（原程序对每个组都输出，偏移 63~123）
            ret += pzSpace(LU(10, 18, langId),
                           QStringLiteral("%1 %2")
                               .arg(pmsg[63 + idx * 55] >> 4)
                               .arg(MU(26, langId)));
            ret += dealWithZhenDi(pmsg[64 + idx * 55], MU(53, langId), langId);
            ret += pzLine(MU(54, langId), QString::number(pmsg[65 + idx * 55]));
            year.y2[0] = pmsg[66 + idx * 55];
            year.y2[1] = pmsg[67 + idx * 55];
            ret += pzLine(MU(55, langId),
                          QStringLiteral("%1-%2-%3 %4:%5:%6")
                              .arg(year.y1).arg(pmsg[68 + idx * 55]).arg(pmsg[69 + idx * 55])
                              .arg(pmsg[70 + idx * 55]).arg(pmsg[71 + idx * 55])
                              .arg(pmsg[72 + idx * 55]));
            const int count = pmsg[123 + idx * 55];
            for (int j = 0; j < count; ++j) {
                const int p = 73 + idx * 55 + j * 10;
                if (p + 10 >= bytes.size()) {
                    break;
                }
                juli.b[0] = pmsg[p];
                juli.b[1] = pmsg[p + 1];
                juli.b[2] = pmsg[p + 2];
                juli.b[3] = pmsg[p + 3];
                temp = MU(56, langId) + QStringLiteral(":[%1]").arg(juli.a);
                juli.b[0] = pmsg[p + 4];
                juli.b[1] = pmsg[p + 5];
                juli.b[2] = pmsg[p + 6];
                juli.b[3] = pmsg[p + 7];
                temp += QStringLiteral("[%1]").arg(juli.a);
                year.y2[0] = pmsg[p + 8];
                year.y2[1] = pmsg[p + 9];
                temp += QStringLiteral("[%1]\r\n").arg(year.y1);
                ret += temp;
            }
            ret += pzLine(MU(57, langId), QString::number(pmsg[123 + idx * 55]));
        }
        break;
    }

    case 0x18: {   // 射击计划表（每条 118 字节）
        ret = MU(0, langId) + QLatin1Char(':') + MU(58, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 118;
            if (base + 118 >= bytes.size()) {
                break;
            }
            ret += pzLine(MU(59, langId), QString::number(pmsg[base]));
            ret += pzLine(MU(60, langId), gbkText(pmsg + base + 1, 40));
            if (pmsg[base + 41] == 0) {
                ret += pzLine(LU(10, 44, langId), LU(8, 20, langId));
            } else if (pmsg[base + 41] == 1) {
                ret += pzLine(LU(10, 44, langId), LU(8, 21, langId));
            }
            if (pmsg[base + 42] == 0) {
                ret += pzLine(LU(10, 45, langId), LU(8, 22, langId));
            } else if (pmsg[base + 42] == 1) {
                ret += pzLine(LU(10, 45, langId), LU(8, 23, langId));
                ret += pzSpace(MU(51, langId),
                               QStringLiteral("%1 %2 %3 %4 %5 %6")
                                   .arg(pmsg[base + 43])
                                   .arg(LU(8, 62, langId))
                                   .arg(pmsg[base + 44])
                                   .arg(LU(8, 63, langId))
                                   .arg(pmsg[base + 45])
                                   .arg(LU(8, 64, langId)));
            }
            ret += pzLine(MU(31, langId), QString::number(pmsg[base + 47]));
            ret += pzLine(LU(10, 18, langId),
                          QStringLiteral("%1 %2 %3 %4")
                              .arg(pmsg[base + 48] >> 4)
                              .arg(MU(26, langId))
                              .arg(pmsg[base + 48] & 0x0f)
                              .arg(MU(27, langId)));
            ret += dealWithZhenDi(pmsg[base + 49], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 20, langId), QString::number(pmsg[base + 50]));
            ret += pzLine(MU(50, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[base + 51]))
                              .arg(pmsg[base + 52] - '0', 0, 16)
                              .arg(pmsg[base + 53] - '0', 0, 16)
                              .arg(pmsg[base + 54] - '0', 0, 16));
            ret += pzLine(LU(10, 42, langId), QString::fromUtf8(kDzlx[pmsg[base + 55]]));
            ret += pzLine(LU(10, 43, langId), QString::number(pmsg[base + 56]));
            ret += pzSpace(LU(10, 18, langId),
                           QStringLiteral("%1 %2")
                               .arg(pmsg[base + 57] >> 4)
                               .arg(MU(26, langId)));
            ret += dealWithZhenDi(pmsg[base + 58], MU(53, langId), langId);
            ret += pzLine(MU(54, langId), QString::number(pmsg[base + 59]));
            year.y2[0] = pmsg[base + 60];
            year.y2[1] = pmsg[base + 61];
            ret += pzLine(MU(55, langId),
                          QStringLiteral("%1-%2-%3 %4:%5:%6")
                              .arg(year.y1).arg(pmsg[base + 62]).arg(pmsg[base + 63])
                              .arg(pmsg[base + 64]).arg(pmsg[base + 65]).arg(pmsg[base + 66]));
            const int count = pmsg[base + 117];
            for (int j = 0; j < count; ++j) {
                const int p = base + 67 + j * 10;
                if (p + 10 >= bytes.size()) {
                    break;
                }
                juli.b[0] = pmsg[p];
                juli.b[1] = pmsg[p + 1];
                juli.b[2] = pmsg[p + 2];
                juli.b[3] = pmsg[p + 3];
                temp = MU(56, langId) + QStringLiteral(":[%1]").arg(juli.a);
                juli.b[0] = pmsg[p + 4];
                juli.b[1] = pmsg[p + 5];
                juli.b[2] = pmsg[p + 6];
                juli.b[3] = pmsg[p + 7];
                temp += QStringLiteral("[%1]").arg(juli.a);
                year.y2[0] = pmsg[p + 8];
                year.y2[1] = pmsg[p + 9];
                temp += QStringLiteral("[%1]\r\n").arg(year.y1);
                ret += temp;
            }
            ret += pzLine(MU(57, langId), QString::number(pmsg[base + 117]));
        }
        break;
    }

    case 0x27: {   // 阵地转移口令
        ret = MU(0, langId) + QLatin1Char(':') + MU(61, langId) + QStringLiteral("\r\n");
        temp.clear();   // 原程序这里多加了一次 temp（残留值），置空避免带入上一条报文内容
        ret += temp;
        ret += QStringLiteral("       \r\n");
        ret += pzSpace(LU(10, 18, langId),
                       QStringLiteral("%1 %2").arg(pmsg[7] >> 4).arg(MU(26, langId)));
        ret += dealWithZhenDi(pmsg[8], MU(53, langId), langId);
        ret += pzLine(MU(54, langId), QString::number(pmsg[9]));
        year.y2[0] = pmsg[10];
        year.y2[1] = pmsg[11];
        ret += pzLine(MU(55, langId),
                      QStringLiteral("%1-%2-%3 %4:%5:%6")
                          .arg(year.y1).arg(pmsg[12]).arg(pmsg[13])
                          .arg(pmsg[14]).arg(pmsg[15]).arg(pmsg[16]));
        const int count = pmsg[67];
        for (int j = 0; j < count; ++j) {
            const int p = 17 + j * 10;
            if (p + 10 >= bytes.size()) {
                break;
            }
            juli.b[0] = pmsg[p];
            juli.b[1] = pmsg[p + 1];
            juli.b[2] = pmsg[p + 2];
            juli.b[3] = pmsg[p + 3];
            temp = MU(56, langId) + QStringLiteral(":[%1]").arg(juli.a);
            juli.b[0] = pmsg[p + 4];
            juli.b[1] = pmsg[p + 5];
            juli.b[2] = pmsg[p + 6];
            juli.b[3] = pmsg[p + 7];
            temp += QStringLiteral("[%1]").arg(juli.a);
            year.y2[0] = pmsg[p + 8];
            year.y2[1] = pmsg[p + 9];
            temp += QStringLiteral("[%1]\r\n").arg(year.y1);
            ret += temp;
        }
        ret += pzLine(MU(57, langId), QString::number(pmsg[67]));
        break;
    }

    case 0x28: {   // 通报预选阵地（每条 12 字节）
        ret = MU(0, langId) + QLatin1Char(':') + MU(62, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            const int base = 8 + idx * 12;
            if (base + 12 >= bytes.size()) {
                break;
            }
            ret += dealWithZhenDi(pmsg[base], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 2, langId), QString::number(pmsg[base + 1]));
            juli.b[0] = pmsg[base + 2];
            juli.b[1] = pmsg[base + 3];
            juli.b[2] = pmsg[base + 4];
            juli.b[3] = pmsg[base + 5];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[base + 6];
            juli.b[1] = pmsg[base + 7];
            juli.b[2] = pmsg[base + 8];
            juli.b[3] = pmsg[base + 9];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[base + 10];
            year.y2[1] = pmsg[base + 11];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += QStringLiteral("       \r\n");
        }
        break;
    }

    case 0x19: {   // 报告弹药条件（原程序未按 i 偏移，逐条输出同一组数据）
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 0, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3 %4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            ret += pzLine(LU(8, 2, langId), QString::fromUtf8(kDzlx[pmsg[13]]));
            juli.b[0] = pmsg[14];
            juli.b[1] = pmsg[15];
            juli.b[2] = pmsg[16];
            juli.b[3] = pmsg[17];
            ret += pzLine(LU(8, 3, langId), pzFloat(juli.a / 100.0f, 1));
            juli.b[0] = pmsg[18];
            juli.b[1] = pmsg[19];
            juli.b[2] = pmsg[20];
            juli.b[3] = pmsg[21];
            ret += pzLine(LU(8, 4, langId), pzFloat(juli.a / 100.0f, 1));
            juli.b[0] = pmsg[22];
            juli.b[1] = pmsg[23];
            juli.b[2] = pmsg[24];
            juli.b[3] = pmsg[25];
            ret += pzLine(LU(8, 5, langId), pzFloat(juli.a / 10.0f, 1));
        }
        break;
    }

    case 0x20: {   // 分队状况
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 40, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3%4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            if (pmsg[13] == 0) {
                ret += pzLine(LU(8, 41, langId), LU(8, 48, langId));   // 可以执行任务
            } else if (pmsg[13] == 1) {
                ret += pzLine(LU(8, 41, langId), LU(8, 49, langId));   // 不能执行任务
            } else {
                ret += pzLine(LU(8, 41, langId), QStringLiteral("error"));
            }
            ret += dealWithZhenDi(pmsg[14], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 2, langId), QString::number(pmsg[15]));
            juli.b[0] = pmsg[16];
            juli.b[1] = pmsg[17];
            juli.b[2] = pmsg[18];
            juli.b[3] = pmsg[19];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[20];
            juli.b[1] = pmsg[21];
            juli.b[2] = pmsg[22];
            juli.b[3] = pmsg[23];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[24];
            year.y2[1] = pmsg[25];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("H:%1").arg(year.y1));
            ret += pzLine(LU(8, 2, langId), QString::fromUtf8(kDzlx[pmsg[26]]));
            ret += pzLine(LU(8, 13, langId), QString::number(pmsg[27]));
            ret += pzLine(LU(8, 42, langId), QString::number(pmsg[28]));
            year.y2[0] = pmsg[30];
            year.y2[1] = pmsg[31];
            QString fuel;
            switch (pmsg[29]) {
            case 0: fuel = LU(8, 44, langId); break;   // 其他
            case 1: fuel = LU(8, 45, langId); break;   // 汽油
            case 2: fuel = LU(8, 46, langId); break;   // 柴油
            case 3: fuel = LU(8, 47, langId); break;   // 机油
            default: fuel = QStringLiteral("error"); break;
            }
            if (fuel == QStringLiteral("error")) {
                ret += pzLine(LU(8, 43, langId), fuel);
            } else {
                ret += pzLine(LU(8, 43, langId),
                              QStringLiteral("%1 %2(L)").arg(fuel).arg(year.y1));
            }
        }
        break;
    }

    case 0x21: {   // 报告开始诸元（BRC3/BRC4）
        ret = MU(0, langId) + QLatin1Char(':') + LU(7, 6, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3%4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            ret += pzLine(LU(8, 11, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[13]))
                              .arg(pmsg[14] - '0', 0, 16)
                              .arg(pmsg[15] - '0', 0, 16)
                              .arg(pmsg[16] - '0', 0, 16));
            ret += pzLine(LU(8, 2, langId), QString::fromUtf8(kDzlx[pmsg[17]]));
            ret += pzLine(LU(8, 13, langId), QString::number(pmsg[18]));
            if (pmsg[19] == 0) {
                ret += pzLine(LU(8, 14, langId), LU(8, 20, langId));
            } else if (pmsg[19] == 1) {
                ret += pzLine(LU(8, 14, langId), LU(8, 21, langId));
            }
            if (pmsg[20] == 0) {
                ret += pzLine(LU(8, 15, langId),
                              QStringLiteral("%1  %2:%3:%4")
                                  .arg(LU(8, 22, langId)).arg(pmsg[21]).arg(pmsg[22]).arg(pmsg[23]));
            } else if (pmsg[20] == 1) {
                ret += pzLine(LU(8, 15, langId),
                              QStringLiteral("%1  %2:%3:%4")
                                  .arg(LU(8, 23, langId)).arg(pmsg[21]).arg(pmsg[22]).arg(pmsg[23]));
            }
            AZBL azbl;
            azbl.d[0] = pmsg[25];
            azbl.d[1] = pmsg[26];
            azbl.d[2] = pmsg[27];
            azbl.d[3] = pmsg[28];
            ret += pzSpace(LU(8, 17, langId), pzFloat(azbl.c, 1));   // 表尺
            azbl.d[0] = pmsg[29];
            azbl.d[1] = pmsg[30];
            azbl.d[2] = pmsg[31];
            azbl.d[3] = pmsg[32];
            ret += pzSpace(LU(8, 26, langId), pzFloat(azbl.c, 1));   // 方向
            azbl.d[0] = pmsg[33];
            azbl.d[1] = pmsg[34];
            azbl.d[2] = pmsg[35];
            azbl.d[3] = pmsg[36];
            ret += pzSpace(LU(8, 27, langId), pzFloat(azbl.c, 3));   // K1
            azbl.d[0] = pmsg[37];
            azbl.d[1] = pmsg[38];
            azbl.d[2] = pmsg[39];
            azbl.d[3] = pmsg[40];
            ret += pzSpace(LU(8, 28, langId), pzFloat(azbl.c, 3));   // K2
            azbl.d[0] = pmsg[41];
            azbl.d[1] = pmsg[42];
            azbl.d[2] = pmsg[43];
            azbl.d[3] = pmsg[44];
            ret += pzSpace(LU(8, 29, langId), pzFloat(azbl.c, 1));   // Φ
            azbl.d[0] = pmsg[45];
            azbl.d[1] = pmsg[46];
            azbl.d[2] = pmsg[47];
            azbl.d[3] = pmsg[48];
            ret += pzSpace(LU(8, 30, langId), pzFloat(azbl.c, 1));   // T
        }
        break;
    }

    case 0x22: {   // 报告当前位置
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 31, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3%4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            ret += dealWithZhenDi(pmsg[13], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 2, langId), QString::number(pmsg[14]));
            juli.b[0] = pmsg[15];
            juli.b[1] = pmsg[16];
            juli.b[2] = pmsg[17];
            juli.b[3] = pmsg[18];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("X:%1").arg(juli.a));
            juli.b[0] = pmsg[19];
            juli.b[1] = pmsg[20];
            juli.b[2] = pmsg[21];
            juli.b[3] = pmsg[22];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("Y:%1").arg(juli.a));
            year.y2[0] = pmsg[23];
            year.y2[1] = pmsg[24];
            ret += pzSpace(LU(10, 0, langId), QStringLiteral("H:%1").arg(year.y1));
        }
        break;
    }

    case 0x23: {   // 完成任务情况
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 50, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3 %4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            ret += pzLine(LU(8, 11, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[13]))
                              .arg(pmsg[14] - '0', 0, 16)
                              .arg(pmsg[15] - '0', 0, 16)
                              .arg(pmsg[16] - '0', 0, 16));
            ret += dealWithWCQK(pmsg[17], LU(8, 51, langId), langId);
            year.y2[0] = pmsg[18];
            year.y2[1] = pmsg[19];
            ret += pzLine(LU(8, 58, langId),
                          QStringLiteral("%1-%2-%3 %4:%5:%6")
                              .arg(year.y1).arg(pmsg[20]).arg(pmsg[21])
                              .arg(pmsg[22]).arg(pmsg[23]).arg(pmsg[24]));
            ret += pzLine(LU(8, 65, langId), QString::number(pmsg[25]));
        }
        break;
    }

    case 0x40:   // 接替指挥结束
        ret = MU(0, langId) + QLatin1Char(':') + LU(7, 1, langId) + QStringLiteral("\r\n");
        ret += pzSpace(LU(7, 2, langId),
                       QStringLiteral("%1 %2").arg(pmsg[7] >> 4).arg(MU(26, langId)));
        break;

    case 0x41:   // 越级指挥结束
        ret = MU(0, langId) + QLatin1Char(':') + LU(7, 3, langId) + QStringLiteral("\r\n");
        ret += pzSpace(LU(7, 4, langId),
                       QStringLiteral("%1 %2").arg(pmsg[7] >> 4).arg(MU(26, langId)));
        ret += pzSpace(LU(7, 5, langId),
                       QStringLiteral("%1 %2").arg(pmsg[8] & 0x0f).arg(MU(27, langId)));
        break;

    case 0x44: {   // 瞄准点分划
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 7, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[11]));
        ret += QStringLiteral("       \r\n");
        for (int idx = 0; idx < pmsg[11]; ++idx) {
            ret += pzSpace(LU(8, 1, langId),
                           QStringLiteral("%1 %2 %3 %4")
                               .arg(pmsg[12] >> 4)
                               .arg(MU(26, langId))
                               .arg(pmsg[12] & 0x0f)
                               .arg(MU(27, langId)));
            year.y2[0] = pmsg[13];
            year.y2[1] = pmsg[14];
            ret += pzLine(LU(8, 8, langId), QString::number(year.y1));
        }
        break;
    }

    case 0x61: {   // 计划内/外射击口令（不含分组表，只有一条诸元）
        ret = MU(0, langId) + QLatin1Char(':') + LU(7, 7, langId) + QStringLiteral("\r\n");
        if (pmsg[7] - 1 == 0) {
            ret += pzLine(LU(7, 8, langId), LU(7, 9, langId));    // 计划内
        } else if (pmsg[7] - 1 == 1) {
            ret += pzLine(LU(7, 8, langId), LU(7, 10, langId));   // 计划外
        }
        ret += dealWithZYFS(pmsg[8] & 0x0f, LU(10, 16, langId), langId);
        if (pmsg[9] == 0) {
            ret += pzLine(LU(10, 17, langId), QStringLiteral("error"));
        } else if (pmsg[9] == 1) {
            ret += pzLine(LU(10, 17, langId), LU(8, 24, langId));   // 纯惯导
        } else if (pmsg[9] == 2) {
            ret += pzLine(LU(10, 17, langId), LU(8, 25, langId));   // 组合导航
        }
        ret += pzSpace(LU(8, 1, langId),
                       QStringLiteral("%1 %2 %3 %4")
                           .arg(pmsg[11] >> 4)
                           .arg(MU(26, langId))
                           .arg(pmsg[11] & 0x0f)
                           .arg(MU(27, langId)));
        ret += dealWithZhenDi(pmsg[12], LU(10, 19, langId), langId);
        ret += pzLine(LU(10, 20, langId), QString::number(pmsg[13]));
        ret += pzLine(LU(10, 21, langId), QString::number(pmsg[14]));
        int idx = 0;
        for (idx = 0; idx < pmsg[14]; ++idx) {
            const int p = 15 + idx * 5;
            if (p + 5 >= bytes.size()) {
                break;
            }
            ret += pzLine(LU(10, 50, langId),
                          QStringLiteral("%1%2%3%4")
                              .arg(static_cast<char>(pmsg[p]))
                              .arg(pmsg[p + 1] - '0', 0, 16)
                              .arg(pmsg[p + 2] - '0', 0, 16)
                              .arg(pmsg[p + 3] - '0', 0, 16));
            ret += pzLine(LU(10, 51, langId), QString::number(pmsg[p + 4]));
        }
        // 原程序用循环结束后的 i 继续取后面的字段（i-1 指向最后一条）
        const int tail = 20 + (idx - 1) * 5;
        if (tail >= 0 && tail + 7 < bytes.size()) {
            ret += pzLine(LU(10, 42, langId), QString::fromUtf8(kDzlx[pmsg[tail]]));
            ret += pzLine(LU(10, 43, langId), QString::number(pmsg[tail + 1]));
            if (pmsg[tail + 2] == 0) {
                ret += pzLine(LU(10, 44, langId), LU(8, 20, langId));
            } else if (pmsg[tail + 2] == 1) {
                ret += pzLine(LU(10, 44, langId), LU(8, 21, langId));
            }
            if (pmsg[tail + 3] == 0) {
                ret += pzLine(LU(10, 45, langId), LU(8, 22, langId));
            } else if (pmsg[tail + 3] == 1) {
                ret += pzLine(LU(10, 45, langId), LU(8, 23, langId));
                ret += pzSpace(MU(51, langId),
                               QStringLiteral("%1 %2 %3 %4 %5 %6")
                                   .arg(pmsg[tail + 4])
                                   .arg(LU(8, 62, langId))
                                   .arg(pmsg[tail + 5])
                                   .arg(LU(8, 63, langId))
                                   .arg(pmsg[tail + 6])
                                   .arg(LU(8, 64, langId)));
            }
        }
        break;
    }

    case 0x62: {   // 射击计划表（多组，组间长度按每组射击单元数累加）
        ret = MU(0, langId) + QLatin1Char(':') + MU(58, langId) + QStringLiteral("\r\n");
        ret += pzLine(MU(31, langId), QString::number(pmsg[7]));
        ret += QStringLiteral("       \r\n");
        int groupLength[4] = { 0, 0, 0, 0 };   // 原程序用 char a[3] 记录每组长度
        for (int idx = 0; idx < pmsg[7]; ++idx) {
            int length = 0;
            if (idx == 1) {
                length = 115 + 5 * groupLength[1];
            } else if (idx == 2) {
                length = 115 + 5 * groupLength[1] + 115 + 5 * groupLength[2];
            }
            const int base = 8 + length;
            if (base + 115 >= bytes.size()) {
                break;
            }
            ret += pzLine(MU(59, langId), QString::number(pmsg[base]));
            ret += pzLine(MU(60, langId), gbkText(pmsg + base + 1, 40));
            if (pmsg[base + 41] == 0) {
                ret += pzLine(LU(10, 44, langId), LU(8, 20, langId));
            } else if (pmsg[base + 41] == 1) {
                ret += pzLine(LU(10, 44, langId), LU(8, 21, langId));
            }
            if (pmsg[base + 42] == 0) {
                ret += pzLine(LU(10, 45, langId), LU(8, 22, langId));
            } else if (pmsg[base + 42] == 1) {
                ret += pzLine(LU(10, 45, langId), LU(8, 23, langId));
                ret += pzSpace(MU(51, langId),
                               QStringLiteral("%1 %2 %3 %4 %5 %6")
                                   .arg(pmsg[base + 43])
                                   .arg(LU(8, 62, langId))
                                   .arg(pmsg[base + 44])
                                   .arg(LU(8, 63, langId))
                                   .arg(pmsg[base + 45])
                                   .arg(LU(8, 64, langId)));
            }
            ret += pzLine(MU(31, langId), QString::number(pmsg[base + 47]));
            if ((pmsg[base + 48] & 0x0f) == 0) {
                ret += pzSpace(LU(8, 1, langId),
                               QStringLiteral("%1 %2")
                                   .arg(pmsg[base + 48] >> 4)
                                   .arg(MU(26, langId)));
            } else {
                ret += pzSpace(LU(8, 1, langId),
                               QStringLiteral("%1 %2 %3 %4")
                                   .arg(pmsg[base + 48] >> 4)
                                   .arg(MU(26, langId))
                                   .arg(pmsg[base + 48] & 0x0f)
                                   .arg(MU(27, langId)));
            }
            ret += dealWithZhenDi(pmsg[base + 49], LU(10, 19, langId), langId);
            ret += pzLine(LU(10, 20, langId), QString::number(pmsg[base + 50]));
            ret += pzLine(LU(10, 21, langId), QString::number(pmsg[base + 51]));
            groupLength[idx + 1] = pmsg[base + 51];

            int ji = 0;
            for (ji = 0; ji < pmsg[base + 51]; ++ji) {
                const int p = base + 52 + ji * 5;
                if (p + 5 >= bytes.size()) {
                    break;
                }
                ret += pzLine(LU(10, 50, langId),
                              QStringLiteral("%1%2%3%4")
                                  .arg(static_cast<char>(pmsg[p]))
                                  .arg(pmsg[p + 1] - '0', 0, 16)
                                  .arg(pmsg[p + 2] - '0', 0, 16)
                                  .arg(pmsg[p + 3] - '0', 0, 16));
                ret += pzLine(LU(10, 51, langId), QString::number(pmsg[p + 4]));
            }
            const int tail = base + 52 + ji * 5;
            if (tail + 12 < bytes.size()) {
                ret += pzLine(LU(10, 42, langId), QString::fromUtf8(kDzlx[pmsg[tail]]));
                ret += pzLine(LU(10, 43, langId), QString::number(pmsg[tail + 1]));
                ret += pzSpace(LU(8, 1, langId),
                               QStringLiteral("%1 %2")
                                   .arg(pmsg[tail + 2] >> 4)
                                   .arg(MU(26, langId)));
                ret += dealWithZhenDi(pmsg[tail + 3], MU(53, langId), langId);
                ret += pzLine(MU(54, langId), QString::number(pmsg[tail + 4]));
                year.y2[0] = pmsg[tail + 5];
                year.y2[1] = pmsg[tail + 6];
                ret += pzLine(MU(55, langId),
                              QStringLiteral("%1-%2-%3 %4:%5:%6")
                                  .arg(year.y1).arg(pmsg[tail + 7]).arg(pmsg[tail + 8])
                                  .arg(pmsg[tail + 9]).arg(pmsg[tail + 10]).arg(pmsg[tail + 11]));
                const int count = pmsg[tail + 62];   // 原 pmsg[122+ji*5+length]
                for (int j = 0; j < count; ++j) {
                    const int q = tail + 12 + j * 10;   // 原 pmsg[72+ji*5+ij*10+length]
                    if (q + 10 >= bytes.size()) {
                        break;
                    }
                    juli.b[0] = pmsg[q];
                    juli.b[1] = pmsg[q + 1];
                    juli.b[2] = pmsg[q + 2];
                    juli.b[3] = pmsg[q + 3];
                    temp = MU(56, langId) + QStringLiteral(":[%1]").arg(juli.a);
                    juli.b[0] = pmsg[q + 4];
                    juli.b[1] = pmsg[q + 5];
                    juli.b[2] = pmsg[q + 6];
                    juli.b[3] = pmsg[q + 7];
                    temp += QStringLiteral("[%1]").arg(juli.a);
                    year.y2[0] = pmsg[q + 8];
                    year.y2[1] = pmsg[q + 9];
                    temp += QStringLiteral("[%1]\r\n").arg(year.y1);
                    ret += temp;
                }
                ret += pzLine(MU(57, langId), QString::number(pmsg[tail + 62]));
            }
        }
        break;
    }

    case 0x63: {   // 报告开始诸元（BRE3/BRE6/BRE8）
        ret = MU(0, langId) + QLatin1Char(':') + LU(8, 9, langId) + QStringLiteral("\r\n");
        ret += pzSpace(LU(8, 1, langId),
                       QStringLiteral("%1 %2 %3 %4")
                           .arg(pmsg[12] >> 4)
                           .arg(MU(26, langId))
                           .arg(pmsg[12] & 0x0f)
                           .arg(MU(27, langId)));
        ret += pzSpace(LU(8, 10, langId), QString::number(pmsg[13]));
        // 逐个射击单元，只保留弹种代号为 M/Y/F 的项（0x4D/0x59/0x46）
        int count = 0;
        for (int k = 0; k < pmsg[13]; ++k) {
            const int p = 14 + k * 5;
            if (p + 5 >= bytes.size()) {
                break;
            }
            if (pmsg[p] == 0x4D || pmsg[p] == 0x59 || pmsg[p] == 0x46) {
                ret += pzSpace(LU(8, 11, langId),
                               QStringLiteral("%1%2%3%4")
                                   .arg(static_cast<char>(pmsg[p]))
                                   .arg(pmsg[p + 1] - '0', 0, 16)
                                   .arg(pmsg[p + 2] - '0', 0, 16)
                                   .arg(pmsg[p + 3] - '0', 0, 16));
                ret += pzSpace(LU(8, 12, langId), QString::number(pmsg[p + 4]));
                ++count;
            }
        }
        // 原程序用 i-- 后以最后一个有效单元为基准读取后续字段
        const int i = count - 1;
        const int tail = 19 + i * 5;
        if (tail >= 0 && tail + 21 < bytes.size()) {
            ret += pzLine(LU(8, 2, langId), QString::fromUtf8(kDzlx[pmsg[tail]]));
            ret += pzLine(LU(8, 13, langId), QString::number(pmsg[tail + 1]));
            if (pmsg[tail + 2] == 0) {
                ret += pzLine(LU(8, 14, langId), LU(8, 20, langId));
            } else if (pmsg[tail + 2] == 1) {
                ret += pzLine(LU(8, 14, langId), LU(8, 21, langId));
            }
            if (pmsg[tail + 3] == 0) {
                ret += pzLine(LU(8, 15, langId),
                              QStringLiteral("%1 %2:%3:%4")
                                  .arg(LU(8, 22, langId)).arg(pmsg[tail + 4])
                                  .arg(pmsg[tail + 5]).arg(pmsg[tail + 6]));
            } else if (pmsg[tail + 3] == 1) {
                ret += pzLine(LU(8, 15, langId),
                              QStringLiteral("%1 %2:%3:%4")
                                  .arg(LU(8, 23, langId)).arg(pmsg[tail + 4])
                                  .arg(pmsg[tail + 5]).arg(pmsg[tail + 6]));
            }
            AZBL azbl;
            azbl.d[0] = pmsg[tail + 8];
            azbl.d[1] = pmsg[tail + 9];
            azbl.d[2] = pmsg[tail + 10];
            azbl.d[3] = pmsg[tail + 11];
            ret += pzSpace(LU(8, 26, langId), pzFloat(azbl.c, 2));   // 方向
            azbl.d[0] = pmsg[tail + 12];
            azbl.d[1] = pmsg[tail + 13];
            azbl.d[2] = pmsg[tail + 14];
            azbl.d[3] = pmsg[tail + 15];
            ret += pzSpace(LU(8, 17, langId), pzFloat(azbl.c, 2));   // 表尺
            azbl.d[0] = pmsg[tail + 16];
            azbl.d[1] = pmsg[tail + 17];
            azbl.d[2] = pmsg[tail + 18];
            azbl.d[3] = pmsg[tail + 19];
            ret += pzSpace(LU(8, 18, langId), pzFloat(azbl.c, 2));   // 引信
            if (pmsg[tail + 20] == 1) {
                ret += pzSpace(LU(8, 19, langId), LU(8, 24, langId));   // 纯惯导
            } else if (pmsg[tail + 20] == 2) {
                ret += pzSpace(LU(8, 19, langId), LU(8, 25, langId));   // 组合制导
            } else {
                ret += pzSpace(LU(8, 19, langId), QStringLiteral("error"));
            }
        }
        break;
    }

    default:
        ret = QStringLiteral("报文代号 0x%1 暂无解析（原程序未定义该分支）\r\n")
                  .arg(pmsg[6], 2, 16, QLatin1Char('0')).toUpper();
        break;
    }

    return ret;
}

// 文本入口：报文内容可能以十六进制文本保存（原共享内存里的格式）
QString decode(const QString &rawText, int flag, int langId)
{
    return decodeBytes(parseHexText(rawText), flag, langId);
}

} // namespace PzMsg
