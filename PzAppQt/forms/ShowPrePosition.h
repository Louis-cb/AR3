#ifndef SHOWPREPOSITION_H
#define SHOWPREPOSITION_H

#include <QDialog>

namespace Ui {
class ShowPrePosition;
}

// 对应原 MFC 类：CShowPrePosition（资源 IDD_DLG_PREPOSITION，源文件 ShowPrePosition.cpp/.h，266 行）
// 数据来源：sys->pre_position[0 .. sys->id_num.PRE_POSITION_NUM-1]，预选阵地库固定 24 组
// （PRE_POS24），所以表格行数固定 24，实际数据不足 24 行时下面留空。
//
// 原 CShowPrePosition::OnCancel() 为空实现，ESC / 关闭窗口都不退出，只能用“退出”按钮。
class ShowPrePosition : public QDialog
{
    Q_OBJECT

public:
    explicit ShowPrePosition(QWidget *parent = nullptr);
    ~ShowPrePosition() override;

    // 对应原 CShowPrePosition::OnCancel()（第 50 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowPrePos, OnShowPrePosMsg)（原文件第 249 行）。
    void onShowPrePosMsg(int wParam, int lParam);

private:
    void initPrePosGrid();         // 原 InitPrePosGrid()（第 69 行）
    void readMemPrePos(int flag);  // 原 ReadMemPrePos(int flag)（第 157 行）
    void applyLanguage();          // 原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE,...)
    void onBtnClose();             // 原 OnBtnClose()（第 236 行）

    Ui::ShowPrePosition *ui;

    // 原 ShowPrePosition.cpp 顶部全局变量 int flag_prepos = -1;
    int m_flagPrePos;
};

#endif // SHOWPREPOSITION_H
