#include "FireCtrl.h"
#include "ui_FireCtrl.h"
#include "PageBre3.h"
#include "PageBre6.h"
#include "PropertyPageBrc3.h"
#include "PropertyPageBrc4.h"
#include "language.h"
#include "pzfont.h"
#include "pzpaths.h"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QPushButton>
#include <QMessageBox>
#include <QProcess>
#include <QTimer>

// 原 FireCtrl.cpp 顶部的当前状态文字（中/英各一套）
static const char *kDqzt[] = {
    "发射前准备完成",
    "发射流程开始",
    "发射流程结束",
    "发射前准备流程开始",
    "                          "
};
static const char *kDqzt2[] = {
    "Pre-firing preparation Finish",
    "Begin firing flow",
    "Over firing flow",
    "Begin Pre-firing preparation",
    " "
};

// 弹种下拉框的 5 项（原资源 IDD_DLG_FIRECTRL 的 DLGINIT），
// 索引含义与原始程序一致：0 BRC3、1 BRC4、2 FD140、3 FD220、4 FD280。
static const char *kFireTypes[] = { "BRC3", "BRC4", "FD140", "FD220", "FD280" };

// 构造函数：创建四个弹种子页并按原 OnInitDialog 初始化界面。
FireCtrl::FireCtrl(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::FireCtrl)
    , m_pageBrc3(nullptr)
    , m_pageBrc4(nullptr)
    , m_pageBre3(nullptr)
    , m_pageBre6(nullptr)
    , m_timerBefore(new QTimer(this))
    , m_timerAfter(new QTimer(this))
    , m_daojishi(0)
    , m_fasheFlag(1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 两个 1 秒定时器，对应原 SetTimer(1)/SetTimer(2)
    m_timerBefore->setInterval(1000);
    m_timerAfter->setInterval(1000);
    connect(m_timerBefore, &QTimer::timeout, this, &FireCtrl::onCountdownTimer);
    connect(m_timerAfter, &QTimer::timeout, this, &FireCtrl::onCountdownTimer);

    // 原 OnInitDialog()：m_pageBrc4.Create / m_pageBrc3.Create / m_pageBre3.Create / m_pageBre6.Create
    // 原程序是四个独立子对话框，统一放到 IDC_DIALOG_AREA 框内显示；Qt 里直接作为该框的子控件。
    m_pageBrc3 = new PropertyPageBrc3(ui->IDC_DIALOG_AREA);
    m_pageBrc4 = new PropertyPageBrc4(ui->IDC_DIALOG_AREA);
    m_pageBre3 = new PageBre3(ui->IDC_DIALOG_AREA);
    m_pageBre6 = new PageBre6(ui->IDC_DIALOG_AREA);
    for (QWidget *page : { static_cast<QWidget *>(m_pageBrc3), static_cast<QWidget *>(m_pageBrc4),
                           static_cast<QWidget *>(m_pageBre3), static_cast<QWidget *>(m_pageBre6) }) {
        page->setWindowFlags(Qt::Widget);
        page->setGeometry(0, 0, ui->IDC_DIALOG_AREA->width(), ui->IDC_DIALOG_AREA->height());
    }

    initFireTypeCombo();
    LanguageManager::instance().apply();   // 发射方式下拉框/按钮文案走语言表
    initDefaults();

    connect(ui->IDC_COMBO_FIRETYPE, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                m_state.danzhong = index;
                activatePage(index);
            });
    // 原 ON_CBN_SELCHANGE(IDC_COMBO_FIREMODE, OnSelchangeComboFiremode)
    connect(ui->IDC_COMBO_FIREMODE, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &FireCtrl::onFireModeChanged);
    // 原 ON_BN_CLICKED(IDC_BTN_ShowText, OnShowText)
    connect(ui->IDC_BTN_ShowText, &QPushButton::clicked, this, &FireCtrl::onShowFlowText);
    // 原 ON_BN_CLICKED(IDC_BTNSet, OnDelete)
    connect(ui->IDC_BTNSet, &QPushButton::clicked, this, &FireCtrl::clearDisplay);
    // 原 ON_BN_CLICKED(IDC_BTN_CLOSE, OnBtnClose)：退出发控信息回主界面，
    // 统一由 MainWindow::createFunctionPage 里对 IDC_BTN_CLOSE 的连接处理。
}

