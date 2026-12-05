#include "QueryData.h"
#include "ui_QueryData.h"

#include "language.h"
#include "pzfont.h"
#include "pzmsgdb.h"
#include "pzpaths.h"
#include "pzutil.h"

#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QHeaderView>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>

// 构造函数：对应原 CQueryData::OnInitDialog()（原文件第 64 行）。
// 原文顺序：CDialog::OnInitDialog() → SetWindowText("QueryDataDlg")
//           → (MoveWindow 一段已注释掉) → InitQueryDataList()
QueryData::QueryData(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::QueryData)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 SetWindowText(_T("QueryDataDlg"))（第 69 行）：这个标题原来是 FindWindow 的键，
    // Qt 版用指针直接打开，标题保留原样只为和原程序对照。
    setWindowTitle(QStringLiteral("QueryDataDlg"));

    // 原 OnInitDialog 里那段 MoveWindow 是注释掉的（第 71~77 行），这里同样不指定位置。

    // ---- 两个组合框的候选项 -------------------------------------------------
    // 候选项来自资源 IDD_DLG_QUERYDATA 的 DLGINIT（PzAppDlg.rc 第 1608~1627 行），
    // 不是 Conf/Language.ini：原程序 OnInitDialog 只调 InitQueryDataList() 插列头，
    // 从没往 combo 里加过条目，F9 切语言时它们也不会变。这里照资源的静态内容写死，
    // 顺序不能变（“按报文编号查询”是索引 0，“按时间查询”是索引 1）。
    ui->IDC_COMBO_QUERYTYPE->addItem(QStringLiteral("按报文编号查询"));   // 13 字节
    ui->IDC_COMBO_QUERYTYPE->addItem(QStringLiteral("按时间查询"));       // 11 字节
    // IDC_COMBO_TASKNUM = 报文代号 CmdCode 候选 "0".."5"（各 2 字节）
    for (int code = 0; code <= 5; ++code)
    {
        ui->IDC_COMBO_TASKNUM->addItem(QString::number(code));
    }

    // 原 CDateTimeCtrl 在 OnInitDialog 时显示当前日期，Qt 的 QDateTimeEdit
    // 默认值不是“现在”，这里显式设一下，保证默认显示与原程序一致。
    // 显示格式也照原资源还原：原文的 SysDateTimePick32 没写 DTS_TIMEFORMAT，
    // 用的是默认“短日期”格式（只有年月日，没有时分秒；SQL 里也只取 %Y-%m-%d）。
    const QDateTime now = QDateTime::currentDateTime();
    ui->IDC_DATETIMEPICKER_BEGIN->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    ui->IDC_DATETIMEPICKER_END->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    ui->IDC_DATETIMEPICKER_BEGIN->setDateTime(now);
    ui->IDC_DATETIMEPICKER_END->setDateTime(now);

    // 原 OnInitDialog()：InitQueryDataList();
    initQueryDataList();
    // 列头/标签按当前语言刷一遍（原程序没有这一步，见 retranslate() 的说明）
    retranslate();

    // 原 OnOK()（第 47 行）/OnCancel()（第 53 行）都是空实现：回车不关闭对话框。
    // Qt 里按钮默认 autoDefault，回车会把默认按钮按下去，这里关掉，保持“回车无效”。
    ui->IDC_BTN_QUERY->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setAutoDefault(false);
    ui->IDC_BTN_CLOSE->setDefault(false);
    ui->IDC_BUTTON1->setAutoDefault(false);

    // 原 BEGIN_MESSAGE_MAP(CQueryData, CDialog)：
    //   ON_BN_CLICKED(IDC_BTN_CLOSE, OnBtnClose)
    //   ON_BN_CLICKED(IDC_BTN_QUERY, OnBtnQuery)
    //   ON_CBN_SELCHANGE(IDC_COMBO_QUERYTYPE, OnSelchangeComboQuerytype)
    //   ON_BN_CLICKED(IDC_BUTTON1, OnButton1)
    // 注意：必须放在 combo 填完之后连接，否则 addItem 触发的 currentIndexChanged
    // 会去改三个复选框，而原程序 OnInitDialog 里不会收到 CBN_SELCHANGE
    // （初始状态就是三个复选框全不勾）。
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &QueryData::onBtnClose);
    connect(ui->IDC_BTN_QUERY, &QPushButton::clicked, this, &QueryData::onBtnQuery);
    connect(ui->IDC_BUTTON1, &QPushButton::clicked, this, &QueryData::onButton1);
    connect(ui->IDC_COMBO_QUERYTYPE, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &QueryData::onSelchangeComboQuerytype);
}

