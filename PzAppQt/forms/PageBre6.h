#ifndef PAGEBRE6_H
#define PAGEBRE6_H

#include <QWidget>

namespace Ui {
class PageBre6;
}

// 对应原 MFC 类：CPageBre6（资源 IDD_PROPERTYPAGE_BRE6，源文件 PageBre6.cpp/.h）
// 发控信息界面里 FD220/FD280（原 BRE6/BRE8）弹种下的流程检测表。
class PageBre6 : public QWidget
{
    Q_OBJECT

public:
    explicit PageBre6(QWidget *parent = nullptr);
    ~PageBre6() override;

    // 对应原 CPageBre6::OnMsgBre6(WM_BRE6)：收到 CAN 发控数据后刷新表格
    void refreshGrid();

    // 对应原 OnDelete() 里 memset(&dm_bre_state, 0xFF)
    void resetData();

private:
    // 对应原 CPageBre6::InitBre6Grid()：9 行 × 24 列
    void initGrid();

    Ui::PageBre6 *ui;

    // 对应原全局 dm_bre_state 的 8 发火箭弹状态
    unsigned char m_danhao[8];
    unsigned char m_duijie[8];
    unsigned char m_battery1[8];
    unsigned char m_battery2[8];
    double m_dianzu[8];
    unsigned char m_step[17][8];   // 17 个流程节点
    unsigned char m_result[8];
};

#endif // PAGEBRE6_H
