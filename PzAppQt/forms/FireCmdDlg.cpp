#include "FireCmdDlg.h"
#include "ui_FireCmdDlg.h"

#include "pzfont.h"

#include <QDateTime>
#include <QIntValidator>
#include <QLineEdit>
#include <QPushButton>

// 构造函数：对应原 CFireCmdDlg::OnInitDialog()（原文件第 63 行）。
// 原文顺序：CDialog::OnInitDialog() → SetWindowText("FireCmdDlg")
//           → m_editTarNum.LimitText(2) → m_editBombNum.LimitText(1)
FireCmdDlg::FireCmdDlg(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::FireCmdDlg)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("FireCmdDlg"))（第 68 行）：这个标题原来是 FindWindow 的键，
    // Qt 版用指针直接打开，标题保留原样只为和原程序对照。
    setWindowTitle(QStringLiteral("FireCmdDlg"));

    // 原 m_editTarNum.LimitText(2);（打击目标个数 → 最多 2 个字符）
    ui->IDC_EDIT_TARNUM->setMaxLength(2);
    // 原 m_editBombNum.LimitText(1);（打击目标弹数 → 最多 1 个字符）
    ui->IDC_EDIT_BOMBNUM->setMaxLength(1);
    // 原资源里这两个 EDITTEXT 都带 ES_NUMBER（只能输入数字），Qt 用验证器等价实现：
    // 打击目标个数 0~99（限 2 位）、打击目标弹数 0~9（限 1 位）。
    ui->IDC_EDIT_TARNUM->setValidator(new QIntValidator(0, 99, this));
    ui->IDC_EDIT_BOMBNUM->setValidator(new QIntValidator(0, 9, this));

    // 原 OnInitDialog 里写着“阵地编号/目标编号从共享内存读出后显示在界面上”，
    // 但对应的 AddString()/InsertItem() 全是注释状态，所以原程序这三个组合框和
    // 列表框本来就是空的。这里保持空表，并把将来要接的数据源记在这里：
    //   IDC_COMBO_FIREPOSNUM <- sys->position[i].POS_ON    （发射阵地编号）
    //   IDC_COMBO_TARNO      <- sys->target[i].TGT_Code    （打击目标编号）
    //   IDC_COMBO_FIRETYPE   <- 发射方式：车内/车外
    //                          （PzText::fireModeBackContent(0/1)，见 pzutil.h）
    //   IDC_LIST_SHOWTAR     <- 已选打击目标列表
    // 补的时候用 pzSys()（pzdata.h），位置就在 setupUi 之后。

    // 时间控件：原 SysDateTimePick32 默认显示当前日期/时间。
    // 原文是两个控件：IDC_DATETIME_DATE 是短日期（DTS_RIGHTALIGN），
    // IDC_DATETIME_TIME 是时间（DTS_UPDOWN）；这里按各自的显示格式还原。
    const QDateTime now = QDateTime::currentDateTime();
    ui->IDC_DATETIME_DATE->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    ui->IDC_DATETIME_TIME->setDisplayFormat(QStringLiteral("HH:mm:ss"));
    ui->IDC_DATETIME_DATE->setDateTime(now);
    ui->IDC_DATETIME_TIME->setDateTime(now);

    // 原 OnOK()/OnCancel() 都是空实现（回车不关闭对话框）。
    // Qt 里按钮默认 autoDefault，回车会把它按下去，这里关掉，保持“回车无效”。
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    ui->IDC_BTN_SENDFIRE->setAutoDefault(false);

    // 原 BEGIN_MESSAGE_MAP(CFireCmdDlg, CDialog)：
    //   ON_BN_CLICKED(IDC_BTN_CLOSE, OnBtnClose)
    // 注意“发送任务口令”IDC_BTN_SENDFIRE 在原程序里**没有**消息处理函数
    // （点了没有任何反应），这里也不连信号，保持原样；将来接任务口令发送时
    // 在构造函数里补 connect 即可。
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &FireCmdDlg::onBtnClose);
}

FireCmdDlg::~FireCmdDlg()
{
    delete ui;
}

// 对应原 OnBtnClose()（原文件第 87 行）：CDialog::OnCancel()。
// Qt 里本对话框是 exec() 模态打开的，所以连 accept() 关闭
// （与 ShowTarget 等已迁移对话框的写法一致）。
void FireCmdDlg::onBtnClose()
{
    accept();
}
