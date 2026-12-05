#ifndef PAGEFREEMSG_H
#define PAGEFREEMSG_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageFreeMsg;
}

// 对应原 MFC 类：CPageFreeMsg（资源 IDD_PRPPERTYPAGE_FREEMSG，源文件 PageFreeMsg.cpp/.h）
// 功能：上报自由报文（最多 300 个字符，写入 sysconfig->free_buffer）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageFreeMsg : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageFreeMsg(QWidget *parent = nullptr);
    ~PageFreeMsg() override;

    // PzEditPage：原 LanguageChangePageFree() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用；MainWindow 也能用
    // QMetaObject::invokeMethod(w,"retranslate") 直接调）：原 LanguageChangePageFree()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 0, strlength)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageFreeMsg *ui;
};

#endif // PAGEFREEMSG_H
