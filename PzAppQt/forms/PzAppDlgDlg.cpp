#include "PzAppDlgDlg.h"
#include "ui_PzAppDlgDlg.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzlight.h"
#include "pzpaths.h"
#include "pzutil.h"

#include <QFile>
#include <QLabel>

namespace {

// 原程序用 AR3hh\res\{red,green,yellow,gray}.bmp 三张 20x20 位图做指示灯，
// 取色即下面对应颜色。Qt 版直接用同色背景绘制，省掉位图文件（Linux 下同样有效）。
const char *const kGrayStyle   = "background-color:#808080;border:1px solid #606060;";
const char *const kGreenStyle  = "background-color:#00ff00;border:1px solid #606060;";
const char *const kRedStyle    = "background-color:#ff0000;border:1px solid #606060;";
const char *const kYellowStyle = "background-color:#ffff00;border:1px solid #606060;";

} // namespace

PzAppDlgDlg::PzAppDlgDlg(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PzAppDlgDlg)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog() 末尾：读 Addr.add 得到营-连-炮-通信方式，
    // 再按 sysconfig->selfinfo.bzzhan = 连号*16 + 炮号 记下本车站号。
    QFile addrFile(pzDataFile(QStringLiteral("Addr.add")));
    if (addrFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QStringList parts = QString::fromLocal8Bit(addrFile.readAll()).trimmed()
                                      .split(QLatin1Char('-'));
        addrFile.close();
        if (parts.size() >= 3) {
            const int lianhao = parts.at(1).toInt();
            const int paohao = parts.at(2).toInt();
            m_bzzhan = lianhao * 16 + paohao;
        }
    }
    // 原程序这一句是 sysconfig->selfinfo.bzzhan=lianhao*16+paohao;（OnInitDialog 里）
    // 各界面（初始设定/发控/报文处理/弹道解算）都会读这个站码，所以必须写进共享数据。
    pzSysConfig()->selfinfo.bzzhan = static_cast<BYTE>(m_bzzhan);

    // 原 OnInitDialog() 里的 SetFontPic()：各单体自检指示灯先全部置灰
    resetIndicators();

    // 原 ON_BN_CLICKED(IDC_SENDCHECK, OnSendcheck)
    connect(ui->IDC_SENDCHECK, &QPushButton::clicked, this, &PzAppDlgDlg::onSendCheckClicked);
}

PzAppDlgDlg::~PzAppDlgDlg()
{
    delete ui;
}

// 由某个“状态码”选灯色的小工具已内联到各 case 里，这里只保留 setLight/resetIndicators

void PzAppDlgDlg::setLight(const char *indicatorName, LightState state)
{
    // 原 CPzAppDlgDlg::SetFontPic()（原文件 783~836 行）以及自检各分支里的
    // SetBitmap(LoadImage(0, GRAY/GREEN/RED/YELLOWLIGHT_DIRECT, ...))：
    // 4 张 bmp 在 AR3hh\res\ 下，Qt 版由 pzlight 统一加载（素材已复制到 data/AR3hh/res/）。
    pzSetLightByName(this, indicatorName, static_cast<int>(state));
}

// 协议层（PzProtocol）解析完报文后要求主界面刷新。
// 对应原 CPzAppDlgDlg::OnInitPage(WM_INITPAGE) 的各个 case —— 原函数也是直接读
// pzdata.h 里那几个全局结构（zitaijiao / fankui / navig_result / sys->define），
// 所以这里只是把“读全局并写界面”这一步接上，格式化逻辑都在 updateXxx 里。
void PzAppDlgDlg::updateFromProtocol(int which, int param)
{
    switch (which) {
    case 1:   // 火炮当前状态（横倾/纵倾）
        updateGunTilt(zitaijiao.hengqing, zitaijiao.zongqing);
        break;
    case 4:   // 定向管方位/表尺反馈
        updateGunFeedback(fankui.AZ, fankui.BL);
        break;
    case 5:   // 惯导导航结果
        updateNavigationResult(navig_result.GDNAVIGX, navig_result.GDNAVIGY,
                               navig_result.GDNAVIGH, navig_result.dingxiangjiao);
        break;
    case 3:   // 任务参数：基准射向
        updateBaseFireDirection(pzSys()->define.jzsx);
        break;
    default:
        break;
    }
}

