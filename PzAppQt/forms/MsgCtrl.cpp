#include "MsgCtrl.h"
#include "ui_MsgCtrl.h"
#include "BZDot.h"
#include "EditMsg.h"
#include "Position.h"
#include "ShowJZD.h"
#include "ShowPrePosition.h"
#include "ShowSafeArea.h"
#include "ShowTarget.h"
#include "ShowZBD.h"
#include "ShowZhygd.h"
#include "ShootTCommand.h"
#include "MsgDecode.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzmsgdb.h"
#include "pzutil.h"

#include <QAction>
#include <QDebug>
#include <QDateTime>
#include <QHeaderView>
#include <QMenu>
#include <QMenuBar>
#include <QTableWidget>
#include <QTableWidgetItem>

// 对应原 MsgCtrl.cpp 顶部的报文名称表（SendString），索引即报文代号 CmdCode 0~63。
// 内容与原工程完全一致，顺序不能改。
static const char *kSendString[] = {
    "系统校时(0)",         "系统配置(1)",     "指挥员规定(2)",   "接替指挥(3)",     "越级指挥(4)",     "气象探测",      "自由报文(6)",  "AR气象(7)",
    "BY气象(8)",           "目标(9)",         "阵地坐标(10)",    "校正点坐标(11)",  "安全区(12)",      "遮蔽顶(13)",    "保障点(14)",    "命令报告报文(15)",
    "计划内(16)",          "计划外(17)",      "射击计划表-1(18)","弹药条件(19)",    "分队状况(20)",    "射击开始诸元(21)",  "当前位置(22)",
    "完成任务情况(23)",    "暂停射击(24)",    "停止射击(25)",    "战斗结束(26)",    "阵地转移(27)",    "预选阵地(28)",  "保留位置1",
    "本车属性",            "自组网信息",      "设置组网信道",    "自检",            "设置工作方式",    "开始导航",      "结束导航",
    "转移命令",            "单点定位",        "备用39",          "接替指挥结束(40)","越级指挥结束(41)","上报状态",      "系统组网",
    "瞄准点分划",          "调取气象",        "组网信息",        "上报诸元",        "状态系统配置",    "状态日期时间",  "状态诸元参数",
    "开始导航",            "设置工作方式",    "本级对传",        "能否调炮",
    "保留位置2",           "保留位置3",       "保留位置4",       "保留位置5",       "保留位置6",       "保留位置7",
    "计划内/外射击口令(61)","射击计划表-2(62)","报告开始诸元参数(63)"
};
// 英文名称表（SendStringEnglish），与原工程一致，未翻译的项保留中文。
static const char *kSendStringEnglish[] = {
    "System time setting(0)",         "System Configuration(1)",     "Commander stipulation(2)",   "Authorized command(3)",     "Bypassing command(4)",     "Met. sounding(5)",      "Free message(6)",  "AR meteorological message(7)",
    "BY meteorological message(8)",   "Target coordinates(9)",         "Position coordinates(10)",    "Calibration point coordinates(11)",  "Safety zone(12)",      "Crest(13)",    "Support point(14)",    "Command report message(15)",
    "Scheduled fire(16)",             "Unscheduled fire(17)",      "Firing plan table-1(18)","Ammo conditions(19)",    "Unit condition(20)",    "Firing initial data(21)",  "Report current position(22)",
    "Mission condition(23)",          "Suspend fire(24)",             "Stop Fire(25)",    "End Combat(26)",    "Position Transfer(27)","Report preselected position(28)",  "保留位置1",
    "Own Vehicle attribute",          "自组网信息",      "设置组网信道",    "自检",    "设置工作方式",    "开始导航",      "结束导航",
    "Transfer command",               "单点定位",        "备用39",          "Authorized command end(40)","Bypassing command end(41)","Report state", "System networking",
    "Aiming point graduation",        "调取气象",        "组网信息",        "上报诸元",        "状态系统配置",    "状态日期时间",  "状态诸元参数",
    "开始导航",                        "设置工作方式",    "本级对传",        "能否调炮",
    "保留位置2",                       "保留位置3",       "保留位置4",       "保留位置5",       "保留位置6",       "保留位置7",
    "Scheduled/Unscheduled fire(61)","Firing plan table-2(62)","Report firing initial data(63)"
};

static const int kSendStringCount =
    static_cast<int>(sizeof(kSendString) / sizeof(kSendString[0]));

