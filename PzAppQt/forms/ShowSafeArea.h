#ifndef SHOWSAFEAREA_H
#define SHOWSAFEAREA_H

#include <QDialog>

namespace Ui {
class ShowSafeArea;
}

// 对应原 MFC 类：CShowSafeArea（资源 IDD_DLG_SAFEAREA，源文件 ShowSafeArea.cpp/.h，253 行）
// 数据来源：usedata->safe_data[0 .. usedata->usedata_num.safe_data_num-1]。
// 每个安全区最多 10 个顶点（DOT_NUM），所以列数固定 32 = 2 + 3*10。
//
// 原 CShowSafeArea::OnCancel() 为空实现，ESC / 关闭窗口都不退出，只能用“退出”按钮。
class ShowSafeArea : public QDialog
{
    Q_OBJECT

public:
    explicit ShowSafeArea(QWidget *parent = nullptr);
    ~ShowSafeArea() override;

    // 对应原 CShowSafeArea::OnCancel()（第 50 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowSafeArea, OnShowSafeAreaMsg)（原文件第 239 行）。
    void onShowSafeAreaMsg(int wParam, int lParam);

private:
    void initSafeAreaGrid();       // 原 InitSafeAreaGrid()（第 102 行）
    void readMemSafeArea();        // 原 ReadMemSafeArea()（第 197 行）
    void applyLanguage();          // 原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE,...)
    void onBtnClose();             // 原 OnBtnClose()（第 69 行）

    Ui::ShowSafeArea *ui;

    // 原 ShowSafeArea.cpp 顶部全局变量 int flag_SafeArea = -1;
    int m_flagSafeArea;
};

#endif // SHOWSAFEAREA_H
