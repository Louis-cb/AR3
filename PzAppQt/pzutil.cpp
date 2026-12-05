#include "pzutil.h"
#include "language.h"

#include <QStringList>
#include <QMessageBox>
#include <QPushButton>

#include <cmath>

namespace PzCoord {

// 原 StdAfx.h：const double PI(3.1415926);
const double PI = 3.1415926;
// 原 PzAppDlg.h：#define mil 6000.0
const double MIL = 6000.0;

// 原 StdAfx.h：#define deg2rad (atan(1)/45.0)、#define rad2deg (45.0/atan(1))
// 注意：原 StdAfx.cpp 里 XYtoBL/BLtoXY 有一部分角度换算直接用 PI/180（PI=3.1415926），
// 另一部分用 rad2deg 宏，两者末位略有差异。为了与老程序的换算结果完全一致，
// 这里逐个照抄：用 PI 的地方仍用 PI，用宏的地方仍用宏。
static inline double rad2deg(double rad) { return rad * (45.0 / std::atan(1.0)); }

// ---------------------------------------------------------------------------
// 原 StdAfx.cpp 第 40 行 XYtoBL()：UTM → 经纬度
// ---------------------------------------------------------------------------
bool XYtoBL(double X, double Y, double *weidu_B, double *jingdu_L, QString *error)
{
    // WGS84 椭球参数
    const double wgs_a = 6378137.0;                       // 长半轴
    const double wgs_f = 1.0 / 298.257223563;             // 扁率
    const double wgs_b = wgs_a * (1.0 - wgs_f);           // 短半轴
    const double wgs_e2 = 2.0 * wgs_f - std::pow(wgs_f, 2); // 第一偏心率的平方

    // UTM 投影参数
    const double m_u_FE = 500000.0;   // 东偏移
    double m_u_FN = 0.0;              // 北偏移（南半球要加 10000000）

    bool inRange = true;
    // 原程序注释：“处理卢旺达问题，打击目标点南北半球同时出现”
    if (X > 6000000.0 && X <= 9999999.0) {
        m_u_FN = 10000000.0;          // 南半球，约 -36°~0°
    } else if (X >= 0.0 && X <= 6000000.0) {
        m_u_FN = 0.0;                 // 北半球，约 0°~54°
    } else {
        inRange = false;
        m_u_FN = 0.0;
        if (error != nullptr) {
            *error = LanguageManager::instance().isChinese()
                ? QStringLiteral("X超出卢旺达有效数据范围，数据转化有误，"
                                 "B[-36.0,54.0],X北纬范围[0,6000000]，X南纬范围(6000000,9999999]")
                : QStringLiteral("X is over range，B[-36.0,54.0]");
        }
    }

    const double m_u_K = 0.9996;      // UTM 比例因子
    double m_u_L0 = 0.0;              // 中央经度（弧度）

    // 带号由 Y 的前两位确定
    const double zonenum = static_cast<double>(static_cast<long>(Y / 1000000));

    m_u_L0 = zonenum * 6.0 - 3.0 - 180.0;   // 中央经度（度）
    m_u_L0 = m_u_L0 * PI / 180.0;           // 度转弧度（原程序用 PI/180）

    const double XL = Y - 1000000.0 * zonenum;   // 去掉带号

    // 下面开始换算（公式与原程序逐项一致）
    const double Mf = (X - m_u_FN) / m_u_K;

    const double Fai = Mf / (wgs_a * (1.0 - wgs_e2 / 4.0
                                      - 3.0 * std::pow(wgs_e2, 2) / 64.0
                                      - 5.0 * std::pow(wgs_e2, 3) / 256.0));

    const double e1 = (wgs_a - wgs_b) / (wgs_a + wgs_b);

    const double Bf = Fai
                      + (3.0 * e1 / 2.0 - 27.0 * std::pow(e1, 3) / 32.0) * std::sin(2.0 * Fai)
                      + (21.0 * std::pow(e1, 2) / 16.0 - 55.0 * std::pow(e1, 4) / 32.0) * std::sin(4.0 * Fai)
                      + 151.0 * std::pow(e1, 3) / 96.0 * std::sin(6.0 * Fai);

    const double Rf = wgs_a * (1.0 - wgs_e2)
                      / std::pow(1.0 - wgs_e2 * std::pow(std::sin(Bf), 2), 1.5);

    const double Nf = wgs_a / std::sqrt(1.0 - wgs_e2 * std::pow(std::sin(Bf), 2));

    const double Tf = std::pow(std::tan(Bf), 2);

    const double wgs_ep2 = std::pow(wgs_a / wgs_b, 2) - 1.0;

    const double Cf = wgs_ep2 * std::pow(std::cos(Bf), 2);

    const double D = (XL - m_u_FE) / (m_u_K * Nf);

    const double B = Bf - Nf * std::tan(Bf)
                     * (D * D / 2.0
                        - (5.0 + 3.0 * Tf + 10.0 * Cf - 4.0 * std::pow(Cf, 2) - 9.0 * wgs_ep2)
                              * std::pow(D, 4) / 24.0
                        + (61.0 + 90.0 * Tf + 298.0 * Cf + 45.0 * std::pow(Tf, 2)
                           - 252.0 * wgs_ep2 - 3.0 * std::pow(Cf, 2))
                              * std::pow(D, 6) / 720.0)
                     / Rf;

    const double L = m_u_L0
                     + (D - (1.0 + 2.0 * Tf + Cf) * std::pow(D, 3) / 6.0
                        + (5.0 - 2.0 * Cf + 28.0 * Tf - 3.0 * std::pow(Cf, 2)
                           + 8.0 * wgs_ep2 + 24.0 * std::pow(Tf, 2))
                              * std::pow(D, 5) / 120.0)
                           / std::cos(Bf);

    if (weidu_B != nullptr) {
        *weidu_B = rad2deg(B);   // 转成度
    }
    if (jingdu_L != nullptr) {
        *jingdu_L = rad2deg(L);
    }
    return inRange;
}

// ---------------------------------------------------------------------------
// 原 StdAfx.cpp 第 192 行 BLtoXY()：经纬度 → UTM
// ---------------------------------------------------------------------------
void BLtoXY(double B, double L, double *wgs84_X, double *wgs84_Y)
{
    // 原程序：B=B*PI/180.0; L=L*PI/180.0;（用 PI 而不是 deg2rad 宏）
    double Brad = B * PI / 180.0;
    double Lrad = L * PI / 180.0;

    // WGS84 椭球参数
    const double wgs_a = 6378137.0;
    const double wgs_f = 1.0 / 298.257223563;
    const double wgs_b = wgs_a * (1.0 - wgs_f);
    const double wgs_e2 = 2.0 * wgs_f - std::pow(wgs_f, 2);
    const double wgs_ep2 = std::pow(wgs_a / wgs_b, 2) - 1.0;
    const double wgs_N = wgs_a / std::sqrt(1.0 - wgs_e2 * std::pow(std::sin(Brad), 2));

    // UTM 投影参数
    const double m_u_FE = 500000.0;
    double m_u_FN = 0.0;
    if (Brad < 0.0) {
        m_u_FN = 10000000.0;   // 南纬
    }
    const double m_u_K = 0.9996;

    // 带号由经度确定（原程序：(L*180/PI+180)/6 取整 +1，L 这时已是弧度）
    const double zonenum =
        static_cast<double>(static_cast<int>((Lrad * 180.0 / PI + 180.0) / 6.0)) + 1.0;
    const double wgs_L0 = (zonenum * 6.0 - 3.0 - 180.0) * PI / 180.0;   // 中央经度（弧度）

    const double T = std::pow(std::tan(Brad), 2);
    const double C = wgs_ep2 * std::pow(std::cos(Brad), 2);
    const double A = (Lrad - wgs_L0) * std::cos(Brad);
    const double M = wgs_a
                     * ((1.0 - wgs_e2 / 4.0 - 3.0 * std::pow(wgs_e2, 2) / 64.0
                         - 5.0 * std::pow(wgs_e2, 3) / 256.0) * Brad
                        - (3.0 * wgs_e2 / 8.0 + 3.0 * std::pow(wgs_e2, 2) / 32.0
                           + 45.0 * std::pow(wgs_e2, 3) / 1024.0) * std::sin(2.0 * Brad)
                        + (15.0 * std::pow(wgs_e2, 2) / 256.0
                           + 45.0 * std::pow(wgs_e2, 3) / 1024.0) * std::sin(4.0 * Brad)
                        - 35.0 * std::pow(wgs_e2, 3) * std::sin(6.0 * Brad) / 3072.0);

    double X = m_u_FN + m_u_K
               * (M + wgs_N * std::tan(Brad)
                          * (A * A / 2.0
                             + (5.0 - T + 9.0 * C + 4.0 * C * C) * std::pow(A, 4) / 24.0)
                  + (61.0 - 58.0 * T + T * T + 600.0 * C - 330.0 * wgs_ep2) * std::pow(A, 6) / 720.0);

    double Y = m_u_FE + m_u_K * wgs_N
               * (A + (1.0 - T + C) * std::pow(A, 3) / 6.0
                  + (5.0 - 18.0 * T + T * T + 72.0 * C - 58.0 * wgs_ep2) * std::pow(A, 5) / 120.0);

    Y = Y + 1000000.0 * zonenum;   // 加带号

    // 原程序 B<0 时北偏移已体现在 X 上，这里保持同样做法
    if (wgs84_X != nullptr) {
        *wgs84_X = X;
    }
    if (wgs84_Y != nullptr) {
        *wgs84_Y = Y;
    }
}

} // namespace PzCoord