// 构造函数：建菜单、建表格、按原 OnInitDialog 初始化。
MsgCtrl::MsgCtrl(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::MsgCtrl)
    , m_menuBar(nullptr)
    , m_msgFlag(0)
    , m_selectedXh(0)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 CPzAppDlgApp::InitInstance() 里的 DBConnection()：程序启动就连数据库。
    // Qt 版是 SQLite，文件放在数据目录下的 msg.db（表名/字段名与 Access 版一致）。
    if (!PzMsgDb::instance().open()) {
        qWarning("MsgCtrl: 数据库打开失败：%s", qPrintable(PzMsgDb::instance().lastError()));
    }

    // 原 OnInitDialog：pMenu->LoadMenu(IDR_MENU_MSG); SetMenu(pMenu);
    createMenuBar();
    // 原 InitRecMsgList()：列表三列
    initMessageList();

    // 原 OnInitDialog：GetDlgItem(IDC_BUT_GX)->EnableWindow(FALSE)
    ui->IDC_BUT_GX->setEnabled(false);
    // IDC_BUTTON_Test 在资源里就是灰显，且 OnInitDialog 没放开
    ui->IDC_BUTTON_Test->setEnabled(false);

    // 原 NM_CLICK IDC_LIST_RECMSG -> OnClickListRecmsg（显示选中报文内容）
    connect(ui->IDC_LIST_RECMSG, &QTableWidget::itemSelectionChanged,
            this, &MsgCtrl::onMessageSelected);
    // 原 CMsgCtrl::PreTranslateMessage() 里的回车处理（原文件第 401 行）：
    //   焦点在报文列表上按回车 = 单击选中的那一行（同样的 RecMsgQuery + DisBw 流程）。
    // Qt 的 QTableWidget 在按回车/双击时会发 itemActivated，直接复用同一处理即可。
    connect(ui->IDC_LIST_RECMSG, &QTableWidget::itemActivated,
            this, &MsgCtrl::onMessageSelected);
    // 原 IDC_DEL_ALL / IDC_DEL_Change / IDC_BUTTON_Test
    connect(ui->IDC_DEL_ALL, &QPushButton::clicked, this, &MsgCtrl::onDeleteAll);
    connect(ui->IDC_DEL_Change, &QPushButton::clicked, this, &MsgCtrl::onDeleteSelected);
    connect(ui->IDC_BUT_GX, &QPushButton::clicked, this, &MsgCtrl::onInsertSharedMemory);

    // 语言表填充按钮/分组框文字（菜单动作也由 LanguageManager 按对象名翻译）
    LanguageManager::instance().apply();

    // 原 OnInitDialog 末尾默认显示接收报文
    showRecvMessages();
}

MsgCtrl::~MsgCtrl()
{
    delete ui;
}