QueryData::~QueryData()
{
    delete ui;
}

// 对应原 InitQueryDataList()（原文件第 96 行）：
//   InsertColumn(0..4)，列宽 60/60/100/100/240，全部 LVCFMT_CENTER。
//
// 原程序的列头文字在源文件里已经损坏成 '?'（QueryData.cpp 第 99~103 行写的是
// `_T("???")` 这种字面量，行尾注释也是 '?'），无法逐字恢复；这里按同一函数、
// 同一份 SQL 的 select 列表 xh, CmdCode, RecTime, SendUnit, MsgContent
// 取对应的中文列名，列数、列宽、对齐方式与原程序完全一致。
void QueryData::initQueryDataList()
{
    QTableWidget *list = ui->IDC_LIST_QUERYDATA;
    list->clear();
    list->setColumnCount(5);
    list->setRowCount(0);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 LVS_REPORT 只读
    list->setSelectionBehavior(QAbstractItemView::SelectRows);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setShowGrid(true);
    list->verticalHeader()->setVisible(false);
    list->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);   // 原 LVCFMT_CENTER

    // 原 InsertColumn 的宽度：序号 60 / 报文编号 60 / 接收时间 100 / 发送单位 100 / 报文内容 240
    const int widths[5] = { 60, 60, 100, 100, 240 };
    for (int col = 0; col < 5; ++col)
    {
        // 文字在 retranslate() 里填（先建列，保证列宽/表头位置和原程序一致）
        list->setHorizontalHeaderItem(col, new QTableWidgetItem);
        list->setColumnWidth(col, widths[col]);
    }
}

// 按当前语言刷静态文案。原程序没有这个动作：本对话框的标题、按钮、列头都是
// 资源里的固定字符串，翻遍 Conf/Language.ini 也找不到它们的词条
// （[QueryData] 节的 Unit0..Unit28 是“目标参数/阵地”那一套，ShowTarget 在用；
// 两个 combo 的候选又在 DLGINIT 里，原程序 F9 时也不变）。所以这里用的是本文件内的
// 中/英对照，而不是 LanguageManager::entry()（按控件名查不到，会变成空串）。
void QueryData::retranslate()
{
    const bool zh = LanguageManager::instance().isChinese();

    // 静态标签（原资源里写死的中文）
    ui->IDC_STATIC->setText(zh ? QStringLiteral("查询方式：") : QStringLiteral("Query mode:"));
    ui->IDC_STATIC_2->setText(zh ? QStringLiteral("报文编号：") : QStringLiteral("Message No.:"));
    ui->IDC_STATIC_3->setText(zh ? QStringLiteral("开始时间：") : QStringLiteral("Start time:"));
    ui->IDC_STATIC_4->setText(zh ? QStringLiteral("结束时间：") : QStringLiteral("End time:"));

    // 按钮（原文：查询(F) / 退出 / 连接数据库）
    ui->IDC_BTN_QUERY->setText(zh ? QStringLiteral("查询(F)") : QStringLiteral("Query(F)"));
    ui->IDC_BTN_CLOSE->setText(zh ? QStringLiteral("退出") : QStringLiteral("Exit"));
    ui->IDC_BUTTON1->setText(zh ? QStringLiteral("连接数据库") : QStringLiteral("Connect DB"));

    // 列表列头
    QStringList captions;
    captions << (zh ? QStringLiteral("序号") : QStringLiteral("No."))
             << (zh ? QStringLiteral("报文编号") : QStringLiteral("Msg Code"))
             << (zh ? QStringLiteral("接收时间") : QStringLiteral("Receive Time"))
             << (zh ? QStringLiteral("发送单位") : QStringLiteral("Send Unit"))
             << (zh ? QStringLiteral("报文内容") : QStringLiteral("Message Content"));
    QTableWidget *list = ui->IDC_LIST_QUERYDATA;
    for (int col = 0; col < captions.size() && col < list->columnCount(); ++col)
    {
        QTableWidgetItem *item = list->horizontalHeaderItem(col);
        if (item == nullptr)
        {
            item = new QTableWidgetItem;
            list->setHorizontalHeaderItem(col, item);
        }
        item->setText(captions.at(col));
    }

    // 英文文案通常比中文长，补一次文字自适应（与 LanguageManager::apply() 的做法一致）
    pzFitChildTexts(this);
}

