#ifndef PAGEAPS_H
#define PAGEAPS_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageAPS;
}

// 对应原 MFC 类：CPageAPS（资源 IDD_PROPERTYPAGE_APS，源文件 PageAPS.cpp/.h）
// 功能：上报瞄准点分划（写入 usedata->mzd_data[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageAPS : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageAPS(QWidget *parent = nullptr);
    ~PageAPS() override;

    // PzEditPage：原 LanguageChangePageAPS() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageAPS()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 6, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageAPS *ui;
    // 原 {{AFX_DATA}} 成员：DDX_Text 把控件值读到这里
    short m_shFh = 0;
    unsigned char m_bUnitCode = 0;
};

#endif // PAGEAPS_H
