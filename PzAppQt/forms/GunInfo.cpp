#include "GunInfo.h"
#include "ui_GunInfo.h"

#include "StatusDlg.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzlight.h"
#include "pzutil.h"

#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace {

// 原程序用 AR3hh\res\{red,green,yellow,gray}.bmp 四张 20×20 位图做指示灯，
// 取色就是下面四种颜色。Qt 版不再 LoadImage，直接用同色背景画方块，
// 样式与 forms/PzAppDlgDlg.cpp 里 setLight() 的完全一致（灰色取 #808080）。
const char *const kGrayStyle   = "background-color:#808080;border:1px solid #606060;";
const char *const kGreenStyle  = "background-color:#00ff00;border:1px solid #606060;";
const char *const kRedStyle    = "background-color:#ff0000;border:1px solid #606060;";
const char *const kYellowStyle = "background-color:#ffff00;border:1px solid #606060;";

// 原 lang[节].MenuUnit[n][lang_flg] → LanguageManager::entry(节名, n)（当前语言）
QString langEntry(const char *section, int nth)
{
    return LanguageManager::instance().entry(section, nth);
}

// 原 lang[节].MenuUnit[n][语言列]（原文件第 951/957/1239 行这种写法）。
// 原结构 language 是 MenuUnit[70][5]，最多 5 种语言；本系统 languagenum=2，
// 只配了中文/英文两列（第 2 列及以后 ReadIniFile 从未填充），Qt 的 langdata.cpp
// 也只收了这两列，且 LanguageManager::entry() 始终按“当前语言”取词。
// 因此语言列参数只用于把调用处的下标夹到 0/1，不参与取词判断 ——
// 这样中文界面下仍是中文、英文界面下仍是英文，与原程序一致。
QString langEntryCol(const char *section, int nth, int langCol)
{
    Q_UNUSED(langCol);
    return LanguageManager::instance().entry(section, nth);
}

// 原 %1.1f（方位/表尺，一位小数）
QString format1(double value)
{
    return QString::number(value, 'f', 1);
}

// 原 DDX_Text(double) 的输出：MFC 里走 AfxTextFloatFormat(... DBL_DIG)，
// 等价于 "%.*g"（15 位有效数字）。例如 23.5 → "23.5"、23.0 → "23"，
// 不是固定 1 位、也不是 6 位小数。
QString formatDDouble(double value)
{
    return QString::number(value, 'g', 15);
}

// 原 hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL) SendMessage(...)。
// Qt 版没有窗口句柄：提示栏 StatusDlg 在 MainWindow 里是常驻子窗口，
// 这里沿父链对象树找它（找不到再翻所有顶层窗口），找到了就在构造函数里接线。
StatusDlg *findStatusBar(QWidget *from)
{
    for (QWidget *w = from; w != nullptr; w = w->parentWidget()) {
        if (StatusDlg *bar = w->findChild<StatusDlg *>()) {
            return bar;
        }
    }
    const QWidgetList tops = QApplication::topLevelWidgets();
    for (QWidget *top : tops) {
        if (StatusDlg *bar = top->findChild<StatusDlg *>()) {
            return bar;
        }
    }
    return nullptr;
}

} // namespace