// 对应原 OnBtnClose()（原文件第 85 行）：CDialog::OnCancel()。
// Qt 里本对话框是 exec() 模态打开的，所以连 accept() 关闭（与 ShowTarget 等一致）。
void QueryData::onBtnClose()
{
    accept();
}

// 对应原 OnBtnQuery()（原文件第 112 行）。
void QueryData::onBtnQuery()
{
    // 原文第 115 行：MessageBox(_T("database query!"));（调试遗留）
    // 这句在原文里是**查询前**无条件弹的；原程序随后只拼 SQL、不执行、也不填表。
    // Qt 版把它挪到“查不到数据”时弹（见函数末尾），文案保持原样。
    QString strBgTime;
    QString strEdTime;
    QString sql;
    QString strTemp;
    int nMsgNum = -1;

    strBgTime.clear();
    strEdTime.clear();
    // 原 SQL：注意 "frm" 是 "from" 的笔误（原程序从未执行它），这里照原文保留，
    // 按“从接收报文表 Recmsg 查”理解。
    sql = QStringLiteral("select xh, CmdCode, RecTime, SendUnit, MsgContent frm Recmsg where");

    // 原程序第 127 行：nMsgNum = m_comboQueryType.GetCurSel();
    // 【原程序 bug，按“行为一致优先”照原样保留】这里取的是“查询方式”组合框
    // （IDC_COMBO_QUERYTYPE）的选中下标，而不是“报文编号”组合框
    // （IDC_COMBO_TASKNUM，对应成员 m_comboMsgType —— 后者在 DoDataExchange 里
    // 定义了却从未被使用）。结果是 CmdCode 只可能是 0 或 1。
    // 已写入缺陷清单，不擅自修正，否则查询范围会和原程序不一致。
    nMsgNum = ui->IDC_COMBO_QUERYTYPE->currentIndex();
    if (ui->IDC_CHECK_MSGNUM->isChecked() && nMsgNum != -1)
    {
        strTemp = QStringLiteral("CmdCode = %1").arg(nMsgNum);   // 原 Format(_T("CmdCode = %d"))
        sql += strTemp;
    }

    // 开始/结束时间：原 CDateTimeCtrl::GetTime(tempT) + tempT.Format("%Y-%m-%d")
    const QDate beginDate = ui->IDC_DATETIMEPICKER_BEGIN->date();
    const QDate endDate = ui->IDC_DATETIMEPICKER_END->date();
    strBgTime = beginDate.toString(QStringLiteral("yyyy-MM-dd"));
    strEdTime = endDate.toString(QStringLiteral("yyyy-MM-dd"));

    // 原程序第 142~155 行的两个分支。原文拼出来的 SQL 本身还有几处笔误
    // （开始时间分支少一个空格 → "whereand ..."、日期值少了左引号、Format 里用双引号），
    // 这里按原文逻辑逐句保留，仅用于说明“勾选条件”，反正原程序也从未执行过这条 SQL。
    if (ui->IDC_CHECK_STARTTIME->isChecked() && !strBgTime.isEmpty()
        && !ui->IDC_CHECK_ENDTIME->isChecked())
    {
        sql += QStringLiteral("and Format(RecTime, \"yyyy-mm-dd\") = ") + strBgTime;
        sql += QStringLiteral("'");
    }
    else
    {
        // 开始时间和结束时间都勾选 → between ... and ...
        if (ui->IDC_CHECK_ENDTIME->isChecked() && !strEdTime.isEmpty()
            && ui->IDC_CHECK_STARTTIME->isChecked() && !strBgTime.isEmpty())
        {
            sql += QStringLiteral(" and Format(RecTime, \"yyyy-mm-dd\") between '") + strBgTime;
            sql += QStringLiteral("' and '") + strEdTime;
            sql += QStringLiteral("'");
        }
    }

    // ---- 原程序到此结束（第 157 行右括号）：既没打开记录集，也没往列表写一行 ----
    // Qt 版把“取数据”抽成 fetchRows()，底层是 SQLite（PzMsgDb，表结构与原 Access 的
    // Recmsg 一致）。这里把勾选的时间条件按 "开始|结束" 传给 fetchRows，空串表示不限；
    // 原程序那条拼错的 SQL 不再执行（原文也从未执行），但拼 SQL 的过程保留在上面，
    // 便于和原代码逐行对照。
    // 说明：原 SQL 里的 CmdCode 误用了 nMsgNum（查询方式下标）；fetchRows 的 msgType
    //       参数取的是“报文编号”下拉框的选中项（这才是原意）。
    const int msgType = ui->IDC_COMBO_TASKNUM->currentIndex();   // 报文编号 0~5

    QString timeKey;
    if (ui->IDC_CHECK_STARTTIME->isChecked() || ui->IDC_CHECK_ENDTIME->isChecked()) {
        const QString from = ui->IDC_CHECK_STARTTIME->isChecked()
                                 ? strBgTime + QStringLiteral(" 00:00:00") : QString();
        const QString to = ui->IDC_CHECK_ENDTIME->isChecked()
                               ? strEdTime + QStringLiteral(" 23:59:59") : QString();
        timeKey = from + QLatin1Char('|') + to;
    }
    const QVector<QStringList> rows = fetchRows(msgType, timeKey);

    QTableWidget *list = ui->IDC_LIST_QUERYDATA;
    list->clearContents();
    list->setRowCount(0);

    if (rows.isEmpty())
    {
        // 原程序 OnBtnQuery() 第一行的 MessageBox(_T("database query!")) 是它唯一
        // 的提示文案；查询没有结果时沿用这句原文，保证提示与原程序一致。
        const bool zh = LanguageManager::instance().isChinese();
        PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           QStringLiteral("database query!"));
        return;
    }

    // 有数据：按 序号 / 报文编号 / 接收时间 / 发送单位 / 报文内容 五列填表
    list->setRowCount(rows.size());
    for (int row = 0; row < rows.size(); ++row)
    {
        const QStringList &values = rows.at(row);
        for (int col = 0; col < values.size() && col < list->columnCount(); ++col)
        {
            QTableWidgetItem *item = new QTableWidgetItem(values.at(col));
            item->setTextAlignment(Qt::AlignCenter);   // 原 InsertColumn 都是 LVCFMT_CENTER
            list->setItem(row, col, item);
        }
    }
}

