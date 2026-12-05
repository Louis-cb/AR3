#ifndef PAGEMISSIONACCOMPLISHMENT_H
#define PAGEMISSIONACCOMPLISHMENT_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageMissionAccomplishment;
}

// 对应原 MFC 类：CPageMissionAccomplishment
// （资源 IDD_PROPERTYPAGE_MISSIONACCOMPLISHMENT，源文件 PageMissionAccomplishment.cpp/.h）
// 功能：上报任务完成情况（目标编号/完成情况/完成时间/弹药消耗 → usedata->task_data[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageMissionAccomplishment : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageMissionAccomplishment(QWidget *parent = nullptr);
    ~PageMissionAccomplishment() override;

    // PzEditPage：原 LanguageChangePageComplish() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageComplish()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 5, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageMissionAccomplishment *ui;
    // 原 {{AFX_DATA}} 成员（DDX_Text）
    unsigned char m_byUnitCode = 0;
    short m_year = 0;
    unsigned char m_month = 0;
    unsigned char m_day = 0;
    unsigned char m_hour = 0;
    unsigned char m_min = 0;
    unsigned char m_sec = 0;
    unsigned char m_dyxh = 0;
    QString m_str_mubiao;   // 原 CString m_str_mubiao
};

#endif // PAGEMISSIONACCOMPLISHMENT_H
