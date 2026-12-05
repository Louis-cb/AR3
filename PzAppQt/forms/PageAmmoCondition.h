#ifndef PAGEAMMOCONDITION_H
#define PAGEAMMOCONDITION_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageAmmoCondition;
}

// 对应原 MFC 类：CPageAmmoCondition（资源 IDD_PROPERTYPAGE_AMMOCONDITION，
// 源文件 PageAmmoCondition.cpp/.h）
// 功能：上报弹药条件（弹种/弹重/药重/药温 → sys->dan_yao[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageAmmoCondition : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageAmmoCondition(QWidget *parent = nullptr);
    ~PageAmmoCondition() override;

    // PzEditPage：原 LanguageChangePageAmmo() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageAmmo()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 1, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageAmmoCondition *ui;
    // 原 {{AFX_DATA}} 成员：DDX_Text 把控件值读到这里
    unsigned char m_btUnitCode = 0;
    float m_nBombWeight = 0.0f;
    float m_nChargeTemp = 0.0f;
    float m_nChargeWeight = 0.0f;
};

#endif // PAGEAMMOCONDITION_H
