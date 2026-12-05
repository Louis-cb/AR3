#include "DDmubiao.h"
#include <QShowEvent>
#include "ui_DDmubiao.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QFile>
#include <QHeaderView>
#include <QTableWidget>
#include <QTableWidgetItem>

// ============================================================================
// 本文件对应原 DDmubiao.cpp（741 行）：CDDmubiao 弹道多目标数据输入界面。
//
// 左边原来是 CGridCtrl（13 行 × 5 列，第 0 行/第 0 列是固定的标题行/列），
// Qt 用 QTableWidget 直接摆 13×5 个单元格来等价实现：行列标题仍然写在 0 行/0 列里，
// 因此 cellText(row,col) 的下标和原程序 GetItemText(row,col) 完全一样（含 0 行/0 列）。
// ============================================================================
namespace {

bool isChinese()
{
    return pzLangId() == 0;
}

QString messageTitle()
{
    return isChinese() ? QStringLiteral("提示") : QStringLiteral("NOTICE");
}

void showInfo(QWidget *parent, const QString &zh, const QString &en)
{
    PzMsg::information(parent, messageTitle(), isChinese() ? zh : en);
}

// 原程序 DDmubiao 用语言表第 5 节（DDJS）的 MenuUnit 下标取文字：
//   [47] 编号   [48] 使用弹数   [49] 阵地   [50] 目标   [51] 打击目标数   [53] 图上显示
// 注意：Qt 的语言表（langdata.cpp）把下拉框候选项也放进了同一节，
// 所以 entry("DDJS", n) 的下标已经和原 MenuUnit 编号不再一一对应
// （例如原 47 号“编号”在 Qt 表里是 IDC_LIST_ShowFile 的第 5 条 = DDJS#54）。
// 这里改成“按控件 ID + 第几条”取，语义与原程序完全相同，也不受表格重排影响。
QString ddText(int originalIndex)
{
    // 原程序表格里的左列标题都取自 lang[5].MenuUnit[47..51]
    // （47 编号 / 48 使用弹数 / 49 阵地 / 50 目标 / 51 打击目标个数 / 53 图上显示）。
    //
    // 这里原来写成 lang.text("DDJS", "IDC_LIST_ShowFile", 4..8)，即"按控件 ID + 同 ID 的第 n 条"
    // 去查词——那是旧 langdata 的捆绑方式。DDJS 节的 47~53 在 Conf/Language.ini 里**没有控件 ID**，
    // 重建 langdata 后这些查询全部落空，于是多目标框左侧那列只剩 "_1/_2/..."，阵地/编号也空了。
    // 现改为按原 MenuUnit 下标直接取，与 Language.ini 的顺序一一对应。
    if (originalIndex < 0) {
        return QString();
    }
    return LanguageManager::instance().entry("DDJS", originalIndex);
}

const int kRowCount = 13;      // 原 m_BRE6Grid.SetRowCount(13)：0 行标题 + 阵地 + 10 目标 + 打击目标数
const int kColumnCount = 5;    // 原 m_BRE6Grid.SetColumnCount(5)：0 列标题 + X + Y + H + 弹数
const int kMaxTarget = 10;     // DDIN 里 mubiaoX/Y/H、danNum 都是 [10]

} // namespace