// 原 CPzAppDlgDlg::SetFontPic()
void PzAppDlgDlg::resetIndicators()
{
    setLight("IDC_STA_FIRECOM", LightGray);   // 火控计算机
    setLight("IDC_STA_SD",      LightGray);   // 随动系统
    setLight("IDC_STA_GD",      LightGray);   // 惯导装置
    setLight("IDC_STA_RYW",     LightGray);   // 右箱药温装置
    setLight("IDC_STA_LYW",     LightGray);   // 左箱药温装置
    setLight("IDC_STA_GNDCTRL", LightGray);   // 地面发控装置
    setLight("IDC_STA_GNSS",    LightGray);   // GNSS 装置
}

// 原 CPzAppDlgDlg::OnSelfCheck(wParam, lParam)
void PzAppDlgDlg::onSelfCheck(int which, int state)
{
    switch (which) {
    case 2:   // 火控计算机：1 正确绿 / 0 错误红 / 2 未检测到灰
        if (state == 1)      setLight("IDC_STA_FIRECOM", LightGreen);
        else if (state == 0) setLight("IDC_STA_FIRECOM", LightRed);
        else if (state == 2) setLight("IDC_STA_FIRECOM", LightGray);
        break;

    case 3:   // 随动系统：0 正确绿 / 1 错误红 / 2 未检测到灰
        if (state == 0)      setLight("IDC_STA_SD", LightGreen);
        else if (state == 1) setLight("IDC_STA_SD", LightRed);
        else if (state == 2) setLight("IDC_STA_SD", LightGray);
        break;

    case 4:   // 惯导装置：0 正确绿 / 1 错误红 / 2 未检测到灰
        if (state == 0)      setLight("IDC_STA_GD", LightGreen);
        else if (state == 1) setLight("IDC_STA_GD", LightRed);
        else if (state == 2) setLight("IDC_STA_GD", LightGray);
        break;

    case 5:   // 药温装置：0 右箱正确 / 1 右箱错误 / 2 左箱正确 / 3 左箱错误
        if (state == 0)      setLight("IDC_STA_RYW", LightGreen);
        else if (state == 1) setLight("IDC_STA_RYW", LightRed);
        else if (state == 2) setLight("IDC_STA_LYW", LightGreen);
        else if (state == 3) setLight("IDC_STA_LYW", LightRed);
        break;

    case 6:   // 地面发控：各板卡全部为 1 才算正常（原程序直接判断 dm_selfcheck 的 10 个字段）
        setLight("IDC_STA_GNDCTRL", (state == 1) ? LightGreen : LightRed);
        break;

    case 7:   // GNSS：0 正确绿 / 1 错误红 / 2 未检测到灰
        if (state == 0)      setLight("IDC_STA_GNSS", LightGreen);
        else if (state == 1) setLight("IDC_STA_GNSS", LightRed);
        else if (state == 2) setLight("IDC_STA_GNSS", LightGray);
        break;

    default:
        break;
    }
}

// 原 CPzAppDlgDlg::OnSendcheck()：先复位指示灯，再发 7 条自检命令（间隔 100~500ms）。
void PzAppDlgDlg::onSendCheckClicked()
{
    resetIndicators();
    emit selfCheckRequested();
}

