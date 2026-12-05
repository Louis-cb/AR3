#include "EditMsg.h"
#include "ui_EditMsg.h"

// 原 EditMsg.cpp 第 8 行 #include "PageFreeMsg.h" 以及 EditMsg.h 里的 8 个页面头文件。
// Qt 版 EditMsg.h 只前置声明这 8 个类（避免页面头文件反向包含 EditMsg.h 时成环），
// 具体类型在这里包含。
#include "PageAmmoCondition.h"
#include "PageAPS.h"
#include "PageBre3InitData.h"
#include "PageCurrentPos.h"
#include "PageFreeMsg.h"
#include "PageInitData.h"
#include "PageMissionAccomplishment.h"
#include "PageUnitCondition.h"

#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegExp>
#include <QRegExpValidator>
#include <QResizeEvent>
#include <QStackedWidget>
#include <QTimer>

#include <cstdio>
#include <cstring>

// ============================================================================
// PzDdx：原 UpdateData(TRUE)（DDX_Text）的等价实现
// ============================================================================

namespace {

// DDX_Text 读的是编辑框的完整文本，这里去掉两端空白后再解析
QString editText(const QLineEdit *edit)
{
    return edit == nullptr ? QString() : edit->text().trimmed();
}

} // namespace

bool PzDdx::readInt(const QLineEdit *edit, int *value)
{
    const QString text = editText(edit);
    if (text.isEmpty() || value == nullptr) {
        return false;
    }
    bool ok = false;
    const int parsed = text.toInt(&ok);
    if (!ok) {
        return false;
    }
    *value = parsed;
    return true;
}

bool PzDdx::readShort(const QLineEdit *edit, short *value)
{
    int parsed = 0;
    if (!readInt(edit, &parsed)) {
        return false;
    }
    if (value != nullptr) {
        *value = static_cast<short>(parsed);
    }
    return true;
}

bool PzDdx::readLong(const QLineEdit *edit, int *value)
{
    // 原成员是 long（Windows 恒 32 位，PZLONG），这里按 32 位整型解析
    const QString text = editText(edit);
    if (text.isEmpty() || value == nullptr) {
        return false;
    }
    bool ok = false;
    const long parsed = text.toLong(&ok);
    if (!ok) {
        return false;
    }
    *value = static_cast<int>(parsed);
    return true;
}

bool PzDdx::readFloat(const QLineEdit *edit, float *value)
{
    const QString text = editText(edit);
    if (text.isEmpty() || value == nullptr) {
        return false;
    }
    bool ok = false;
    const float parsed = text.toFloat(&ok);
    if (!ok) {
        return false;
    }
    *value = parsed;
    return true;
}

bool PzDdx::readUByte(const QLineEdit *edit, unsigned char *value)
{
    // 原 DDX_Text(BYTE&) 用无符号解析，超范围时截断成 1 个字节
    const QString text = editText(edit);
    if (text.isEmpty() || value == nullptr) {
        return false;
    }
    bool ok = false;
    const uint parsed = text.toUInt(&ok);
    if (!ok) {
        return false;
    }
    *value = static_cast<unsigned char>(parsed & 0xFF);
    return true;
}

// ============================================================================
// 字符串/输入限制的小工具
// ============================================================================

void pzRefillCombo(QComboBox *combo, const QStringList &items)
{
    if (combo == nullptr) {
        return;
    }
    const int current = combo->currentIndex();
    combo->clear();
    combo->addItems(items);
    if (current >= 0 && current < items.size()) {
        combo->setCurrentIndex(current);
    } else {
        combo->setCurrentIndex(-1);
    }
}

void pzUnicodeToChar(const QString &text, char *out, int charLen)
{
    if (out == nullptr || charLen <= 0) {
        return;
    }

    // 原 StdAfx.cpp：WideCharToMultiByte(..., -1, ...) 的长度含结尾 0，
    // 截到 nCharLen 后整段拷过去；nLen < nCharLen 时再补一个 0。
    const QByteArray bytes = text.toLocal8Bit();
    const int total = bytes.size() + 1;             // 含结尾 0
    const int copyLen = qMin(total, charLen);
    std::memcpy(out, bytes.constData(), static_cast<size_t>(copyLen));
    if (copyLen < charLen) {
        out[copyLen] = 0;
    }
}

