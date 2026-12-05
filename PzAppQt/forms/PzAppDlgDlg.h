#ifndef PZAPPDLGDLG_H
#define PZAPPDLGDLG_H

#include <QWidget>

namespace Ui {
class PzAppDlgDlg;
}

// 对应原 MFC 类：CPzAppDlgDlg（资源 IDD_PZAPPDLG_DIALOG，源文件 PzAppDlgDlg.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 原程序这个类同时承担两件事：一是主界面显示（本文件），二是 CAN 报文收发与解析
// （OnCanMsg / DealWithCanMsg / DisBw 等）。报文解析部分已单独迁到 MsgDecode.cpp，
// 这里只保留“界面显示”这一半，并把数据来源改成由上层调用下面这些槽函数推送。
class PzAppDlgDlg : public QWidget
{
    Q_OBJECT

public:
    explicit PzAppDlgDlg(QWidget *parent = nullptr);
    ~PzAppDlgDlg() override;

    // 原 CPzAppDlgDlg::OnInitDialog() 里读 Addr.add 得到的本车站号
    // （sysconfig->selfinfo.bzzhan = 连号*16 + 炮号）
    int stationNumber() const { return m_bzzhan; }

    // 指示灯状态，对应原程序 AR3hh\res\{red,green,yellow,gray}.bmp
    enum LightState {
        LightGray = 0,   // 未检测到
        LightGreen = 1,  // 正确
        LightRed = 2,    // 错误
        LightYellow = 3
    };

    // 协议层解析完报文后要求主界面刷新（原 WM_INITPAGE 各分支）。
    // which 是原 SendMessage 的 wParam：1 姿态、3 任务参数、4 反馈、5 导航。
    // 数据来源就是 pzdata.h 里的全局结构（原程序也是从这里取），所以这里只做搬运。
    void updateFromProtocol(int which, int param);

    // 原 CPzAppDlgDlg::SetFontPic()：上电时 7 个自检指示灯全部置灰
    void resetIndicators();

signals:
    // 原程序超界/提示信息是 SendMessage(StatusDlg, WM_STATUS, ...)，
    // Qt 版改成信号，由 MainWindow 转给 StatusDlg::setMessage（30 秒后自动清除）。
    void statusMessage(const QString &text);

    // 原 CPzAppDlgDlg::OnSendcheck()：先复位指示灯，再依次发 7 条自检命令。
    // CAN 通信模块尚未移植，这里把“该发哪些命令”作为信号交给上层处理。
    void selfCheckRequested();

public slots:
    // 原 CPzAppDlgDlg::OnSelfCheck(wParam, lParam)
    //   which = 2 火控计算机 / 3 随动系统 / 4 惯导装置 / 5 药温装置 / 6 地面发控 / 7 GNSS
    //   state 的含义随 which 不同，与原程序完全一致：
    //     2 : 1 绿 0 红 2 灰
    //     3 : 0 绿 1 红 2 灰
    //     4 : 0 绿 1 红 2 灰
    //     5 : 0 右箱绿 1 右箱红 2 左箱绿 3 左箱红
    //     6 : 忽略 state，按各板卡自检结果汇总（这里由 CAN 模块传入 0/1）
    //     7 : 0 绿 1 红 2 灰
    void onSelfCheck(int which, int state);

    // 原 CPzAppDlgDlg::OnInitPage(wParam, lParam) 的各个分支
    // case 1：火炮当前状态（横倾/纵倾，超界时提示并且不刷新数值）
    void updateGunTilt(double hengQing, double zongQing);
    // case 4：定向管方位/表尺（超界时提示）
    void updateGunFeedback(double dxgfw, double dxgbc);
    // case 5：惯导导航结果（车体定向角 + 阵地坐标）
    //   原程序：jingdu=GDNAVIGX/1e6、weidu=GDNAVIGY/1e6，再做 BLtoXY 换算成北向/东向坐标，
    //   车体北向角 = 定向角/1000*mil/360。参数就是惯导结构 NAVIG_RESULT 里对应的几个字段。
    void updateNavigationResult(long gdNavX, long gdNavY, short gdNavH, unsigned int dingxiangjiao);
    // case 3 / lParam==1：基准射向
    void updateBaseFireDirection(int jzsx);
    // case 3 / lParam==3：当前射击口令（阵地编号 / 目标编号 / 弹数 / 弹种）
    void updateShootCommand(int positionNum, const QString &targetNum,
                            int rocketNum, const QString &rocketTypeName);

private:
    void setLight(const char *indicatorName, LightState state);
    // 原 CPzAppDlgDlg::OnSendcheck() 里 SetFontPic() 之后发命令的那一段
    void onSendCheckClicked();

    Ui::PzAppDlgDlg *ui;
    int m_bzzhan = 0;
};

#endif // PZAPPDLGDLG_H