DDmubiao::DDmubiao(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::DDmubiao)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog：SetWindowText(_T("DDmubiaoDlg"))
    setWindowTitle(QStringLiteral("DDmubiaoDlg"));

    // 原 OnInitDialog：InitDDmubiaoGrid()
    initGrid();

    // 原 OnInitDialog：SetDlgItemText(IDC_BTN_MapShow, lang[5].MenuUnit[53])
    //                   SetDlgItemText(IDC_STATIC_ZD,  lang[5].MenuUnit[49])
    retranslate();

    // 原 OnInitDialog：四个编辑框的字符数限制
    //   m_EditMyX.LimitText(7); m_EditMyY.LimitText(8);   XY 正常显示 7、8 位
    //   m_EditMyB.LimitText(10); m_EditMyL.LimitText(10);
    ui->IDC_EDIT_MyX->setMaxLength(7);
    ui->IDC_EDIT_MyY->setMaxLength(8);
    ui->IDC_EDIT_MyB->setMaxLength(10);
    ui->IDC_EDIT_MyL->setMaxLength(10);

    // 原 OnInitDialog：mubiaoData() 读已有多目标文件
    loadTargetData();

    // 原 OnInitDialog 末尾：按阵地坐标来源灰显“从 GNSS 取”/“从惯导取”按钮
    //   zdflagGNSS 0 GNSS 获取 → 惯导按钮灰；1 惯导获取 → GNSS 按钮灰；其它（手动）→ 两个都灰
    if (zdflagGNSS == 0) {
        ui->IDC_BTN_ZDFromINS->setEnabled(false);
    } else if (zdflagGNSS == 1) {
        ui->IDC_BTN_ZDFromGNSS->setEnabled(false);
    } else {
        ui->IDC_BTN_ZDFromINS->setEnabled(false);
        ui->IDC_BTN_ZDFromGNSS->setEnabled(false);
    }

    // 原消息映射里的 6 个按钮
    connect(ui->IDOK, &QPushButton::clicked, this, &DDmubiao::onOk);
    connect(ui->IDCANCEL, &QPushButton::clicked, this, &DDmubiao::reject);
    connect(ui->IDC_BTN_ZDFromGNSS, &QPushButton::clicked, this, &DDmubiao::onFromGnss);
    connect(ui->IDC_BTN_ZDFromINS, &QPushButton::clicked, this, &DDmubiao::onFromIns);
    connect(ui->IDC_BTN_XYtoBL, &QPushButton::clicked, this, &DDmubiao::onXyToBl);
    connect(ui->IDC_BTN_BLtoXY, &QPushButton::clicked, this, &DDmubiao::onBlToXy);
    connect(ui->IDC_BTN_MapShow, &QPushButton::clicked, this, &DDmubiao::onMapShow);
}

DDmubiao::~DDmubiao()
{
    delete ui;
}

// 对应原 CDDmubiao::InitDDmubiaoGrid()（原文件第 302 行）：
//   SetRowCount(13); SetFixedRowCount(1); SetColumnCount(5); SetFixedColumnCount(1);
//   SetColumnWidth(0,20); SetEditable(TRUE); SetFocusCell(1,1);
//   行高 25（标题行 30）、列宽 80 / 100 / 100 / 100 / 100；SetRowResize(FALSE)
// 原 IDD_DLG_DDmubiao 为 331x227 DLU（FONT 10 "System"）。表格 5 列合计 480 px 时，
// 原始宽度放不下会出横向滚动条；用户要求默认可见 5 列，这里把窗口与表格各放宽一点。

// 让 13 行一屏显示（原 167 DLU 高只够 9 行多，需要滚动）：
// 行高 row0=30、其余 25 → 需要 30 + 12*25 = 330 px。
// 表格加高多少，对话框就加高多少，并把底部 X/Y/B/L 与 >>/<< 一起下移，
// 右侧 OK/Cancel/阵地分组框保持原位（与原程序布局关系一致）。
void DDmubiao::applyGridLayout()
{
    QTableWidget *grid = ui->IDC_CUSTOM_DDmubiao;
    if (grid == nullptr) {
        return;
    }
    // 13 行：第 0 行（表头行）30px，其余 25px，再加边框
    int contentH = 30;
    for (int row = 1; row < kRowCount; ++row) {
        contentH += 25;
    }
    const int frame = 2 * grid->frameWidth();
    const int needH = contentH + frame;

    // 先定高（让垂直滚动条消失，viewport 宽度才是可用的真实宽度）
    const int delta = needH - grid->height();
    if (delta != 0) {
        grid->setMinimumHeight(needH);
        grid->setMaximumHeight(needH);
        grid->resize(grid->width(), needH);
        resize(width(), qMax(height() + delta, minimumSizeHint().height()));
        const char *bottomWidgets[] = {
            "IDC_STATIC", "IDC_STATIC_2", "IDC_STATIC_3", "IDC_STATIC_4",
            "IDC_EDIT_MyX", "IDC_EDIT_MyY", "IDC_EDIT_MyB", "IDC_EDIT_MyL",
            "IDC_BTN_XYtoBL", "IDC_BTN_BLtoXY",
        };
        for (const char *name : bottomWidgets) {
            if (QWidget *w = findChild<QWidget *>(QString::fromLatin1(name))) {
                w->move(w->x(), w->y() + delta);
            }
        }
    }

    // 再按真实视口宽度分配列宽：第 0 列 96，其余 4 列均分且最后一列吃掉余数，
    // 保证 5 列宽度之和恰好等于视口宽度（不会出横向滚动条）。
    const int viewportW = grid->viewport()->width();
    if (viewportW > 200) {
        const int first = 120;   // 放得下"打击目标个数"6 个汉字 + 单元格内边距
        const int rest = viewportW - first;
        const int each = qMax(50, rest / (kColumnCount - 1));
        for (int col = 0; col < kColumnCount; ++col) {
            if (col == 0) {
                grid->setColumnWidth(col, first);
            } else if (col == kColumnCount - 1) {
                grid->setColumnWidth(col, qMax(50, viewportW - first - each * (kColumnCount - 2)));
            } else {
                grid->setColumnWidth(col, each);
            }
        }
    }
    m_gridLaidOut = true;
}