// 构造函数：对应原 CGunInfo::OnInitDialog()（原文件第 174 行）。
// 原文顺序：CDialog::OnInitDialog() → SetWindowText("GunInfoDlg")
//           → MoveWindow(全屏 1/10 处) → SetFontPic()
GunInfo::GunInfo(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::GunInfo)
    , m_yaodewendu(0.0)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("GunInfoDlg"))：这个标题原来是 FindWindow 的键，
    // Qt 版界面之间用指针直接切换，标题保留原样只为和原程序对照。
    setWindowTitle(QStringLiteral("GunInfoDlg"));

    // 原 OnInitDialog 里按屏幕 1/10 处 MoveWindow 到 (0, cy/10)-(cx, cy*19/20)：
    // 本界面在 Qt 版里是 PageHost 的常驻页，位置/大小由 MainWindow::layoutChildren()
    // 统一决定，这里再 MoveWindow 会盖住菜单条，故略去。

    // 原构造函数里 {{AFX_DATA_INIT(CGunInfo)}} 把 m_nBCFK/m_nBCJS/m_nFWFK/m_nFWJS/
    // m_yaodewendu 清 0、m_cstring_zdbc/m_cstring_zdfw 清空，随后
    // CDialog::OnInitDialog() 的 UpdateData(FALSE) 会把 0 写进编辑框。
    // 那 4 个 float 和 2 个 CString 在原类里只出现在 DoDataExchange() 中，
    // OnGunInfoMsg() 从不读它们（数值都是 GetDlgItem()->SetWindowText() 直接写控件），
    // 所以这里只还原界面初值，不再保留这几个成员。
    ui->IDC_FWJS->setText(QStringLiteral("0"));
    ui->IDC_BCJS->setText(QStringLiteral("0"));
    ui->IDC_FWFK->setText(QStringLiteral("0"));
    ui->IDC_BCFK->setText(QStringLiteral("0"));
    ui->IDC_ZDFW->clear();   // 原 m_cstring_zdfw = _T("")
    ui->IDC_ZDBC->clear();   // 原 m_cstring_zdbc = _T("")
    updateYaowenEdit();      // 原 m_yaodewendu = 0.0 → UpdateData(FALSE)

    // 原 OnInitDialog()：SetFontPic();//设置
    setFontPic();

    // 原 OnOK()/OnCancel() 都是空实现（回车、ESC 都不关闭窗口）。
    // Qt 的 QDialog 里按钮默认 autoDefault，回车会把唯一/默认按钮按下去，
    // 这里关掉，保持“回车无效”；ESC 由 MainWindow 的全局事件过滤器处理。
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    ui->IDC_BUTTON_QYYW->setAutoDefault(false);
    ui->IDC_BUTTON_QZYW->setAutoDefault(false);
    ui->IDC_BUTTON2_QPJYW->setAutoDefault(false);

    // 原 BEGIN_MESSAGE_MAP(CGunInfo, CDialog) 里的四个 ON_BN_CLICKED
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &GunInfo::onBtnClose);
    connect(ui->IDC_BUTTON_QYYW, &QPushButton::clicked, this, &GunInfo::onButtonQyyw);
    connect(ui->IDC_BUTTON_QZYW, &QPushButton::clicked, this, &GunInfo::onButtonQzyw);
    connect(ui->IDC_BUTTON2_QPJYW, &QPushButton::clicked, this, &GunInfo::onButton2Qpjyw);

    // 原 ON_MESSAGE(WM_GUNINFO, OnGunInfoMsg)：消息由通信/解算模块发
    // （原 PzAppDlgDlg.cpp 用 ::FindWindow("GunInfoDlg") + ::SendMessage(WM_GUNINFO,...)）。
    // Qt 版没有消息循环，由上层直接调 onGunInfoMsg()。

    // 原超界提示：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
    //             ::SendMessage(hWnd, WM_STATUS, (WPARAM)&strTemp, 0);
    // Qt 版：找到常驻的提示栏，把 statusMessage 接到 StatusDlg::setMessage；
    // 找不到时只发信号（等价于原程序 FindWindow 返回 NULL 时什么都不做）。
    if (StatusDlg *bar = findStatusBar(this)) {
        connect(this, &GunInfo::statusMessage, bar, &StatusDlg::setMessage);
    }
}

GunInfo::~GunInfo()
{
    delete ui;
}

// 原 SetFontPic() 里 pWnd->ModifyStyle(0,SS_BITMAP) + SetBitmap(LoadImage(...))：
// 按状态色画方块。Qt 的 QLabel 用样式表即等价于原来的 20×20 位图。
void GunInfo::setLight(const char *indicatorName, LightState state)
{
    // 原 CGunInfo::SetFontPic() / 各个自检分支：从 AR3hh\\res\\{gray,green,red,yellow}.bmp
    // 读图后 SetBitmap 到 IDC_STATIC_*_PIC 上。Qt 版改由 pzlight 统一处理
    // （同样读这 4 张 bmp，按控件高度等比缩放绘制）；state 的取值顺序与 PzLightState 一致。
    pzSetLightByName(this, indicatorName, static_cast<int>(state));
}

// 原 UpdateData(FALSE)：把成员 m_yaodewendu 写回 IDC_EDIT_yaowen。
void GunInfo::updateYaowenEdit()
{
    ui->IDC_EDIT_yaowen->setText(formatDDouble(m_yaodewendu));
}

