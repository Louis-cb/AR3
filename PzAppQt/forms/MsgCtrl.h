#ifndef MSGCTRL_H
#define MSGCTRL_H

#include <QDialog>
#include <QList>
#include <QString>

class QMenu;
class QMenuBar;

namespace Ui {
class MsgCtrl;
}

// 一条报文记录，对应原数据库 Recmsg/SendMsg 表里的一行：
// xh 序号、RecTime 时间、CmdCode 报文代号、MsgContent 报文原始内容。
struct PzMsgRecord
{
    int xh = 0;
    QString time;
    int cmdCode = 0;
    QString content;
};

// 对应原 MFC 类：CMsgCtrl（资源 IDD_DLG_MSGCTRL，源文件 MsgCtrl.cpp/.h）
// 功能：顶部菜单（编辑报文/查看数据/查看收发报文/退出）、接收报文列表、报文内容显示。
class MsgCtrl : public QDialog
{
    Q_OBJECT

public:
    explicit MsgCtrl(QWidget *parent = nullptr);
    ~MsgCtrl() override;

    // 供 CAN 通信模块调用：收到一帧报文后追加到“接收报文”列表。
    // 对应原 CMsgCtrl::OnMsgCtrl(WM_MSGCTRL) -> OnSubmenuRecmsg() -> ShowDBData() 的入库+刷新流程。
    void appendReceivedMessage(int cmdCode, const QString &content);
    // 对应原发送报文入库 + ShowSendDBData()
    void appendSentMessage(int cmdCode, const QString &content);

signals:
    // 原 IDD_MENU_QUIT：隐藏本窗口、恢复菜单按钮并回主界面
    void exitRequested();

    // “编辑报文”界面（EditMsg）里各属性页在发送成功后：
    //   原 pWnd->SendMessage(WM_SENDMSG, which, 0);        → 交给主界面发报文
    //   原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0);  → 提示栏文字
    // 这两个界面之间不直接认识，由 MainWindow 统一接：statusMessage → StatusDlg，
    // sendMessage → 主界面的发送入口（CAN 未移植前只是记录/提示）。
    void statusMessage(const QString &text);
    void sendMessage(int which);

public slots:
    // F9 切换语言后的统一刷新入口（由 MainWindow 调用）。
    // 原 CMsgCtrl::OnMsgCtrl(WM_MSGCTRL, 100, flag) → LanguageChangMsgCtrl()：
    // 里边把 IDC_STATIC_MSGTYPE 重置成 lang[4].MenuUnit[16]（“报文列表”）。
    void retranslate();

private slots:
    // 原 NM_CLICK IDC_LIST_RECMSG / PreTranslateMessage 回车：按序号显示报文内容
    void onMessageSelected();
    // 原 IDD_SUBMENU_RECMSG / IDD_SUBMENU_SENDMSG：切换接收/发送报文列表
    void showRecvMessages();
    void showSendMessages();
    // 原 IDC_DEL_ALL：删除所有报文
    void onDeleteAll();
    // 原 IDC_DEL_Change：删除所选报文
    void onDeleteSelected();
    // 原 IDD_MENU_EDITMSG：进入编辑报文界面
    void onEditMessage();
    // 原 IDC_BUT_GX：把选中报文写入共享内存（通信模块接管，这里保留入口）
    void onInsertSharedMemory();

private:
    // 对应原 OnInitDialog() 中 pMenu->LoadMenu(IDR_MENU_MSG) + SetMenu(pMenu)
    void createMenuBar();
    // 对应原 InitRecMsgList()：序号/时间/报文名称三列
    void initMessageList();
    // 原 SetDlgItemText(IDC_STATIC_MSGTYPE, lang[4].MenuUnit[31 or 32])：
    // 分组框标题（接收报文 / 发送报文）要跟着语言走，不能写死中文
    void setMessageTypeTitle(int nth);
    // 对应原 ShowDBData()/ShowSendDBData()：把内存中的报文记录刷新到表格
    void rebuildMessageList();
    // 用报文代号查中/英文名称（原 SendString / SendStringEnglish 数组）
    QString messageName(int cmdCode) const;
    // 显示某条报文的详细内容（原 CPzAppDlgDlg::DisBw 的占位实现）
    void showMessageContent(const PzMsgRecord &record);
    // 打开“查看数据”里的各个子界面（原 OnSubmenuXxx 的 DoModal）
    void openChildDialog(int which);

    Ui::MsgCtrl *ui;
    QMenuBar *m_menuBar;

    int m_msgFlag;                      // 原全局 msgflag：0 接收，1 发送

    int m_selectedXh;                   // 原全局 nxh：选中报文序号
};

#endif // MSGCTRL_H
