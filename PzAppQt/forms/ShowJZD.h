#ifndef SHOWJZD_H
#define SHOWJZD_H

#include <QDialog>

namespace Ui {
class ShowJZD;
}

// 对应原 MFC 类：CShowJZD（资源 IDD_DLG_JZD，源文件 ShowJZD.cpp/.h，217 行）
// 数据来源：usedata->jzdot_data[0 .. usedata->usedata_num.jzdot_data_num-1]（校正点）。
//
// 原程序把行数写死成 5 行（1 行标题 + 4 行数据），而 zbdot/jzdot 数组容量是 10，
// 超过 4 个校正点时多出来的数据填不进表格（原样保留，见移植报告）。
// 原 CShowJZD 把 OnCancel() 重写成空实现，ESC / 关闭按钮都不退出，只能用“退出”按钮。
class ShowJZD : public QDialog
{
    Q_OBJECT

public:
    explicit ShowJZD(QWidget *parent = nullptr);
    ~ShowJZD() override;

    // 对应原 CShowJZD::OnCancel()（第 56 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowJZD, OnShowJZDMsg)（原文件第 203 行）。
    void onShowJZDMsg(int wParam, int lParam);

private:
    void initJZDGrid();        // 原 InitJZDGrid()（第 87 行）
    void readMemJzd();         // 原 ReadMemJzd()（第 163 行）
    void applyLanguage();      // 原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE,...)
    void onBtnClose();         // 原 OnBtnClose()（第 151 行）

    Ui::ShowJZD *ui;

    // 原 ShowJZD.cpp 顶部全局变量 int flag_JZD = -1;
    int m_flagJZD;
};

#endif // SHOWJZD_H
