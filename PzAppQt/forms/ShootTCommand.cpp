#include "ShootTCommand.h"
#include "ui_ShootTCommand.h"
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

// 原 CharToUnicode()：char[N] 定长字段按系统 ANSI 编码（GBK）解码。
// 打击目标编号 target_code[5] 是 4 位编号 + '\0'，先找结束符再转码。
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

// 原 lang[8].MenuUnit[nth][lang_flg]，节名 EditMsgPage
QString langEntry8(int nth)
{
    return LanguageManager::instance().entry("EditMsgPage", nth);
}

} // namespace

// 构造函数：对应原 OnInitDialog()（原文件第 53 行）。
// 原文顺序：SetWindowText("ShootDlg") → InitShootGrid() → 关闭按钮文字
//           → 分组框标题 IDC_STATIC_JHWKL → ReadMemShoot(lang_flg-1)
ShootTCommand::ShootTCommand(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::ShootTCommand)
    , m_flagJHWKL(-1)
    , m_klFlag(0)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("ShootDlg"))
    setWindowTitle(QStringLiteral("ShootDlg"));

    // 原 OnOK() 空实现：回车不关闭
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &ShootTCommand::onBtnClose);

    initShootGrid();                 // 初始化列表内容
    applyLanguage();                 // 关闭按钮 + 分组框标题
    readMemShoot(pzLangId());        // 从共享内存读入已有口令内容

    // 原 CGridCtrl 打开时没有当前单元格，不会画虚线焦点框；QTableWidget 填数据后
    // 当前单元格会落在 (0,0)，这里清掉以保持外观一致。
    ui->IDC_GRID_SHOOT->setCurrentCell(-1, -1);
}

ShootTCommand::~ShootTCommand()
{
    delete ui;
}

// 对应原 OnBtnClose()（原文件第 357 行）：复位 flag_JHWKL / kl_flag 后关闭 → accept()
void ShootTCommand::onBtnClose()
{
    m_flagJHWKL = -1;
    m_klFlag = 0;
    accept();
}

// 对应原 InitShootGrid()（原文件第 74 行）：
// 31 列、第 0 行固定标题行、只读、列宽全部 80、行高 30。
void ShootTCommand::initShootGrid()
{
    QTableWidget *grid = ui->IDC_GRID_SHOOT;
    const int klNum = pzSys()->id_num.ls_shoot_kl_num;    // 计划外射击口令个数

    // 原 CGridCtrl::SetRowCount() 在行数不变时直接 return，已填好的数据会保留；
    // QTableWidget 设置行列数同样不清单元格，所以这里不能调 clear()。
    grid->setRowCount(klNum);             // 原 SetRowCount(ls_shoot_kl_num + 1)（含标题行）
    grid->setColumnCount(31);
    grid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 SetEditable(FALSE)
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setWordWrap(false);
    grid->setTextElideMode(Qt::ElideRight);
    grid->verticalHeader()->setVisible(false);
    grid->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    grid->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    // 原来 31 个列标题写死在注释里，实际从 lang[10].MenuUnit[16..46] 取。
    // 顺序：决定诸元方式、制导方式、作战单位编号、阵地类型、阵地编号、目标个数、
    //       目标编号1/打击目标1使用弹数 … 目标编号10/打击目标10使用弹数、
    //       弹种、每炮总弹数、发射方式、射击时机、射击时间
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setHorizontalHeaderItem(col, new QTableWidgetItem(langEntry2(16 + col)));
    }

    grid->verticalHeader()->setDefaultSectionSize(30);
    for (int col = 0; col < grid->columnCount(); ++col) {
        grid->setColumnWidth(col, 80);    // 原程序第 0 列也是 80
    }
    grid->horizontalHeader()->setFixedHeight(30);   // 原 SetRowHeight(0,30)
}