FireCtrl::~FireCtrl()
{
    delete ui;
}

// 弹种下拉框：原 DLGINIT 静态 5 项，直接补齐，保证不出现空框。
void FireCtrl::initFireTypeCombo()
{
    ui->IDC_COMBO_FIRETYPE->clear();
    for (const char *type : kFireTypes) {
        ui->IDC_COMBO_FIRETYPE->addItem(QString::fromLatin1(type));
    }
}

// 对应原 CFireCtrl::OnInitDialog()：
// K1/K2/Φ/T/ΔT/计时框设为只读灰显，弹数限 2 位，弹种默认 FD280，弹数 1，
// 发射方式默认“车内”，计时框用大字号，默认显示 BRE6 页（ActivatePage(3)）。
void FireCtrl::initDefaults()
{
    ui->IDC_EDIT_K1->setEnabled(false);
    ui->IDC_EDIT_K2->setEnabled(false);
    ui->IDC_EDIT_FAI->setEnabled(false);
    ui->IDC_EDIT_T->setEnabled(false);
    ui->IDC_EDIT_DET->setEnabled(false);
    ui->IDC_EDIT_TIMECOUNT->setEnabled(false);

    ui->IDC_EDIT_ROCKETNUM->setMaxLength(2);

    ui->IDC_COMBO_FIRETYPE->setCurrentIndex(4);   // 原 SetCurSel(4)：FD280
    ui->IDC_EDIT_ROCKETNUM->setText(QStringLiteral("1"));
    ui->IDC_COMBO_FIREMODE->setCurrentIndex(0);   // 车内
    m_state.danzhong = 4;
    m_state.danshu = 1;

    // 原程序 CreatePointFont(500, "宋体")：计时数字 50pt，按 96DPI 换算成 66px
    QFont timerFont = ui->IDC_EDIT_TIMECOUNT->font();
    timerFont.setPixelSize(66);
    ui->IDC_EDIT_TIMECOUNT->setFont(timerFont);

    // 原 ActivatePage(3)：默认显示 BRE6 页
    activatePage(3);
    ui->IDC_EDIT_TIMECOUNT->setText(QStringLiteral("0s"));
}

// 对应原 CFireCtrl::ActivatePage()：
// 0 BRC3、1 BRC4、2 BRE3、3/4 BRE6；原程序用 ShowWindow 切换四个子窗口，
// Qt 里改成 show/hide 同一父框下的四个页。
void FireCtrl::activatePage(int index)
{
    m_pageBrc3->hide();
    m_pageBrc4->hide();
    m_pageBre3->hide();
    m_pageBre6->hide();

    switch (index) {
    case 0:
        m_pageBrc3->show();
        break;
    case 1:
        m_pageBrc4->show();
        break;
    case 2:
        m_pageBre3->show();
        break;
    case 3:
    case 4:
        m_pageBre6->show();   // 原程序 BRE8 与 BRE6 共用同一页
        break;
    default:
        break;
    }
}

