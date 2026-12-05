#ifndef STATUSDLG_H
#define STATUSDLG_H

#include <QWidget>

class QTimer;

namespace Ui {
class StatusDlg;
}

// 对应原 MFC 类：CStatusDlg（资源 IDD_DLG_STATUS，源文件 StatusDlg.cpp/.h）
//
// 原程序的行为（见 StatusDlg.cpp）：
//   * OnInitDialog：标题设为 "StatusDlg"，窗口放到屏幕最下方 1/20 处；
//   * SetStatusText()/OnStatusMsg(WM_STATUS)：把提示内容写进 IDC_STATIC_NEIRONG，
//     并 SetTimer(0, 30000) —— 30 秒后自动清空，所以提示是“临时”的；
//   * OnNaviMsg(WM_NAVI)：把左边 IDC_STATIC_TAG 的文字换成语言表 lang[7].MenuUnit[0][lParam]。
class StatusDlg : public QWidget
{
    Q_OBJECT

public:
    explicit StatusDlg(QWidget *parent = nullptr);
    ~StatusDlg() override;

    // 原 CStatusDlg::SetStatusText / OnStatusMsg：显示提示内容并启动 30 秒自动清空定时器
    void setMessage(const QString &text);
    // 只改左侧“提示:”标签（原 OnNaviMsg）
    void setTagText(const QString &text);
    // 原 OnNaviMsg 收到的是语言表下标，这里按 section=StatusDlg / id=IDC_STATIC_TAG 取词条
    void setTagFromLanguage(int index);

    // F9 切换语言后的统一刷新入口（由 MainWindow 调用）。
    // 原程序是收到 WM_NAVI(100, flag) 后重设“提示:”标签。
    void retranslate();

private slots:
    void clearMessage();

private:
    Ui::StatusDlg *ui;
    QTimer *m_clearTimer;   // 原 SetTimer(0, 30000, NULL)：30 秒后清空提示
};

#endif // STATUSDLG_H
