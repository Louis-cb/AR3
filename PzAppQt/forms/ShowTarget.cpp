#include "ShowTarget.h"
#include "ui_ShowTarget.h"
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

// 原 CharToUnicode(char*, CString*)：MultiByteToWideChar(CP_ACP, ...)，
// 即按系统 ANSI 编码（中文 Windows = GBK）把字节串转成宽字符。
// 结构体里的 char[N] 是定长字段，不保证有 '\0'，所以先按长度找结束符再转码，
// 不能用 QString(code)（那会被当成 Latin-1/UTF-8，中文地名会变乱码）。
QString gbkText(const char *data, int maxLen)
{
    int len = 0;
    while ((len < maxLen) && (data[len] != '\0')) {
        ++len;
    }
    return QString::fromLocal8Bit(data, len);
}

// 原 GVC 网格的 GV_ITEM：mask = GVIF_TEXT|GVIF_FORMAT，
// nFormat = DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS。
// Qt 对应：单行（表格 setWordWrap(false)）、居中、超长省略号。
void setCell(QTableWidget *grid, int row, int col, const QString &text)
{
    if ((row < 0) || (row >= grid->rowCount()) || (col < 0) || (col >= grid->columnCount())) {
        return;   // 原 CGridCtrl::SetItem 行/列越界时也是直接失败返回
    }
    QTableWidgetItem *item = grid->item(row, col);
    if (item == nullptr) {
        item = new QTableWidgetItem;
        grid->setItem(row, col, item);
    }
    item->setText(text);
    item->setTextAlignment(Qt::AlignCenter);
}

// 原 lang[9].MenuUnit[nth][lang_flg]，节名为 QueryData。
QString langEntry(int nth)
{
    return LanguageManager::instance().entry("QueryData", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 72 行）。
// 原文顺序：SetWindowText("TargetDlg") → InitTargetGrid() → ReadMemTarget(lang_flg-1)
//           → LanguageChangeShowTar(lang_flg-1)
ShowTarget::ShowTarget(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShowTarget)
    , m_flagTarget(-1)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("TargetDlg"))：这个标题原来是 FindWindow 的键，
    // Qt 版用指针直接打开，标题保留原样只为和原程序对照。
    setWindowTitle(QStringLiteral("TargetDlg"));

    // 原 OnOK()（第 48 行）是空实现：回车不关闭对话框。
    // Qt 里对话框内唯一的按钮会自动成为默认按钮，回车就把它按下去，
    // 这里把 autoDefault/default 关掉，保持“回车无效”。
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShowTarget::onBtnClose);

    initTargetGrid();                    // 初始化列表内容
    readMemTarget(pzLangId());           // 从共享内存读入已有目标内容
    languageChangeShowTar(pzLangId());   // 语言相关文字 + 再读一遍数据

    // 原 CGridCtrl 打开时没有“当前单元格”（m_idCurrentCell = (-1,-1)），不会画虚线焦点框；
    // QTableWidget 首次填数据后当前单元格会落在 (0,0)，这里清掉以保持外观和原程序一致。
    ui->IDC_GRID_SHOWTARGET->setCurrentCell(-1, -1);
}

ShowTarget::~ShowTarget()
{
    delete ui;
}

// 对应原 OnBtnClose()（原文件第 60 行）：
// 复位 flag_target 后关闭；原实现是 CDialog::OnCancel()，
// Qt 里这些对话框是 exec() 模态打开的，所以连 accept()。
void ShowTarget::onBtnClose()
{
    m_flagTarget = -1;
    accept();
}

// 对应原 InitTargetGrid()（原文件第 104 行）：
// 11 列、第 0 行为固定标题行、只读、列宽 100/120、行高 25（标题行 30）。
void ShowTarget::initTargetGrid()
{
    QTableWidget *grid = ui->IDC_GRID_SHOWTARGET;
    // 原程序直接拿 TARGET_ID 当行数，超过数组容量 TARGET120 会读越界，这里按容量截断。
    const int targetNum = qMin(static_cast<int>(pzSys()->id_num.TARGET_ID),
                               static_cast<int>(TARGET120));   // 目标个数（最多 120）

    // 原 SetRowCount(target_num+1) + SetFixedRowCount(1) 把第 0 行当固定标题行；
    // Qt 用表格自带的水平表头（固定在顶部），所以数据行数就是 target_num，
    // 显示效果和原程序一致：列标题在上，数据从第一行开始。
    // 原 CGridCtrl::SetRowCount()/SetColumnCount() 在行/列数不变时直接 return，
    // 已填好的单元格内容会被保留——这正是原程序切语言时再调一次 InitXxxGrid()
    // 重设列头、却不用重新填数据的原因。QTableWidget 设置行列数同样不清单元格，
    // 所以这里不能调 clear()，否则重设列头的瞬间表格会变成空白。
    grid->setRowCount(targetNum);
    grid->setColumnCount(11);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);                                    // 原 DT_SINGLELINE
    grid->setTextElideMode(Qt::ElideRight);                      // 原 DT_END_ELLIPSIS
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setVisible(true);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);      // 原 DT_CENTER
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);  // 原 SetRowResize(FALSE)
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原程序这段列标题写了两遍，内容完全一样，区别只是“用 flag_target 还是
    // lang_flg-1 取语言”。Qt 版语言序号统一由 LanguageManager 提供（当前语言），
    // 所以只保留一份，列顺序严格照原程序：
    // 目标编号 / 目标性质 / X(m) / Y(m) / H(m) / 目标正面 / 目标纵深 / 目标态势 /
    // 发现日期 / 发现时间 / 目标重要性
    QStringList captions;
    captions << langEntry(1) << langEntry(2)
             << QStringLiteral("X(m)") << QStringLiteral("Y(m)") << QStringLiteral("H(m)")
             << langEntry(17) << langEntry(18) << langEntry(19)
             << langEntry(20) << langEntry(21) << langEntry(22);
    for (int col = 0; col < captions.size() && col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(captions.at(col)));
    }

    // 原循环：每行 SetRowHeight(row,25)，第 0 列宽 100、其余 120；最后标题行 30。
    grid->verticalHeader()->setDefaultSectionSize(25);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, (col == 0) ? 100 : 120);
    }
    grid->horizontalHeader()->setFixedHeight(30);   // 原 SetRowHeight(0,30)
}