// 对应原 OnFireCtrlMsg(WM_FIREINFO)：所有分支与注释保持原逻辑，
// 数据来源由原全局 dm_state 改为本类 m_state，其余显示动作不变。
void FireCtrl::onFireInfoMessage(int wParam, int lParam)
{
    const bool zh = (LanguageManager::instance().index() == 0);
    QString stateText;

    switch (wParam) {
    case 0:   // 返回弹种：显示窗口、更新弹种、切换表格页并提示可以发送装定数据
        show();
        raise();
        ui->IDC_COMBO_FIRETYPE->setCurrentIndex(lParam);
        m_state.danzhong = lParam;
        activatePage(lParam);
        QMessageBox::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                                 zh ? QStringLiteral("接收到地面发控的弹种信息，可以发送装定数据")
                                    : QStringLiteral("Receive message of rocket type,please send file"));
        break;
    case 1:   // 更新弹数
        m_state.danshu = lParam;
        ui->IDC_EDIT_ROCKETNUM->setText(QString::number(m_state.danshu));
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(kDqzt[4]));
        break;
    case 2:   // 更新发射方式
        ui->IDC_COMBO_FIREMODE->setCurrentIndex(lParam);
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(kDqzt[4]));
        break;
    case 3:   // 更新 K1（只有 BRC3/BRC4 显示）
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_state.K1 = lParam;
            ui->IDC_EDIT_K1->setText(QString::number(m_state.K1, 'f', 4));
        }
        break;
    case 4:   // 更新 K2
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_state.K2 = lParam;
            ui->IDC_EDIT_K2->setText(QString::number(m_state.K2, 'f', 4));
        }
        break;
    case 5:   // 更新 Φ
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_state.fi = lParam;
            ui->IDC_EDIT_FAI->setText(QString::number(m_state.fi, 'f', 4));
        }
        break;
    case 6:   // 更新 T
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_state.T = lParam;
            ui->IDC_EDIT_T->setText(QString::number(m_state.T, 'f', 4));
        }
        break;
    case 7:   // 更新 ΔT
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_state.deT = lParam;
            ui->IDC_EDIT_DET->setText(QString::number(m_state.deT, 'f', 4));
        }
        break;
    case 8:   // 发射前准备流程开始：按弹种设定倒计时初值并启动 1 号定时器
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_daojishi = 85;          // BRC3/BRC4
        } else if (m_state.danzhong == 2) {
            m_daojishi = 248;         // FD140
        } else {
            m_daojishi = 290;         // FD220/FD280
        }
        m_timerBefore->start();
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(zh ? kDqzt[3] : kDqzt2[3]));
        break;
    case 9:   // 发射前准备完成：允许按发射按钮
        m_fasheFlag = 0;
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(zh ? kDqzt[0] : kDqzt2[0]));
        break;
    case 10:  // 发射流程开始：停 1 号定时器，启动 2 号定时器
        if (m_state.danzhong == 0 || m_state.danzhong == 1) {
            m_daojishi = 6;           // 显示 5、4、3、2、1、0
        } else if (m_state.danzhong == 2) {
            m_daojishi = 15;
        } else {
            m_daojishi = 4;           // 显示 3、2、1、0
        }
        m_timerBefore->stop();
        m_timerAfter->start();
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(zh ? kDqzt[1] : kDqzt2[1]));
        break;
    case 11:  // 发射流程结束
        m_timerBefore->stop();
        m_timerAfter->stop();
        ui->IDC_STATIC_DQZT->setText(QString::fromUtf8(zh ? kDqzt[2] : kDqzt2[2]));
        break;
    case 12:
        break;
    case 13:  // 只刷新表格页（原程序向 Brc3Dlg/Brc4Dlg/Bre3Dlg/Bre6Dlg 发 WM_BRCx）
        if (m_state.danzhong == 0) {
            m_pageBrc3->refreshGrid();
        } else if (m_state.danzhong == 1) {
            m_pageBrc4->refreshGrid();
        } else if (m_state.danzhong == 2) {
            m_pageBre3->refreshGrid();
        } else if (m_state.danzhong == 3 || m_state.danzhong == 4) {
            m_pageBre6->refreshGrid();
        }
        break;
    case 14:  // 原代码此分支整体被注释，保留空实现
        break;
    case 15:  // 清空弹状态：原程序把 dm_brc_state/dm_bre_state 全部置 0xFF
        m_pageBrc3->resetData();
        m_pageBrc4->resetData();
        m_pageBre3->resetData();
        m_pageBre6->resetData();
        break;
    case 100: // 语言切换：原 LanguageChangeFire(lParam)，Qt 版由 LanguageManager 统一处理
        LanguageManager::instance().apply();
        break;
    default:
        break;
    }
}

