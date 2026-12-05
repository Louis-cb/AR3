#ifndef SHOWTARGET_H
#define SHOWTARGET_H

#include <QDialog>

namespace Ui {
class ShowTarget;
}

// 对应原 MFC 类：CShowTarget（资源 IDD_DLG_TARGET，源文件 ShowTarget.cpp/.h，386 行）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 数据来源：sys->target[0 .. sys->id_num.TARGET_ID-1]（原共享内存 sys，Qt 端 pzSys()）。
// 原窗口标题 "TargetDlg" 只用于 FindWindow 投递 WM_ShowTarget，Qt 版直接调用槽函数，
// 标题仅为对照保留。
class ShowTarget : public QDialog
{
    Q_OBJECT

public:
    explicit ShowTarget(QWidget *parent = nullptr);
    ~ShowTarget() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowTarget, OnShowTarMsg)（原文件第 371 行）：
    // wParam==100 时按 lParam（语言序号 0 中文 / 1 英文）重设列头并重填数据。
    void onShowTargetMsg(int wParam, int lParam);

    // 原处理函数名 OnShowTarMsg 的别名，方便调用方按原名字连接。
    void onShowTarMsg(int wParam, int lParam) { onShowTargetMsg(wParam, lParam); }

private:
    void initTargetGrid();                 // 原 InitTargetGrid()（第 104 行）
    void readMemTarget(int flag);          // 原 ReadMemTarget(int)（第 182 行）
    void languageChangeShowTar(int flag);  // 原 LanguageChangeShowTar(LPARAM)（第 303 行）
    void onBtnClose();                     // 原 OnBtnClose()（第 60 行）

    Ui::ShowTarget *ui;

    // 原 ShowTarget.cpp 顶部全局变量 int flag_target = -1;
    // >=0：由 WM_ShowTarget 带进来的语言序号（0 中文 / 1 英文）；-1：未收到消息。
    // Qt 版列头文字由 LanguageManager 按当前语言给出，这个值只在“选哪套数据字典”
    // （中文 PzText 表 / 英文 lang[9] 表）时和原程序用法一致。
    int m_flagTarget;
};

#endif // SHOWTARGET_H