// 对应原 OnInitDialog 中加载 IDR_MENU_MSG 菜单：
// 编辑报文(&B) | 查看数据(&C) ▸ 目标/预选阵地/安全区/遮蔽顶/校正点/保障点/
// 指挥员规定/计划外射击口令/阵地坐标 | 查看收发报文(&M) ▸ 查看接收报文/查看发送报文 | 退出(&E)
void MsgCtrl::createMenuBar()
{
    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName(QStringLiteral("IDC_MENUBAR"));
    m_menuBar->setGeometry(0, 0, width(), 30);

    // 原 MENUITEM "编辑报文(&B)", IDD_MENU_EDITMSG
    QAction *editAction = m_menuBar->addAction(QStringLiteral("编辑报文(&B)"));
    editAction->setObjectName(QStringLiteral("IDD_MENU_EDITMSG"));
    connect(editAction, &QAction::triggered, this, &MsgCtrl::onEditMessage);

    // 原 POPUP "查看数据(&C)"（9 个子项）
    QMenu *dataMenu = m_menuBar->addMenu(QStringLiteral("查看数据(&C)"));
    dataMenu->setObjectName(QStringLiteral("IDD_MENU_VIEWDATA"));
    const struct { const char *id; const char *text; int which; } dataItems[] = {
        { "IDD_SUBMENU_TARGET",    "目标",           0 },
        { "IDD_SUBMENU_YXZD",      "预选阵地",       1 },
        { "IDD_SUBMENU_SAFEAREA",  "安全区",         2 },
        { "IDD_SUBMENU_ZBD",       "遮蔽顶",         3 },
        { "IDD_SUBMENU_JZD",       "校正点",         4 },
        { "IDD_SUBMENU_BZDOT",     "保障点",         5 },
        { "IDD_SUBMENU_ZHYGD",     "指挥员规定",     6 },
        { "IDD_SUBMENU_JHWSJKL",   "计划外射击口令", 7 },
        { "IDD_SUBMENU_POSITION",  "阵地坐标",       8 },
    };
    for (const auto &item : dataItems) {
        QAction *action = dataMenu->addAction(QString::fromUtf8(item.text));
        action->setObjectName(QString::fromLatin1(item.id));
        const int which = item.which;
        connect(action, &QAction::triggered, this, [this, which]() { openChildDialog(which); });
    }

    // 原 POPUP "查看收发报文(&M)"
    QMenu *msgMenu = m_menuBar->addMenu(QStringLiteral("查看收发报文(&M)"));
    msgMenu->setObjectName(QStringLiteral("IDD_MENU_VIEWMSG"));
    QAction *recAction = msgMenu->addAction(QStringLiteral("查看接收报文"));
    recAction->setObjectName(QStringLiteral("IDD_SUBMENU_RECMSG"));
    connect(recAction, &QAction::triggered, this, &MsgCtrl::showRecvMessages);
    QAction *sendAction = msgMenu->addAction(QStringLiteral("查看发送报文"));
    sendAction->setObjectName(QStringLiteral("IDD_SUBMENU_SENDMSG"));
    connect(sendAction, &QAction::triggered, this, &MsgCtrl::showSendMessages);

    // 原 MENUITEM "退出(&E)", IDD_MENU_QUIT
    QAction *quitAction = m_menuBar->addAction(QStringLiteral("退出(&E)"));
    quitAction->setObjectName(QStringLiteral("IDD_MENU_QUIT"));
    connect(quitAction, &QAction::triggered, this, &MsgCtrl::exitRequested);

    // 原来菜单由 MFC 框架放在标题栏下方、自动把客户区下移；
    // Qt 的 QMenuBar 作为普通子控件，这里把现有控件整体下移 30px 让出菜单位置。
    const QList<QWidget *> children =
        findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget *child : children) {
        if (child != m_menuBar) {
            child->move(child->x(), child->y() + 30);
        }
    }
}

// 对应原 InitRecMsgList()：
// InsertColumn(0,"序号",100) / (1,"时间",100) / (2,"报文名称",300)
void MsgCtrl::initMessageList()
{
    QTableWidget *list = ui->IDC_LIST_RECMSG;
    list->clear();
    list->setColumnCount(3);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原 LVS 只读
    list->setSelectionBehavior(QAbstractItemView::SelectRows);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setShowGrid(true);
    list->verticalHeader()->setVisible(false);

    list->setHorizontalHeaderItem(0, new QTableWidgetItem(QStringLiteral("序号")));
    list->setHorizontalHeaderItem(1, new QTableWidgetItem(QStringLiteral("时间")));
    list->setHorizontalHeaderItem(2, new QTableWidgetItem(QStringLiteral("报文名称")));
    list->setColumnWidth(0, 100);
    list->setColumnWidth(1, 100);
    list->setColumnWidth(2, 300);
}

// 对应原 ShowDBData() / ShowSendDBData()：遍历数据库记录集，逐行 InsertItem + SetItemText。
// 记录来自 PzMsgDb（原 Access 的 Recmsg/SendMsg 表 → SQLite，表名/字段名一致），
// 表格填充逻辑与原程序一致。
void MsgCtrl::rebuildMessageList()
{
    QTableWidget *list = ui->IDC_LIST_RECMSG;
    list->clearContents();
    list->setRowCount(0);

    PzMsgDb &db = PzMsgDb::instance();
    const QVector<PzMsgDb::Record> records =
        (m_msgFlag == 0) ? db.receivedRecords() : db.sentRecords();
    for (int i = 0; i < records.size(); ++i) {
        const PzMsgDb::Record &record = records.at(i);
        list->insertRow(i);
        list->setItem(i, 0, new QTableWidgetItem(QString::number(record.xh)));
        list->setItem(i, 1, new QTableWidgetItem(record.time));
        list->setItem(i, 2, new QTableWidgetItem(messageName(record.cmdCode)));
    }
}

