#ifndef DDJS_H
#define DDJS_H

#include <QByteArray>
#include <QDialog>

#include "pzddjs.h"   // PzDdjs：原 CDdjs 的弹道解算部分（DDbegin/DDend/各弹种解算）
#include "pztypes.h"

namespace Ui {
class Ddjs;
}

// 对应原 MFC 类：CDdjs（资源 IDD_DLG_DDJS，源文件 Ddjs.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 迁移范围说明：本类的 4154 行里，真正属于“界面逻辑”的只有 OnSelchangeCOMBOdanzhong /
// OnSelchangeCOMBOzhendi / OnKillfocusCOMBOtyle / ReadMubiaoFile / OnLookMet0 / ListShow /
// LanguageChangeDDJS / DeleteData / PreTranslateMessage 这几段。
//
// 其余约 3700 行（BRE3/BRE6/BRC3/BRC4/BRE8 的 XXXDDbegin、XXXDDJiSuan、ReadSGFile、
// ReadDDJG、ReadFanSuan、Onfile/FileName、OnSendFile/OnSendPaoData/OnBUTTONSendDzCs、
// OnDDJSMsg、DDbegin、DDend、DealWithZBData、BLHtoShexiang、slj）**已全部平移到
// pzddjs.h/.cpp 的 class PzDdjs**（不需要任何外部 DLL：原 DDbegin/DDend 是工程内自己
// 实现的成员函数，只是名字像 DLL 接口）。本类现在只负责：
//   * 把界面上的值收进 DDJS_IN（等价于原 UpdateData(TRUE) + GetWindowText/GetCheck）；
//   * 把 PzDdjs 算出来的 DDJS_OUT 刷回控件（等价于原 UpdateData(FALSE) + SetWindowText/
//     EnableWindow），并填“生成文件”列表框；
//   * 6 个按钮的接线（原 OnDDbeginDll / OnDDJiSuan / Onfile / OnSendFile /
//     OnSendPaoData / OnBUTTONSendDzDs）。
//
// 弹道射角修正 CDdxz 已平移为 pzddxz.h/.cpp 的 PzDdxz。
class Ddjs : public QDialog
{
    Q_OBJECT

public:
    explicit Ddjs(QWidget *parent = nullptr);
    ~Ddjs() override;

signals:
    // 原各处直接调 YCHJ_SendString(4, 0, pSend)（设备类型 4 = USBcan2，索引 0）。
    // CAN 通信层未移植，这里只把“要发的数据段”交给上层；
    // 帧头（CANInd/Level/Source/Aim）由通信层按 what 补。
    void sendCanCommand(const QByteArray &frame, const QString &what);

    // 原 FindWindow("StatusDlg") + SendMessage(WM_STATUS, &mess, 0)
    void statusMessage(const QString &text);

public slots:
    // 原 CDdjs::OnSelchangeCOMBOdanzhong()：弹种切换
    void onAmmoTypeChanged();
    // 原 CDdjs::OnSelchangeCOMBOzhendi()：阵地坐标来源切换（GNSS / 惯导）
    void onZhendiSourceChanged();
    // 原 CDdjs::OnKillfocusCOMBOtyle()：数据获取方式切换（自动 / 手动）
    void onDataGetModeChanged();
    // 原 CDdjs::OnLookMet0()：查看气象报文
    void onLookMet();
    // F9 切换语言后的统一刷新入口（沿用 LanguageChangeDDJS 的下标）
    void retranslate();

    // ---- 原消息映射里的 6 个按钮 ----
    // ON_BN_CLICKED(IDC_BUTTON_DDCSJS,     OnDDbeginDll)   **弹道参数计算(P)**
    void onDdBeginClicked();
    // ON_BN_CLICKED(IDC_BUTTON_DDJS,        OnDDJiSuan)    **弹道解算(C)**
    void onDdJiSuanClicked();
    // ON_BN_CLICKED(IDC_BUTTON_BuildFile,   Onfile)        **生成装定文件(B)**
    void onBuildFileClicked();
    // ON_BN_CLICKED(IDC_BUTTON_SendFile,    OnSendFile)    **发送装定数据(S)**
    void onSendFileClicked();
    // ON_BN_CLICKED(IDC_BUTTON_SendData,    OnSendPaoData) **发送调炮数据(Q)**
    void onSendPaoDataClicked();
    // ON_BN_CLICKED(IDC_BUTTON_SendDzDs,    OnBUTTONSendDzDs) **发送弹种弹数(W)**
    void onSendDzDsClicked();

    // 原 ON_MESSAGE(WM_DDJS, OnDDJSMsg)：CAN 回传的“文件接收结果”2 字节消息
    // （data[0]=原 wParam 消息类型，data[1]=原 lParam 序号）。
    void onCanResult(const unsigned char *data, int len);
    // 协议层 PzProtocol::requestRefresh((PzPageDdjs<<16)|wParam, lParam) 的接收槽，
    // 等价于原程序 FindWindow("DdjsDlg")+SendMessage(WM_DDJS,wParam,lParam)。
    void onProtocolRefresh(int which, int param);
    // 原 CDdjs::OnDblclkLISTShowFile()：双击“生成文件”列表 → 用记事本打开该文件
    void onFileListDoubleClicked(int row, int column);

protected:
    // 原 CDdjs::PreTranslateMessage()（原文件第 2976 行）：
    //   按 'H' 把“生成文件”列表框第 3 列（返回结果）的 12 行清空。
    //   （同一函数里 'E' 退出那段在原程序里是注释掉的，所以裸 E 不退出。）
    void keyPressEvent(QKeyEvent *event) override;

