#include "ShowSafeArea.h"
#include "ui_ShowSafeArea.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pztypes.h"

#include <QHeaderView>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>

namespace {

// 原 GV_ITEM：DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS
void setCell(QTableWidget *grid, int row, int col, const QString &text)
{
    if ((row < 0) || (row >= grid->rowCount()) || (col < 0) || (col >= grid->columnCount())) {
        return;
    }
    QTableWidgetItem *item = grid->item(row, col);
    if (item == nullptr) {
        item = new QTableWidgetItem;
        grid->setItem(row, col, item);
    }
    item->setText(text);
    item->setTextAlignment(Qt::AlignCenter);
}

// 原 lang[9].MenuUnit[nth][lang_flg]，节名 QueryData
QString langEntry(int nth)
{
    return LanguageManager::instance().entry("QueryData", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 81 行）。
// 原文顺序：SetWindowText("SafeAreaDlg") → InitSafeAreaGrid() → 关闭按钮文字
//           → ReadMemSafeArea()
ShowSafeArea::ShowSafeArea(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowSafeArea)
    , m_flagSafeArea(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("SafeAreaDlg"))
    setWindowTitle(QStringLiteral("SafeAreaDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowSafeArea::onBtnClose);

    initSafeAreaGrid();
    applyLanguage();
    readMemSafeArea();

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_CUSTOM_SAFEAREA->setCurrentCell(-1, -1);
}

ShowSafeArea::~ShowSafeArea()
{
    delete ui;
}

// 对应原 CShowSafeArea::OnCancel()（原文件第 50 行）：空实现，ESC/关闭按钮不退出。
void ShowSafeArea::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 69 行）：复位 flag_SafeArea 后关闭 → accept()
void ShowSafeArea::onBtnClose()
{
    m_flagSafeArea = -1;
    accept();
}

// 对应原 InitSafeAreaGrid()（原文件第 102 行）：
// 32 列（安全区编号 + 顶点数 + 10 个顶点的 X/Y/H）、只读、第 0 列宽 50、其余 60。
void ShowSafeArea::initSafeAreaGrid()
{
    QTableWidget *grid = ui->IDC_CUSTOM_SAFEAREA;
    // 原程序直接用 safe_data_num 当行数/循环上界，超过数组容量 SAFENUM 会读越界，这里截断。
    const int safeNum = qMin(static_cast<int>(pzUseData()->usedata_num.safe_data_num),
                             static_cast<int>(SAFENUM));   // 安全区组数

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // 原程序切语言时只重设列头、不重新读数据，靠的就是这一点。
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(safeNum);           // 原 SetRowCount(Safearea_num+1)（含标题行）
    grid->setColumnCount(32);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：安全区编号 / 安全区顶点数，之后是 X0(m) Y0(m) H0(m) … X9 Y9 H9
    // （2017-9-25 起 XY 已正过来，列顺序 X、Y、H 与原程序一致）
    QStringList captions;
    captions << langEntry(34) << langEntry(35);
    for (int i = 0; i < DOT_NUM; ++i) {
        captions << QStringLiteral("X%1(m)").arg(i)
                 << QStringLiteral("Y%1(m)").arg(i)
                 << QStringLiteral("H%1(m)").arg(i);
    }
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(25);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 50 : 60);
    }
    grid->horizontalHeader()->setFixedHeight(30);
}

// 对应原 ReadMemSafeArea()（原文件第 197 行）：从共享内存读出安全区内容。
void ShowSafeArea::readMemSafeArea()
{
    QTableWidget *grid = ui->IDC_CUSTOM_SAFEAREA;
    const int safeNum = qMin(static_cast<int>(pzUseData()->usedata_num.safe_data_num),
                             static_cast<int>(SAFENUM));

    for (int row = 0; (row < safeNum) && (row < grid->rowCount()); ++row) {
        const SafeArea_DATA &aqq = pzUseData()->safe_data[row];
        QStringList values;

        values << QString::number(aqq.Safe_code)    // 安全区编号
               << QString::number(aqq.Dot_num);     // 安全区顶点数

        // 每个顶点 3 列（X、Y、H）。数组容量是 DOT_NUM=10，Dot_num 越界时按 10 截断
        // （原程序直接按 Dot_num 循环，脏数据会读越界）。
        const int dotNum = qMin(static_cast<int>(aqq.Dot_num), static_cast<int>(DOT_NUM));
        for (int i = 0; i < dotNum; ++i) {
            values << QString::number(aqq.xyh[i].x)
                   << QString::number(aqq.xyh[i].y)
                   << QString::number(aqq.xyh[i].h);
        }

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])
void ShowSafeArea::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);
}

// 对应原 OnShowSafeAreaMsg(WPARAM wParam, LPARAM lParam)（原文件第 239 行）
void ShowSafeArea::onShowSafeAreaMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagSafeArea = lParam;   // 原 flag_SafeArea = lParam;
        initSafeAreaGrid();        // 重设列头
        applyLanguage();
        // 原函数没有重新读数据（表内全是数字），照原样。
        break;
    default:
        break;
    }
}