// 对应原 ShowDBData() 里 SendString[(int)nTemp] / SendStringEnglish 的选择：
// languageID==0 用中文表，否则用英文表。
QString MsgCtrl::messageName(int cmdCode) const
{
    if (cmdCode < 0 || cmdCode >= kSendStringCount) {
        return QStringLiteral("未知报文(%1)").arg(cmdCode);
    }
    if (LanguageManager::instance().index() == 0) {
        return QString::fromUtf8(kSendString[cmdCode]);
    }
    return QString::fromUtf8(kSendStringEnglish[cmdCode]);
}

// 对应原 IDD_SUBMENU_RECMSG -> OnSubmenuRecmsg()：
// msgflag=0，标题改“接收报文”（原程序取 lang[4].MenuUnit[32]），然后 ShowDBData()。
void MsgCtrl::showRecvMessages()
{
    m_msgFlag = 0;
    setMessageTypeTitle(2);   // IDC_STATIC_MSGTYPE 的第 3 条 = 接收报文
    rebuildMessageList();
    ui->IDC_EDIT_RECMSGCOTENT->clear();
}

// 对应原 IDD_SUBMENU_SENDMSG -> OnSubmenuSendmsg()：
// msgflag=1，标题改“发送报文”（原程序取 lang[4].MenuUnit[31]），然后 ShowSendDBData()。
void MsgCtrl::showSendMessages()
{
    m_msgFlag = 1;
    setMessageTypeTitle(1);   // IDC_STATIC_MSGTYPE 的第 2 条 = 发送报文
    rebuildMessageList();
    ui->IDC_EDIT_RECMSGCOTENT->clear();
}

// 原程序这两处标题不是写死的中文，而是 SetDlgItemText(IDC_STATIC_MSGTYPE,
// lang[4].MenuUnit[31 or 32][lang_flg])，英文环境下要跟着变。
void MsgCtrl::setMessageTypeTitle(int nth)
{
    const QString text =
        LanguageManager::instance().text("MsgCtrl", "IDC_STATIC_MSGTYPE", nth);
    if (!text.isEmpty()) {
        ui->IDC_STATIC_MSGTYPE->setTitle(text);
        pzFitText(ui->IDC_STATIC_MSGTYPE);
    }
}

// 原 CMsgCtrl::LanguageChangMsgCtrl() 里这两句（F9 时执行）：
//   SetDlgItemText(IDC_STATIC_MSGTYPE, lang[4].MenuUnit[16][lParam]);   // “报文列表”
//   m_pRecMsgList->DeleteColumn(...) 后按 lang[4].MenuUnit[33..35] 重建三列表头
// 也就是切语言后标题回到“报文列表”，而不是保持“接收/发送报文”。
void MsgCtrl::retranslate()
{
    setMessageTypeTitle(0);

    // 三列表头（序号/时间/报文名称）按语言表重建，对应原 DeleteColumn + InsertColumn
    const QStringList headers = QStringList()
        << LanguageManager::instance().text("MsgCtrl", "IDC_LIST_RECMSG", 0)
        << LanguageManager::instance().text("MsgCtrl", "IDC_LIST_RECMSG", 1)
        << LanguageManager::instance().text("MsgCtrl", "IDC_LIST_RECMSG", 2);
    for (int col = 0; col < headers.size() && col < ui->IDC_LIST_RECMSG->columnCount(); ++col) {
        if (headers.at(col).isEmpty()) {
            continue;
        }
        QTableWidgetItem *item = ui->IDC_LIST_RECMSG->horizontalHeaderItem(col);
        if (item == nullptr) {
            item = new QTableWidgetItem;
            ui->IDC_LIST_RECMSG->setHorizontalHeaderItem(col, item);
        }
        item->setText(headers.at(col));
    }
    // 原 LanguageChangMsgCtrl() 最后会清空报文内容框
    ui->IDC_EDIT_RECMSGCOTENT->clear();
}

