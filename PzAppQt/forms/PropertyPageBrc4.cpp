#include "PropertyPageBrc4.h"
#include "ui_PropertyPageBrc4.h"
#include "language.h"
#include "pzfont.h"

#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>

// 构造函数：建立 BRC4 数据表（原 OnInitDialog -> InitBRC4Grid）。
PropertyPageBrc4::PropertyPageBrc4(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::PropertyPageBrc4)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 InitBRC4Grid() 的无效值预置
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

PropertyPageBrc4::~PropertyPageBrc4()
{
    delete ui;
}

// 对应原 InitBRC4Grid()：11 行 × 9 列，列标题与 BRC3 相同。
void PropertyPageBrc4::initGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRC4;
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

// 对应原 OnDelete() 中 memset(&dm_brc_state, 0xFF)
void PropertyPageBrc4::resetData()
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

// 对应原 OnMsgBrc4(WM_BRC4) 的表格刷新：无效值显示空白，有效值按数值显示。
void PropertyPageBrc4::refreshGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BRC4;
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
