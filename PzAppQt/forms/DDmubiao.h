#ifndef DDMUBIAO_H
#define DDMUBIAO_H

#include <QDialog>
#include <QString>

#include "pztypes.h"

namespace Ui {
class DDmubiao;
}

// 对应原 MFC 类：CDDmubiao（资源 IDD_DLG_DDmubiao，源文件 DDmubiao.cpp/.h）
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致，可直接按原函数逐段迁移。
//
// 弹道多目标数据输入：左边是原 CGridCtrl（Qt 用 QTableWidget 替代，13 行 × 5 列，
// 第 0 行是列标题、第 0 列是行标题，与原 GridCtrl 的“固定行/固定列”等价），
// 右边是 OK/取消、GNSS 取阵地、惯导取阵地、图上显示，下面是 XY↔BL 手工换算。
//
// 数据文件与原程序完全一致：
//   multiobjective.txt     —— “OK”写出的多目标数据（Ddjs 的弹道解算读它）
//   multiobjective_map.txt —— “图上显示”写出的同一份数据（给地图界面用）
// 文件格式：第 1 行 “阵地X\t阵地Y\t阵地H”，第 2 行 “目标个数”，
//           之后每行 “目标X\t目标Y\t目标H\t弹数”，空行后三行 GBK 中文说明。
class DDmubiao : public QDialog
{
    Q_OBJECT

public:
    explicit DDmubiao(QWidget *parent = nullptr);
    ~DDmubiao() override;

public slots:
    // 对应原 CDDmubiao::OnDDmubiao(100, lParam)：按新语言重设按钮文字、分组标题、
    // 表格的列表头/行标题（原程序是重新调一遍 InitDDmubiaoGrid）。
    // 与工程约定一致：F9 切语言后由外层调用（模态对话框重新打开时构造里也会调一次）。
    void retranslate();

signals:
    // 原程序 pWnd->SendMessage(WM_MAPCHANGE, 99, 0)（窗口名 "AR3MapDlg"）：
    // 通知地图界面按 multiobjective_map.txt 显示阵地和多目标
    void mapShowRequested();

private slots:
    void onOk();        // 对应原 CDDmubiao::OnOK()：校验并写 multiobjective.txt
    void onFromGnss();  // 对应原 OnFromGNSS()：从 GNSS 结果取阵地坐标
    void onFromIns();   // 对应原 OnFromINS()：从惯导结果取阵地坐标
    void onXyToBl();    // 对应原 OnXYtoBL()：X/Y → B/L
    void onBlToXy();    // 对应原 OnBLtoXY()：B/L → X/Y
    void onMapShow();   // 对应原 OnBTNMapShow()：写 multiobjective_map.txt + 通知地图

private:
    void initGrid();

    // 让 13 行一屏显示（表格加高、底部控件下移），见 .cpp 说明
    void ensureAllRowsVisible();

    // 表格在构造函数里还没拿到真实尺寸（此时 viewport()->width() 偏小），
    // 按它分配列宽会挤出横向滚动条、把最后一行顶出可视区。
    // 所以真正生效的排版放在 showEvent 里（拿到实际大小后）再做一次。
    void applyGridLayout();
    bool m_gridLaidOut = false;

protected:
    void showEvent(QShowEvent *event) override;        // 对应原 InitDDmubiaoGrid()：建表、列标题、行标题
    void updateGridTexts(); // 原 OnDDmubiao(100,...) 里的语言刷新部分
    void loadTargetData();  // 对应原 mubiaoData()：读 multiobjective.txt 回填

    // 原 CGridCtrl::GetItemText / SetItemText
    QString cellText(int row, int col) const;
    void setCellText(int row, int col, const QString &text);

    // 原程序 OnOK()/OnBTNMapShow() 里重复的“把界面数据读进 shui 并写文件”部分
    void collectFromGrid(int mubiaoNum);
    bool writeTargetFile(const QString &fileName, int mubiaoNum) const;

    Ui::DDmubiao *ui;
    DDIN m_shui;   // 原 CDDmubiao::shui（弹道解算库入口结构体）
};

#endif // DDMUBIAO_H
