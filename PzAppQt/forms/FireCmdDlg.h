#ifndef FIRECMDDLG_H
#define FIRECMDDLG_H

#include <QDialog>

namespace Ui {
class FireCmdDlg;
}

// 对应原 MFC 类：CFireCmdDlg（资源 IDD_DLG_FIRECMD，源文件 FireCmdDlg.cpp/.h）
// “任务口令 / 发火命令”对话框。
//
// 原程序只做了最基础的初始化，**没有任何发送逻辑**，而且全工程没有任何地方
// new / DoModal 过它（和 AddDlg 一样是一份未启用的草稿）：
//   * OnInitDialog()：SetWindowText("FireCmdDlg")、IDC_EDIT_TARNUM 限 2 位、
//     IDC_EDIT_BOMBNUM 限 1 位；三个组合框和一个列表框都空着
//     （“从共享内存读出”的 AddString()/InsertItem() 在原文里是注释掉的）；
//   * 消息映射里只有 IDC_BTN_CLOSE → OnBtnClose()（CDialog::OnCancel()），
//     “发送任务口令” IDC_BTN_SENDFIRE 没有 ON_BN_CLICKED，点了不会有反应。
class FireCmdDlg : public QDialog
{
    Q_OBJECT

public:
    explicit FireCmdDlg(QWidget *parent = nullptr);
    ~FireCmdDlg() override;

public slots:
    // 原 OnBtnClose()（原文件第 87 行）
    void onBtnClose();

private:
    Ui::FireCmdDlg *ui;
};

#endif // FIRECMDDLG_H
