#include "Position.h"
#include "ui_Position.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QGroupBox>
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

// 原 lang[10].MenuUnit[nth][lang_flg]，节名 QueryData2
QString langEntry2(int nth)
{
    return LanguageManager::instance().entry("QueryData2", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 72 行）。
// 原文顺序：SetWindowText("PositionDlg") → InitPositionGrid() → LanguageChangeShowPosition(lang)
//           → ReadMemPosition(lang) → UpdateData(FALSE)
// 注意原程序把 ReadMemPosition() 调了两次（LanguageChangeShowPosition 内部已经读了一遍），
// 第二次纯属重复，Qt 版只填一次。
Position::Position(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::Position)
    , m_flagPosition(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("PositionDlg"))
    setWindowTitle(QStringLiteral("PositionDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &Position::onBtnClose);

    initPositionGrid();                       // 初始化列表内容
    languageChangeShowPosition(pzLangId());   // 标题/按钮文字 + 读数据

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_SHOWPOSITION->setCurrentCell(-1, -1);
}

Position::~Position()
{
    delete ui;
}

// 对应原 CPosition::OnCancel()（原文件第 49 行）：空实现，ESC/关闭按钮不退出。
void Position::reject()
{
    // 有意留空：与原程序一致。
}

// 对应原 OnBtnClose()（原文件第 65 行）：复位 flag_position 后关闭 → accept()
void Position::onBtnClose()
{
    m_flagPosition = -1;
    accept();
}

// 对应原 InitPositionGrid()（原文件第 91 行）：
// 6 列、第 0 行固定标题行、只读、第 0 列宽 80、其余 120、行高 30。
void Position::initPositionGrid()
{
    QTableWidget *grid = ui->IDC_GRID_SHOWPOSITION;
    // 原程序直接用 MY_POSITION_ID 当行数/循环上界，超过数组容量 ZHAN_NUM 会读越界，这里截断。
    const int positionNum = qMin(static_cast<int>(pzSys()->id_num.MY_POSITION_ID),
                                 static_cast<int>(ZHAN_NUM));   // 阵地个数（实时显示）

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(positionNum);       // 原 SetRowCount(MY_POSITION_ID+1)（含标题行）
    grid->setColumnCount(6);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原列标题：阵地类型 / 阵地编号 / X / Y / H / 作战单位编号
    // （2017-9-25 起 XY 已正过来；表头就是 X、Y、H，没有单位）
    QStringList captions;
    captions << langEntry2(1) << langEntry2(2)
             << QStringLiteral("X") << QStringLiteral("Y") << QStringLiteral("H")
             << langEntry2(3);
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(30);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 80 : 120);
    }
    grid->horizontalHeader()->setFixedHeight(30);
}

// 对应原 ReadMemPosition(int flag)（原文件第 159 行）。
// flag：0 = 中文（PositionTypeBackContent 字典），1 = 英文（lang[10].MenuUnit[7..10]）。
void Position::readMemPosition(int flag)
{
    QTableWidget *grid = ui->IDC_GRID_SHOWPOSITION;
    const int positionNum = qMin(static_cast<int>(pzSys()->id_num.MY_POSITION_ID),
                                 static_cast<int>(ZHAN_NUM));

    for (int row = 0; (row < positionNum) && (row < grid->rowCount()); ++row) {
        const MY_POSITION &ls = pzSys()->position[row];
        QStringList values;

        // 阵地类型：中文用 PositionTypeBackContent()，英文用 lang[10].MenuUnit[7..10]
        QString text;
        if (flag == 0) {
            text = PzText::positionTypeBackContent(ls.POS_type);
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

        values << QString::number(ls.POS_ON)      // 阵地编号
               << QString::number(ls.xyh.x)       // X
               << QString::number(ls.xyh.y)       // Y
               << QString::number(ls.xyh.h)       // H
               // 作战单位编号：原 Format(_T("%x"), station_code)，小写十六进制、不补零
               << QString::number(static_cast<int>(ls.station_code), 16);

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 LanguageChangeShowPosition(LPARAM lParam)（原文件第 249 行）：
// 重设分组框标题和退出按钮文字，再重读一遍数据（阵地类型文案随语言变）。
void Position::languageChangeShowPosition(int flag)
{
    // 原 SetDlgItemText(IDC_STATIC_Position, lang[10].MenuUnit[0][lParam]) = “阵地坐标”
    ui->IDC_STATIC_Position->setTitle(langEntry2(0));
    pzFitText(ui->IDC_STATIC_Position);

    // 原 SetDlgItemText(IDC_BTN_CLOSE, lang[10].MenuUnit[6][lParam]) = “退出(&E)”
    ui->IDC_BTN_CLOSE->setText(langEntry2(6));
    pzFitText(ui->IDC_BTN_CLOSE);

    readMemPosition(flag);
}

// 对应原 OnShowPositionMsg(WPARAM wParam, LPARAM lParam)（原文件第 233 行）
void Position::onShowPositionMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagPosition = lParam;   // 原 flag_position = lParam;
        initPositionGrid();        // 重设列头
        languageChangeShowPosition(lParam);
        break;
    default:
        break;
    }
}