void DDmubiao::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    // 第一次显示时按真实尺寸重排（之后用户手动调整窗口也允许再排一次）
    applyGridLayout();
}

void DDmubiao::ensureAllRowsVisible()
{
    applyGridLayout();
}

void DDmubiao::initGrid()
{
    QTableWidget *grid = ui->IDC_CUSTOM_DDmubiao;
    grid->setRowCount(kRowCount);
    grid->setColumnCount(kColumnCount);

    // 原 GridCtrl 的“固定行/固定列”就是普通单元格，这里把 Qt 自带的表头藏掉，
    // 让第 0 行/第 0 列当标题用，下标与原程序完全一致
    grid->horizontalHeader()->setVisible(false);
    grid->verticalHeader()->setVisible(false);
    grid->setShowGrid(true);

    // 原 m_BRE6Grid.SetEditable(TRUE)：单元格可编辑（双击/选中后再点进入编辑）
    grid->setEditTriggers(QAbstractItemView::DoubleClicked
                          | QAbstractItemView::SelectedClicked
                          | QAbstractItemView::EditKeyPressed);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);

    // 原 SetRowHeight(row,25) + 标题行 30
    for (int row = 0; row < kRowCount; ++row) {
        grid->setRowHeight(row, row == 0 ? 30 : 25);
    }
    // 原循环里 col == 0 时 80，其余 100（合计 480 px）。原对话框 331x227 DLU 里表格只有
    // 242 DLU 宽，5 列放不下、必须横向滚动；用户要求"默认就能看到 5 列"，
    // 所以这里按可用宽度分配：第 0 列固定 80，其余 4 列均分剩余宽度（不小于 60）。
    {
        const int tableWidth = qMax(360, grid->viewport()->width());
        // 第 0 列要放得下"打击目标个数"（6 个汉字），原 80px 会被截断成"打击目标数"
        const int firstColumn = 120;
        const int others = qMax(60, (tableWidth - firstColumn) / (kColumnCount - 1));
        for (int col = 0; col < kColumnCount; ++col) {
            grid->setColumnWidth(col, col == 0 ? firstColumn : others);
        }
    }

    // 原 SetFocusCell(1,1)
    grid->setCurrentCell(1, 1);

    // 标题文字（列标题在第 0 行、行标题在第 0 列）
    updateGridTexts();

    // 一屏显示 13 行：表格加高到 330px，对话框同步加高，底部控件下移
    ensureAllRowsVisible();
}