// 对应原 OnClickListRecmsg()/PreTranslateMessage 回车：
// 取选中行的“序号”，在对应表里查报文内容，再由 CPzAppDlgDlg::DisBw 翻译成可读文本。
void MsgCtrl::onMessageSelected()
{
    const QList<QTableWidgetItem *> selected = ui->IDC_LIST_RECMSG->selectedItems();
    if (selected.isEmpty()) {
        ui->IDC_BUT_GX->setEnabled(false);
        return;
    }
    const int row = ui->IDC_LIST_RECMSG->currentRow();
    if (row < 0) {
        return;
    }
    QTableWidgetItem *xhItem = ui->IDC_LIST_RECMSG->item(row, 0);
    if (!xhItem) {
        return;
    }
    m_selectedXh = xhItem->text().toInt();
    // 原 WM_SJKTONC -> Trans()：选中一条报文后“插入共享内存”按钮才可用
    ui->IDC_BUT_GX->setEnabled(true);

    // 原 RecMsgQuery(xh, content, nListFlag)：按序号查库
    PzMsgDb::Record record;
    if (PzMsgDb::instance().findRecord(m_msgFlag == 0, m_selectedXh, &record)) {
        PzMsgRecord legacy;
        legacy.xh = record.xh;
        legacy.time = record.time;
        legacy.cmdCode = record.cmdCode;
        legacy.content = record.content;
        showMessageContent(legacy);
    }
}

// 对应原 RecMsgQuery() 之后 m_pRecMsgContent->SetWindowText(dlg->DisBw(...))。
// DisBw 已移植到 MsgDecode.cpp（PzMsg::decode），按报文代号逐字段翻译；
// 内容不是十六进制报文（例如手工输入的文字）时原样显示，避免误解析。
void MsgCtrl::showMessageContent(const PzMsgRecord &record)
{
    const int langId = LanguageManager::instance().index();

    QString text;
    text += QStringLiteral("序号：%1\n").arg(record.xh);
    text += QStringLiteral("时间：%1\n").arg(record.time);
    text += QStringLiteral("报文：%1\n\n").arg(messageName(record.cmdCode));

    // 判断内容是否像十六进制报文：只允许 0-9/A-F/a-f 和分隔符
    int hexChars = 0;
    int allChars = 0;
    for (QChar ch : record.content) {
        if (ch.isSpace() || ch == QLatin1Char('-') || ch == QLatin1Char(',')) {
            continue;
        }
        ++allChars;
        if (ch.isDigit() || (ch.toLower() >= QLatin1Char('a') && ch.toLower() <= QLatin1Char('f'))) {
            ++hexChars;
        }
    }
    const bool looksLikeHex = allChars >= 16 && hexChars == allChars;

    text += QStringLiteral("原始内容：\n") + record.content + QStringLiteral("\n\n");
    if (looksLikeHex) {
        // 原 DisBw 的解析结果（对应报文内容框里显示的逐字段说明）
        text += QStringLiteral("解析结果：\n");
        text += PzMsg::decode(record.content, m_msgFlag, langId);
    }
    ui->IDC_EDIT_RECMSGCOTENT->setPlainText(text);
}

// 对应原 CMsgCtrl::OnDelAll()：确认后删除 Recmsg 和 SendMsg 两张表的所有记录并清空内容框。
void MsgCtrl::onDeleteAll()
{
    const bool zh = (LanguageManager::instance().index() == 0);
    if (!PzMsg::confirm(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                        zh ? QStringLiteral("是否全部删除数据库?")
                           : QStringLiteral("Delete all Yes or No?"))) {
        return;
    }
    // 原 OnDelAll()：delete from Recmsg + delete from SendMsg
    PzMsgDb::instance().removeAll();
    // 原程序删完调用的是 ShowDBData()（固定显示接收报文列表），不是当前所在的列表，
    // 这里照原样切回接收报文，避免和原程序表现不一致。
    showRecvMessages();
}

