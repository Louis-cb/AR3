#include "PageBre3.h"
#include "ui_PageBre3.h"
#include "language.h"
#include "pzfont.h"

#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>

// 构造函数：建立 FD140 流程检测表（原 OnInitDialog -> InitBre3Grid）。
PageBre3::PageBre3(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageBre3)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 InitBre3Grid() 里把 dm_bre_state 各字段预置为无效值
    for (int i = 0; i < 10; ++i) {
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

PageBre3::~PageBre3()
{
    delete ui;
}

// 对应原 InitBre3Grid()：
// 行数 11（表头 + 10 发弹），列数 24（弹号/选弹/对接/热电池1/热电池2/阻值
// + 17 个流程节点 + 结果），第一列显示弹序号。
void PageBre3::initGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRE3;
    grid->clear();
    grid->setRowCount(11);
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
    // 原程序用 1~17 表示 17 个流程节点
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
void PageBre3::resetData()
{
    for (int i = 0; i < 10; ++i) {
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

// 对应原 OnMsgBre3(WM_BRE3) 的表格刷新：无效值显示空白，有效值显示数字。
void PageBre3::refreshGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRE3;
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
        for (int step = 0; step < 17; ++step) {
            grid->setItem(row, 6 + step, new QTableWidgetItem(
                m_step[step][i] == 0xFF ? QString() : QString::number(m_step[step][i])));
        }
        grid->setItem(row, 23, new QTableWidgetItem(
            m_result[i] == 0xFF ? QString() : QString::number(m_result[i])));
    }
}
