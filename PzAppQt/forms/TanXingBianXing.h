#ifndef TANXINGBIANXING_H
#define TANXINGBIANXING_H

#include <QDialog>

namespace Ui {
class TanXingBianXing;
}

// 对应原 MFC 类：CTanXingBianXing（资源 IDD_DIALOG_TANXING，源文件 TanXingBianXing.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 弹性变形修正表：10 行（1~10）× 6 列（15°/25°/35°/45°/55°/65°）共 60 个数值输入框。
//   * 打开时按弹种读 XZ.DAT（BRC4）或 ZCXZ.DAT（BRC3），原程序用 fscanf("%f,") 依次读 60 个；
//   * “保存”校验每个值都在 [0,10] 之间，然后按 "%.2f," 覆盖写回同一个文件。
// 文件里 60 个数的顺序与原程序的 m_n115、m_n125、…、m_n1065 完全一致（按行优先，行内按角度）。
class TanXingBianXing : public QDialog
{
    Q_OBJECT

public:
    explicit TanXingBianXing(QWidget *parent = nullptr);
    ~TanXingBianXing() override;

public slots:
    // 对应原 CTanXingBianXing::OnTanXBX(100, lParam) → LanguageChangeTXBX(lParam)。
    // 与工程约定一致：F9 切语言后由外层调用（模态对话框重新打开时构造里也会调一次）。
    void retranslate();

private slots:
    void onSave();   // 对应原 CTanXingBianXing::OnButtonSavetxbx()

private:
    // 对应原 CTanXingBianXing::OnInitDialog()（原文件第 92 行）：读文件 + 回填 + 语言
    void loadDeformationFile();

    // 取数据文件名：原程序 (sys->define).dantype==0 → "xz.dat"，否则 "zcxz.dat"
    QString dataFileName() const;

    // 原 UpdateData(TRUE)：60 个值从控件取出来；任一格为空/非数字返回 false
    bool readValues(double *values) const;
    // 原 UpdateData(FALSE)：60 个值写回控件
    void writeValues(const double *values);

    Ui::TanXingBianXing *ui;
};

#endif // TANXINGBIANXING_H