QString pzCharToUnicode(const char *buf, int maxLen)
{
    if (buf == nullptr || maxLen <= 0) {
        return QString();
    }
    // 原 CharToUnicode 按“到第一个 0 为止”的 C 字符串换算
    int len = 0;
    while (len < maxLen && buf[len] != '\0') {
        ++len;
    }
    return QString::fromLocal8Bit(buf, len);
}

void pzLimitDigits(QLineEdit *edit, bool allowMinus)
{
    if (edit == nullptr) {
        return;
    }
    // 原资源 ES_NUMBER 只允许数字；CMyEdit::OnChar 额外允许 '-'（坐标可能是负的）
    const QString pattern = allowMinus ? QStringLiteral("-?\\d*") : QStringLiteral("\\d*");
    edit->setValidator(new QRegExpValidator(QRegExp(pattern), edit));
}

// ============================================================================
// CEditMsg
// ============================================================================

EditMsg::EditMsg(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::EditMsg)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog() 第 62~69 行：按屏幕分辨率在屏幕 1/10 处往下显示“编辑报文”框
    //   rcTemp.TopLeft() = (0, cy/10); rcTemp.BottomRight() = (cx, cy*19/20); MoveWindow(&rcTemp);
    resize(CXSCREEN, (CYSCREEN * 19) / 20 - CYSCREEN / 10);   // 1024 x 653
    move(0, CYSCREEN / 10);                                    // (0, 76)

    // 原 OnInitDialog() 第 71 行 SetWindowText(_T("EditMsgDlg"))：
    // 这个名字在 8 个页面和 MsgCtrl 里都被 FindWindow 用到，Qt 版保留为窗口标题
    setWindowTitle(QStringLiteral("EditMsgDlg"));

    // 原资源 STYLE DS_MODALFRAME | WS_POPUP 没有 WS_SYSMENU，也就是**没有标题栏和关闭按钮**，
    // 唯一的出口是“退出发报界面(&E)”（见 OnBtnClose）。Qt 版去掉关闭按钮，保持同样的用法。
    setWindowFlag(Qt::WindowCloseButtonHint, false);

    // 原 OnInitDialog() 第 75~83 行：先读 Addr.add 算本站站码，再创建页面
    readAddrFile();

    // 原 OnInitDialog() 第 84~91 行：m_pageXxx.Create(IDD_..., this)
    createPages();

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_CLOSE) / ON_BN_CLICKED(IDC_BTN_InBW)
    connect(ui->IDC_BTN_CLOSE, &QPushButton::clicked, this, &EditMsg::OnBtnClose);
    connect(ui->IDC_BTN_InBW, &QPushButton::clicked, this, &EditMsg::OnBTNPutInBW);

    // 原 ON_CBN_DROPDOWN(IDC_COMBO_MSGTYPE, OnDropdownComboMsgtype)：
    // 下拉框一拉开就把显示区清空。Qt 没有“下拉框弹出”信号，改成监听下拉列表的显示事件。
    if (QAbstractItemView *view = ui->IDC_COMBO_MSGTYPE->view()) {
        view->installEventFilter(this);
    }

    // 原程序语言切换时由主界面向本窗口 SendMessage(WM_EditMsg, 100, flag)。
    //
    // 注意这是原程序的一条**死路径**：CEditMsg 是 DoModal() 打开的模态对话框，模态期间
    // 主界面的 PreTranslateMessage 收不到 F9，也就没人给 EditMsgDlg 发 WM_EditMsg ——
    // 原程序开着“编辑报文”时按 F9，本对话框的文案要等下次打开才更新。
    //
    // Qt 版 MainWindow 装的是应用级事件过滤器（qApp->installEventFilter），模态对话框
    // 打开时也能收到 F9，所以这里挂一个应用级过滤器，收到 F9 后等主窗口处理完
    // （切换 + LanguageManager::apply()）再刷一遍自己的文案 —— 这是有意的改进：
    // retranslate() 同时是 MainWindow 统一调用的“语言刷新槽”。
    qApp->installEventFilter(this);

    // 原 OnInitDialog() 第 72 行 LanguageChangeEditMsg(sysconfig->lang_flg-1)
    retranslate();

    // 原 OnInitDialog() 里 8 个页面 Create 之后并不会自动显示，显示区是空白的；
    // 各页的 OnInitDialog() 由 createPages() 里的 reload() 走了一遍。
    m_stack->setCurrentWidget(m_blankPage);
    MoveChilds();
}

EditMsg::~EditMsg()
{
    qApp->removeEventFilter(this);
    delete ui;
}

