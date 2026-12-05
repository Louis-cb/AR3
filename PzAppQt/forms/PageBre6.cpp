#include "PageBre6.h"
#include "ui_PageBre6.h"
#include "language.h"
#include "pzfont.h"

#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>

// 构造函数：建立 FD220/FD280 流程检测表（原 OnInitDialog -> InitBre6Grid）。
PageBre6::PageBre6(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageBre6)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 InitBre6Grid() 的无效值预置
    for (int i = 0; i < 8; ++i) {
        m_danhao[i] = 0xFF;
        m_duijie[i] = 0xFF;
        m_battery1[i] = 0xFF;
        m_battery2[i] = 0xFF;
        m_dianzu[i] = 9999.0;
        m_result[i] = 0xFF;
        for (int step = 0; step < 17; ++step) {
            m_step[step][i] = 0xFF;
        }
    }

    initGrid();
}

PageBre6::~PageBre6()
{
    delete ui;
}

// 对应原 InitBre6Grid()：9 行（表头 + 8 发弹）× 24 列，列定义与 FD140 表相同。
void PageBre6::initGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRE6;
    grid->clear();
    grid->setRowCount(9);
    grid->setColumnCount(24);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setShowGrid(true);
    grid->verticalHeader()->setVisible(false);

    QStringList captions;
    captions << QStringLiteral("弹号")
             << QStringLiteral("选弹")
             << QStringLiteral("对接")
             << QStringLiteral("热电池1")
             << QStringLiteral("热电池2")
             << QStringLiteral("阻值");
    for (int i = 1; i <= 17; ++i) {
        captions << QString::number(i);
    }
    captions << QStringLiteral("结果");

    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    for (int row = 0; row < grid->rowCount(); ++row) {
        grid->setItem(row, 0, new QTableWidgetItem(QString::number(row)));
        grid->setRowHeight(row, 43);
        for (int col = 0; col < grid->columnCount(); ++col) {
            grid->setColumnWidth(col, col == 0 ? 100 : 111);
        }
    }
    grid->setRowHeight(0, 35);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    refreshGrid();
}

// 对应原 OnDelete() 中 memset(&dm_bre_state, 0xFF)
void PageBre6::resetData()
{
    for (int i = 0; i < 8; ++i) {
        m_danhao[i] = 0xFF;
        m_duijie[i] = 0xFF;
        m_battery1[i] = 0xFF;
        m_battery2[i] = 0xFF;
        m_dianzu[i] = 9999.0;
        m_result[i] = 0xFF;
        for (int step = 0; step < 17; ++step) {
            m_step[step][i] = 0xFF;
        }
    }
    refreshGrid();
}

// 对应原 OnMsgBre6(WM_BRE6) 的表格刷新。
void PageBre6::refreshGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRE6;
    for (int i = 0; i < 8; ++i) {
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
        for (int step = 0; step < 17; ++step) {
            grid->setItem(row, 6 + step, new QTableWidgetItem(
                m_step[step][i] == 0xFF ? QString() : QString::number(m_step[step][i])));
        }
        grid->setItem(row, 23, new QTableWidgetItem(
            m_result[i] == 0xFF ? QString() : QString::number(m_result[i])));
    }
}