namespace PzText {

namespace {

// 原工程里的中文表都是 GBK 字面量，这里按 UTF-8 重写，文字与原件逐字一致。
QString fromTable(const char *const *table, int index, int count)
{
    if ((index < 0) || (index >= count)) {
        return QString();
    }
    return QString::fromUtf8(table[index]);
}

unsigned char lookup(const char *const *table, int count, const QString &text)
{
    for (int i = 0; i < count; ++i) {
        if (text == QString::fromUtf8(table[i])) {
            return static_cast<unsigned char>(i);
        }
    }
    return 0xff;
}

const char *const kTargetProp[] = {
    "炮兵阵地", "导弹阵地", "集结或行进地域", "集群装甲目标", "指挥机构", "通信枢纽",
    "军用机场", "防空兵阵地", "后勤保障基地", "交通枢纽", "电信中心",
    "发电厂和电力设施", "石油化工厂", "其它"
};
const int kTargetPropCount = 14;

const char *const kActiveState[] = { "重要", "很重要", "非常重要" };
const int kActiveStateCount = 3;

const char *const kDataMode[] = { "炮决定诸元", "营决定诸元", "连决定诸元" };
const int kDataModeCount = 3;

const char *const kPosType[] = { "发射阵地", "技术阵地", "机动阵地", "其它阵地" };
const int kPosTypeCount = 4;

const char *const kPosActive[] = { "发射阵地", "技术阵地", "机动阵地", "其他阵地" };
const int kPosActiveCount = 4;

const char *const kTargetNum[] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" };
const int kTargetNumCount = 10;

const char *const kTargetCode[] = {
    "P001", "P002", "P003", "P004", "P005", "P006", "P007", "P008", "P009", "P010"
};
const int kTargetCodeCount = 10;

const char *const kRocketType[] = { "BRC4", "BRC3", "FD140", "FD220", "FD280" };
const int kRocketTypeCount = 5;

// 注意：原 RocketTypeBack() 只认 FD140/FD220/FD280 三种，序号 0~2；
// 而 RocketTypeBackContent() 的表是 5 种（BRC4/BRC3/FD140/FD220/FD280）。
// 原程序就是这么写的（弹种下拉框索引与报文里的弹种编号不是同一套），这里保持原样。
const char *const kRocketTypeBackIn[] = { "FD140", "FD220", "FD280" };
const int kRocketTypeBackInCount = 3;

const char *const kFireMode[] = { "车内", "车外" };
const int kFireModeCount = 2;

const char *const kFireOccasion[] = { "按照指挥信号放", "按照射击时间放" };
const int kFireOccasionCount = 2;

const char *const kBzd[] = { "弹药补给点", "油料补给点", "维修分队", "气象保障分队" };
const int kBzdCount = 4;

const char *const kGuideMode[] = { "", "纯惯导", "组合导航" };
const int kGuideModeCount = 3;

} // namespace

unsigned char targetPropertyId(const QString &text)
{
    return lookup(kTargetProp, kTargetPropCount, text);
}

QString targetPropertyName(unsigned char proid)
{
    return fromTable(kTargetProp, proid, kTargetPropCount);
}

unsigned char targetActiveState(const QString &text)
{
    // 原 Target_ActiveState() 的 for 循环没有花括号，return 0xff 也在循环体内，
    // 结果就是“只有第 0 项能匹配，其余一律返回 0xff”。这是原程序遗留的行为，
    // 为了与老版本保持一致，这里照原样实现（不是移植笔误）。
    return lookup(kActiveState, 1, text);
}

QString targetActiveContent(unsigned char state)
{
    return fromTable(kActiveState, state, kActiveStateCount);
}

unsigned char dataModeBack(const QString &text)
{
    return lookup(kDataMode, kDataModeCount, text);
}

QString dataModeBackContent(unsigned char state)
{
    return fromTable(kDataMode, state, kDataModeCount);
}

unsigned char positionTypeBack(const QString &text)
{
    return lookup(kPosType, kPosTypeCount, text);
}

QString positionTypeBackContent(unsigned char state)
{
    return fromTable(kPosType, state, kPosTypeCount);
}

QString positionActiveContent(unsigned char state)
{
    return fromTable(kPosActive, state, kPosActiveCount);
}

unsigned char targetNumberBack(const QString &text)
{
    return lookup(kTargetNum, kTargetNumCount, text);
}

QString targetNumberBackContent(unsigned char state)
{
    return fromTable(kTargetNum, state, kTargetNumCount);
}

unsigned char targetCodeBack(const QString &text)
{
    return lookup(kTargetCode, kTargetCodeCount, text);
}

QString targetCodeBackContent(unsigned char state)
{
    return fromTable(kTargetCode, state, kTargetCodeCount);
}

unsigned char rocketTypeBack(const QString &text)
{
    return lookup(kRocketTypeBackIn, kRocketTypeBackInCount, text);
}

QString rocketTypeBackContent(unsigned char state)
{
    return fromTable(kRocketType, state, kRocketTypeCount);
}

QString rocketTypeComboText(int index)
{
    return fromTable(kRocketType, index, kRocketTypeCount);
}

unsigned char fireModeBack(const QString &text)
{
    return lookup(kFireMode, kFireModeCount, text);
}

QString fireModeBackContent(unsigned char state)
{
    return fromTable(kFireMode, state, kFireModeCount);
}

unsigned char fireOccasionBack(const QString &text)
{
    return lookup(kFireOccasion, kFireOccasionCount, text);
}

QString fireOccasionBackContent(unsigned char state)
{
    return fromTable(kFireOccasion, state, kFireOccasionCount);
}

QString bzdName(unsigned char proid)
{
    return fromTable(kBzd, proid, kBzdCount);
}

unsigned char guideModeBack(const QString &text)
{
    return lookup(kGuideMode, kGuideModeCount, text);
}

QString guideModeBackContent(unsigned char state)
{
    return fromTable(kGuideMode, state, kGuideModeCount);
}

// 原 PzAppDlgDlg.cpp 第 53~72 行的全局字符串表
QStringList decideModeTexts()
{
    return QStringList()
        << QStringLiteral(" 炮决定开始诸元")
        << QStringLiteral(" 连决定开始诸元")
        << QStringLiteral(" 营决定开始诸元");
}

QStringList timeModeTexts()
{
    return QStringList() << QStringLiteral("人工对时") << QStringLiteral("GPS对时");
}

QStringList battleTypeTexts()
{
    return QStringList() << QStringLiteral("防御") << QStringLiteral("进攻");
}

QStringList ammoTypeTexts()
{
    return QStringList() << QStringLiteral("BRC4") << QStringLiteral("BRC3")
                         << QStringLiteral("FD140") << QStringLiteral("FD220")
                         << QStringLiteral("FD280");
}

QStringList coordinateTypeTexts()
{
    return QStringList() << QStringLiteral("84坐标") << QStringLiteral("54坐标");
}

} // namespace PzText

namespace PzMsg {

bool confirm(QWidget *parent, const QString &title, const QString &text, bool defaultYes)
{
    const bool zh = LanguageManager::instance().isChinese();

    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Question);
    box.setText(text);

    QPushButton *yes = box.addButton(zh ? QStringLiteral("是") : QStringLiteral("Yes"),
                                     QMessageBox::AcceptRole);
    QPushButton *no = box.addButton(zh ? QStringLiteral("否") : QStringLiteral("No"),
                                    QMessageBox::RejectRole);
    box.setDefaultButton(defaultYes ? yes : no);
    box.exec();

    return box.clickedButton() == yes;
}

void information(QWidget *parent, const QString &title, const QString &text)
{
    const bool zh = LanguageManager::instance().isChinese();

    QMessageBox box(parent);
    box.setWindowTitle(title);
    box.setIcon(QMessageBox::Information);
    box.setText(text);
    box.addButton(zh ? QStringLiteral("确定") : QStringLiteral("OK"),
                  QMessageBox::AcceptRole);
    box.exec();
}

} // namespace PzMsg
