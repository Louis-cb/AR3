#include "ShowZBD.h"
#include "ui_ShowZBD.h"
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

// 原 CharToUnicode()：char[N] 定长字段按系统 ANSI 编码（GBK）解码，
// 先找到 '\0' 再转，避免把结构体后面补的字节也读进来。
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

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 81 行）。
// 原文顺序：SetWindowText("ZBDDlg") → InitZBDGrid() → 关闭按钮文字 → ReadMemZbd()
ShowZBD::ShowZBD(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowZBD)
    , m_flagZBD(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("ZBDDlg"))
    setWindowTitle(QStringLiteral("ZBDDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowZBD::onBtnClose);

    initZBDGrid();
    applyLanguage();
    readMemZbd();

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_ZBD->setCurrentCell(-1, -1);
}

ShowZBD::~ShowZBD()
{
    delete ui;
}

// 对应原 CShowZBD::OnCancel()（原文件第 50 行）：原程序把 CDialog::OnCancel()
// 整句注释掉，等于空实现——ESC 和窗口关闭按钮都不会关闭对话框，
// 只能用“退出”按钮（它会显式调用基类 CDialog::OnCancel()）。
void ShowZBD::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 69 行）：复位 flag_ZBD 后关闭 → accept()
void ShowZBD::onBtnClose()
{
    m_flagZBD = -1;
    accept();
}

// 对应原 InitZBDGrid()（原文件第 100 行）：
// 8 列、第 0 行固定标题行、只读、列宽 100/120、行高 25（标题行 30）。
void ShowZBD::initZBDGrid()
{
    QTableWidget *grid = ui->IDC_GRID_ZBD;
    // 原程序直接用 zbd_data_num 当行数/循环上界，超过数组容量 ZBDNUM5 会读越界，这里截断。
    const int zbdNum = qMin(static_cast<int>(pzUseData()->usedata_num.zbd_data_num),
                            static_cast<int>(ZBDNUM5));   // 遮蔽顶组数（最多 5）

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // 原程序切语言时只重设列头、不重新读数据，靠的就是这一点。
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(zbdNum);            // 原 SetRowCount(zbd_num+1)（含标题行）
    grid->setColumnCount(8);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：遮蔽顶编号 / 目标编号 / 发射阵地编号 / 遮蔽距离(m) / 遮蔽顶高度(m)
    // 之后是固定的 X(m) / Y(m) / H(m)（2017-9-25 起 XY 已正过来）
    QStringList captions;
    captions << langEntry(36) << langEntry(37) << langEntry(38)
             << langEntry(39) << langEntry(40)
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

// 对应原 ReadMemZbd()（原文件第 176 行）：从共享内存读出遮蔽顶数据。
// 原程序里没有任何随语言变化的地名字段，所以本函数不接收语言参数。
void ShowZBD::readMemZbd()
{
    QTableWidget *grid = ui->IDC_GRID_ZBD;
    const int zbdNum = qMin(static_cast<int>(pzUseData()->usedata_num.zbd_data_num),
                            static_cast<int>(ZBDNUM5));

    for (int row = 0; (row < zbdNum) && (row < grid->rowCount()); ++row) {
        const ZBD_DATA &zbd = pzUseData()->zbd_data[row];
        QStringList values;

        // 遮蔽顶编号（原 lsstr.Format(_T("%d"), zbd.zb_code)）
        const QString code = QString::number(zbd.zb_code);
        values << code;
        // 原代码此处有 `if(lsstr=="") {usedata->usedata_num.zbd_data_num; continue;}`
        // —— Format 之后不可能是空串，是原作者留下的死代码（那句成员访问也没有效果），
        // 行为上等价于“不跳过”，这里不再照抄。

        // 目标编号：原 memcpy(tar_no, zbd.tar_code, 4); tar_no[4]='\0'; CharToUnicode(...)
        values << gbkText(zbd.tar_code, 4);

        values << QString::number(zbd.Pos_code)    // 发射阵地编号
               << QString::number(zbd.zb_dis)      // 遮蔽距离(m)
               << QString::number(zbd.zb_gd)       // 遮蔽顶高度(m)
               << QString::number(zbd.xyh.x)       // X(m)
               << QString::number(zbd.xyh.y)       // Y(m)
               << QString::number(zbd.xyh.h);      // H(m)

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])
void ShowZBD::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);
}

// 对应原 OnShowZBDMsg(WPARAM wParam, LPARAM lParam)（原文件第 229 行）
void ShowZBD::onShowZBDMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagZBD = lParam;   // 原 flag_ZBD = lParam;
        initZBDGrid();        // 重设列头
        applyLanguage();      // 关闭按钮文字
        // 原函数没有重新读数据（表里只有数字和 ASCII 编号，不受语言影响），照原样。
        break;
    default:
        break;
    }
}