// 原 OnInitPage() case 1：火炮当前状态
void PzAppDlgDlg::updateGunTilt(double hengQing, double zongQing)
{
    // 原程序：横倾、纵倾超过 ±50mil 认为超界，提示后直接 return（不刷新数值）
    if (hengQing > 50.0 || hengQing < -50.0) {
        emit statusMessage(LanguageManager::instance().text("mainpage", "IDC_STATIC_JiZSX", 1));
        return;
    }
    if (zongQing > 50.0 || zongQing < -50.0) {
        emit statusMessage(LanguageManager::instance().text("mainpage", "IDC_STATIC_JiZSX", 2));
        return;
    }

    ui->IDC_STA_HQVAL->setText(QString::number(hengQing, 'f', 2));   // 原 %1.2f
    ui->IDC_STA_ZQVAL->setText(QString::number(zongQing, 'f', 2));
}

// 原 OnInitPage() case 4：定向管方位/表尺反馈
void PzAppDlgDlg::updateGunFeedback(double dxgfw, double dxgbc)
{
    // 方位：0~6000mil（负值原程序已加 6000）
    if (dxgfw > PzCoord::MIL || dxgfw < 0.0) {
        emit statusMessage(LanguageManager::instance().text("mainpage", "IDC_STATIC_JiZSX", 3));
        return;
    }
    // 表尺：-18~1083.3mil
    if (dxgbc > 1083.3 || dxgbc < -18.0) {
        emit statusMessage(LanguageManager::instance().text("mainpage", "IDC_STATIC_JiZSX", 4));
    }

    ui->IDC_STA_DXGFW->setText(QString::number(dxgfw, 'f', 1));   // 原 %1.1f
    ui->IDC_STA_DXGBC->setText(QString::number(dxgbc, 'f', 1));
}

// 原 OnInitPage() case 5：惯导导航结果
void PzAppDlgDlg::updateNavigationResult(long gdNavX, long gdNavY, short gdNavH,
                                         unsigned int dingxiangjiao)
{
    // 惯导给的是 0.000001 度单位的经度/纬度
    const double jingdu = static_cast<double>(gdNavX) / 1000000.0;
    const double weidu = static_cast<double>(gdNavY) / 1000000.0;

    // 原程序这里调用 BLtoXY(weidu, jingdu, utmx, utmy)，已移植到 pzutil.cpp
    double utmx = 0.0;
    double utmy = 0.0;
    PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

    const long x = static_cast<long>(utmx + 0.5);   // 北向
    const long y = static_cast<long>(utmy + 0.5);   // 东向
    const long h = gdNavH;

    // 车体北向角 = 惯导定向角（0.001 度）/ 1000 * mil / 360
    const double ctbxj = static_cast<double>(dingxiangjiao) / 1000.0 * PzCoord::MIL / 360.0;

    ui->IDC_STA_CTBXJ->setText(QString::number(ctbxj, 'f', 1));   // 原 %1.1f
    ui->IDC_STA_PPX->setText(QString::number(x));
    ui->IDC_STA_PPY->setText(QString::number(y));
    ui->IDC_STA_PPH->setText(QString::number(h));
}

// 原 OnInitPage() case 3 / lParam==1：基准射向
void PzAppDlgDlg::updateBaseFireDirection(int jzsx)
{
    ui->IDC_STATIC_JZSX->setText(QString::number(jzsx));
}

// 原 OnInitPage() case 3 / lParam==3：当前射击口令
void PzAppDlgDlg::updateShootCommand(int positionNum, const QString &targetNum,
                                     int rocketNum, const QString &rocketTypeName)
{
    // 原程序用 "%2d" 格式化，这里保留两位宽度的观感
    ui->IDC_STATIC_PosNum->setText(QStringLiteral("%1").arg(positionNum, 2, 10, QLatin1Char(' ')));
    ui->IDC_STATIC_TarNum->setText(targetNum);
    ui->IDC_STATIC_RocketNum->setText(QStringLiteral("%1").arg(rocketNum, 2, 10, QLatin1Char(' ')));
    ui->IDC_STATIC_RocketType->setText(rocketTypeName);
}
