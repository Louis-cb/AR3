#ifndef PAGEINITDATA_H
#define PAGEINITDATA_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageInitData;
}

// 对应原 MFC 类：CPageInitData（资源 IDD_PROPERTYPAGE_INITDATA，
// 源文件 PageInitData.cpp/.h）
// 功能：上报开始诸元参数（简控弹 BRC3/BRC4 分支 → sys->Report_kl[0]）。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageInitData : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageInitData(QWidget *parent = nullptr);
    ~PageInitData() override;

    // PzEditPage：原 LanguageChangePageBrc3() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageBrc3()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 3, 0)
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);
    // 原 OnBtnExit()：回 EditMsg
    void exitRequested();

private slots:
    void onSendData();              // 原 OnBtnSenddata()
    void onExit();                  // 原 OnBtnExit()
    void onSelchangeComboSjsj(int); // 原 OnSelchangeComboSjsj()（2015-7-27 加）

private:
    // 目标编号校验（M/Y/F 开头、后 3 位不再出现 M/Y/F），原第 116~153 行
    bool checkTargetCode(bool zh, const QString &title);

    Ui::PageInitData *ui;
    // 原 {{AFX_DATA}} 成员（DDX_Text）
    unsigned char m_byUnitCode = 0;
    int m_danshu = 0;
    int m_hour = 0;
    int m_min = 0;
    int m_sec1 = 0;
    float m_biaochi = 0.0f;
    float m_k1 = 0.0f;
    float m_k2 = 0.0f;
    float m_fai = 0.0f;
    float m_kctime = 0.0f;
    float m_fangwei = 0.0f;
    QString m_str_mubiao;   // 原 CString m_str_mubiao
};

#endif // PAGEINITDATA_H