// 对应原 SetFontPic()（原文件第 203 行）。
// 原函数前半段（第 206~269 行）是 CreateFont + 给 22 个控件逐个 SetFont(&m_font)
// （宋体、20 像素、FW_BOLD）。Qt 版的字号与文字自适应统一由 pzApplyFixedFont() /
// pzFitText() 处理（见 pzfont.h），所以这里只保留后半段“控制图片显示”
// （第 271~401 行）：每个 *_PIC 都载入 gray.bmp，也就是上电全部置灰。
void GunInfo::setFontPic()
{
    setLight("IDC_STATIC_PLDY_PIC",   LightGray);   // PLC电源指示图片
    setLight("IDC_STATIC_QJD_PIC",    LightGray);   // 千斤顶放列指示图片
    setLight("IDC_STATIC_AUTO_PIC",   LightGray);   // 自动指示图片
    setLight("IDC_STATIC_SJQ_PIC",    LightGray);   // 射击区指示图片
    setLight("IDC_STATIC_QJDZC_PIC",  LightGray);   // 千斤顶支撑到位信号指示图片
    setLight("IDC_STATIC_CD_PIC",     LightGray);   // 传动指示图片
    setLight("IDC_STATIC_QJDSQ_PIC",  LightGray);   // 千斤顶收起指示图片
    setLight("IDC_STATIC_ZXCJ_PIC",   LightGray);   // 左箱插接信号指示图片
    setLight("IDC_STATIC_YXCJ_PIC",   LightGray);   // 右箱插接信号指示
    setLight("IDC_STATIC_JTDW1_PIC",  LightGray);   // 1号管弹解脱到位
    setLight("IDC_STATIC_JTDW2_PIC",  LightGray);   // 2号管弹解脱到位
    setLight("IDC_STATIC_JTDW3_PIC",  LightGray);   // 3号管弹解脱到位
    setLight("IDC_STATIC_JTDW4_PIC",  LightGray);   // 4号管弹解脱到位
    setLight("IDC_STATIC_JTDW5_PIC",  LightGray);   // 5号管弹解脱到位
    setLight("IDC_STATIC_JTDW6_PIC",  LightGray);   // 6号管弹解脱到位
    setLight("IDC_STATIC_JTDW7_PIC",  LightGray);   // 7号管弹解脱到位
    setLight("IDC_STATIC_JTDW8_PIC",  LightGray);   // 8号管弹解脱到位
    ///////2017-1-22 add
    setLight("IDC_STATIC_XJGDQJT_PIC", LightGray);  // 行军固定器解脱到位
    setLight("IDC_STATIC_ZXSJZS_PIC",  LightGray);  // 左箱锁紧指示
    setLight("IDC_STATIC_YXSJZS_PIC",  LightGray);  // 右箱锁紧指示
    setLight("IDC_STATIC_QDDSJ_PIC",   LightGray);  // 前挡弹锁紧指示
}

// 原 FindWindow("StatusDlg") + SendMessage(WM_STATUS, (WPARAM)&strTemp, 0)：
// 把提示文字交给提示栏（构造函数里已把本信号接到 StatusDlg::setMessage）。
void GunInfo::showStatus(const QString &text)
{
    emit statusMessage(text);
}

