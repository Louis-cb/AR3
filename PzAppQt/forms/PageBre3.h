#ifndef PAGEBRE3_H
#define PAGEBRE3_H

#include <QWidget>

namespace Ui {
class PageBre3;
}

// 对应原 MFC 类：CPageBre3（资源 IDD_PROPERTYPAGE_BRE3，源文件 PageBre3.cpp/.h）
// 发控信息界面里 FD140（原 BRE3）弹种下的流程检测表，原程序用 MFCGridCtrl。
class PageBre3 : public QWidget
{
    Q_OBJECT

public:
    explicit PageBre3(QWidget *parent = nullptr);
    ~PageBre3() override;

    // 对应原 CPageBre3::OnMsgBre3(WM_BRE3)：收到 CAN 发控数据后刷新表格
    void refreshGrid();

    // 对应原 OnDelete() 里 memset(&dm_bre_state, 0xFF)
    void resetData();

private:
    // 对应原 CPageBre3::InitBre3Grid()：11 行 × 24 列
    void initGrid();

    Ui::PageBre3 *ui;

    // 对应原全局 dm_bre_state 的 10 发火箭弹状态（0xFF/9999 表示无效）
    unsigned char m_danhao[10];
    unsigned char m_duijie[10];
    unsigned char m_battery1[10];
    unsigned char m_battery2[10];
    double m_dianzu[10];
    unsigned char m_step[17][10];   // 17 个流程节点
    unsigned char m_result[10];
};

#endif // PAGEBRE3_H
