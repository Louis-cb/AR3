#ifndef FIRECTRL_H
#define FIRECTRL_H

#include <QDialog>

class QTimer;
class PropertyPageBrc3;
class PropertyPageBrc4;
class PageBre3;
class PageBre6;

namespace Ui {
class FireCtrl;
}

// 对应原 MFC 类：CFireCtrl（资源 IDD_DLG_FIRECTRL，源文件 FireCtrl.cpp/.h）
// 发控信息界面：顶部弹种/弹数/发射方式/K1/K2/Φ/T/ΔT/计时，下面是四种弹种的检测表格。
// 表格用于显示地面发控通过 CAN 上报的每发弹状态，原程序收到 WM_FIREINFO 后刷新。
class FireCtrl : public QDialog
{
    Q_OBJECT

public:
    explicit FireCtrl(QWidget *parent = nullptr);
    ~FireCtrl() override;

    // 对应原 CFireCtrl::OnFireCtrlMsg(WM_FIREINFO)：
    // wParam 为消息类型（0 弹种、1 弹数、2 发射方式、3~7 K1/K2/Φ/Τ/ΔT、
    // 8~11 流程状态、13 只刷新表格、15 清空弹状态…），lParam 为附带数值。
    // 该函数只负责“把 CAN 收到的值显示到界面”，判断与数据来源保持原样。
    void onFireInfoMessage(int wParam, int lParam);

private slots:
    // 对应原 OnSelchangeComboFiremode()：发射方式改变后通过 CAN 下发（原代码保留）
    void onFireModeChanged();
    // 对应原 OnTimer()：nIDEvent==1 发射前倒计时、==2 发射后倒计时
    void onCountdownTimer();
    // 对应原 OnShowText()：用记事本打开流程说明文件
    void onShowFlowText();

private:
    // 对应原 OnInitDialog()：创建四个子页、设置默认值和控件灰显
    void initDefaults();
    // 弹种下拉框内容（原 DLGINIT 的 5 项）
    void initFireTypeCombo();
    // 对应原 ActivatePage()：按弹种切换显示的子表格页
    void activatePage(int index);
    // 对应原 OnDelete(IDC_BTNSet)：清空界面上显示的装订数据
    void clearDisplay();

    Ui::FireCtrl *ui;

    PropertyPageBrc3 *m_pageBrc3;
    PropertyPageBrc4 *m_pageBrc4;
    PageBre3 *m_pageBre3;
    PageBre6 *m_pageBre6;

    QTimer *m_timerBefore;   // 原 SetTimer(1)
    QTimer *m_timerAfter;    // 原 SetTimer(2)
    int m_daojishi;          // 原全局 Daojishi（秒）
    int m_fasheFlag;         // 原全局 fashe_flag：0 可发射，1 不可发射

    // 原全局 dm_state 的界面相关字段
    struct DmState {
        int danzhong = 3;        // 当前弹种
        int danshu = 1;          // 弹数
        int fashefangshi = 0;    // 发射方式
        double K1 = 0.0;
        double K2 = 0.0;
        double fi = 0.0;
        double T = 0.0;
        double deT = 0.0;
    } m_state;
};

#endif // FIRECTRL_H