// 对应原 OnGunInfoMsg(WPARAM wParam, LPARAM lParam)（原文件第 411 行）。
// 注意：各 case 的绿/红/灰编码在原文里是逐个写死的，这里逐 case 照抄，
//       不做任何“统一化”（原文所有指示灯分支恰好都是 1 红 / 0 绿 / 2 灰）。
void GunInfo::onGunInfoMsg(int wParam, int lParam)
{
    float bc = 0.0f;
    float fw = 0.0f;

    switch (wParam)
    {
    case 0:   // 更新PLC电源状态（原文件第 420 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_PLDY_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_PLDY_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_PLDY_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 1:   // 更新1号管弹解脱到位状态（原文件第 447 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW1_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW1_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW1_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 2:   // 更新千斤顶放列状态（原文件第 474 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_QJD_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_QJD_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_QJD_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 3:   // 更新千斤顶支撑到位状态（原文件第 501 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_QJDZC_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_QJDZC_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_QJDZC_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 4:   // 更新自动指示状态（原文件第 528 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_AUTO_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_AUTO_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_AUTO_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 5:   // 更新传动指示状态（原文件第 555 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_CD_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_CD_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_CD_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 6:   // 更新射击区指示状态（原文件第 582 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_SJQ_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_SJQ_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_SJQ_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 7:   // 更新千斤顶收起状态（原文件第 609 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_QJDSQ_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_QJDSQ_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_QJDSQ_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 8:   // 更新2号管弹解脱到位状态（原文件第 636 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW2_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW2_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW2_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 9:   // 更新3号管弹解脱到位状态（原文件第 663 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW3_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW3_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW3_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 10:  // 更新4号管弹解脱到位状态（原文件第 690 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW4_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW4_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW4_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 11:  // 更新5号管弹解脱到位状态（原文件第 717 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW5_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW5_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW5_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 12:  // 更新6号管弹解脱到位状态（原文件第 744 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW6_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW6_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW6_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 13:  // 更新7号管弹解脱到位状态（原文件第 771 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW7_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW7_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW7_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 14:  // 更新左箱插接信号指示状态（原文件第 798 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_ZXCJ_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_ZXCJ_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_ZXCJ_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 15:  // 更新右箱插接信号指示状态（原文件第 825 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_YXCJ_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_YXCJ_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_YXCJ_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 16:  // 发送调炮数据（原文件第 854 行）
        // 原程序这里有一段 FindWindow("GunInfoDlg") + ShowWindow/BringWindowToTop，
        // 2011-8-5 已整段注释掉（“弹道界面发完调炮数据后，不转到火炮信息界面”），
        // 所以 Qt 版同样不切窗口。
        if (lParam == 0)   // 操瞄解算的方位表尺
        {
            fw = jiesuan.AZ;
            bc = jiesuan.BL;
            if (fw > PzCoord::MIL || fw < 0)   // 范围 0~6000mil
            {
                showStatus(langEntry("mainpage", 27));   // 解算方位超界
                return;
            }
            if (bc > 1083.3 || bc < -18)   // -1度~65度；小胡放到 -18mil（6000mil 制）2016-8-11
            {
                showStatus(langEntry("mainpage", 28));   // 解算表尺超界
                return;
            }
            ui->IDC_FWJS->setText(format1(fw));   // 原 %1.1f，解算方位
            ui->IDC_BCJS->setText(format1(bc));   // 原 %1.1f，解算表尺
        }
        else if (lParam == 1)   // 装定的表尺方位
        {
            fw = install.AZ;
            bc = install.BL;
            if (fw > PzCoord::MIL || fw < 0)   // 范围
            {
                showStatus(langEntry("mainpage", 29));   // 装定方位超界
                return;
            }
            if (bc > PzCoord::MIL || bc < 0)   // 范围（原程序装定表尺用的是 0~6000）
            {
                showStatus(langEntry("mainpage", 30));   // 装定表尺超界
                return;
            }
            ui->IDC_ZDFW->setText(format1(fw));   // 原 %1.1f，装定方位
            ui->IDC_ZDBC->setText(format1(bc));   // 原 %1.1f，装定表尺
        }
        else if (lParam == 2)   // 反馈的表尺方位，和调炮到位信息
        {
            fw = fankui.AZ;
            bc = fankui.BL;
            if (fw > PzCoord::MIL || fw < 0)   // 范围
            {
                showStatus(langEntry("mainpage", 31));   // 反馈方位超界
                return;
            }
            if (bc > 1083.3 || bc < -18)   // 范围，同解算表尺
            {
                showStatus(langEntry("mainpage", 32));   // 反馈表尺超界
                return;
            }
            ui->IDC_FWFK->setText(format1(fw));   // 原 %1.1f，反馈方位
            ui->IDC_BCFK->setText(format1(bc));   // 原 %1.1f，反馈表尺
            if (fankui.dwflag == 0)   // 0x00表示调炮不到位，0x01表示调炮到位
            {
                // 原程序：strTemp = lang[3].MenuUnit[30][lParam];（本分支 lParam == 2）
                // 原结构 language 是 MenuUnit[70][5]（最多 5 种语言），本系统 languagenum=2、
                // 只配了中文/英文两列。这里 lParam 是“数据组号”，却被原文当成“语言列”用，
                // 属于原程序的参数误用；这里把语言列夹到 0/1，取词仍按当前语言，
                // 中英两种语言下的显示都与原程序一致（详见 langEntryCol 的说明）。
                const int langCol = (lParam == 0) ? 0 : 1;
                ui->IDC_STATIC_DWZH->setText(langEntryCol("GunInfo", 30, langCol));   // 调炮不到位
            }
            else
            {
                const int langCol = (lParam == 0) ? 0 : 1;
                ui->IDC_STATIC_DWZH->setText(langEntryCol("GunInfo", 31, langCol));   // 调炮到位
            }
        }
        break;

    case 17:  // 药温（原文件第 962 行）
        // 原程序先 UpdateData(TRUE) 把编辑框内容读回 m_yaodewendu，紧接着就被
        // sys->yaowen.yao_temp/10.0 覆盖，等于白读；这里只做有意义的那一步。
        // （原文注释掉的 m_huanjwd 环境温度超界判断同样不迁：2016-8-22 已去掉环境温度。）
        m_yaodewendu = pzSys()->yaowen.yao_temp / 10.0;   // 0.1 单位 → 度
        if (m_yaodewendu > 55 || m_yaodewendu < -40)
        {
            showStatus(langEntry("mainpage", 34));   // 药温超界
            return;
        }
        updateYaowenEdit();   // 原 UpdateData(FALSE)
        break;

    case 18:  // 更新8号管弹解脱到位状态（原文件第 993 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_JTDW8_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_JTDW8_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_JTDW8_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 19:  // 行军固定器解脱到位（原文件第 1019 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_XJGDQJT_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_XJGDQJT_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_XJGDQJT_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 20:  // 左箱锁紧指示（原文件第 1045 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_ZXSJZS_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_ZXSJZS_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_ZXSJZS_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 21:  // 右箱锁紧指示（原文件第 1071 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_YXSJZS_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_YXSJZS_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_YXSJZS_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 22:  // 前挡弹锁紧指示（原文件第 1097 行）
        if (lParam == 1) {          // 错误，红灯
            setLight("IDC_STATIC_QDDSJ_PIC", LightRed);
        } else if (lParam == 0) {   // 正确，绿灯
            setLight("IDC_STATIC_QDDSJ_PIC", LightGreen);
        } else if (lParam == 2) {   // 未检测到，灰灯
            setLight("IDC_STATIC_QDDSJ_PIC", LightGray);
        } else {
            return;
        }
        break;

    case 100: // 语言切换（原文件第 1123 行）
        languageChangeGunInfo(lParam);
        break;

    default:
        break;
    }
    // 原函数末尾 DeleteObject(temp1)：Qt 版不载位图，没有需要释放的位图句柄。
}