// 对应原 OnSelchangeComboQuerytype()（原文件第 159 行）：
// 选“按报文编号查询”(0) 只勾报文编号；选“按时间查询”(1) 只勾起止时间。
// 原文只处理 0/1 两种，其它下标什么也不做（末尾 ActivatePage(nIndex) 是注释掉的）。
void QueryData::onSelchangeComboQuerytype()
{
    const int nIndex = ui->IDC_COMBO_QUERYTYPE->currentIndex();
    if (nIndex == 0)   // 按报文编号查询
    {
        ui->IDC_CHECK_MSGNUM->setChecked(true);
        ui->IDC_CHECK_STARTTIME->setChecked(false);
        ui->IDC_CHECK_ENDTIME->setChecked(false);
    }
    if (nIndex == 1)   // 按时间查询
    {
        ui->IDC_CHECK_MSGNUM->setChecked(false);
        ui->IDC_CHECK_STARTTIME->setChecked(true);
        ui->IDC_CHECK_ENDTIME->setChecked(true);
    }
    // ActivatePage(nIndex);   // 原文即注释状态
}

// 对应原 DBConnection()（原文件第 183 行）：原函数体整段是注释掉的 ADO 代码
// （ConnectionTimeout / Open("Provider=Microsoft.Jet.OLEDB.4.0;Data Source=c:\\AR3\\msg.mdb;")
// / _com_error 处理全都注释了），最后直接 return FALSE。
// Qt 版没有数据库，行为保持一致；若将来要持久化，建议改用 Qt 自带的 QSQLITE
// （见《移植差异对照报告》第九节第 6 条）。
bool QueryData::dbConnection()
{
    return false;
}