// 对应原 OnSelchangeComboFiremode()：
// 原代码通过 YCHJ_SendString 向 CAN 发送发射方式（设备类型 4、目标地面发控），
// 新的 Qt 工程没有 CAN 驱动，这里保留发送数据组织方式并用注释说明。
void FireCtrl::onFireModeChanged()
{
    const int nIndex = ui->IDC_COMBO_FIREMODE->currentIndex();
    // 原数据帧内容：DataLen=2, Data[0]=0x20, Data[1]=发射方式索引
    // YCHJ_APP_OBJ pSend = {};
    // pSend.CANInd = 0; pSend.Level = 0; pSend.Source = 0; pSend.Aim[3] = 1;
    // pSend.DataLen = 2; pSend.Data[0] = 0x20; pSend.Data[1] = nIndex + 0x30;
    // YCHJ_SendString(4, 0, pSend);
    Q_UNUSED(nIndex);
}

// 对应原 OnTimer()：1 号定时器是发射前倒计时，2 号是发射后倒计时；
// 倒计时到 0 时停表，发射前还要在允许发射时提示一次。
void FireCtrl::onCountdownTimer()
{
    const bool zh = (LanguageManager::instance().index() == 0);
    const int nIndex = ui->IDC_COMBO_FIRETYPE->currentIndex();

    if (sender() == m_timerBefore) {
        if (nIndex >= 0 && nIndex <= 4 && m_daojishi != 0) {
            --m_daojishi;
        } else if (nIndex >= 0 && nIndex <= 4 && m_daojishi == 0) {
            m_timerBefore->stop();
            if (m_fasheFlag == 0) {
                QMessageBox::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                                         zh ? QStringLiteral("可以按发射按钮！")
                                            : QStringLiteral("OK可以按发射按钮！"));
                m_fasheFlag = 1;
            }
        }
    } else if (sender() == m_timerAfter) {
        if (nIndex >= 0 && nIndex <= 4 && m_daojishi != 0) {
            --m_daojishi;
        } else if (nIndex >= 0 && nIndex <= 4 && m_daojishi == 0) {
            m_timerAfter->stop();
        }
    }

    ui->IDC_EDIT_TIMECOUNT->setText(QStringLiteral("%1s").arg(m_daojishi));
}

// 对应原 OnShowText()：用记事本打开当前目录下的流程说明文件（中/英各一份）。
// 原程序用 ShellExecute 打开相对文件名；Qt 版按 pzDataFile 解析到实际数据目录，
// 文件不存在时给出提示，避免像以前那样静默失败。
void FireCtrl::onShowFlowText()
{
    const bool zh = (LanguageManager::instance().index() == 0);
    const QString file = pzDataFile(zh ? QStringLiteral("liuchengText.txt")
                                       : QStringLiteral("liuchengText_En.txt"));
    if (!QFileInfo::exists(file)) {
        QMessageBox::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                                 (zh ? QStringLiteral("找不到流程说明文件：")
                                     : QStringLiteral("Cannot find file: ")) + file);
        return;
    }
    QProcess::startDetached(QStringLiteral("notepad.exe"), QStringList() << file);
}

// 对应原 OnDelete(IDC_BTNSet)：弹数恢复 1、发射方式恢复车内、
// K1/K2/Φ/T/ΔT 清零、清空两个状态结构并刷新当前表格页、清空当前状态文字。
void FireCtrl::clearDisplay()
{
    m_state.danshu = 1;
    m_state.K1 = 0.0;
    m_state.K2 = 0.0;
    m_state.fi = 0.0;
    m_state.T = 0.0;
    m_state.deT = 0.0;

    ui->IDC_EDIT_ROCKETNUM->setText(QStringLiteral("1"));
    ui->IDC_COMBO_FIREMODE->setCurrentIndex(0);
    ui->IDC_EDIT_K1->setText(QStringLiteral("0"));
    ui->IDC_EDIT_K2->setText(QStringLiteral("0"));
    ui->IDC_EDIT_FAI->setText(QStringLiteral("0"));
    ui->IDC_EDIT_T->setText(QStringLiteral("0"));
    ui->IDC_EDIT_DET->setText(QStringLiteral("0"));

    m_pageBrc3->resetData();
    m_pageBrc4->resetData();
    m_pageBre3->resetData();
    m_pageBre6->resetData();

    m_timerBefore->stop();
    m_timerAfter->stop();
    m_daojishi = 0;
    ui->IDC_EDIT_TIMECOUNT->setText(QStringLiteral("0s"));
    ui->IDC_STATIC_DQZT->setText(QString());
}
