#include "BZDot.h"
#include "ui_BZDot.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QHeaderView>
#include <QPushButton>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>

namespace {

// 原 CharToUnicode()：char[N] 定长字段按系统 ANSI 编码（GBK）解码。
// 地名 place_name[20] 是 GBK 字节串，必须先截到 '\0' 再转，不能用 QString(code)。
QString gbkText(const char *data, int maxLen)
{
    int len = 0;
    while ((len < maxLen) && (data[len] != '\0')) {
        ++len;
    }
    return QString::fromLocal8Bit(data, len);
}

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

// 原 lang[10].MenuUnit[nth][lang_flg]，节名 QueryData2
QString langEntry2(int nth)
{
    return LanguageManager::instance().entry("QueryData2", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 80 行）。
// 原文顺序：SetWindowText("BZDotDlg") → InitBZDotGrid() → 关闭按钮文字
//           → ReadMemBzd(lang_flg-1)
BZDot::BZDot(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::BZDot)
    , m_flagBZDot(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("BZDotDlg"))
    setWindowTitle(QStringLiteral("BZDotDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &BZDot::onBtnClose);

    initBZDotGrid();
    applyLanguage();
    readMemBzd(pzLangId());

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_BZDOT->setCurrentCell(-1, -1);
}

BZDot::~BZDot()
{
    delete ui;
}

// 对应原 CBZDot::OnCancel()（原文件第 63 行）：空实现，ESC/关闭按钮不退出。
void BZDot::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 56 行）：复位保障点标识后关闭 → accept()
void BZDot::onBtnClose()
{
    m_flagBZDot = -1;   // 原 flag_BZDot = -1（保障点标识）
    accept();
}

// 对应原 InitBZDotGrid()（原文件第 99 行）：
// 5 列、第 0 行固定标题行、只读、列宽 100/120、行高 25（标题行 30）。
void BZDot::initBZDotGrid()
{
    QTableWidget *grid = ui->IDC_GRID_BZDOT;
    // 原程序直接用 bzdot_data_num 当行数/循环上界，超过数组容量 BZDOTNUM 会读越界，这里截断。
    const int bzDotNum = qMin(static_cast<int>(pzUseData()->usedata_num.bzdot_data_num),
                              static_cast<int>(BZDOTNUM));   // 保障点个数（最多 4）

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    // （本界面切语言时会重新 ReadMemBzd()，即便清空也会重填，但不 clean 更接近原程序。）
    grid->setRowCount(bzDotNum);          // 原 SetRowCount(BzDot_num+1)（含标题行）
    grid->setColumnCount(5);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：保障点名称 / 地名 / X(m) / Y(m) / Z(m)
    // （注意：这里第三列表头是 Z(m)，其它界面是 H(m)，照原样保留）
    QStringList captions;
    captions << langEntry(43) << langEntry(44)
             << QStringLiteral("X(m)") << QStringLiteral("Y(m)") << QStringLiteral("Z(m)");
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(25);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 100 : 120);
    }
    grid->horizontalHeader()->setFixedHeight(30);
}

// 对应原 ReadMemBzd(int flag)（原文件第 164 行）：读取保障点数据。
// flag：0 = 中文（ReBzd_Name 字典），1 = 英文（lang[10].MenuUnit[11..14]）。
void BZDot::readMemBzd(int flag)
{
    QTableWidget *grid = ui->IDC_GRID_BZDOT;
    const int bzDotNum = qMin(static_cast<int>(pzUseData()->usedata_num.bzdot_data_num),
                              static_cast<int>(BZDOTNUM));

    for (int row = 0; (row < bzDotNum) && (row < grid->rowCount()); ++row) {
        const BZDOT_DATA &bzd = pzUseData()->bzdot_data[row];
        QStringList values;

        // 保障点名称：0 弹药补给点 1 油料补给点 2 维修分队 3 气象保障分队
        QString name;
        if (flag == 0) {
            name = PzText::bzdName(bzd.GiveDot_flag);
        } else if (bzd.GiveDot_flag == 0) {
            name = langEntry2(11);
        } else if (bzd.GiveDot_flag == 1) {
            name = langEntry2(12);
        } else if (bzd.GiveDot_flag == 2) {
            name = langEntry2(13);
        } else {
            name = langEntry2(14);
        }
        // 原代码：if(lsstr=="") {usedata->usedata_num.bzdot_data_num; continue;}
        // 这里 lsstr 就是保障点名称，取值 >3 时字典查不到（空串），原程序会跳过整行，
        // 表格里该行保持空白。这一条不是死代码，照原样保留。
        if (name.isEmpty()) {
            continue;
        }
        values << name;

        // 地名：原 CharToUnicode(bzd.place_name, &lsstr)
        values << gbkText(bzd.place_name, static_cast<int>(sizeof(bzd.place_name)));

        values << QString::number(bzd.xyh.x)    // X(m)
               << QString::number(bzd.xyh.y)    // Y(m)
               << QString::number(bzd.xyh.h);   // Z(m)

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])
void BZDot::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);
}

// 对应原 OnShowBZDotMsg(WPARAM wParam, LPARAM lParam)（原文件第 228 行）
void BZDot::onShowBZDotMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagBZDot = lParam;   // 原 flag_BZDot = lParam（保障点标识）
        initBZDotGrid();        // 初始设置（重设列头）
        applyLanguage();
        readMemBzd(lParam);     // 从共享内存中读取数据（保障点名称随语言变）
        break;
    default:
        break;
    }
}
