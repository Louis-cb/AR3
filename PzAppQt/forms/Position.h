#ifndef POSITION_H
#define POSITION_H

#include <QDialog>

namespace Ui {
class Position;
}

// 对应原 MFC 类：CPosition（资源 IDD_DLG_POSITION，源文件 Position.cpp/.h，256 行）
// 显示“阵地坐标”，数据来源：sys->position[0 .. sys->id_num.MY_POSITION_ID-1]（最多 30 个）。
//
// 原 CPosition::OnCancel() 为空实现，ESC / 关闭窗口都不退出，只能用“退出”按钮。
class Position : public QDialog
{
    Q_OBJECT

public:
    explicit Position(QWidget *parent = nullptr);
    ~Position() override;

    // 对应原 CPosition::OnCancel()（第 49 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowPosition, OnShowPositionMsg)（原文件第 233 行）。
    void onShowPositionMsg(int wParam, int lParam);

private:
    void initPositionGrid();               // 原 InitPositionGrid()（第 91 行）
    void readMemPosition(int flag);        // 原 ReadMemPosition(int flag)（第 159 行）
    void languageChangeShowPosition(int flag);  // 原 LanguageChangeShowPosition(LPARAM)（第 249 行）
    void onBtnClose();                     // 原 OnBtnClose()（第 65 行）

    Ui::Position *ui;

    // 原 Position.cpp 顶部全局变量 int flag_position = -1;
    int m_flagPosition;
};

#endif // POSITION_H