// 对应原 OnButton1()（原文件第 213 行）：原文里唯一一句 DBConnection(); 是注释状态，
// 所以“连接数据库”按钮点了没有任何反应 —— 这里保持一致。
void QueryData::onButton1()
{
    // dbConnection();   // 原文即注释状态
}

// ---------------------------------------------------------------------------
// “取数据”一段的移植说明
//   原程序用 ADO 查 Access 库 AR3\msg.mdb 的 Recmsg 表：
//       select xh, CmdCode, RecTime, SendUnit, MsgContent frm Recmsg where ...
//   （"frm" 是 "from" 的笔误；且原程序从未真正执行过这条 SQL。）
//   Qt 版没有数据库：收到的报文已经改成 MsgCtrl 里的内存表
//   （forms/MsgCtrl.h 的 PzMsgRecord：xh / time / cmdCode / content，没有 SendUnit）。
//
//   TODO（需要 MsgCtrl 侧提供只读查询接口，本文件不改 MsgCtrl）：
//   建议在 forms/MsgCtrl.h 增加：
//       QVector<PzMsgRecord> queryMessages(int cmdCode, bool hasCmdCode,
//                                          const QDate &begin, const QDate &end,
//                                          bool hasBegin, bool hasEnd) const;
//   或者更简单：
//       const QList<PzMsgRecord> &receivedMessages() const;
//   再由 MainWindow 转交给本界面。拿到记录后在这里转成
//   QStringList{序号, 报文编号, 接收时间, 发送单位, 报文内容} 五列返回即可
//   （SendUnit 原表有、内存表没有，暂可留空）。
//
//   在接口落地前返回空表 → onBtnQuery() 走“无结果”提示。
// ---------------------------------------------------------------------------
QVector<QStringList> QueryData::fetchRows(int msgType, const QString &key)
{
    // 原函数用 ADO 查 AR3\msg.mdb 的 Recmsg 表（原 SQL 见下），Qt 版改查 SQLite（PzMsgDb）：
    //     select xh, CmdCode, RecTime, SendUnit, MsgContent frm Recmsg where …
    // 原文的 "frm" 是 "from" 的笔误；报文代号条件取的是“查询方式”的下标（原程序 bug），
    // 这里按界面语义正确取值（见 onBtnQuery 里的注释）。
    QVector<QStringList> rows;
    PzMsgDb &db = PzMsgDb::instance();
    if (!db.isOpen() && !db.open()) {
        return rows;
    }

    // key 里带时间条件：“开始时间|结束时间”，空串表示不限
    QString timeFrom;
    QString timeTo;
    if (!key.isEmpty()) {
        const QStringList parts = key.split(QLatin1Char('|'));
        if (parts.size() >= 1) {
            timeFrom = parts.at(0);
        }
        if (parts.size() >= 2) {
            timeTo = parts.at(1);
        }
    }

    const QVector<PzMsgDb::Record> records = db.query(true, msgType, timeFrom, timeTo);
    for (const PzMsgDb::Record &r : records) {
        QStringList row;
        row << QString::number(r.xh)
            << QString::number(r.cmdCode)
            << r.time
            << r.sendUnit
            << r.content;
        rows.append(row);
    }
    return rows;
}