// 对应原 InitDDmubiaoGrid() 里写标题的那两段，以及 OnDDmubiao(100, lParam) 里的语言刷新。
// 原程序用全局 flag_DDmubiao 记住语言序号（初值 -1 = 还没切过语言，用当前语言）；
// Qt 版语言只有 LanguageManager 一个来源，直接取当前语言即可。
void DDmubiao::updateGridTexts()
{
    // 列标题：编号 / X / Y / H / 使用弹数
    setCellText(0, 0, ddText(47));
    setCellText(0, 1, QStringLiteral("X"));
    setCellText(0, 2, QStringLiteral("Y"));
    setCellText(0, 3, QStringLiteral("H"));
    setCellText(0, 4, ddText(48));

    // 行标题：第 1 行“阵地”、2~11 行“目标_1”…“目标_10”、第 12 行“打击目标数”
    for (int row = 0; row < kRowCount; ++row) {
        if (row == 1) {
            setCellText(row, 0, ddText(49));            // 阵地
        } else if (row == 12) {
            setCellText(row, 0, ddText(51));            // 打击目标数
        } else if (row >= 2) {
            setCellText(row, 0, QStringLiteral("%1_%2").arg(ddText(50)).arg(row - 1));
        }
    }
}

// 对应原 OnInitDialog 里的
//   SetDlgItemText(IDC_BTN_MapShow, lang[5].MenuUnit[53][sysconfig->lang_flg-1]);
//   SetDlgItemText(IDC_STATIC_ZD,   lang[5].MenuUnit[49][sysconfig->lang_flg-1]);
void DDmubiao::retranslate()
{
    ui->IDC_BTN_MapShow->setText(ddText(53));
    ui->IDC_STATIC_ZD->setTitle(ddText(49));
    updateGridTexts();
    pzFitChildTexts(this);
}

// 原 CGridCtrl::GetItemText(row,col)
QString DDmubiao::cellText(int row, int col) const
{
    const QTableWidgetItem *item = ui->IDC_CUSTOM_DDmubiao->item(row, col);
    return (item == nullptr) ? QString() : item->text();
}

// 原 CGridCtrl::SetItemText(row,col,text)
void DDmubiao::setCellText(int row, int col, const QString &text)
{
    QTableWidget *grid = ui->IDC_CUSTOM_DDmubiao;
    QTableWidgetItem *item = grid->item(row, col);
    if (item == nullptr) {
        item = new QTableWidgetItem;
        grid->setItem(row, col, item);
    }
    item->setText(text);
}