// 对应原 LanguageChangeGunInfo(LPARAM lParam)（原文件第 1237 行）：
// 原程序用 SetDlgItemText(IDC_xxx, lang[3].MenuUnit[n][lParam]) 逐条改文案。
// 说明：本函数与 LanguageManager::apply() 做的是同一件事（apply 按对象名刷全程序），
// 保留它是因为原 WM_GUNINFO wParam=100 会显式调它；lParam（语言列）只保留在签名里，
// 实际取词走 LanguageManager 的“当前语言”。
void GunInfo::languageChangeGunInfo(int langId)
{
    ui->IDC_STATIC_GunInfo_ZDFW->setText(langEntryCol("GunInfo", 0, langId));    // 装定方位:
    ui->IDC_STATIC_GunInfo_ZDBC->setText(langEntryCol("GunInfo", 1, langId));    // 装定表尺:
    ui->IDC_STATIC_GunInfo_FWJS->setText(langEntryCol("GunInfo", 2, langId));    // 解算方位:
    ui->IDC_STATIC_GunInfo_BCJS->setText(langEntryCol("GunInfo", 3, langId));    // 解算表尺:
    ui->IDC_STATIC_GunInfo_FWFK->setText(langEntryCol("GunInfo", 4, langId));    // 反馈方位:
    ui->IDC_STATIC_GunInfo_BCFK->setText(langEntryCol("GunInfo", 5, langId));    // 反馈表尺:
    ui->IDC_STATIC_GunInfo_DWZT->setText(langEntryCol("GunInfo", 6, langId));    // 到位状态:

    // 原程序第 1247 行：只有“确实收到过反馈数据”时才显示到位状态文字
    // （没有反馈数据时结构体是 0，dwflag==0 会被误判成“调炮不到位”）。
    if (fankui.dwflag == 0 && fankui.AZ != 0 && fankui.BL != 0)
    {
        ui->IDC_STATIC_DWZH->setText(langEntryCol("GunInfo", 30, langId));   // 调炮不到位
    }
    else if (fankui.dwflag == 1)
    {
        ui->IDC_STATIC_DWZH->setText(langEntryCol("GunInfo", 31, langId));   // 调炮到位
    }
    else
    {
        ui->IDC_STATIC_DWZH->clear();
    }

    ui->IDC_STATIC_PLDY->setText(langEntryCol("GunInfo", 7, langId));     // PLC电源指示
    ui->IDC_STATIC_QJDZC->setText(langEntryCol("GunInfo", 8, langId));    // 千斤顶支撑到位信号指示
    ui->IDC_STATIC_QJD->setText(langEntryCol("GunInfo", 9, langId));      // 千斤顶放列指示
    ui->IDC_STATIC_QJDSQ->setText(langEntryCol("GunInfo", 10, langId));   // 千斤顶收起指示
    ui->IDC_STATIC_AUTO->setText(langEntryCol("GunInfo", 11, langId));    // 自动指示
    ui->IDC_STATIC_CD->setText(langEntryCol("GunInfo", 12, langId));      // 传动指示
    ui->IDC_STATIC_SJQ->setText(langEntryCol("GunInfo", 13, langId));     // 射击区指示
    ui->IDC_STATIC_ZXCJ->setText(langEntryCol("GunInfo", 14, langId));    // 左箱插接
    ui->IDC_STATIC_YXCJ->setText(langEntryCol("GunInfo", 15, langId));    // 右箱插接

    ui->IDC_STATIC_JTDW1->setText(langEntryCol("GunInfo", 16, langId));   // 1号管弹解脱到位
    ui->IDC_STATIC_JTDW2->setText(langEntryCol("GunInfo", 17, langId));   // 2号管弹解脱到位
    ui->IDC_STATIC_JTDW3->setText(langEntryCol("GunInfo", 18, langId));   // 3号管弹解脱到位
    ui->IDC_STATIC_JTDW4->setText(langEntryCol("GunInfo", 19, langId));   // 4号管弹解脱到位
    ui->IDC_STATIC_JTDW5->setText(langEntryCol("GunInfo", 20, langId));   // 5号管弹解脱到位
    ui->IDC_STATIC_JTDW6->setText(langEntryCol("GunInfo", 21, langId));   // 6号管弹解脱到位
    ui->IDC_STATIC_JTDW7->setText(langEntryCol("GunInfo", 22, langId));   // 7号管弹解脱到位
    ui->IDC_STATIC_JTDW8->setText(langEntryCol("GunInfo", 23, langId));   // 8号管弹解脱到位

    ui->IDC_BUTTON_QYYW->setText(langEntryCol("GunInfo", 24, langId));    // 取右药温
    ui->IDC_BUTTON_QZYW->setText(langEntryCol("GunInfo", 25, langId));    // 取左药温
    ui->IDC_BUTTON2_QPJYW->setText(langEntryCol("GunInfo", 26, langId));  // 取平均药温
    // 原程序第 1282 行 SetDlgItemText(IDC_STATIC_HuanJingWD, MenuUnit[27]) 已注释掉：
    // 2016-8-22 去掉环境温度，界面上也没有这个控件，这里不迁。
    ui->IDC_STATIC_GunInfo_YW->setText(langEntryCol("GunInfo", 28, langId));   // 药温
    ui->IDC_BTN_CLOSE->setText(langEntryCol("GunInfo", 29, langId));           // 退出(火炮信息)

    ///////2017-1-22 add
    ui->IDC_STATIC_XJGDQJT->setText(langEntryCol("GunInfo", 32, langId));      // 行军固定器解脱到位
    ui->IDC_STATIC_ZXSJZS->setText(langEntryCol("GunInfo", 33, langId));       // 左箱锁紧指示
    ui->IDC_STATIC_YXSJZS->setText(langEntryCol("GunInfo", 34, langId));       // 右箱锁紧指示
    ui->IDC_STATIC_QDDSJ->setText(langEntryCol("GunInfo", 35, langId));        // 前挡弹锁紧指示

    // 原文用固定字号，换语言后不加宽；Qt 版控件宽度是按中文画的，
    // 这里补一次自适应，避免英文文案显示不全（与 LanguageManager::apply() 一致）。
    pzFitChildTexts(this);
}