    // "数据获取方式"的处理：原 MFC 只有 CBN_KILLFOCUS 一个入口；Qt 里光靠 FocusOut
    // 不可靠（从下拉列表选完后焦点常常仍在该下拉框上，点别处也不一定发 FocusOut），
    // 所以两个入口都接：选中(activated) → force=true 立即执行；焦点离开 → force=false 去重执行。
    void applyDataGetMode(bool force);

    // 原 MFC 是 CBN_KILLFOCUS（离开下拉框时触发，不是选中时）：
    // 用户在"数据获取方式"里选完"手动输入数据"后，焦点离开该下拉框（例如点弹数框）
    // 才会执行 OnKillfocusCOMBOtyle()，所以原程序"点一下别的地方才弹多目标输入"。
    // Qt 的 QComboBox::activated 是选中即触发，语义不同，因此改用焦点事件。
    bool eventFilter(QObject *watched, QEvent *event) override;

    // 防重入：onDataGetModeChanged() 里会弹模态的"多目标输入"对话框，
    // 对话框起来会从"数据获取方式"下拉框抢走焦点 → 再发一次 FocusOut → 递归再弹一个。
    bool m_inDataGetMode = false;

    // 上次处理过的（数据获取方式, 阵地坐标）组合，用于去重：
    // 选中与失焦两个入口都可能触发，值没变就不重复执行（否则会重复弹多目标对话框）。
    int m_lastTyle = -1;
    int m_lastZhendi = -1;

private:
    // 对应原 CDdjs::ListShow()：初始化“生成文件”列表框的 4 个列头
    void initFileList();

    // 对应原 CDdjs::OnInitDialog() 中的静态初始化（下拉框初值、按钮灰显、输入长度限制）
    void initDefaults();

    // 弹种下拉框：原资源 DLGINIT 里写死的 5 项（BRC3/BRC4/FD140/FD220/FD280）
    void initAmmoTypeCombo();

    // 原 CDdjs::ReadMubiaoFile()：从 multiobjective.txt 读回 DDmubiao 录入的多目标数据
    void readMubiaoFile();

    // 原 OnKillfocusCOMBOtyle() 里 tyleflag==2 且是制导弹时的
    //   CDDmubiao DlgDDmubiao; DlgDDmubiao.DoModal();
    void openMultiTargetDialog();

    // 原 OnKillfocusCOMBOtyle() 的收尾（原 Ddjs.cpp 第 3519~3542 行）：
    // 放行“弹道参数计算(P)”按钮、按 ddin.mubiaoNum 设“目标”下拉框、把焦点放到弹数框。
    // 制导弹（FD140/FD220/FD280）就是靠这一步才能点得动参数计算。
    void finishDataGetMode();

    // 原 CDdjs::DealWithSafeArea(DDIN ddin)（原 Ddjs.cpp 第 3680 行）：
    // 射线法判断目标点是否落在安全区多边形内，拼成提示文字送提示栏。
    // 由 onDataGetModeChanged() 的“自动获取数据”分支调用（原第 3383 行）。
    void dealWithSafeArea(const DDIN &ddin);

    // 把 ddin 里的阵地/弹数刷到界面（原 UpdateData(FALSE) 部分）
    void refreshFromDdin();

    // 原 DeleteData() 里与界面有关的部分：清空上一次的计算结果
    // 对应原 CDdjs::DeleteData()（原文件第 2856~2972 行）：弹种切换时清空全部输入，
    // 并按弹种放开/禁止输入区。原程序里它由 OnSelchangeCOMBOdanzhong() 第一步调用。
    // 关键行为：简控弹(BRC3/BRC4, danflag 0/1)放开目标/阵地 X/Y/H 与各项复选，
    //           制导弹(FD140/FD220/FD280, danflag 2/3/4)全部禁止（只能用多目标界面）。
    void resetForAmmoType();

    void clearResults();

    // ---- 与 PzDdjs 的桥 ----
    // 原 UpdateData(TRUE) + 各处 GetDlgItem(...)->GetWindowText()/GetCheck()/GetCurSel()
    DDJS_IN collectInput() const;
    // 原 UpdateData(FALSE) + 各 SetWindowText()/EnableWindow() + 列表框刷新
    void applyOutput();

    Ui::Ddjs *ui;

    // 弹道解算（原 CDdjs 里那一半逻辑）
    PzDdjs *m_pzddjs = nullptr;

    // 原 CDdjs 的成员：制导弹多目标输入结构（DDbeginDll.h）与几个界面变量
    //
    // 原 CDdjs 还有一个成员 `CDdxz *dandxz;`（弹道射角修正对象，各处 new/delete）。
    // Qt 版 PzDdxz 是轻量普通类，用到的地方栈上构造一个（PzDdjs 里），
    // 所以不再保留这个指针成员。
    DDIN m_ddin;          // 原 ddin（组好后连同其它参数一起交给 PzDdjs）
    int m_danshu = 0;     // 原 m_danshu：本次发射总弹数
    double m_zhendiX = 0; // 原 m_zhendiX
    double m_zhendiY = 0; // 原 m_zhendiY
    double m_zhendiH = 0; // 原 m_zhendiH
};

#endif // DDJS_H