// 原 OnInitDialog() 第 75~83 行（以及 PageAmmoCondition 等页 OnInitDialog 里重复的一段）：
//   fpAddr = fopen("Addr.add","r"); fscanf(fpAddr,"%d-%d-%d-%d",&yinghao,&lianhao,&paohao,&fangshi);
//   sysconfig->selfinfo.bzzhan = lianhao*16 + paohao;
void EditMsg::readAddrFile()
{
    int yinghao = 0;
    int lianhao = 0;
    int paohao = 0;
    int fangshi = 0;

    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 原程序 fopen 失败时 lianhao/paohao 是未初始化的栈变量，算出来的站码是随机值
        // （原程序缺陷）。这里失败就保持 sysconfig->selfinfo.bzzhan 不变。
        return;
    }
    const QByteArray raw = file.readAll().trimmed();
    file.close();

    if (std::sscanf(raw.constData(), "%d-%d-%d-%d", &yinghao, &lianhao, &paohao, &fangshi) < 3) {
        return;
    }
    pzSysConfig()->selfinfo.bzzhan = static_cast<BYTE>(lianhao * 16 + paohao);
}

// 原 OnInitDialog() 第 84~91 行的 8 个 CDialog::Create()，以及第 342~357 行的 MoveChilds()。
// 8 个页面的顺序必须与发报类型下拉框的 8 项、ActivatePage() 的 case 0~7 完全一致。
void EditMsg::createPages()
{
    // 原来 8 个页面都是直接 Create 在主对话框上再 MoveWindow 到 IDC_DIALOG_AREA；
    // Qt 版用一个 QStackedWidget 铺在同一位置，靠“当前页”实现 ShowWindow/SW_HIDE 的效果。
    m_stack = new QStackedWidget(this);
    m_stack->setObjectName(QStringLiteral("IDC_PAGE_STACK"));

    // 空白页 = 原程序刚打开本对话框、还没点 PutIn 时的样子（报文模板区里什么都没有），
    // 也是各页“退出”之后回到的状态。
    m_blankPage = new QWidget(m_stack);
    m_stack->addWidget(m_blankPage);

    PzEditPage *pages[8] = {
        new PageFreeMsg(this),                // 0 报告自由报文
        new PageAmmoCondition(this),          // 1 报告弹药条件
        new PageUnitCondition(this),          // 2 报告分队状况
        new PageInitData(this),               // 3 报告开始诸元(BRC3/BRC4)
        new PageBre3InitData(this),           // 4 报告开始诸元(FD140/FD220/FD280)
        new PageCurrentPos(this),             // 5 报告当前位置
        new PageMissionAccomplishment(this),  // 6 报告完成任务情况
        new PageAPS(this)                     // 7 上报瞄准点分划
    };

    for (int i = 0; i < 8; ++i) {
        PzEditPage *page = pages[i];
        QWidget *widget = page->asWidget();

        // 原页面是 CDialog::Create(IDD_xxx, this) 建出来的子对话框，Qt 里降成普通子控件
        widget->setWindowFlags(Qt::Widget);
        m_stack->addWidget(widget);
        m_pageList.append(page);

        // 原 OnBtnSenddata() 末尾的两条 SendMessage → 页面信号，由本对话框转发出去
        connect(widget, SIGNAL(sendMessage(int)), this, SIGNAL(sendMessage(int)));
        connect(widget, SIGNAL(statusMessage(QString)), this, SIGNAL(statusMessage(QString)));
        // 原 OnBtnExit()：FindWindow("EditMsgDlg") + ShowWindow + SetFocus
        connect(widget, SIGNAL(exitRequested()), this, SLOT(deactivatePage()));

        // 原 CDialog::Create() 会走各页的 OnInitDialog()：LanguageChangePageXxx() + 取数填表
        page->retranslate();
        page->reload();
    }
}

PzEditPage *EditMsg::pageAt(int index) const
{
    if (index < 0 || index >= m_pageList.size()) {
        return nullptr;
    }
    return m_pageList.at(index);
}

// 原 ActivatePage(int nIndex)（EditMsg.cpp 第 158 行）：
// 8 个页面 ShowWindow 只留一个 SW_SHOW，再 SetFocus() 到该页，末尾 MoveChilds()。
void EditMsg::ActivatePage(int nIndex)
{
    PzEditPage *page = pageAt(nIndex);
    if (page == nullptr) {
        // 原 switch 的 default 分支：序号非法时什么都不显示，只重新摆一次位置
        MoveChilds();
        return;
    }

    m_currentIndex = nIndex;
    m_stack->setCurrentWidget(page->asWidget());

    // 原 ActivatePage() 末尾的 m_pageXxx.SetFocus()；Qt 版由各页 reload() 把焦点放到
    // 自己的第一个输入控件上（等价于原 OnInitDialog() 里的 SetFocus）。
    // 另外按移植约定，每次进入页面都重新取一次数（原程序只在 Create 时取一次）。
    page->reload();
    MoveChilds();
}