// 对应原 ReadMemTarget(int flag)（原文件第 182 行）：从共享内存读出目标数据。
// flag：0 = 中文（走 ReTar_proName / Target_ActiveContent 这套字典），
//       1 = 英文（走 lang[9].MenuUnit[3..16]）。
void ShowTarget::readMemTarget(int flag)
{
    QTableWidget *grid = ui->IDC_GRID_SHOWTARGET;
    const int targetNum = qMin(static_cast<int>(pzSys()->id_num.TARGET_ID),
                               static_cast<int>(TARGET120));

    for (int row = 0; (row < targetNum) && (row < grid->rowCount()); ++row) {
        const TARGET &ls = pzSys()->target[row];
        const DATE_TIME &dt = ls.date_time;
        QStringList values;

        // 目标编号：原 memcpy(chr, ls.TGT_Code, 4); chr[4]='\0'; CharToUnicode(chr,...)
        values << gbkText(ls.TGT_Code, 4);

        // 目标性质：中文用 ReTar_proName()，英文用 lang[9].MenuUnit[3..16]
        // （type 0~12 依次对应 3~15，其余走 16 = “其它”）
        QString text;
        if (flag == 0) {
            text = PzText::targetPropertyName(ls.type);
        } else {
            text = langEntry((ls.type <= 12) ? (3 + ls.type) : 16);
        }
        values << text;

        values << QString::number(ls.xyh.x)    // X(m)
               << QString::number(ls.xyh.y)    // Y(m)
               << QString::number(ls.xyh.h)    // H(m)
               << QString::number(ls.face)     // 目标正面
               << QString::number(ls.depth)    // 目标纵深
               << QString::number(ls.posture)  // 目标态势
               // 原 Format(_T("%d-%d-%d"), 年,月,日)：不补零，和原程序一致
               << QString::number(dt.date.year) + QLatin1Char('-')
                      + QString::number(dt.date.month) + QLatin1Char('-')
                      + QString::number(dt.date.day)
               // 原 Format(_T("%d:%d:%d"), 时,分,秒)：同样不补零
               << QString::number(dt.time.hour) + QLatin1Char(':')
                      + QString::number(dt.time.min) + QLatin1Char(':')
                      + QString::number(dt.time.sec)
               // 目标重要性：原程序这一列固定调中文函数 Target_ActiveContent()，
               // 英文环境下也显示中文（原程序缺陷），这里照原样保留。
               << PzText::targetActiveContent(ls.importance);

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 LanguageChangeShowTar(LPARAM lParam)（原文件第 303 行）：
// 切语言后重设分组框标题、关闭按钮文字，并重新读一遍目标数据。
// 原函数里被整段注释掉的代码（目标编号/性质/正面…等静态标签、目标性质与重要性
// 下拉框、插入/保存按钮）在 ShowTarget.ui 里并不存在（本界面只有分组框 + 表格 +
// 退出按钮），所以只迁移仍然有效的三件事。
void ShowTarget::languageChangeShowTar(int flag)
{
    // 原 SetDlgItemText(IDC_STATIC_Target, lang[9].MenuUnit[0][lParam]) = “目标参数”
    ui->IDC_STATIC_Target->setTitle(langEntry(0));
    pzFitText(ui->IDC_STATIC_Target);

    // 原 SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][lParam]) = “退出(&E)”
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);

    readMemTarget(flag);
}

// 对应原 OnShowTarMsg(WPARAM wParam, LPARAM lParam)（原文件第 371 行）：
// 主界面切语言时 SendMessage(WM_ShowTarget, 100, lang_flg-1) 走到这里。
// 原函数的 m_targetGrid.UpdateData(TRUE); Invalidate(true); 是 MFC 网格的刷新手
// 段，Qt 的 QTableWidget 自动重绘，不需要。
void ShowTarget::onShowTargetMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagTarget = lParam;   // 原 flag_target = lParam;
        initTargetGrid();        // 重设列头（语言已由 LanguageManager 切好）
        languageChangeShowTar(lParam);
        break;
    default:
        break;
    }
}