// 对应原 OnBtnClose()（原文件第 125 行）：
// 原实现是 ::ShowWindow(m_hWnd, SW_HIDE) + FindWindow("MenuDlg") 恢复菜单按钮
// + CMenuDlg::OnMainDlg("GunInfoDlg") 回主界面。Qt 版是常驻页面，
// 这里只发出 exitRequested()，由 MainWindow 负责切回主界面并恢复菜单按钮。
void GunInfo::onBtnClose()
{
    emit exitRequested();
}

// F9 切换语言后的统一刷新入口（MainWindow 调用）。
// 等价于原程序给 GunInfoDlg 发 WM_GUNINFO(100, lang_flg)：
//   wParam=100 → OnGunInfoMsg 里调 LanguageChangeGunInfo(lParam)。
// 注意 IDC_STATIC_DWZH（到位/不到位）这种“多词条运行期控件”必须由本函数按当前
// fankui.dwflag 重新取，不能让 LanguageManager::apply() 统一刷成第一条。
void GunInfo::retranslate()
{
    languageChangeGunInfo(pzLangId());
}

// 对应原 OnButtonQyyw()（原文件第 1138 行）：取右箱药温。
// 原程序先清空药温显示，再发 2 字节 CAN 帧（2016-9-12 把 Data[1] 由 0x01 改成 0x02）：
//   pSend.Data[0]=0x47; pSend.Data[1]=0x02;
//   if(YCHJ_SendString(4,0,pSend)!=1) AfxMessageBox(_T("send data error!"));
void GunInfo::onButtonQyyw()
{
    m_yaodewendu = 0.0;   // 清空药温界面 2016-9-19
    updateYaowenEdit();   // 原 UpdateData(FALSE)

    // CAN 通信层（YchjCanApp.dll 的 YCHJ_SendString(4, 0, pSend)）尚未移植：
    // 参数原样交给上层发送。没有任何接收者 = 原来的“设备打不开”，
    // 与原文 YCHJ_SendString 返回 !=1 时一样弹提示。
    const bool hasReceiver = (receivers(SIGNAL(canSendRequested(int,int))) > 0);
    emit canSendRequested(0x47, 0x02);
    if (!hasReceiver) {
        PzMsg::information(this,
                           LanguageManager::instance().isChinese()
                               ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           QStringLiteral("send data error!"));
    }
}