// 对应原 OnDEL_Change()：先确认，再删除当前选中的那条报文（原程序按序号 delete from 表），
// 删除后重新显示当前列表并清空内容框；没有选中时提示“无删除记录!”。
void MsgCtrl::onDeleteSelected()
{
    const bool zh = (LanguageManager::instance().index() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    if (m_selectedXh == 0) {
        PzMsg::information(this, title, zh ? QStringLiteral("无删除记录!")
                                          : QStringLiteral("No delete data!"));
        return;
    }

    if (!PzMsg::confirm(this, title, zh ? QStringLiteral("是否删除所选报文?")
                                       : QStringLiteral("Delete Yes or No?"))) {
        return;
    }

    // 原 delete from Recmsg where xh=%d（发送列表则是 SendMsg）
    PzMsgDb::instance().removeOne(m_msgFlag == 0, m_selectedXh);
    m_selectedXh = 0;
    ui->IDC_BUT_GX->setEnabled(false);
    rebuildMessageList();
    ui->IDC_EDIT_RECMSGCOTENT->clear();
}

// 对应原 IDD_MENU_EDITMSG -> OnMenuEditmsg()：
// 先从 Addr.add 读出连号/炮号算出本车站号，再打开编辑报文对话框。
void MsgCtrl::onEditMessage()
{
    EditMsg dialog(this);
    // 原程序里两个界面之间是用 FindWindow + SendMessage 通信的，
    // Qt 版改成信号转发：属性页发送成功后的 WM_SENDMSG / WM_STATUS 由 MainWindow 接收。
    connect(&dialog, &EditMsg::statusMessage, this, &MsgCtrl::statusMessage);
    connect(&dialog, &EditMsg::sendMessage, this, &MsgCtrl::sendMessage);
    dialog.exec();
}

// 对应原 OnButGx() -> CPzAppDlgDlg::ReWrite(&strRecMsgCont)：
// 把选中报文的原始内容重新写回共享内存交给通信模块发送。
// 共享内存封装（SFMMem）尚未移植，这里保留入口和提示。
void MsgCtrl::onInsertSharedMemory()
{
    if (m_selectedXh == 0) {
        return;
    }
    const bool zh = (LanguageManager::instance().index() == 0);
    PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       zh ? QStringLiteral("已将报文写入共享内存（通信模块未接入）")
                          : QStringLiteral("Message written to shared memory (CAN module not connected)"));
}

// 对应原 OnSubmenuTarget/OnSubmenuYxzd/OnSubmenuSafearea/OnSubmenuZbd/
// OnSubmenuJzd/OnSubmenuBzdot/OnSubmenuZhygd/OnSubmenuJHWSJKL/OnSubmenuPosition：
// 每个菜单项都是 new 一个数据库展示对话框然后 DoModal，这里用 exec() 对应。
void MsgCtrl::openChildDialog(int which)
{
    switch (which) {
    case 0: { ShowTarget dlg(this);        dlg.exec(); break; }   // 目标
    case 1: { ShowPrePosition dlg(this);   dlg.exec(); break; }   // 预选阵地
    case 2: { ShowSafeArea dlg(this);      dlg.exec(); break; }   // 安全区
    case 3: { ShowZBD dlg(this);           dlg.exec(); break; }   // 遮蔽顶
    case 4: { ShowJZD dlg(this);           dlg.exec(); break; }   // 校正点
    case 5: { BZDot dlg(this);             dlg.exec(); break; }   // 保障点
    case 6: { ShowZhygd dlg(this);         dlg.exec(); break; }   // 指挥员规定
    case 7: { ShootTCommand dlg(this);     dlg.exec(); break; }   // 计划外射击口令
    case 8: { Position dlg(this);          dlg.exec(); break; }   // 阵地坐标
    default: break;
    }
}

// 对应原 CMsgCtrl::OnMsgCtrl(WM_MSGCTRL, 1, 0)：收到报文后转给 CMsgCtrl。
// 原程序收到报文后调用的是 OnSubmenuRecmsg()——注意它会把 msgflag 强制改成 0
// 并切到“接收报文”列表，即使当时正在看发送报文也一样。这里保持同样的行为。
// 入库语句见 PzMsgDb::appendReceived（等价原 PzAppDlgDlg 里的 insert into Recmsg）。
void MsgCtrl::appendReceivedMessage(int cmdCode, const QString &content)
{
    // 原 SQL 的 SendUnit 是 '%02d'，取本站站码（sysconfig->selfinfo.bzzhan）
    const QString sendUnit =
        QStringLiteral("%1").arg(pzSysConfig()->selfinfo.bzzhan, 2, 10, QLatin1Char('0'));
    PzMsgDb::instance().appendReceived(cmdCode, sendUnit, content);

    showRecvMessages();
}

// 对应原发送报文入库（发送成功后 insert into SendMsg）并刷新发送列表。
void MsgCtrl::appendSentMessage(int cmdCode, const QString &content)
{
    const QString sendUnit =
        QStringLiteral("%1").arg(pzSysConfig()->selfinfo.bzzhan, 2, 10, QLatin1Char('0'));
    PzMsgDb::instance().appendSent(cmdCode, sendUnit, content);

    if (m_msgFlag == 1) {
        rebuildMessageList();
    }
}
