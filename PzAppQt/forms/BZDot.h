#ifndef BZDOT_H
#define BZDOT_H

#include <QDialog>

namespace Ui {
class BZDot;
}

// 对应原 MFC 类：CBZDot（资源 IDD_DLG_BZDOT，源文件 BZDot.cpp/.h，243 行）
// 数据来源：usedata->bzdot_data[0 .. usedata->usedata_num.bzdot_data_num-1]（保障点，最多 4 组）。
//
// 保障点名称是随语言变化的（弹药补给点/油料补给点/维修分队/气象保障分队），
// 所以 ReadMemBzd() 需要语言参数；原 C BZDot::OnCancel() 为空实现，
// ESC / 关闭窗口都不退出，只能用“退出”按钮。
class BZDot : public QDialog
{
    Q_OBJECT

public:
    explicit BZDot(QWidget *parent = nullptr);
    ~BZDot() override;

    // 对应原 CBZDot::OnCancel()（第 63 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowBZDot, OnShowBZDotMsg)（原文件第 228 行）。
    void onShowBZDotMsg(int wParam, int lParam);

private:
    void initBZDotGrid();          // 原 InitBZDotGrid()（第 99 行）
    void readMemBzd(int flag);     // 原 ReadMemBzd(int flag)（第 164 行）
    void applyLanguage();          // 原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE,...)
    void onBtnClose();             // 原 OnBtnClose()（第 56 行）

    Ui::BZDot *ui;

    // 原 BZDot.cpp 顶部全局变量 int flag_BZDot = -1;
    int m_flagBZDot;
};

#endif // BZDOT_H
