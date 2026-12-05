#ifndef GUNINFO_H
#define GUNINFO_H

#include <QDialog>

namespace Ui {
class GunInfo;
}

// 对应原 MFC 类：CGunInfo（资源 IDD_DLG_GUNINFO，源文件 GunInfo.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 原程序是一个**常驻窗口**（CPzAppDlgDlg::OnInitDialog() 里 new + Create，
// 之后一直存在，靠 WM_GUNINFO 消息刷新，见 PzAppDlgDlg.cpp 第 1454/1482/1497/
// 1540~1547/1667 行的 ::SendMessage(WM_GUNINFO, wParam, lParam)）：
//   wParam = 0~22 选“哪个指示灯 / 哪组数据”，lParam = 状态码；
//   wParam = 16    解算/装定/反馈三组方位表尺（lParam = 0/1/2）；
//   wParam = 17    药温；
//   wParam = 100   语言切换（lParam = 语言列）。
class GunInfo : public QDialog
{
    Q_OBJECT

public:
    explicit GunInfo(QWidget *parent = nullptr);
    ~GunInfo() override;

    // 原 SetFontPic()（原文件第 203 行）：上电时把 21 个指示灯全部置灰
    // （原程序是 LoadImage(AR3hh\res\gray.bmp)）
    void setFontPic();

signals:
    // 原 OnBtnClose()（原文件第 125 行）：隐藏自己、恢复菜单按钮、回主界面。
    // 本界面是常驻页面（非模态 exec() 打开），所以不 close()，只通知上层；
    // 由 MainWindow 决定切回主界面（原程序是 FindWindow("MenuDlg") + OnMainDlg）。
    void exitRequested();

    // 原 ::SendMessage(hWndStatusDlg, WM_STATUS, (WPARAM)&strTemp, 0)：
    // 把“解算/装定/反馈方位表尺超界、药温超界”等提示送到最下面的提示栏，
    // 提示栏显示 30 秒后自动清空（见 StatusDlg::setMessage）。
    void statusMessage(const QString &text);

    // 原三个“取药温”按钮里的 YCHJ_SendString(4, 0, pSend)：
    // 设备类型 4（USBcan2）、索引 0，2 字节数据帧 —— Data[0] 固定 0x47，
    // Data[1] = 0x01 左箱 / 0x02 右箱 / 0x03 平均药温。
    // CAN 通信层（YchjCanApp.dll）尚未移植，这里把“该发什么”交给上层；
    // 没有任何接收者时，等价于原程序“CAN 设备打不开”的情况，会弹 send data error!
    void canSendRequested(int data0, int data1);

public slots:
    // 原 OnGunInfoMsg(WPARAM wParam, LPARAM lParam)（原文件第 411 行，WM_GUNINFO）
    void onGunInfoMsg(int wParam, int lParam);
    // 原 LanguageChangeGunInfo(LPARAM lParam)（原文件第 1237 行，WM_GUNINFO wParam=100）
    void languageChangeGunInfo(int langId);
    // F9 切换语言后的统一刷新入口（由 MainWindow 调用，等价于原 WM_GUNINFO(100, flag)）
    void retranslate();
    // 原 OnButtonQyyw() / OnButtonQzyw() / OnButton2Qpjyw()（第 1138/1171/1204 行）
    void onButtonQyyw();   // 取右药温
    void onButtonQzyw();   // 取左药温
    void onButton2Qpjyw(); // 取平均药温
    // 原 OnBtnClose()（原文件第 125 行）
    void onBtnClose();

private:
    // 原 AR3hh\res\{red,green,gray,yellow}.bmp 四张指示灯位图
    enum LightState { LightGray = 0, LightGreen, LightRed, LightYellow };

    // 原 pWnd->SetBitmap(LoadImage(...))：Qt 版用样式表画同色方块（不再载图）
    void setLight(const char *indicatorName, LightState state);
    // 原 FindWindow("StatusDlg") + SendMessage(WM_STATUS)：这里发 statusMessage 信号
    void showStatus(const QString &text);
    // 原 UpdateData(FALSE)：把成员 m_yaodewendu 写回 IDC_EDIT_yaowen
    void updateYaowenEdit();

    Ui::GunInfo *ui;
    // 原 CGunInfo::m_yaodewendu（DDX_Text 变量，单位：度）
    double m_yaodewendu;
};

#endif // GUNINFO_H
