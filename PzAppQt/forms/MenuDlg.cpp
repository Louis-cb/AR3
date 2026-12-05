#include "MenuDlg.h"
#include "ui_MenuDlg.h"
#include "pzfont.h"
#include "pzpaths.h"

#include <QDateTime>
#include <QFile>
#include <QPushButton>
#include <QTimer>

MenuDlg::MenuDlg(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::MenuDlg)
    , m_timer(new QTimer(this))
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 CMenuDlg::OnTimer()：每秒把当前时间写到 IDC_BTN_TIMESHOW
    connect(m_timer, &QTimer::timeout, this, [this]() {
        ui->IDC_BTN_TIMESHOW->setText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
    });
    m_timer->start(1000);
    ui->IDC_BTN_TIMESHOW->setText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));

    // 原 OnBtnGuninfo / OnBtnNavigation / OnBtnDdjs / OnBtnMsgctrl / OnBtnFirectrl / OnBtnInitsetting
    connect(ui->IDC_BTN_GUNINFO,    &QPushButton::clicked, this, [this]() { emit functionRequested(0); });
    connect(ui->IDC_BTN_NAVIGATION, &QPushButton::clicked, this, [this]() { emit functionRequested(1); });
    connect(ui->IDC_BTN_DDJS,       &QPushButton::clicked, this, [this]() { emit functionRequested(2); });
    connect(ui->IDC_BTN_MSGCTRL,    &QPushButton::clicked, this, [this]() { emit functionRequested(3); });
    connect(ui->IDC_BTN_FIRECTRL,   &QPushButton::clicked, this, [this]() { emit functionRequested(4); });
    connect(ui->IDC_BTN_INITSETTING,&QPushButton::clicked, this, [this]() { emit functionRequested(5); });

    // 原 OnExit
    connect(ui->IDC_BUTTON1, &QPushButton::clicked, this, &MenuDlg::exitRequested);

    // 原 CMenuDlg::OnInitDialog()：从 Addr.add 读取营-连-炮-通信方式并显示在菜单条上
    refreshAddressFromFile();
}

// 从 Addr.add 读取 "营-连-炮-通信方式"（原 fscanf("%d-%d-%d-%d")）。
// 原程序写在可执行文件当前目录，Qt 版统一走 pzDataFile() 定位数据目录。
void MenuDlg::refreshAddressFromFile()
{
    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;   // 文件不存在时保持空白，等初始设定界面保存后再显示
    }
    const QStringList parts = QString::fromLocal8Bit(file.readAll()).trimmed()
                                  .split(QLatin1Char('-'));
    file.close();
    if (parts.size() < 3) {
        return;
    }
    setAddressDisplay(parts.at(0).toInt(), parts.at(1).toInt(), parts.at(2).toInt());
}

// 把营/连/炮编号写到菜单条右上角的三个只读框（原程序 SetWindowText 对应控件）
void MenuDlg::setAddressDisplay(int ying, int lian, int pao)
{
    ui->IDC_YING->setText(QString::number(ying));
    ui->IDC_LIAN->setText(QString::number(lian));
    ui->IDC_PAO->setText(QString::number(pao));
}

// 原 CMenuDlg 各 OnBtnXxx() 开头的“设置按钮状态”循环，以及各子界面 OnBtnClose 里
// PostMessage(MenuDlg, WM_BTNMSG, n, 0) 对应的恢复动作：
//   case n: m_btnXxx.EnableWindow(TRUE)
// 这里合并成一个入口：进入某个功能界面就灰掉它自己的按钮，回到主界面就全部放开。
void MenuDlg::setActiveFunction(int index)
{
    m_activeFunction = index;

    QPushButton *buttons[] = {
        ui->IDC_BTN_GUNINFO,      // 0 火炮信息
        ui->IDC_BTN_NAVIGATION,   // 1 导航
        ui->IDC_BTN_DDJS,         // 2 弹道解算
        ui->IDC_BTN_MSGCTRL,      // 3 报文处理
        ui->IDC_BTN_FIRECTRL,     // 4 发控信息
        ui->IDC_BTN_INITSETTING   // 5 初始设定
    };
    const int count = static_cast<int>(sizeof(buttons) / sizeof(buttons[0]));

    for (int i = 0; i < count; ++i) {
        if (buttons[i] != nullptr) {
            buttons[i]->setEnabled(i != index);
        }
    }
}

// 原 CMenuDlg::OnMsgInfo(0, 0)：收到系统校时报文后刷新时钟显示
void MenuDlg::refreshClock()
{
    ui->IDC_BTN_TIMESHOW->setText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")));
}

MenuDlg::~MenuDlg()
{
    delete ui;
}
