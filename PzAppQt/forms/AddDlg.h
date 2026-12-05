#ifndef ADDDLG_H
#define ADDDLG_H

#include <QDialog>

namespace Ui {
class AddDlg;
}

// 对应原 MFC 类：CAddDlg（资源 IDD_DLG_ADD，源文件 AddDlg.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 原程序这个对话框内容很少，而且**没有被任何代码打开过**（全工程只有它自己的
// .cpp/.h 和资源定义，没有 CAddDlg 的 new/DoModal），是一份未启用的草稿：
//   * OnInitDialog() 只把窗口 MoveWindow 到 (100, 242)-(230, 450)；
//   * 两个复选框“连(1)/火控台(2)”没有消息处理函数；
//   * 唯一的按钮“确定（S）”的处理函数 OnBtnOk() 里调的是 CDialog::OnCancel()。
class AddDlg : public QDialog
{
    Q_OBJECT

public:
    explicit AddDlg(QWidget *parent = nullptr);
    ~AddDlg() override;

public slots:
    // 原 OnBtnOk()（原文件第 59 行）：CDialog::OnCancel()
    void onBtnOk();

private:
    Ui::AddDlg *ui;
};

#endif // ADDDLG_H