// 原 MoveChilds()（EditMsg.cpp 第 342 行）：
// 取 IDC_DIALOG_AREA 的矩形，把 8 个页面全部 MoveWindow 到这个矩形上。
void EditMsg::MoveChilds()
{
    if (m_stack == nullptr || ui->IDC_DIALOG_AREA == nullptr) {
        return;
    }
    m_stack->setGeometry(ui->IDC_DIALOG_AREA->geometry());
    m_stack->raise();
}

void EditMsg::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    MoveChilds();
}

// 原 CEditMsg::OnCancel() 被重载成空实现（EditMsg.cpp 第 108~112 行），
// 所以原程序里 ESC 键**关不掉**这个对话框，只能点“退出发报界面(&E)”（它直接调基类
// CDialog::OnCancel()）。Qt 的 QDialog 默认用 ESC 调 reject()，这里照原程序吞掉 ESC。
void EditMsg::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        event->ignore();
        return;
    }
    QDialog::keyPressEvent(event);
}

bool EditMsg::eventFilter(QObject *watched, QEvent *event)
{
    // 原 ON_CBN_DROPDOWN(IDC_COMBO_MSGTYPE, OnDropdownComboMsgtype)
    if (ui->IDC_COMBO_MSGTYPE != nullptr && watched == ui->IDC_COMBO_MSGTYPE->view()
        && event->type() == QEvent::Show) {
        OnDropdownComboMsgtype();
    } else if (event->type() == QEvent::KeyPress) {
        const QKeyEvent *keyEvent = static_cast<const QKeyEvent *>(event);
        if (keyEvent->key() == Qt::Key_F9) {
            // 主窗口在同一个 F9 事件里切换语言并 apply()（应用级过滤器按安装顺序的
            // 逆序调用，本过滤器先跑），所以排到事件循环下一轮再刷新自己的文案。
            QTimer::singleShot(0, this, SLOT(retranslate()));
        }
    }
    return QDialog::eventFilter(watched, event);
}

// 原 OnBtnClose()（EditMsg.cpp 第 101 行）：
//   CDialog::OnCancel();   // 直接调基类版本 —— ONCancel() 被重载成空实现，不能走虚函数
// 对模态对话框来说等于 EndDialog(IDCANCEL)，Qt 里就是 reject()。
void EditMsg::OnBtnClose()
{
    reject();
}

// 原 OnBTNPutInBW()（EditMsg.cpp 第 390 行）：
//   int nIndex = m_ComboMsgType.GetCurSel();  ActivatePage(nIndex);
void EditMsg::OnBTNPutInBW()
{
    ActivatePage(ui->IDC_COMBO_MSGTYPE->currentIndex());
}

// 原 OnDropdownComboMsgtype()（EditMsg.cpp 第 403 行）：
// 重新选择报文类型时把 8 个页面全部 SW_HIDE，即清空显示区。
void EditMsg::OnDropdownComboMsgtype()
{
    m_currentIndex = -1;
    if (m_stack != nullptr) {
        m_stack->setCurrentWidget(m_blankPage);
    }
}

// 原各页 OnBtnExit()（例如 PageAPS.cpp 第 163 行）：
//   hWnd = ::FindWindow(NULL, _T("EditMsgDlg"));
//   ::ShowWindow(hWnd, SW_SHOWNORMAL);  pWnd->SetFocus();
//   CDialog::OnCancel();                // 把该子页窗口 DestroyWindow() 掉
// Qt 版页面不是独立窗口，等价实现为：回到空白显示区、把本对话框提到前面、
// 焦点交回“发报类型”下拉框。
// 与原程序的差别：原程序会把子页窗口销毁，之后再点 PutIn 也显示不出该页（原程序缺陷）；
// Qt 版保留页面对象，可以再次进入。
void EditMsg::deactivatePage()
{
    m_currentIndex = -1;
    if (m_stack != nullptr) {
        m_stack->setCurrentWidget(m_blankPage);
    }
    raise();
    activateWindow();
    ui->IDC_COMBO_MSGTYPE->setFocus();
}

