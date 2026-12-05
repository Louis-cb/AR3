#ifndef SHOWZBD_H
#define SHOWZBD_H

#include <QDialog>

namespace Ui {
class ShowZBD;
}

// 对应原 MFC 类：CShowZBD（资源 IDD_DLG_ZBD，源文件 ShowZBD.cpp/.h，243 行）
// 数据来源：usedata->zbd_data[0 .. usedata->usedata_num.zbd_data_num-1]（遮蔽顶，最多 5 组）。
//
// 注意：原 CShowZBD 把 OnCancel() 重写成空实现，所以 ESC 和窗口关闭按钮都被屏蔽，
// 只能用“退出”按钮关闭对话框（OnBtnClose 里显式调的是 CDialog::OnCancel()）。
// 这里用 reject() 空实现保持同样行为。
class ShowZBD : public QDialog
{
    Q_OBJECT

public:
    explicit ShowZBD(QWidget *parent = nullptr);
    ~ShowZBD() override;

    // 对应原 CShowZBD::OnCancel()（第 50 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowZBD, OnShowZBDMsg)（原文件第 229 行）。
    void onShowZBDMsg(int wParam, int lParam);

private:
    void initZBDGrid();        // 原 InitZBDGrid()（第 100 行）
    void readMemZbd();         // 原 ReadMemZbd()（第 176 行）
    void applyLanguage();      // 原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE,...)
    void onBtnClose();         // 原 OnBtnClose()（第 69 行）

    Ui::ShowZBD *ui;

    // 原 ShowZBD.cpp 顶部全局变量 int flag_ZBD = -1;
    int m_flagZBD;
};

#endif // SHOWZBD_H
