#include "ShowZhygd.h"
#include "ui_ShowZhygd.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStringList>

namespace {

// 原 lang[9].MenuUnit[nth][lang_flg]，节名 QueryData
QString langEntry(int nth)
{
    return LanguageManager::instance().entry("QueryData", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 96 行）。
// 原文顺序：SetWindowText("ZhygdDlg") → ReadMemZhygd() → LanguageChangeShowZhygd(lang_flg-1)
ShowZhygd::ShowZhygd(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowZhygd)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("ZhygdDlg"))
    setWindowTitle(QStringLiteral("ZhygdDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowZhygd::onBtnClose);

    readMemZhygd();
    languageChangeShowZhygd(pzLangId());
}

ShowZhygd::~ShowZhygd()
{
    delete ui;
}

// 对应原 CShowZhygd::OnCancel()（原文件第 71 行）：空实现，ESC/关闭按钮不退出。
void ShowZhygd::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 85 行）：原实现直接 CDialog::OnCancel()，没有别的清理。
void ShowZhygd::onBtnClose()
{
    accept();
}

// 对应原 ReadMemZhygd()（原文件第 114 行）：从 sys->define（指挥员规定）取数据填控件。
// 原程序这里用三张本地表 zdlx1[]（战斗类型）/ dzlx1[]（弹种）/ syzb1[]（坐标系），
// 内容与 PzText::battleTypeTexts()/ammoTypeTexts()/coordinateTypeTexts() 完全一致，
// Qt 版直接用公共字典。原程序用下标直接访问数组，越界会读越界，这里 value() 越界返回空串。
void ShowZhygd::readMemZhygd()
{
    const COMMANDER &define = pzSys()->define;
    const QStringList battleType = PzText::battleTypeTexts();      // 原 zdlx1[]：防御 / 进攻
    const QStringList ammoType = PzText::ammoTypeTexts();          // 原 dzlx1[]：BRC4…FD280
    const QStringList coorType = PzText::coordinateTypeTexts();    // 原 syzb1[]：84坐标 / 54坐标

    ui->IDC_ZDLX->setText(battleType.value(define.ammotype));      // 战斗类型
    ui->IDC_DANZHONG->setText(ammoType.value(define.dantype));     // 弹种
    ui->IDC_DYXE->setText(QString::number(define.dylimit));        // 弹药限额
    ui->IDC_JZSX->setText(QString::number(define.jzsx));           // 基准射向(mil)

    // 左右射界存的是 0.1mil，界面显示整数 mil：原 int(leftlimit/10.0+0.5)
    ui->IDC_LFXSJ->setText(QString::number(static_cast<int>(define.leftlimit / 10.0 + 0.5)));
    ui->IDC_RFXSJ->setText(QString::number(static_cast<int>(define.rightlimit / 10.0 + 0.5)));

    // 最大/最小射距离：2017-8-30 起直接取整，不再 /10.0+0.5（原注释如此）
    ui->IDC_MAXJULI->setText(QString::number(static_cast<int>(define.maxdis)));
    ui->IDC_MINJULI->setText(QString::number(static_cast<int>(define.mindis)));

    ui->IDC_COOR->setText(coorType.value(define.coor_type));       // 使用坐标系
}

// 对应原 LanguageChangeShowZhygd(LPARAM lParam)（原文件第 150 行）：
// 切换语言后重设 9 个标签、退出按钮，并按当前数据重新取“使用坐标系/战斗类型”的文案。
void ShowZhygd::languageChangeShowZhygd(int flag)
{
    // 原函数用 lParam 作 lang[9] 的语言下标；Qt 版当前语言由 LanguageManager 统一提供，
    // flag 只用于和原函数签名对照，不参与取值。
    Q_UNUSED(flag);

    const struct { QLabel *label; int nth; } captions[] = {
        { ui->IDC_STATIC_ZDLX,    45 },   // 战斗类型：
        { ui->IDC_STATIC_DanZ,    46 },   // 弹种：
        { ui->IDC_STATIC_DYXE,    47 },   // 弹药限额：
        { ui->IDC_STATIC_JZSX,    48 },   // 基准射向：
        { ui->IDC_STATIC_LFXSJ,   49 },   // 左方向射界：
        { ui->IDC_STATIC_RFXSJ,   50 },   // 右方向射界：
        { ui->IDC_STATIC_MINJULI, 51 },   // 最小射距离：
        { ui->IDC_STATIC_MAXJULI, 52 },   // 最大射距离：
        { ui->IDC_STATIC_COOR,    53 },   // 使用坐标系：
    };
    for (const auto &item : captions) {
        item.label->setText(langEntry(item.nth));
        pzFitText(item.label);
    }

    // 原 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][lParam]) = “退出(&E)”
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);

    // 使用坐标系：原程序按 sys->define.coor_type 现取文案（其它值保持原内容不变）
    if (pzSys()->define.coor_type == 0) {
        ui->IDC_COOR->setText(langEntry(56));      // 84坐标
    } else if (pzSys()->define.coor_type == 1) {
        ui->IDC_COOR->setText(langEntry(57));      // 54坐标
    }

    // 战斗类型：原程序按 sys->define.ammotype 现取文案
    if (pzSys()->define.ammotype == 0) {
        ui->IDC_ZDLX->setText(langEntry(54));      // 防御
    } else if (pzSys()->define.ammotype == 1) {
        ui->IDC_ZDLX->setText(langEntry(55));      // 进攻
    }
}

// 对应原 OnShowZhygdMsg(WPARAM wParam, LPARAM lParam)（原文件第 134 行）
void ShowZhygd::onShowZhygdMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        // 原函数只调用 LanguageChangeShowZhygd(lParam)，没有重读数据
        languageChangeShowZhygd(lParam);
        break;
    default:
        break;
    }
}