// 对应原 CDDmubiao::mubiaoData()（原文件第 451 行）：读 multiobjective.txt 回填界面。
// 原程序 fscanf(fp,"%d%d%d", 阵地) → fscanf(fp,"%d", 目标数) →
//         每个目标 fscanf(fp,"%d%d%d%d", X,Y,H,弹数)
void DDmubiao::loadTargetData()
{
    QFile file(pzDataFile(QStringLiteral("multiobjective.txt")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 原程序：AfxMessageBox("multiobjective.txt为空" / "multiobjective.txt is empty")
        showInfo(this, QStringLiteral("multiobjective.txt为空"),
                 QStringLiteral("multiobjective.txt is empty"));
        return;
    }
    const QString content = QString::fromLocal8Bit(file.readAll());
    file.close();

    // 按空白（空格/Tab/换行）切分。文件末尾还有三行 GBK 中文说明，
    // 它们不是数字，取到需要的个数后就不会再往下读。
    QString normalized = content;
    normalized.replace(QLatin1Char('\r'), QLatin1Char(' '));
    normalized.replace(QLatin1Char('\n'), QLatin1Char(' '));
    normalized.replace(QLatin1Char('\t'), QLatin1Char(' '));
    const QStringList tokens = normalized.split(QLatin1Char(' '), QString::SkipEmptyParts);

    int index = 0;
    const auto nextInt = [&tokens, &index](int fallback) -> int {
        while (index < tokens.size()) {
            bool ok = false;
            const int value = tokens.at(index).toInt(&ok);
            ++index;
            if (ok) {
                return value;
            }
        }
        return fallback;
    };

    m_shui.zhendiX = nextInt(0);
    m_shui.zhendiY = nextInt(0);
    m_shui.zhendiH = nextInt(0);
    const int mubiaoNum = nextInt(0);

    // 原程序直接拿文件里的目标个数当循环上限，文件被改坏（>10）时会写坏 mubiaoX[10] 之后的数组；
    // 这里限制在 [0,10]（DDIN 的数组容量），正常数据不受影响。
    const int count = qBound(0, mubiaoNum, kMaxTarget);
    for (int i = 0; i < count; ++i) {
        m_shui.mubiaoX[i] = nextInt(0);
        m_shui.mubiaoY[i] = nextInt(0);
        m_shui.mubiaoH[i] = nextInt(0);
        m_shui.danNum[i] = nextInt(0);
    }

    // 回填界面（原程序 str.Format("%d",…) + m_BRE6Grid.SetItemText）
    setCellText(12, 1, QString::number(mubiaoNum));   // 打击目标数
    setCellText(1, 1, QString::number(static_cast<long>(m_shui.zhendiX)));
    setCellText(1, 2, QString::number(static_cast<long>(m_shui.zhendiY)));
    setCellText(1, 3, QString::number(static_cast<int>(m_shui.zhendiH)));
    for (int i = 0; i < count; ++i) {
        setCellText(i + 2, 1, QString::number(static_cast<long>(m_shui.mubiaoX[i])));
        setCellText(i + 2, 2, QString::number(static_cast<long>(m_shui.mubiaoY[i])));
        setCellText(i + 2, 3, QString::number(static_cast<int>(m_shui.mubiaoH[i])));
        setCellText(i + 2, 4, QString::number(static_cast<int>(m_shui.danNum[i])));
    }
}

// 把界面上前 mubiaoNum 组目标（含阵地）读进 m_shui。
// 对应原 OnOK()/OnBTNMapShow() 里那两段一模一样的 _wtol/_wtoi(GetItemText(...))。
void DDmubiao::collectFromGrid(int mubiaoNum)
{
    m_shui.zhendiX = cellText(1, 1).toInt();
    m_shui.zhendiY = cellText(1, 2).toInt();
    m_shui.zhendiH = cellText(1, 3).toInt();

    for (int i = 0; i < mubiaoNum; ++i) {
        m_shui.mubiaoX[i] = cellText(i + 2, 1).toInt();
        m_shui.mubiaoY[i] = cellText(i + 2, 2).toInt();
        m_shui.mubiaoH[i] = cellText(i + 2, 3).toInt();
        m_shui.danNum[i] = cellText(i + 2, 4).toInt();
    }
}

// 写多目标数据文件。原程序两处的 fprintf 序列完全一致：
//   fprintf(fp,"%d\t%d\t%d\n",阵地X,阵地Y,阵地H);
//   fprintf(fp,"%d\n",目标个数);
//   每个目标 fprintf(fp,"%d\t%d\t%d\t%d\n",X,Y,H,弹数);
//   fprintf(fp,"\n"); fprintf(fp,"阵地坐标XYH\n"); fprintf(fp,"打击目标个数\n");
//   fprintf(fp,"目标点的XYH\n");
// 末尾三行中文在原程序里是 GBK 字节，这里用 toLocal8Bit() 保持同样的落盘格式。
bool DDmubiao::writeTargetFile(const QString &fileName, int mubiaoNum) const
{
    QFile file(pzDataFile(fileName));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        return false;
    }

    QByteArray content;
    content += QStringLiteral("%1\t%2\t%3\n")
                   .arg(static_cast<long>(m_shui.zhendiX))
                   .arg(static_cast<long>(m_shui.zhendiY))
                   .arg(static_cast<int>(m_shui.zhendiH))
                   .toLatin1();
    content += QStringLiteral("%1\n").arg(mubiaoNum).toLatin1();
    for (int i = 0; i < mubiaoNum; ++i) {
        content += QStringLiteral("%1\t%2\t%3\t%4\n")
                       .arg(static_cast<long>(m_shui.mubiaoX[i]))
                       .arg(static_cast<long>(m_shui.mubiaoY[i]))
                       .arg(static_cast<int>(m_shui.mubiaoH[i]))
                       .arg(static_cast<int>(m_shui.danNum[i]))
                       .toLatin1();
    }
    content += QByteArrayLiteral("\n");
    content += QStringLiteral("阵地坐标XYH\n").toLocal8Bit();
    content += QStringLiteral("打击目标个数\n").toLocal8Bit();
    content += QStringLiteral("目标点的XYH\n").toLocal8Bit();

    file.write(content);
    file.close();
    return true;
}

