#ifndef SHOOTTCOMMAND_H
#define SHOOTTCOMMAND_H

#include <QDialog>

namespace Ui {
class ShootTCommand;
}

// 对应原 MFC 类：CShootTCommand（资源 IDD_DLG_JHWKL，源文件 ShootTCommand.cpp/.h，388 行）
// 显示“计划外射击口令”，数据来源：sys->kl370[0 .. sys->id_num.ls_shoot_kl_num-1]。
// 表格 31 列：决定诸元方式、制导方式、作战单位编号、阵地类型、阵地编号、目标个数、
// 10 组“目标编号 + 使用弹数”、弹种、每炮总弹数、发射方式、射击时机、射击时间。
//
// 原 CShootTCommand 没有重写 OnCancel()，所以 ESC / 关闭窗口会直接关闭对话框。
class ShootTCommand : public QDialog
{
    Q_OBJECT

public:
    explicit ShootTCommand(QWidget *parent = nullptr);
    ~ShootTCommand() override;

public slots:
    // 对应原 ON_MESSAGE(WM_ShowJHWKL, OnShowJHWKLMsg)（原文件第 370 行）。
    void onShowJHWKLMsg(int wParam, int lParam);

private:
    void initShootGrid();          // 原 InitShootGrid()（第 74 行）
    void readMemShoot(int flag);   // 原 ReadMemShoot(int flag)（第 165 行）
    void applyLanguage();          // 原 OnInitDialog 里的关闭按钮 / 分组框标题
    void onBtnClose();             // 原 OnBtnClose()（第 357 行）

    Ui::ShootTCommand *ui;

    // 原 ShootTCommand.cpp 顶部全局变量 int flag_JHWKL = -1;
    int m_flagJHWKL;
    // 原全局变量 int kl_flag = 0;（口令序号计数器，>=100 归零）
    int m_klFlag;
};

#endif // SHOOTTCOMMAND_H