// 原 LanguageChangeEditMsg(lParam)（EditMsg.cpp 第 364 行）
//   + OnEditMsg(wParam=100) 里逐个调 8 个页面的 LanguageChangePageXxx(lParam)（第 132 行）。
// 原程序取的是 lang[4]（MsgCtrl 节）和 lang[8]（EditMsgPage 节），Qt 语言表里：
//   lang[4].MenuUnit[21] -> text("MsgCtrl","IDC_STATIC_EditMsg_Fabao")
//   lang[4].MenuUnit[22] -> text("MsgCtrl","IDC_STATIC_EditMsg_MoBan")
//   lang[4].MenuUnit[23] -> text("MsgCtrl","IDC_BTN_CLOSE")
//   lang[8].MenuUnit[66] -> text("EditMsgPage","IDC_BTN_InBW")
// 本函数是全工程统一的“语言刷新槽”：语言序号由 LanguageManager 现取（其 index() 就是
// pzLangId()，由 toggle() 同步写 sysconfig->lang_flg），8 个页面各有自己的 retranslate()，
// 因此 LanguageManager::apply() 跳过“运行期多词条控件”也不会漏刷。
void EditMsg::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_EditMsg_Fabao->setText(lang.text("MsgCtrl", "IDC_STATIC_EditMsg_Fabao", 0));
    ui->IDC_STATIC_EditMsg_MoBan->setTitle(lang.text("MsgCtrl", "IDC_STATIC_EditMsg_MoBan", 0));
    ui->IDC_BTN_CLOSE->setText(lang.text("MsgCtrl", "IDC_BTN_CLOSE", 0));
    ui->IDC_BTN_InBW->setText(lang.text("EditMsgPage", "IDC_BTN_InBW", 0));

    // 原 LanguageChangeEditMsg() 里 m_ComboMsgType 的 8 个候选项
    refreshMsgTypeCombo();

    // 原 OnEditMsg(wParam=100) 的 8 行：各页面自己换文案
    for (PzEditPage *page : m_pageList) {
        page->retranslate();
    }

    // 文字换语言后宽度会变，按全工程的约定重算一次（pzfont.h 的文字自适应）
    pzFitText(ui->IDC_STATIC_EditMsg_Fabao);
    pzFitText(ui->IDC_STATIC_EditMsg_MoBan);
    pzFitText(ui->IDC_BTN_CLOSE);
    pzFitText(ui->IDC_BTN_InBW);
}

// 原 LanguageChangeEditMsg() 第 371~382 行的 ResetContent + 8 个 AddString。
// 顺序必须与 ActivatePage() 的 case 0~7 一致：
//   0 报告自由报文 1 报告弹药条件 2 报告分队状况 3 报告开始诸元(BRC3/BRC4)
//   4 报告开始诸元(FD140/FD220/FD280) 5 报告当前位置 6 报告完成任务情况 7 上报瞄准点分划
// 注意语言表里的放置方式：IDC_COMBO_MSGTYPE 只收了 7 条（等于原 Unit24~Unit30），
// 原 Unit37（报告开始诸元(FD140/FD220/FD280)）被放在 IDC_DEL_Change 名下第 2 条，
// 所以第 5 项单独按那个 ID 取。
void EditMsg::refreshMsgTypeCombo()
{
    LanguageManager &lang = LanguageManager::instance();

    QStringList items;
    items << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 0)   // 原 lang[4].MenuUnit[24]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 1)   // 原 [25]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 2)   // 原 [26]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 3)   // 原 [27]
          << lang.text("MsgCtrl", "IDC_DEL_Change", 1)      // 原 [37]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 4)   // 原 [28]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 5)   // 原 [29]
          << lang.text("MsgCtrl", "IDC_COMBO_MSGTYPE", 6);  // 原 [30]

    // 原程序 ResetContent 之后不恢复选中项；这里保留（否则切一次语言就要重选一次，
    // 老代码 ResetContent 之后直接发送会报“请选择…”）。初始状态仍然是“未选中”，
    // 与原来的下拉框一致：不选类型直接点 PutIn 什么也不会显示。
    const int current = ui->IDC_COMBO_MSGTYPE->currentIndex();
    ui->IDC_COMBO_MSGTYPE->clear();
    ui->IDC_COMBO_MSGTYPE->addItems(items);
    ui->IDC_COMBO_MSGTYPE->setCurrentIndex((current >= 0 && current < items.size()) ? current : -1);
}