// 对应原 CDDmubiao::OnOK()（原文件第 71 行）：校验全部输入，通过后写 multiobjective.txt。
void DDmubiao::onOk()
{
    int mubiaoNum = cellText(12, 1).toInt();
    if (mubiaoNum == 0) {
        showInfo(this, QStringLiteral("请先输入打击目标个数！"),
                 QStringLiteral("Please put in Target Num"));
        return;
    }

    // 阵地坐标（原程序：shui.zhendiX/Y/H）
    collectFromGrid(0);   // 只取阵地，目标在后面按个数取

    // 原程序注释掉了“阵地 X/Y 不能为 0”的判断（2011-3-10 去掉），只校验范围
    if (m_shui.zhendiY < 1000000 || m_shui.zhendiY > 60833979) {
        showInfo(this, QStringLiteral("输入阵地坐标Y有误!Y[1000000,60833979]"),
                 QStringLiteral("Position_Y error! Y[1000000,60833979]"));
        return;
    }
    if (m_shui.zhendiX < 0 || m_shui.zhendiX > 9999999) {
        showInfo(this, QStringLiteral("输入阵地坐标X有误!X[0,9999999]"),
                 QStringLiteral("Position_X error! X[0,9999999]"));
        return;
    }
    if (m_shui.zhendiH > 5000 || m_shui.zhendiH < -200 || cellText(1, 3).isEmpty()) {
        showInfo(this, QStringLiteral("输入阵地坐标H有误！H[-200,5000]"),
                 QStringLiteral("Position_H error! H[-200,5000]"));
        return;
    }

    // 打击目标个数：FD220/FD280 为 [1,8]，FD140 为 [1,10]
    if (danflag == 3 || danflag == 4) {
        if (mubiaoNum > 8 || mubiaoNum < 1) {
            showInfo(this, QStringLiteral("打击目标个数有误！FD220、FD280[1,8]"),
                     QStringLiteral("Target_Num error! FD220、FD280[1,8]"));
            return;
        }
    }
    if (danflag == 2) {
        if (mubiaoNum > 10 || mubiaoNum < 1) {
            showInfo(this, QStringLiteral("打击目标个数有误！FD140[1,10]"),
                     QStringLiteral("Target_Num error! FD140[1,10]"));
            return;
        }
    }

    // 原程序对 BRC3/BRC4（danflag 0/1）没有个数校验，直接当循环上限用；
    // DDIN 的数组只有 10 个元素，这里统一截到 10（对上面已经校验过的合法值没有影响）
    if (mubiaoNum > kMaxTarget) {
        mubiaoNum = kMaxTarget;
    }
    collectFromGrid(mubiaoNum);

    int dansum = 0;
    for (int i = 0; i < mubiaoNum; ++i) {
        dansum += m_shui.danNum[i];

        // 目标 Y：Y[1000000,60833979]，去掉带号后不大于 833979
        if (m_shui.mubiaoY[i] < 1000000 || m_shui.mubiaoY[i] > 60833979
            || (static_cast<long>(m_shui.mubiaoY[i]) % 1000000) > 833979) {
            showInfo(this,
                     QStringLiteral("输入目标_%1坐标Y有误！Y[1000000,60833979],非带号部分不大于833979")
                         .arg(i + 1),
                     QStringLiteral("Target_%1 Y error! Y[1000000,60833979],other data <=833979")
                         .arg(i + 1));
            return;
        }
        if (m_shui.mubiaoX[i] < 0 || m_shui.mubiaoX[i] > 9999999) {
            showInfo(this,
                     QStringLiteral("输入目标_%1坐标X有误！X[0,9999999]").arg(i + 1),
                     QStringLiteral("Target_%1 X error! X[0,9999999]").arg(i + 1));
            return;
        }
        if (m_shui.mubiaoH[i] > 5000 || m_shui.mubiaoH[i] < -200
            || cellText(i + 2, 3).isEmpty()) {
            showInfo(this,
                     QStringLiteral("输入目标_%1坐标H有误！H[-200,5000]").arg(i + 1),
                     QStringLiteral("Target_%1 H error! H[-200,5000]").arg(i + 1));
            return;
        }
        if (danflag == 3 || danflag == 4) {
            if (m_shui.danNum[i] <= 0 || m_shui.danNum[i] > 8) {
                showInfo(this,
                         QStringLiteral("输入目标_%1使用弹数有误！FD220/FD280[1,8]").arg(i + 1),
                         QStringLiteral("Target_%1 Rocket_Num error! FD220/FD280[1,8]").arg(i + 1));
                return;
            }
        }
        if (danflag == 2) {
            if (m_shui.danNum[i] <= 0 || m_shui.danNum[i] > 10) {
                showInfo(this,
                         QStringLiteral("输入目标_%1使用弹数有误！FD140[1,10]").arg(i + 1),
                         QStringLiteral("Target_%1 Rocket_Num error! FD140[1,10]").arg(i + 1));
                return;
            }
        }
    }

    if (danflag == 3 || danflag == 4) {
        if (dansum <= 0 || dansum > 8) {
            showInfo(this, QStringLiteral("总弹数有误！FD220/FD280[1,8]"),
                     QStringLiteral("All Rocket_Num error! FD220/FD280[1,8]"));
            return;
        }
    }
    if (danflag == 2) {
        if (dansum <= 0 || dansum > 10) {
            showInfo(this, QStringLiteral("总弹数有误！FD140[1,10]"),
                     QStringLiteral("All Rocket_Num error! FD140[1,10]"));
            return;
        }
    }

    if (!writeTargetFile(QStringLiteral("multiobjective.txt"), mubiaoNum)) {
        showInfo(this, QStringLiteral("multiobjective.txt写入失败"),
                 QStringLiteral("Cannot write multiobjective.txt"));
        return;
    }

    // 原程序：flag_DDmubiao=-1;（"必须加"，用于下次打开时按当前语言重建表头）。
    // Qt 版表头文字直接取当前语言，没有这个全局标志了。

    // 原程序最后 CDialog::OnOK() 关闭对话框
    accept();
}

