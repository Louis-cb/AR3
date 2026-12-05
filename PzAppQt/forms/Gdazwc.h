#ifndef GDAZWC_H
#define GDAZWC_H

#include <QDialog>

namespace Ui {
class Gdazwc;
}

// 对应原 MFC 类：CGdazwc（资源 IDD_DLG_GDAZWC，源文件 Gdazwc.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 惯导安装误差界面：6 个数值输入（里程系数 + 安装误差 A~E）。
//   * 打开时读 gdwc.dat（原程序 fopen("gdwc.dat","r") + 6 次 fscanf("%f,")）；
//   * “保存”按原格式 "%0.4f," + 5 个 "%0.2f," 覆盖写回；
//   * “发送”把界面值按原程序的缩放/四舍五入规则写进全局 gd_wc，再交给上层组帧
//     （原程序 SendMessage(MainDlg, WM_GDINFO, 0, 3)）。
class Gdazwc : public QDialog
{
    Q_OBJECT

public:
    explicit Gdazwc(QWidget *parent = nullptr);
    ~Gdazwc() override;

public slots:
    // 对应原 CGdazwc::OnGdAzWc(100, lParam) → LanguageChangeWC(lParam)。
    // 与工程约定一致：F9 切语言后由外层调用（本对话框是模态的，重新打开时构造里也会调一次）。
    void retranslate();

signals:
    // 原程序 pWnd->SendMessage(WM_GDINFO, 0, 3)（窗口名 "MainDlg"）：
    // 由通信层组 0xA3 帧（里程系数 + 安装误差 A~E，各 2 字节小端，共 13 字节）。
    void gdInfoRequested(int wParam, int lParam);

private slots:
    void onSave();   // 对应原 CGdazwc::OnButtonSaveazwc()
    void onSend();   // 对应原 CGdazwc::OnButtonSendazwc()

private:
    // 对应原 CGdazwc::OnInitDialog()：读 gdwc.dat 回填界面 + 套语言文案
    void loadErrorFile();

    // 原 UpdateData(TRUE)：把 6 个编辑框的值取出来；任一格不是合法数字返回 false
    // （原程序这时直接 return，什么也不提示——"请确认输入数据的合法性!" 被注释掉了）
    bool readValues(double *values) const;
    // 原 UpdateData(FALSE)：把 6 个值写回编辑框
    void writeValues(const double *values);

    Ui::Gdazwc *ui;
};

#endif // GDAZWC_H
