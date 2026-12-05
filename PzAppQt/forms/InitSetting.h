#ifndef INITSETTING_H
#define INITSETTING_H

#include <QByteArray>
#include <QDialog>
#include <QString>

class QKeyEvent;

namespace Ui {
class InitSetting;
}

// 对应原 MFC 类：CInitSetting（资源 IDD_DLG_INITSETTING，源文件 InitSetting.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 原程序这个界面是“初始设定”：地址（营/连/炮）、通信方式、导航数据源、制导方式、
// 校正点坐标（GNSS/指挥车/手动）、惯导信息显示、GNSS 信息显示、惯导命令按钮、
// 安装误差和弹性变形两个子对话框的入口。
//
// Qt 版没有 CAN 驱动，凡是原程序“组一帧命令发出去”的地方都改成信号，界面逻辑不变：
//   * sendCanCommand(frame, what)：本文件里就把字节序列组好的命令（GNSS 的 0xA9 帧）；
//   * gdInfoRequested(wParam, lParam)：原程序转给主界面（CPzAppDlgDlg::RSMSG）由通信层组帧的
//     惯导命令（0xA0~0xA6），帧内容在各调用处的中文注释里写明；
//   * mapPositionRequested / mapBeginNavigationRequested / mapEndNavigationRequested：
//     原程序 FindWindow("AR3MapDlg") + SendMessage(WM_MAPGPSINFO / WM_MAPBEGINDH / WM_MAPENDDH)。
class InitSetting : public QDialog
{
    Q_OBJECT

public:
    explicit InitSetting(QWidget *parent = nullptr);
    ~InitSetting() override;

public slots:
    // 对应原 CInitSetting::OnGDInfoMsg(ON_MESSAGE(WM_GDINFO))：
    //   wParam==1 时 lParam 为消息类别（0 自检 1 启动 2 寻北 3 误差应答 4 导航结果
    //   5 误差数据 6 指挥车校正坐标 7 校正点应答），把惯导返回结果显示到 IDC_* 控件。
    void onGdInfoMsg(int wParam, int lParam);

    // 对应原 CInitSetting::OnGNSSMsg(ON_MESSAGE(WM_GNSSMsg))：
    //   wParam 0 校正点坐标（navig_result_gnss）1 GNSS 信息（sysconfig->GpsInfo）100 语言切换。
    void onGnssMsg(int wParam, int lParam);

    // 对应原 CInitSetting::LanguageChangeInit(lParam)（原文件第 1642 行）：
    // F9 切语言后由 MainWindow 统一调用（MainWindow 对每个页面 QMetaObject::invokeMethod
    // 调用 retranslate()）。单个词条的控件 LanguageManager::apply() 也会刷，
    // 这里仍按原程序逐条重设一遍，保证不依赖 apply() 的类名映射也能正确显示；
    // 两个下拉框的候选项也在这里重建（原函数最后 ResetContent + AddString 那一段）。
    void retranslate();


signals:
    // 原程序在这里直接 YCHJ_SendString() 的整帧数据（帧头 Aim/CANInd 等由通信层补），
    // what 是给人看的命令名（中文/英文随当前语言）。
    void sendCanCommand(const QByteArray &frame, const QString &what);

    // 原程序 pWnd->SendMessage(WM_GDINFO, wParam, lParam)（窗口名 "MainDlg"），
    // 由主界面的通信层按 lParam 组 0xA0~0xA6 惯导命令帧，具体帧内容见各调用处注释。
    void gdInfoRequested(int wParam, int lParam);

    // 原 pWnd->SendMessage(WM_MAPGPSINFO, m_navi_x, m_navi_y)：阵地定位，在图上标绘阵地
    void mapPositionRequested(long x, long y);
    // 原 pWnd->SendMessage(WM_MAPBEGINDH, gnss?0:1, 0)：开始导航
    void mapBeginNavigationRequested(int mode);
    // 原 pWnd->SendMessage(WM_MAPENDDH, 0, 0)：结束导航（原程序在 GNSS 结束命令后延时 1 秒发）
    void mapEndNavigationRequested();

protected:
    // 原 CInitSetting::OnCancel() 是空实现，目的就是屏蔽 ESC 关闭对话框。
    // Qt 的 QDialog 默认把 ESC 当 reject()，这里同样吃掉。
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    // 对应原 CInitSetting::OnBtnSaveinfo()：校验营/连/炮号并写入 Addr.add
    void onSaveSettings();

    // ---- 以下槽函数名与原消息映射里的处理函数一一对应（原文件行号见各实现处注释）----
    void onBtnStartgd();                // 发送校正坐标，即启动惯导
    void onBtnGdfindnorth();            // 惯导寻北
    void onBtnGuandaocheck();           // 惯导自检
    void onBtnGetnav();                 // 取导航信息
    void onBtnEndnav();                 // 结束导航
    void onButtonGetwc();               // 取回安装误差
    void onButtonSendwc();              // 发送安装误差（打开 GDWCDlg）
    void onButtonTanxingxiuzheng();     // 弹性变形修正（打开 TanXBXDlg）
    void onGnssRadio();                 // 导航数据源：GNSS
    void onNaviRadio();                 // 导航数据源：惯导
    void onRadioZhdh();                 // 制导方式：组合导航
    void onRadioCgddh();                // 制导方式：纯惯导
    void onDingWei();                   // 阵地定位
    void onBtnBeginDH();                // 开始导航
    void onCheckTypeChanged();          // 校正点坐标来源变化

private:
    // 对应原 CInitSetting::OnInitDialog()：读取 Addr.add 回填界面
    void loadSettings();

    // 保存成功后刷新顶部菜单条的营/连/炮显示（原程序向 MenuDlg 发 SetWindowText）
    void updateMenuAddress(int ying, int lian, int pao);

    // 原程序 FindWindow("StatusDlg") + SendMessage(WM_STATUS, &mess, 0)
    void showStatus(const QString &text);

    // 原 CMenuDlg::OnBtnXxx() 里“恢复按钮”的对应动作（PostMessage(WM_BTNMSG, 5, 0)）
    void restoreMenuButton();

    // 校正点坐标来源下拉框的处理主体：
    //   checktype 0 GNSS 获取 / 1 指挥车获取 / 2 手动输入
    //   sendFrame：原程序每次 CBN_KILLFOCUS 都会发 0xA9F8 帧；构造时只摆界面状态、不发帧。
    void applyCheckType(int checktype, bool sendFrame);

    Ui::InitSetting *ui;
};

#endif // INITSETTING_H
