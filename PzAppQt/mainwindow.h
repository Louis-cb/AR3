#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QList>
#include <QWidget>

#include "pzcan.h"   // 槽 onCanFrameReceived 用到 YCHJ_APP_OBJ

class MenuDlg;
class PageHost;
class PzAppDlgDlg;
class StatusDlg;

// 主框架：按原 MFC 程序的三个窗口拼装（见 MenuDlg.cpp / StatusDlg.cpp 中的 MoveWindow）
//   菜单条  (0, 0,        w, h/10)    —— CMenuDlg   -> MenuDlg
//   主界面  (0, h/10,     w, h*9/10)  —— CPzAppDlgDlg -> PzAppDlgDlg
//   提示栏  (0, h*19/20,  w, h/20)    —— CStatusDlg -> StatusDlg（浮在主界面之上）
//
// 原程序里 6 个功能界面（火炮信息/导航/弹道解算/报文处理/发控信息/初始设定）
// 都是在 CPzAppDlgDlg::OnInitDialog() 里一次性 Create() 出来的独立窗口，
// 这里同样在启动时全部建好，中间区域用 PageHost 一次显示一个。
// 这样“报文处理界面还没打开就收不到报文”“F9 切换语言时未打开的界面不刷新”
// 这两类和原程序不一致的问题就不会出现。
//
// 各功能界面“退出”时（原 OnBtnClose）要做三件事：隐藏自己、把菜单条上对应的按钮
// 恢复成可用（PostMessage(WM_BTNMSG, n, 0)）、回主界面并让主界面获得焦点
// （OnMainDlg()）。对应到 Qt 就是 showMainPage() 里的那几步。
class MainWindow : public QWidget
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void onFunctionRequested(int index);
    void onExitRequested();
    // 功能界面（报文处理/发控信息）通过“退出”菜单或按钮请求回主界面
    void showMainPage();

public:
    // 冒烟测试（Linux 无显示环境 / CI 用）：
    //   打开"导航(F3)"页 → 加载 data/map/Rwanda_StdVec.wks → 等待渲染 → 截整窗 PNG。
    // 返回 true 表示截图成功；调用方可用环境变量 PZ_SMOKE_PNG 触发（见 main.cpp）。
    bool pzSmokeTest(const QString &outPngPath);
    // 原 CPzAppDlgDlg::OnSendMsg(WM_SENDMSG, which, 0)：
    // “编辑报文”各属性页把数据写进共享数据后，通知主界面组帧发送。
    // CAN 通信层未移植，这里先按原程序的 wParam 编号记录并给出提示。
    void onSendMessageRequested(int which);
    // 原各界面直接调 YCHJ_SendString(4, 0, pSend) 的地方（初始设定里的取导航信息/结束导航等）。
    // 参数是已经组好的数据段，CAN 层移植后在这里填“帧头 + 发送”。
    void onCanCommandRequested(const QByteArray &frame, const QString &what);
    // 原 ::SendMessage(MainDlg, WM_GDINFO, wParam, lParam)：主界面按 lParam 组 0xA0~0xA6
    // 惯导命令帧（帧内容见 InitSetting.cpp 各调用处注释）。
    void onGdInfoRequested(int wParam, int lParam);
    // 原 CGunInfo 三个“取药温”按钮里的 YCHJ_SendString(4,0,pSend)：
    // 数据段 {0x47, 0x01/0x02/0x03}，目的设备 Aim[2]=火控计算机。
    void onGunInfoCanSend(int data0, int data1);
    // 原 CPzAppDlgDlg::OnCanMsg(WM_CANRECE_MESSAGE)：CAN 收到一帧
    void onCanFrameReceived(const YCHJ_APP_OBJ &frame);
    // 协议层解析完报文后要求界面刷新（原 FindWindow + SendMessage(WM_xxx)）。
    // which 的高 16 位是目标页（见 pzprotocol.h 的 PzRefreshPage），低 16 位是原 wParam。
    void onProtocolRefresh(int which, int param);

public slots:
    // 供 CAN 通信模块调用：收到报文后交给 MsgCtrl 显示（原 CMsgCtrl::OnMsgCtrl / WM_MSGCTRL）。
    // 原程序用 PostMessage(FindWindow("MsgCtrlDlg"), WM_MSGCTRL, ...) 发消息；
    // Qt 版界面启动时就已经建好，所以这里直接调用，语义与原程序一致（不会被丢弃）。
    void dispatchMessage(int cmdCode, const QString &content);
    // 供 CAN 通信模块调用：收到地面发控信息后交给 FireCtrl 刷新（原 WM_FIREINFO）。
    void dispatchFireInfo(int wParam, int lParam);
    // 供 CAN 通信模块调用：单体自检结果（原 CPzAppDlgDlg::OnSelfCheck / WM_SELFCHECK）
    void dispatchSelfCheck(int which, int state);
    // 供 CAN 通信模块调用：主界面数据刷新（原 CPzAppDlgDlg::OnInitPage / WM_INITPAGE）
    // 这几个入口与原 OnSelfCheck/OnInitPage 的各个 case 一一对应。
    void dispatchGunTilt(double hengQing, double zongQing);                 // case 1
    void dispatchGunFeedback(double dxgfw, double dxgbc);                   // case 4
    void dispatchNavigationResult(long gdNavX, long gdNavY, short gdNavH,
                                  unsigned int dingxiangjiao);              // case 5
    void dispatchBaseFireDirection(int jzsx);                               // case 3/lParam 1
    void dispatchShootCommand(int positionNum, const QString &targetNum,
                              int rocketNum, const QString &rocketTypeName); // case 3/lParam 3

private:
    void layoutChildren();
    void createAllPages();
    void showFunctionPage(int index);
    // F9 之后让各界面按“当前状态”重新取运行期文案。
    // 约定：界面若有运行期多词条（如 GunInfo 的到位/不到位、MsgCtrl 的接收/发送报文标题），
    // 就实现一个 public slot `void retranslate();`，这里用元对象统一调用，
    // 对应原程序 DealWithF9() 里逐个窗口 SendMessage(WM_xxx, 100, flag) 的那一圈。
    void retranslateAllPages();
    // 原 CMenuDlg::OnBtnNavigation() + CPzAppDlgDlg::OnInitPage(6)：
    // 导航界面要先把指挥员问一遍“是否启动地图”，同意后才创出地图窗口。
    bool confirmStartMap();

    MenuDlg *m_menu;
    PzAppDlgDlg *m_main;
    StatusDlg *m_status;
    PageHost *m_pages;

    QList<QWidget *> m_pageList;   // 6 个功能界面，启动时全部创建（与原程序一致）
    int m_activeIndex = -1;        // -1 = 正在显示主界面
};

#endif // MAINWINDOW_H