// 对应原 ReadMemShoot(int flag)（原文件第 165 行）：读共享内存里的计划外射击口令。
// flag：0 = 中文（PzText 字典），1 = 英文（lang[8]/lang[10] 表）。
void ShootTCommand::readMemShoot(int flag)
{
    QTableWidget *grid = ui->IDC_GRID_SHOOT;
    // 原程序按 ls_shoot_kl_num 直接索引 sys->kl370[]（容量 TARGET120=120），
    // 越界会读脏数据，这里按数组容量截断。
    const int klNum = qMin(static_cast<int>(pzSys()->id_num.ls_shoot_kl_num),
                           static_cast<int>(TARGET120));

    // 原程序把 lsstr 声明在行循环外面，某些 else 分支不赋值时会沿用上一次的字符串
    // （原程序遗留行为，见移植报告），这里同样放在循环外以保持一致的显示。
    QString lsstr;

    for (int row = 0; (row < klNum) && (row < grid->rowCount()); ++row) {
        const PLAN_LS_TASK_KL370 &ls = pzSys()->kl370[row];
        QStringList values;

        // 原程序的“口令序号”计数器：>=100 归零，每行自增；生成“口令N”文本的两行
        // 早已被原作者注释掉，所以它只有计数作用、不影响显示，这里照原样保留。
        if (m_klFlag >= 100) {
            m_klFlag = 0;
        }
        ++m_klFlag;

        // 决定诸元方式：中文用 DataModeBackContent()，英文用 lang[10].MenuUnit[47..49]
        if (flag == 0) {
            lsstr = PzText::dataModeBackContent(ls.decidemode);
        } else if (ls.decidemode == 0) {
            lsstr = langEntry2(47);   // 炮决定诸元
        } else if (ls.decidemode == 1) {
            lsstr = langEntry2(48);   // 连营决定诸元
        } else if (ls.decidemode == 2) {
            lsstr = langEntry2(49);   // 营决定诸元
        }
        values << lsstr;

        // 制导方式：中文用 GuideModeBackContent()，英文用 lang[8].MenuUnit[24/25]
        if (flag == 0) {
            lsstr = PzText::guideModeBackContent(ls.guidemode);
        } else if (ls.guidemode == 1) {
            lsstr = langEntry8(24);   // 纯惯导
        } else if (ls.guidemode == 2) {
            lsstr = langEntry8(25);   // 组合制导
        }
        values << lsstr;

        // 作战单位编号：原 Format(_T("%d%d"), fire_unit>>4, fire_unit&0x0f)
        // 例如 0x12 → “12”（连号 + 炮号）
        values << QString::number(static_cast<int>(ls.fire_unit >> 4))
                      + QString::number(static_cast<int>(ls.fire_unit & 0x0f));

        // 阵地类型：中文用 Pos_ActiveContent()，英文用 lang[8].MenuUnit[35..38]
        if (flag == 0) {
            lsstr = PzText::positionActiveContent(ls.firepos_type);
        } else if (ls.firepos_type == 0) {
            lsstr = langEntry8(35);   // 发射阵地
        } else if (ls.firepos_type == 1) {
            lsstr = langEntry8(36);   // 技术阵地
        } else if (ls.firepos_type == 2) {
            lsstr = langEntry8(37);   // 机动阵地
        } else if (ls.firepos_type == 3) {
            lsstr = langEntry8(38);   // 其它
        }
        values << lsstr;

        values << QString::number(static_cast<int>(ls.firepos_num));   // 阵地编号
        values << QString::number(static_cast<int>(ls.tar_num));       // 目标个数

        // 10 组“目标编号 + 打击该目标使用弹数”，不足 10 组补 "NULL"。
        // 原程序用 ls.tar_num 直接索引 usebomb[10]，这里按容量截断。
        const int tarNum = qMin(static_cast<int>(ls.tar_num), 10);
        for (int i = 0; i < tarNum; ++i) {
            values << gbkText(ls.usebomb[i].target_code, 4);          // 目标编号
            values << QString::number(static_cast<int>(ls.usebomb[i].bomb_num));  // 使用弹数
        }
        for (int i = tarNum; i < 10; ++i) {
            values << QStringLiteral("NULL") << QStringLiteral("NULL");
        }

        // 弹种 / 每炮总弹数
        values << PzText::rocketTypeBackContent(ls.bomb);
        values << QString::number(static_cast<int>(ls.bomb_num));

        // 发射方式：中文用 FireModeBackContent()，英文用 lang[8].MenuUnit[20/21]
        if (flag == 0) {
            lsstr = PzText::fireModeBackContent(ls.shootstyle);
        } else if (ls.shootstyle == 0) {
            lsstr = langEntry8(20);   // 车内
        } else if (ls.shootstyle == 1) {
            lsstr = langEntry8(21);   // 车外
        }
        values << lsstr;

        // 射击时机：中文用 FireOccasionBackContent()，英文用 lang[8].MenuUnit[22/23]
        if (flag == 0) {
            lsstr = PzText::fireOccasionBackContent(ls.fire_id);
        } else if (ls.fire_id == 0) {
            lsstr = langEntry8(22);   // 按指挥信号放
        } else if (ls.fire_id == 1) {
            lsstr = langEntry8(23);   // 按规定时间放
        }
        values << lsstr;

        // 射击时间：按指挥信号放时显示 NULL，按射击时间放时显示 时:分:秒
        // （原程序 else 分支什么都不加，该行会少一格，这里照原样）
        if (ls.fire_id == 0) {
            values << QStringLiteral("NULL");
        } else if (ls.fire_id == 1) {
            values << QString::number(ls.fire_time.hour) + QLatin1Char(':')
                          + QString::number(ls.fire_time.min) + QLatin1Char(':')
                          + QString::number(ls.fire_time.sec);
        }

        for (int col = 0; col < values.size(); ++col) {
            setCell(grid, row, col, values.at(col));
        }
    }
}

// 对应原 OnInitDialog 里的
//   SetDlgItemText(IDC_BTN_CLOSE, lang[9].MenuUnit[28][...])       = “退出(&E)”
//   SetDlgItemText(IDC_STATIC_JHWKL, lang[10].MenuUnit[15][...])   = “计划外射击口令：”
void ShootTCommand::applyLanguage()
{
    ui->IDC_BTN_CLOSE->setText(langEntry(28));
    pzFitText(ui->IDC_BTN_CLOSE);

    ui->IDC_STATIC_JHWKL->setTitle(langEntry2(15));
    pzFitText(ui->IDC_STATIC_JHWKL);
}

// 对应原 OnShowJHWKLMsg(WPARAM wParam, LPARAM lParam)（原文件第 370 行）
void ShootTCommand::onShowJHWKLMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 100:
        m_flagJHWKL = lParam;   // 原 flag_JHWKL = lParam;
        initShootGrid();        // 重设列头
        readMemShoot(lParam);   // 口令内容随语言变，要重新读
        applyLanguage();        // 关闭按钮 + 分组框标题
        break;
    default:
        break;
    }
}
