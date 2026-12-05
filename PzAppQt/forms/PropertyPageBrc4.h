#ifndef PROPERTYPAGEBRC4_H
#define PROPERTYPAGEBRC4_H

#include <QDialog>

namespace Ui {
class PropertyPageBrc4;
}

// 对应原 MFC 类：CPropertyPageBrc4（资源 IDD_DLG_FIRECTRLBRC4，源文件 PropertyPageBrc4.cpp/.h）
// 发控信息界面里 BRC4 弹种下的装订/检测数据表。
class PropertyPageBrc4 : public QDialog
{
    Q_OBJECT

public:
    explicit PropertyPageBrc4(QWidget *parent = nullptr);
    ~PropertyPageBrc4() override;

    // 对应原 CPropertyPageBrc4::OnMsgBrc4(WM_BRC4)：收到 CAN 发控数据后刷新表格
    void refreshGrid();

    // 对应原 OnDelete() 里 memset(&dm_brc_state, 0xFF)
    void resetData();

private:
    // 对应原 CPropertyPageBrc4::InitBRC4Grid()
    void initGrid();

    Ui::PropertyPageBrc4 *ui;

    // 对应原全局 dm_brc_state 的 10 发火箭弹状态
    unsigned char m_danhao[10];
    unsigned char m_duijie[10];
    unsigned char m_battery1[10];
    unsigned char m_battery2[10];
    double m_dianzu[10];
    double m_T[10];
    double m_deT[10];
    unsigned char m_result[10];
};

#endif // PROPERTYPAGEBRC4_H
