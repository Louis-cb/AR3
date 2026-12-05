#ifndef PAGEBRE3INITDATA_H
#define PAGEBRE3INITDATA_H

#include <QWidget>

#include "EditMsg.h"   // PzEditPage / PzDdx / pzPageExitText()

namespace Ui {
class PageBre3InitData;
}

// 对应原 MFC 类：CPageBre3InitData（资源 IDD_PROPERTYPAGE_BRE3INITDATA，
// 源文件 PageBre3InitData.cpp/.h，1491 行）
// 功能：上报开始诸元参数（制导弹 FD140/FD220/FD280 分支 → sys->Report_brekl[0]）。
// 这一页支持 1~10 个目标，每个目标一个编号框和一个使用弹数框。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
class PageBre3InitData : public QWidget, public PzEditPage
{
    Q_OBJECT

public:
    explicit PageBre3InitData(QWidget *parent = nullptr);
    ~PageBre3InitData() override;

    // PzEditPage：原 LanguageChangePageBre3() / OnInitDialog()
    QWidget *asWidget() override { return this; }

public slots:
    // 全工程统一的“语言刷新槽”（F9 后由 EditMsg 调用）：原 LanguageChangePageBre3()
    void retranslate() override;
    // 原 OnInitDialog() 里的取数填表（进入页面时也会再调一次）
    void reload() override;

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, 7, 0)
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
    void readdata();    // 原 readdata()：从共享内存取数填表
    void GetMubiao();   // 原 GetMubiao()：把界面数据写回共享内存

    Ui::PageBre3InitData *ui;
    // 原 {{AFX_DATA}} 成员（DDX_Text），初值与原程序构造函数一致
    unsigned char m_UnitCode = 0;
    unsigned char m_by_mbgs = 0;      // 目标个数
    unsigned char m_Syds = 0;         // 第 1 个目标的使用弹数
    unsigned char m_zongdanshu = 0;   // 总弹数
    int m_hour = 0;
    int m_min = 0;
    int m_sec = 0;
    float m_biaochi = 0.0f;
    float m_fangxiang = 0.0f;
    float m_hangxiangjiao = 0.0f;
    unsigned char m_syds2 = 0;
    unsigned char m_syds10 = 0;
    unsigned char m_syds3 = 0;
    unsigned char m_syds4 = 0;
    unsigned char m_syds5 = 0;
    unsigned char m_syds6 = 0;
    unsigned char m_syds7 = 0;
    unsigned char m_syds8 = 0;
    unsigned char m_syds9 = 0;
    QString m_str_mubiao;
    QString m_str_mbbh10;
    QString m_str_mbbh2;
    QString m_str_mbbh3;
    QString m_str_mbbh4;
    QString m_str_mbbh5;
    QString m_str_mbbh6;
    QString m_str_mbbh7;
    QString m_str_mbbh8;
    QString m_str_mbbh9;
};

#endif // PAGEBRE3INITDATA_H
