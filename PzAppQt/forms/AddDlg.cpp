#include "AddDlg.h"
#include "ui_AddDlg.h"

#include "pzfont.h"

#include <QPushButton>

// 构造函数：对应原 CAddDlg::OnInitDialog()（原文件第 65 行）。
// 原文顺序：CDialog::OnInitDialog() → 按 (100,242)-(230,450) MoveWindow。
AddDlg::AddDlg(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::AddDlg)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog()：
    //   int cx = 100; int cy = 450;
    //   rcTemp.BottomRight() = CPoint(cx+130, cy);
    //   rcTemp.TopLeft()     = CPoint(cx, cy-208);
    //   MoveWindow(&rcTemp);
    // 即固定放在屏幕 (100, 242) 处、大小 130×208。原资源 IDD_DLG_ADD 是 62×104
    // 个对话框单位（≈124×208 px），这里连同 MoveWindow 一起照原样还原。
    setGeometry(100, 242, 130, 208);

    // 原 OnOK()/OnCancel() 都是空实现（回车、ESC 都不关闭对话框）。
    // Qt 的 QDialog 里按钮默认 autoDefault，回车会把按钮按下去，这里关掉，
    // 保持“回车无效”（ESC 仍按 Qt 默认关闭，原程序是吞掉的，此对话框未启用，影响很小）。
    ui->IDC_BTN_OK->setAutoDefault(false);
    ui->IDC_BTN_OK->setDefault(false);

    // 原 BEGIN_MESSAGE_MAP(CAddDlg, CDialog)：ON_BN_CLICKED(IDC_BTN_OK, OnBtnOk)
    connect(ui->IDC_BTN_OK, &QPushButton::clicked, this, &AddDlg::onBtnOk);

    // 原 IDC_CHECK1（连(1)）/ IDC_CHECK2（火控台(2)）两个复选框没有消息处理函数，
    // 也没有 DDX 变量，勾选与否不影响任何数据，这里同样不接线。
}

AddDlg::~AddDlg()
{
    delete ui;
}

// 对应原 OnBtnOk()（原文件第 59 行）：
//   CDialog::OnCancel();
// 注意“确定（S）”按钮调的是 OnCancel 而不是 OnOK（原程序就是这样写的），
// 也就是只关闭对话框、DoModal() 返回 IDCANCEL；Qt 里对应 reject()。
void AddDlg::onBtnOk()
{
    reject();
}
