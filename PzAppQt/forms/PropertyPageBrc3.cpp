#include "PropertyPageBrc3.h"
#include "ui_PropertyPageBrc3.h"
#include "language.h"
#include "pzfont.h"

#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>

// 构造函数：建立表格结构（原 OnInitDialog -> InitBRC3Grid）。
PropertyPageBrc3::PropertyPageBrc3(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::PropertyPageBrc3)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 对应原 InitBRC3Grid() 里把 dm_brc_state 各字段预置为无效值
    for (int i = 0; i < 10; ++i) {
        m_danhao[i] = 0xFF;
        m_duijie[i] = 0xFF;
        m_battery1[i] = 0xFF;
        m_battery2[i] = 0xFF;
        m_dianzu[i] = 9999.0;
        m_T[i] = 9999.0;
        m_deT[i] = 9999.0;
        m_result[i] = 0xFF;
    }

    initGrid();
}

PropertyPageBrc3::~PropertyPageBrc3()
{
    delete ui;
}

// 对应原 InitBRC3Grid()：
// 行数 11（1 行表头 + 10 发弹）、列数 9，第一列显示弹序号，表格只读。
// 列标题与语言表 FireCtrl 节的 IDC_STATIC_Fire_State 顺序一致。
void PropertyPageBrc3::initGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRC3;
    grid->clear();
    grid->setRowCount(11);
    grid->setColumnCount(9);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setShowGrid(true);
    grid->verticalHeader()->setVisible(false);

    const QStringList captions = QStringList()
        << QStringLiteral("弹号")
        << QStringLiteral("选弹")
        << QStringLiteral("对接")
        << QStringLiteral("热电池1")
        << QStringLiteral("热电池2")
        << QStringLiteral("阻值")
        << QStringLiteral("T")
        << QStringLiteral("ΔT")
        << QStringLiteral("结果");
    for (int col = 0; col < captions.size(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    // 第一列显示 0~10 的序号，与原文 SetItemText(row, 0, row) 一致
    for (int row = 0; row < grid->rowCount(); ++row) {
        grid->setItem(row, 0, new QTableWidgetItem(QString::number(row)));
        grid->setRowHeight(row, 43);
        for (int col = 0; col < grid->columnCount(); ++col) {
            grid->setColumnWidth(col, col == 0 ? 100 : 111);
        }
    }
    grid->setRowHeight(0, 35);
    // 原程序 SetRowResize(FALSE)：禁止用户拖动行高
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    refreshGrid();
}

// 对应原 OnDelete() 中 memset(&dm_brc_state, 0xFF)：全部字段恢复无效值后重画表格
void PropertyPageBrc3::resetData()
{
    for (int i = 0; i < 10; ++i) {
        m_danhao[i] = 0xFF;
        m_duijie[i] = 0xFF;
        m_battery1[i] = 0xFF;
        m_battery2[i] = 0xFF;
        m_dianzu[i] = 9999.0;
        m_T[i] = 9999.0;
        m_deT[i] = 9999.0;
        m_result[i] = 0xFF;
    }
    refreshGrid();
}

// 对应原 OnMsgBrc3(WM_BRC3) 的表格刷新部分：
// 0xFF / 9999.0 按原界面习惯显示为空白，其余按数值显示。
void PropertyPageBrc3::refreshGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRC3;
    for (int i = 0; i < 10; ++i) {
        const int row = i + 1;
        grid->setItem(row, 1, new QTableWidgetItem(
            m_danhao[i] == 0xFF ? QString() : QString::number(m_danhao[i])));
        grid->setItem(row, 2, new QTableWidgetItem(
            m_duijie[i] == 0xFF ? QString() : QString::number(m_duijie[i])));
        grid->setItem(row, 3, new QTableWidgetItem(
            m_battery1[i] == 0xFF ? QString() : QString::number(m_battery1[i])));
        grid->setItem(row, 4, new QTableWidgetItem(
            m_battery2[i] == 0xFF ? QString() : QString::number(m_battery2[i])));
        grid->setItem(row, 5, new QTableWidgetItem(
            m_dianzu[i] == 9999.0 ? QString() : QString::number(m_dianzu[i], 'f', 2)));
        grid->setItem(row, 6, new QTableWidgetItem(
            m_T[i] == 9999.0 ? QString() : QString::number(m_T[i], 'f', 2)));
        grid->setItem(row, 7, new QTableWidgetItem(
            m_deT[i] == 9999.0 ? QString() : QString::number(m_deT[i], 'f', 2)));
        grid->setItem(row, 8, new QTableWidgetItem(
            m_result[i] == 0xFF ? QString() : QString::number(m_result[i])));
    }
}