// 对应原 OnButtonQzyw()（原文件第 1171 行）：取左箱药温。
// 原程序先清空药温显示，再发 2 字节 CAN 帧（2016-9-12 把 Data[1] 由 0x02 改成 0x01）：
//   pSend.Data[0]=0x47; pSend.Data[1]=0x01;
void GunInfo::onButtonQzyw()
{
    m_yaodewendu = 0.0;   // 清空药温界面 2016-9-19
    updateYaowenEdit();   // 原 UpdateData(FALSE)

    const bool hasReceiver = (receivers(SIGNAL(canSendRequested(int,int))) > 0);
    emit canSendRequested(0x47, 0x01);
    if (!hasReceiver) {
        PzMsg::information(this,
                           LanguageManager::instance().isChinese()
                               ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           QStringLiteral("send data error!"));
    }
}

// 对应原 OnButton2Qpjyw()（原文件第 1204 行）：取平均药温。
// 原程序先清空药温显示，再发 2 字节 CAN 帧：
//   pSend.Data[0]=0x47; pSend.Data[1]=0x03;
void GunInfo::onButton2Qpjyw()
{
    m_yaodewendu = 0.0;   // 清空药温界面 2016-9-19
    updateYaowenEdit();   // 原 UpdateData(FALSE)

    const bool hasReceiver = (receivers(SIGNAL(canSendRequested(int,int))) > 0);
    emit canSendRequested(0x47, 0x03);
    if (!hasReceiver) {
        PzMsg::information(this,
                           LanguageManager::instance().isChinese()
                               ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           QStringLiteral("send data error!"));
    }
}
