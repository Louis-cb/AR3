#ifndef PAGECURRENTPOS_H
#define PAGECURRENTPOS_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageCurrentPos;
}

// 对应原 MFC 类：CPageCurrentPos（资源 IDD_PROPERTYPAGE_CURRENTPOS，
// 源文件 PageCurrentPos.cpp/.h）
// 功能：上报当前位置（阵地类型/编号/坐标 → sys->position[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageCurrentPos : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageCurrentPos(QWidget *parent = nullptr);
    ~PageCurrentPos() override;

    // PzEditPage：原 LanguageChangePageCurPos() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageCurPos()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 4, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageCurrentPos *ui;
    // 原 {{AFX_DATA}} 成员（DDX_Text）
    unsigned char m_bPosNum = 0;
    unsigned char m_byUnitCode = 0;
    short m_shCoorH = 0;
    int m_lCoorX = 0;   // 原 long（PZLONG，32 位）
    int m_lCoorY = 0;
};

#endif // PAGECURRENTPOS_H
