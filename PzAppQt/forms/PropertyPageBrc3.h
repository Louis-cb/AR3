#ifndef PROPERTYPAGEBRC3_H
#define PROPERTYPAGEBRC3_H

#include <QDialog>

namespace Ui {
class PropertyPageBrc3;
}

// 对应原 MFC 类：CPropertyPageBrc3（资源 IDD_DLG_FIRECTRLBRC3，源文件 PropertyPageBrc3.cpp/.h）
// 发控信息界面里 BRC3 弹种下的装订/检测数据表（原程序用 MFCGridCtrl）。
class PropertyPageBrc3 : public QDialog
{
    Q_OBJECT

public:
    explicit PropertyPageBrc3(QWidget *parent = nullptr);
    ~PropertyPageBrc3() override;

    // 对应原 CPropertyPageBrc3::OnMsgBrc3(WM_BRC3)：收到 CAN 发控数据后刷新表格。
    // 数据缓冲区按原 _DM_BRC_STATE 的字段顺序保存，未收到数据时显示为空。
    void refreshGrid();

    // 对应原 OnDelete() 里 memset(&dm_brc_state, 0xFF)：把 10 发弹状态恢复为无效值
    void resetData();

private:
    // 对应原 CPropertyPageBrc3::InitBRC3Grid()：11 行 × 9 列、首行首列冻结
    void initGrid();

    Ui::PropertyPageBrc3 *ui;

    // 对应原全局 dm_brc_state 的 10 发火箭弹状态（0xFF/9999 表示无效）
    unsigned char m_danhao[10];     // 弹号
    unsigned char m_duijie[10];     // 对接
    unsigned char m_battery1[10];   // 热电池1
    unsigned char m_battery2[10];   // 热电池2
    double m_dianzu[10];            // 阻值
    double m_T[10];                 // T
    double m_deT[10];               // ΔT
    unsigned char m_result[10];     // 结果
};

#endif // PROPERTYPAGEBRC3_H