// 对应原 CDDmubiao::OnFromGNSS()（原文件第 549 行）：用 GNSS 的经纬度算出阵地 X/Y/H。
void DDmubiao::onFromGnss()
{
    const double jingdu = static_cast<double>(navig_result_gnss.GDNAVIGX) / 1000000.0;
    const double weidu = static_cast<double>(navig_result_gnss.GDNAVIGY) / 1000000.0;
    if (jingdu == 0 && weidu == 0) {
        showInfo(this, QStringLiteral("无GNSS获取的阵地数据"),
                 QStringLiteral("No position coordinate from GNSS"));
        return;
    }

    double utmx = 0.0;
    double utmy = 0.0;
    PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);   // 经纬度 → UTM

    // 2017-9-25 之后原程序：X 取 utmx、Y 取 utmy（都 +0.5 取整）
    const long zd_x = static_cast<long>(utmx + 0.5);
    const long zd_y = static_cast<long>(utmy + 0.5);
    const int zd_h = static_cast<int>(navig_result_gnss.GDNAVIGH);

    setCellText(1, 1, QString::number(zd_x));
    setCellText(1, 2, QString::number(zd_y));
    setCellText(1, 3, QString::number(zd_h));
    // 原程序最后 m_BRE6Grid.Refresh()：Qt 的单元格 setText 会自动重绘，不需要这一步
}

