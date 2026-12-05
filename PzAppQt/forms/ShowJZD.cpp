#include "ShowJZD.h"
#include "ui_ShowJZD.h"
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

// 构造函数：对应原 OnInitDialog()（原文件第 68 行）。
// 原文顺序：SetWindowText("JZDDlg") → InitJZDGrid() → 关闭按钮文字 → ReadMemJzd()
ShowJZD::ShowJZD(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowJZD)
    , m_flagJZD(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("JZDDlg"))
    setWindowTitle(QStringLiteral("JZDDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowJZD::onBtnClose);

    initJZDGrid();
    applyLanguage();
    readMemJzd();

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_JZD->setCurrentCell(-1, -1);
}

ShowJZD::~ShowJZD()
{
    delete ui;
}

// 对应原 CShowJZD::OnCancel()（原文件第 56 行）：空实现，ESC/关闭按钮不退出。
void ShowJZD::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 151 行）：复位 flag_JZD 后关闭 → accept()
void ShowJZD::onBtnClose()
{
    m_flagJZD = -1;
    accept();
}

// 对应原 InitJZDGrid()（原文件第 87 行）：
// 5 列、固定 4 行数据（原 SetRowCount(5) + SetFixedRowCount(1)）、只读。
void ShowJZD::initJZDGrid()
{
    QTableWidget *grid = ui->IDC_GRID_JZD;

    // 原程序这里声明了 `int jzd_num = usedata->usedata_num.jzdot_data_num;` 却没使用，
    // 行数是写死的 5（标题行 + 4 行数据）。Qt 用表格自带表头，所以固定 4 行数据。
    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // 原程序切语言时只重设列头、不重新读数据，靠的就是这一点。
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(4);                  // 原 SetRowCount(5) - 固定标题行 1
    grid->setColumnCount(5);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：校正点编号 / 火力单位 / X(m) / Y(m) / H(m)
    QStringList captions;
    captions << langEntry(41) << langEntry(42)
             << QStringLiteral("X(m)") << QStringLiteral("Y(m)") << QStringLiteral("H(m)");
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(25);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 100 : 120);
    }
    grid->horizontalHeader()->setFixedHeight(30);
}

// 对应原 ReadMemJzd()（原文件第 163 行）：从共享内存读出校正点数据。
void ShowJZD::readMemJzd()
{
    QTableWidget *grid = ui->IDC_GRID_JZD;
    const int jzdNum = pzUseData()->usedata_num.jzdot_data_num;

    // 原程序按 jzdot_data_num 循环写 row+1 行，但表格只有 5 行（4 行数据），
    // 超出的 SetItem 会被 CGridCtrl 拒绝；Qt 这里同样按表格实际行数截断。
    for (int row = 0; (row < jzdNum) && (row < grid->rowCount()); ++row) {
        const JZDOT_DATA &jzd = pzUseData()->jzdot_data[row];
        QStringList values;

        values << QString::number(jzd.jz_code);   // 校正点编号

        // 火力单位：原 Format(_T("%s%d_%s%d"), "BTY", unit&0xf0, "Gun", unit&0x0f)
        // 注意：高 4 位用的是 unit&0xf0（没有右移 4 位），所以 unit=0x12 时显示
        // “BTY16_Gun2”而不是“BTY1_Gun2”。这是原程序的写法，这里照原样保留，
        // 详见移植报告“原程序缺陷”一节。
        values << QStringLiteral("BTY%1_Gun%2")
                      .arg(static_cast<int>(jzd.unit & 0xf0))
                      .arg(static_cast<int>(jzd.unit & 0x0f));

        values << QString::number(jzd.xyh.x)    // X(m)
               << QString::number(jzd.xyh.y)    // Y(m)
               << QString::number(jzd.xyh.h);   // H(m)

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])
void ShowJZD::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);
}

// 对应原 OnShowJZDMsg(WPARAM wParam, LPARAM lParam)（原文件第 203 行）
void ShowJZD::onShowJZDMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagJZD = lParam;   // 原 flag_JZD = lParam;
        initJZDGrid();        // 重设列头
        applyLanguage();
        // 原函数没有重新读数据，照原样。
        break;
    default:
        break;
    }
}
