#ifndef SHOWZHYGD_H
#define SHOWZHYGD_H

#include <QDialog>

namespace Ui {
class ShowZhygd;
}

// 对应原 MFC 类：CShowZhygd（资源 IDD_DLG_ZHYGD，源文件 ShowZhygd.cpp/.h，188 行）
// 数据来源：sys->define（指挥员规定 COMMANDER）。本界面没有表格，只有 9 个静态标签
// 和 9 个只读编辑框，原程序用 DDX_Text 把成员变量和控件绑起来，Qt 版直接 setText。
//
// 原 CShowZhygd::OnCancel() 为空实现，ESC / 关闭窗口都不退出，只能用“退出”按钮。
class ShowZhygd : public QDialog
{
    Q_OBJECT

public:
    explicit ShowZhygd(QWidget *parent = nullptr);
    ~ShowZhygd() override;

    // 对应原 CShowZhygd::OnCancel()（第 71 行）：空实现，ESC/关闭窗口不退出。
    void reject() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowZhygd, OnShowZhygdMsg)（原文件第 134 行）。
    void onShowZhygdMsg(int wParam, int lParam);

private:
    void readMemZhygd();                   // 原 ReadMemZhygd()（第 114 行）
    void languageChangeShowZhygd(int flag);// 原 LanguageChangeShowZhygd(LPARAM)（第 150 行）
    void onBtnClose();                     // 原 OnBtnClose()（第 85 行）

    Ui::ShowZhygd *ui;
};

#endif // SHOWZHYGD_H
