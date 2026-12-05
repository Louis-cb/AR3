#include "ShowPrePosition.h"
#include "ui_ShowPrePosition.h"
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

// 构造函数：对应原 OnInitDialog()（原文件第 137 行）。
// 原文顺序：SetWindowText("PrePosDlg") → InitPrePosGrid() → 关闭按钮文字
//           → ReadMemPrePos(lang_flg-1)
ShowPrePosition::ShowPrePosition(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowPrePosition)
    , m_flagPrePos(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("PrePosDlg"))
    setWindowTitle(QStringLiteral("PrePosDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowPrePosition::onBtnClose);

    initPrePosGrid();
    applyLanguage();
    readMemPrePos(pzLangId());

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_SHOWPREPOS->setCurrentCell(-1, -1);
}

ShowPrePosition::~ShowPrePosition()
{
    delete ui;
}

// 对应原 CShowPrePosition::OnCancel()（原文件第 50 行）：空实现，ESC/关闭按钮不退出。
void ShowPrePosition::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 236 行）：复位 flag_prepos 后关闭 → accept()
void ShowPrePosition::onBtnClose()
{
    m_flagPrePos = -1;
    accept();
}

// 对应原 InitPrePosGrid()（原文件第 69 行）：
// 5 列、固定 24 行数据（预选阵地库容量）、只读、第 0 列宽 100、其余 149。
void ShowPrePosition::initPrePosGrid()
{
    QTableWidget *grid = ui->IDC_GRID_SHOWPREPOS;
    // 原程序：int PrePos_num = 24;（注释里写着“从缓存中读取预选阵地个数”但没读）
    const int prePosNum = PRE_POS24;

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(prePosNum);         // 原 SetRowCount(PrePos_num+1)（含标题行）
    grid->setColumnCount(5);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：阵地编号 / 配置位置(X) / 配置位置(Y) / 配置位置(H) / 阵地类型
    // （数据列顺序也是 编号、X、Y、H、类型，见 ReadMemPrePos）
    QStringList captions;
    captions << langEntry(29) << langEntry(30) << langEntry(31)
             << langEntry(32) << langEntry(33);
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(25);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 100 : 149);
    }
    grid->horizontalHeader()->setFixedHeight(30);
}

// 对应原 ReadMemPrePos(int flag)（原文件第 157 行）：从共享内存读出预选阵地内容。
// flag：0 = 中文（Pos_ActiveContent 字典），1 = 英文（lang[10].MenuUnit[7..10]）。
void ShowPrePosition::readMemPrePos(int flag)
{
    QTableWidget *grid = ui->IDC_GRID_SHOWPREPOS;
    // 数组容量就是 PRE_POS24，PRE_POSITION_NUM 超过 24 时按 24 截断（原程序会读越界）。
    const int prePosNum = qMin(static_cast<int>(pzSys()->id_num.PRE_POSITION_NUM),
                               static_cast<int>(PRE_POS24));

    for (int row = 0; (row < prePosNum) && (row < grid->rowCount()); ++row) {
        const PRE_POSITION &ls = pzSys()->pre_position[row];
        QStringList values;

        values << QString::number(ls.POS_ON)     // 阵地编号
               << QString::number(ls.xyh.x)      // 配置位置(X)
               << QString::number(ls.xyh.y)      // 配置位置(Y)
               << QString::number(ls.xyh.h);     // 配置位置(H)

        // 阵地类型：中文用 Pos_ActiveContent()，英文用 lang[10].MenuUnit[7..10]
        QString text;
        if (flag == 0) {
            text = PzText::positionActiveContent(ls.POS_type);
        } else if (ls.POS_type == 0) {
            text = langEntry2(7);    // 发射阵地
        } else if (ls.POS_type == 1) {
            text = langEntry2(8);    // 技术阵地
        } else if (ls.POS_type == 2) {
            text = langEntry2(9);    // 机动阵地
        } else {
            text = langEntry2(10);   // 其它
        }
        values << text;

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])
void ShowPrePosition::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);
}

// 对应原 OnShowPrePosMsg(WPARAM wParam, LPARAM lParam)（原文件第 249 行）
void ShowPrePosition::onShowPrePosMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagPrePos = lParam;   // 原 flag_prepos = lParam;
        initPrePosGrid();        // 重设列头
        applyLanguage();
        readMemPrePos(lParam);   // 阵地类型随语言变，要重新读
        break;
    default:
        break;
    }
}
