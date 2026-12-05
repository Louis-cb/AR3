#ifndef PAGEUNITCONDITION_H
#define PAGEUNITCONDITION_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageUnitCondition;
}

// 对应原 MFC 类：CPageUnitCondition（资源 IDD_PROPERTYPAGE_UNITCONDITION，
// 源文件 PageUnitCondition.cpp/.h）
// 功能：上报分队状况（装备状况/阵地类型/坐标/弹种弹数/人数/油料 → usedata->fdzk_data[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageUnitCondition : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageUnitCondition(QWidget *parent = nullptr);
    ~PageUnitCondition() override;

    // PzEditPage：原 LanguageChangePageUnit() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageUnit()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 2, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();   // 原 OnBtnSenddata()
    void onExit();       // 原 OnBtnExit()

private:
    Ui::PageUnitCondition *ui;
    // 原 {{AFX_DATA}} 成员（DDX_Text），初值与原程序构造函数一致
    unsigned char m_byUnitCode = 11;
    int m_x = 0;   // 原 long（PZLONG，32 位）
    int m_y = 0;
    unsigned char m_danshu = 0;
    unsigned char m_renshu = 1;
    short m_oilnum = 0;
    unsigned char m_byPosNum = 0;
    int m_h = 0;
};

#endif // PAGEUNITCONDITION_H
