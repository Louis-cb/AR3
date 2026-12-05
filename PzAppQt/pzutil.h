#ifndef PZUTIL_H
#define PZUTIL_H

#include <QString>
#include <QStringList>

class QWidget;

// 原工程 StdAfx.cpp / StdAfx.h 里的公共工具函数移植。
//
// 这些函数是原程序里被各界面反复调用的一部分“公共逻辑”，本身不依赖 MFC
// （只用到 double 运算和字符串比较），移植后各界面才能保持一致的行为：
//   * XYtoBL / BLtoXY：UTM 投影与经纬度的互换（原 StdAfx.cpp 第 40/192 行）；
//   * ReTar_ProID / Target_ActiveContent ... 等：报文里“代码 ↔ 中文名称”的互查表。
//
// 注意：数值常量与原工程严格一致（PI=3.1415926、rad2deg=45/atan(1)、
// UTM 比例因子 0.9996 等），不要改成更精确的常数，否则换算结果会和原程序差几十米。
namespace PzCoord {

// 原 StdAfx.h 的 const double PI(3.1415926)
extern const double PI;
// 原 PzAppDlg.h 的 #define mil 6000.0
extern const double MIL;

// 原 XYtoBL(double X, double Y, double &weidu_B, double &jingdu_L)：
// UTM 投影坐标（Y 带带号，8 位）→ 经纬度（单位：度）。
// 原函数在 X 超界时用 AfxMessageBox 弹提示；这里改为返回 false 并由 error 返回提示文字，
// 由界面决定怎么显示（原来的 m_u_FN 照样取 0，继续换算）。
bool XYtoBL(double X, double Y, double *weidu_B, double *jingdu_L, QString *error = nullptr);

// 原 BLtoXY(double B, double L, double &wgs84_X, double &wgs84_Y)：
// 经纬度（单位：度）→ UTM 投影坐标（Y 加带号）。
void BLtoXY(double B, double L, double *wgs84_X, double *wgs84_Y);

} // namespace PzCoord

// 原 StdAfx.cpp 里的“代码 ↔ 名称”互查表。
// 表项文字与原工程逐字一致；返回 0xff 表示“没有匹配项”（原程序同样返回 0xff）。
namespace PzText {

// 目标性质（炮兵阵地/导弹阵地/…）
unsigned char targetPropertyId(const QString &text);
QString targetPropertyName(unsigned char proid);

// 目标重要性（重要/很重要/非常重要）
unsigned char targetActiveState(const QString &text);
QString targetActiveContent(unsigned char state);

// 决定诸元方式（炮/营/连决定诸元）
unsigned char dataModeBack(const QString &text);
QString dataModeBackContent(unsigned char state);

// 阵地类型（发射/技术/机动/其它阵地）
unsigned char positionTypeBack(const QString &text);
QString positionTypeBackContent(unsigned char state);
QString positionActiveContent(unsigned char state);   // 原 Pos_ActiveContent，措辞略不同（其它阵地）

// 目标个数 / 弹数（1~10）
unsigned char targetNumberBack(const QString &text);
QString targetNumberBackContent(unsigned char state);

// 目标编号（P001~P010）
unsigned char targetCodeBack(const QString &text);
QString targetCodeBackContent(unsigned char state);

// 弹种（BRC4/BRC3/FD140/FD220/FD280，序号 0~4）
unsigned char rocketTypeBack(const QString &text);
QString rocketTypeBackContent(unsigned char state);
// 弹种下拉框顺序（原 PzAppDlgDlg.cpp 的 danzlx[]）
QString rocketTypeComboText(int index);

// 发射方式（车内/车外）
unsigned char fireModeBack(const QString &text);
QString fireModeBackContent(unsigned char state);

// 射击时机（按照指挥信号放/按照射击时间放）
unsigned char fireOccasionBack(const QString &text);
QString fireOccasionBackContent(unsigned char state);

// 保障点（弹药补给点/油料补给点/维修分队/气象保障分队）
QString bzdName(unsigned char proid);

// 制导方式（空/纯惯导/组合导航）
unsigned char guideModeBack(const QString &text);
QString guideModeBackContent(unsigned char state);

// 原 PzAppDlgDlg.cpp 顶部的一批全局字符串表，报文解析与各界面共用。
//   zyfs 决定开始诸元方式、dslx 对时方式、zdlx 阵地类型、dzlx 弹种、syzb 使用坐标
QStringList decideModeTexts();      // zyfs[]
QStringList timeModeTexts();        // dslx[]
QStringList battleTypeTexts();      // zdlx[]
QStringList ammoTypeTexts();        // dzlx[] / danzlx[]
QStringList coordinateTypeTexts();  // syzb[]

} // namespace PzText

// 原程序的 MessageBox / AfxMessageBox 都用 MB_YESNO、MB_OKCANCEL 这类标准按钮，
// 在中文 Windows 上显示的是“是/否/确定/取消”。Qt 自带的按钮文字来自 qt_zh_CN.qm 翻译，
// 没装翻译时一律显示 Yes/No/OK，和原程序观感不一致，所以在 Linux/Windows 下统一自己给按钮文字。
namespace PzMsg {

// 是否确认（原 MessageBox(..., MB_YESNO) / MB_OKCANCEL）
// defaultYes：原程序没写 MB_DEFBUTTON2 时默认落在第一个按钮（是/确定）。
bool confirm(QWidget *parent, const QString &title, const QString &text, bool defaultYes = true);

// 仅提示（原 AfxMessageBox(text) / MessageBox(text, "提示信息")）
void information(QWidget *parent, const QString &title, const QString &text);

} // namespace PzMsg

#endif // PZUTIL_H