// 对应原 CDDmubiao::OnFromINS()（原文件第 594 行）：用惯导的经纬度算出阵地 X/Y/H。
void DDmubiao::onFromIns()
{
    const double jingdu = static_cast<double>(navig_result.GDNAVIGX) / 1000000.0;
    const double weidu = static_cast<double>(navig_result.GDNAVIGY) / 1000000.0;
    if (jingdu == 0 && weidu == 0) {
        showInfo(this, QStringLiteral("无惯导获取的阵地数据"),
                 QStringLiteral("No position coordinate from INS"));
        return;
    }

    double utmx = 0.0;
    double utmy = 0.0;
    PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

    const long zd_x = static_cast<long>(utmx + 0.5);
    const long zd_y = static_cast<long>(utmy + 0.5);
    const int zd_h = static_cast<int>(navig_result.GDNAVIGH);

    setCellText(1, 1, QString::number(zd_x));
    setCellText(1, 2, QString::number(zd_y));
    setCellText(1, 3, QString::number(zd_h));
}

// 对应原 CDDmubiao::OnXYtoBL()（原文件第 637 行）：X/Y → B/L（注意 XY 交换的坑）。
// 原程序把 "%.6f" 的结果截到 char[10] 再 atof，等于“保留 6 位小数”；
// 这里直接用 "%.6f" 写回编辑框，效果相同（原程序的 char[10] 对 4 位整数+6 位小数会截断，
// 属于原程序缺陷，见交付说明）。
void DDmubiao::onXyToBl()
{
    const int myX = ui->IDC_EDIT_MyX->text().toInt();
    const int myY = ui->IDC_EDIT_MyY->text().toInt();

    double B = 0.0;
    double L = 0.0;
    QString error;
    // 原函数 XYtoBL 在 X 超界时自己弹一个消息框，然后照常返回；
    // PzCoord::XYtoBL 改成返回 false + 错误文字，这里补上同样的提示并继续。
    if (!PzCoord::XYtoBL(static_cast<double>(myX), static_cast<double>(myY), &B, &L, &error)) {
        PzMsg::information(this, messageTitle(), error);
    }

    ui->IDC_EDIT_MyB->setText(QString::asprintf("%.6f", B));
    ui->IDC_EDIT_MyL->setText(QString::asprintf("%.6f", L));
}

// 对应原 CDDmubiao::OnBLtoXY()（原文件第 678 行）：B/L → X/Y。
void DDmubiao::onBlToXy()
{
    const double myB = ui->IDC_EDIT_MyB->text().toDouble();
    const double myL = ui->IDC_EDIT_MyL->text().toDouble();

    double X = 0.0;
    double Y = 0.0;
    PzCoord::BLtoXY(myB, myL, &X, &Y);   // 经纬度 → UTM（Y 带带号）

    // 原程序：(long)(X+0.5)、(long)(Y+0.5)，再写回 IDC_EDIT_MyX / IDC_EDIT_MyY
    ui->IDC_EDIT_MyX->setText(QString::asprintf("%ld", static_cast<long>(X + 0.5)));
    ui->IDC_EDIT_MyY->setText(QString::asprintf("%ld", static_cast<long>(Y + 0.5)));
}

// 对应原 CDDmubiao::OnBTNMapShow()（原文件第 698 行）：
// 把界面数据按同样的格式写到 multiobjective_map.txt，再通知地图界面（WM_MAPCHANGE, 99）。
// 注意这个函数在原程序里不做任何范围校验。
void DDmubiao::onMapShow()
{
    int mubiaoNum = cellText(12, 1).toInt();
    // 同 loadTargetData：原程序没有上限保护，这里按 DDIN 的数组容量截断
    if (mubiaoNum > kMaxTarget) {
        mubiaoNum = kMaxTarget;
    } else if (mubiaoNum < 0) {
        mubiaoNum = 0;
    }

    collectFromGrid(mubiaoNum);

    if (!writeTargetFile(QStringLiteral("multiobjective_map.txt"), mubiaoNum)) {
        showInfo(this, QStringLiteral("multiobjective_map.txt写入失败"),
                 QStringLiteral("Cannot write multiobjective_map.txt"));
        return;
    }

    // 原程序 FindWindow("AR3MapDlg") + SendMessage(WM_MAPCHANGE, 99, 0)：
    // Qt 版发给上层（MainWindow / 地图界面）处理
    emit mapShowRequested();
}
