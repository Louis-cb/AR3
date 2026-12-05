#ifndef MENUDLG_H
#define MENUDLG_H

#include <QWidget>

class QTimer;

namespace Ui {
class MenuDlg;
}

// 对应原 MFC 类：CMenuDlg（资源 IDD_DLG_MENU，源文件 MenuDlg.cpp/.h）
// 顶部菜单条：6 个功能按钮 + 营/连/炮编号 + 时钟 + 退出。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
class MenuDlg : public QWidget
{
    Q_OBJECT

public:
    explicit MenuDlg(QWidget *parent = nullptr);
    ~MenuDlg() override;

    // 对应原 CMenuDlg::OnInitDialog() 读 Addr.add 后填充营/连/炮编号；
    // 初始设定界面保存设置后也会调用本函数刷新显示（原程序用 FindWindow + SetWindowText）。
    void refreshAddressFromFile();
    void setAddressDisplay(int ying, int lian, int pao);

    // 原 CMenuDlg 每个 OnBtnXxx() 开头的那段“设置按钮状态”：
    //   先把上次按下的按钮 EnableWindow(TRUE)，再把本次的 EnableWindow(FALSE)，
    // 也就是“当前正在显示的功能界面，其菜单按钮变灰”。
    // 各功能界面“退出”时（原 OnBtnClose 里 PostMessage(WM_BTNMSG, n, 0)）恢复成可用。
    // index：0 火炮信息 1 导航 2 报文处理 3 弹道解算 4 发控信息 5 初始设定，-1 = 全部可用（主界面）
    void setActiveFunction(int index);

    // 原 CMenuDlg::OnMsgInfo(wParam==0) / OnTimer：把当前时间刷到 IDC_BTN_TIMESHOW。
    // 报文处理层（PzProtocol）解析到系统校时报文后会要求刷新时钟。
    void refreshClock();

signals:
    // 0 火炮信息(F2) 1 导航(F3) 2 弹道解算(F4) 3 报文处理(F5) 4 发控信息(F6) 5 初始设定(F7)
    void functionRequested(int index);
    void exitRequested();

private:
    Ui::MenuDlg *ui;
    QTimer *m_timer;
    int m_activeFunction = -1;
};

#endif // MENUDLG_H
