#include "mainwindow.h"

#include "forms/AR3Map.h"
#include "pzbasemap.h"
#include "pzpaths.h"
#include "forms/Ddjs.h"
#include "forms/FireCtrl.h"
#include "forms/GunInfo.h"
#include "forms/InitSetting.h"
#include "forms/MenuDlg.h"
#include "forms/MsgCtrl.h"
#include "forms/PzAppDlgDlg.h"
#include "forms/StatusDlg.h"
#include "language.h"
#include "pagehost.h"
#include "pzcan.h"
#include "pzprotocol.h"
#include "pzserial.h"
#include "pzutil.h"

#include <QApplication>
#include <QDebug>
#include <QThread>
#include <QPixmap>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QVector>
#include <QTextEdit>
#include <QAbstractSpinBox>
#include <QComboBox>

namespace {

// 功能界面序号（与 MenuDlg::functionRequested 的 0~5 一致）
enum PageIndex {
    PageGunInfo = 0,
    PageNavigation,
    PageDdjs,
    PageMsgCtrl,
    PageFireCtrl,
    PageInitSetting,
    PageCount
};

// 焦点是否落在“要键盘输入的控件”上。
// 原程序里 &E 之类的助记符只会被按钮吃掉，不会影响输入框；
// 这里要加“裸字母键也能触发退出按钮”，就必须先排除正在输入的场合。
bool isTextEntryFocused()
{
    QWidget *focus = QApplication::focusWidget();
    if (focus == nullptr) {
        return false;
    }
    if (qobject_cast<QLineEdit *>(focus) != nullptr
        || qobject_cast<QPlainTextEdit *>(focus) != nullptr
        || qobject_cast<QTextEdit *>(focus) != nullptr
        || qobject_cast<QAbstractSpinBox *>(focus) != nullptr) {
        return true;
    }
    if (QComboBox *combo = qobject_cast<QComboBox *>(focus)) {
        return combo->isEditable();
    }
    return false;
}

// 在一棵控件树里找“退出/关闭”类按钮，并取出它的助记符字母。
// 原程序每个功能界面的退出按钮标题形如“退出弹道解算(&E)”“退出初始设定(&E)”
// “退出发报界面(&E)”，MFC 里对应 Alt+E；这里同时支持裸字母 E。
QPushButton *findExitButton(QWidget *root, QChar *mnemonic)
{
    if (root == nullptr) {
        return nullptr;
    }
    const QList<QPushButton *> buttons = root->findChildren<QPushButton *>();
    for (QPushButton *button : buttons) {
        const QString text = button->text();
        if (!button->isVisible() || !button->isEnabled()) {
            continue;
        }
        const bool looksLikeExit = text.contains(QStringLiteral("退出"))
                                   || text.contains(QStringLiteral("关闭"))
                                   || text.contains(QStringLiteral("Exit"), Qt::CaseInsensitive)
                                   || text.contains(QStringLiteral("Close"), Qt::CaseInsensitive);
        if (!looksLikeExit) {
            continue;
        }
        if (mnemonic != nullptr) {
            // 形如 “…(&E)”：取括号里的字母
            int idx = text.indexOf(QStringLiteral("(&"));
            if (idx >= 0 && idx + 3 < text.size()) {
                *mnemonic = text.at(idx + 2).toUpper();
            } else {
                *mnemonic = QChar();
            }
        }
        return button;
    }
    return nullptr;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QWidget(parent)
    , m_menu(new MenuDlg(this))
    , m_main(new PzAppDlgDlg(this))
    , m_status(new StatusDlg(this))
    , m_pages(new PageHost(this))
{
    setWindowTitle(QStringLiteral("PzAppDlg"));
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    // 原程序是三个无边框窗口按屏幕坐标直接 MoveWindow 拼出来的：
    //   MenuDlg   (0, 0, 1024, 768/10)
    //   MainDlg   (0, 768/10, 1024, 768)
    //   StatusDlg (0, 768*19/20, 1024, 768/20)
    // 也就是说整块界面从屏幕左上角 (0,0) 开始铺满 1024×768，这里同样固定到左上角，
    // 否则 Qt 会按窗口管理器的默认位置把窗口摆到屏幕中间，和原程序的呈现不一致。
    resize(1024, 768);   // 原 StdAfx.h：CXSCREEN 1024 / CYSCREEN 768
    move(0, 0);

    connect(m_menu, &MenuDlg::functionRequested, this, &MainWindow::onFunctionRequested);
    connect(m_menu, &MenuDlg::exitRequested, this, &MainWindow::onExitRequested);

    // 主界面把提示信息交给提示栏（原程序 SendMessage(StatusDlg, WM_STATUS, ...)）
    connect(m_main, &PzAppDlgDlg::statusMessage, m_status, &StatusDlg::setMessage);

    // 功能键 F2~F9 在全程序范围生效（原 CPzAppDlgApp::PreTranslateMessage）
    qApp->installEventFilter(this);

    m_menu->show();
    m_main->show();
    m_pages->hide();
    m_status->show();

    // 原 CPzAppDlgDlg::OnInitDialog()：启动时就把 6 个功能界面全部创建出来
    createAllPages();

    layoutChildren();

    // 原程序启动后即按 Language.ini 套一遍文案
    LanguageManager::instance().apply();

    // 提示栏先给“程序已启动”，下面 CAN/串口的初始化结果会覆盖它——
    // 这样用户一眼能看到设备到底连上没有，而不是被一句“程序已启动”挡住。
    m_status->setMessage(LanguageManager::instance().isChinese()
                             ? QStringLiteral("程序已启动")
                             : QStringLiteral("Program started"));

    // 原 CPzAppDlgDlg::OnInitDialog() 里的 OpenCanPort()：程序启动就打开 CAN 设备
    // （设备类型 4 = USBcan2，索引 0，两路 CAN 都用 125kbps）。
    // 打不开时原程序弹 AfxMessageBox("打开CAN设备失败")；Qt 版改成写提示栏，
    // 否则每次启动（尤其没接 CAN 卡的开发机）都会被模态框挡住。
    // 原 OnInitDialog() 里还有 m_mscomm1.SetPortOpen(true)：串口 1、9600-8-N-1。
    // 两者都可能失败，这里把结果汇总成一条提示，免得后一个覆盖前一个。
    PzCan &can = PzCan::instance();
    connect(&can, &PzCan::errorText, m_status, &StatusDlg::setMessage);
    connect(&can, &PzCan::frameReceived, this, &MainWindow::onCanFrameReceived);

    PzSerial &serial = PzSerial::instance();
    connect(&serial, &PzSerial::errorText, m_status, &StatusDlg::setMessage);

    // 协议层（PzProtocol）解析报文后要刷界面/写提示栏，这里把两个信号接上
    PzProtocol &proto = PzProtocol::instance();
    connect(&proto, &PzProtocol::statusMessage, m_status, &StatusDlg::setMessage);
    connect(&proto, &PzProtocol::requestRefresh, this, &MainWindow::onProtocolRefresh);

    QStringList deviceNotes;
    deviceNotes << (can.open() ? QStringLiteral("CAN 已打开")
                               : QStringLiteral("CAN 未连接（%1）").arg(can.lastError()));
    deviceNotes << (serial.open() ? QStringLiteral("串口已打开")
                                  : QStringLiteral("串口未连接"));
    m_status->setMessage(deviceNotes.join(QStringLiteral("；")));

    // 原 CPzAppDlgDlg::OnInitDialog() 末尾没有显式 SetFocus，但它自己就是模态主窗口，
    // 系统会把焦点给它；Qt 里没有这一层，必须自己指定，否则启动后 F2~F9 之类
    // 依赖“有焦点控件才会收到按键”的快捷键会时灵时不灵。
    m_main->setFocus();
}

MainWindow::~MainWindow()
{
    // 原 CMenuDlg::OnExit()：ShutdownWinIo(); YCHJ_CloseCan(4,0);
    PzCan::instance().close();
    PzSerial::instance().close();
}

// 原 CPzAppDlgDlg::OnCanMsg(WM_CANRECE_MESSAGE)：DLL 投递过来的一帧。
// 原程序先 DealWithLength() 做长度校验，再交给 DealWithCanMsg()（约 1300 行）解析成
// 共享内存里的 TARGET/MY_POSITION/DM_STATE…，然后分发到各界面。
// 这部分报文解析尚未迁移（见报告第十三节），所以这里只做“收帧可见化”：
// 把命令字和长度写到提示栏，等 DealWithCanMsg 移植过来后在这里接上即可。
void MainWindow::onCanFrameReceived(const YCHJ_APP_OBJ &frame)
{
    // 原程序是 DLL 把一整批帧 PostMessage 给窗口，OnCanMsg 再逐帧处理。
    // Qt 版 PzCan 每收到一帧发一次信号，这里包成单元素数组交给协议层
    // （pzcanparse.cpp 的 onCanMsg 内部按 frames 逐个处理，与原 DealWithCanMsg 的循环等价）。
    QVector<YCHJ_APP_OBJ> batch;
    batch.append(frame);
    PzProtocol::instance().onCanMsg(batch);
}

// 协议层（PzProtocol）解析完报文后要求界面刷新。
// 原程序是 FindWindow(窗口名) + SendMessage(WM_xxx, wParam, lParam)；
// Qt 版把目标页编在 which 的高 16 位（见 pzprotocol.h 的 PzRefreshPage / pzRefresh）。
// pzdecode.cpp 里还有几处用的是早期“窗口序号 0..3”的老编码，这里一并兼容：
//   0 菜单条 / 1 主界面 / 2 初始设定 / 3 报文处理
void MainWindow::onProtocolRefresh(int which, int param)
{
    int page = 0;
    int wParam = param;

    if ((which & 0xFFFF0000) != 0) {
        // 新编码：(页号 << 16) | 原 wParam
        page = (which >> 16) & 0xFFFF;
        wParam = which & 0xFFFF;
    } else {
        // 兼容 pzdecode.cpp 的旧编码
        switch (which) {
        case 0: page = 8; break;            // 菜单条（时钟）
        case 1: page = PzPageMain; break;
        case 2: page = PzPageInitSet; break;
        case 3: page = 9; break;            // 报文处理
        default: return;
        }
        wParam = param;
    }

    switch (page) {
    case PzPageMain:
        // 原 WM_INITPAGE(1/4/5) 与 WM_SELFCHECK(2/3/4/5/6/7) 的分支：
        // 具体数据由 pzdata.h 里的全局结构提供，界面按 wParam 取
        m_main->updateFromProtocol(wParam, param);
        break;
    case PzPageFireCtrl:
        if (auto *pageW = qobject_cast<FireCtrl *>(m_pageList.value(PageFireCtrl))) {
            pageW->onFireInfoMessage(wParam, param);
        }
        break;
    case PzPageGunInfo:
        if (auto *pageW = qobject_cast<GunInfo *>(m_pageList.value(PageGunInfo))) {
            pageW->onGunInfoMsg(wParam, param);
        }
        break;
    case PzPageInitSet:
        if (auto *pageW = qobject_cast<InitSetting *>(m_pageList.value(PageInitSetting))) {
            // 惯导/GNSS 两类消息原程序靠窗口名区分，这里 wParam>=0 一律先按惯导处理，
            // 需要时可由协议层用不同页号（见 todo）细分。
            pageW->onGdInfoMsg(wParam, param);
        }
        break;
    case PzPageDdjs:
        // 原 WM_DDJS：弹道解算界面收到文件发送结果（弹道库未移植，暂只提示）
        m_status->setMessage(QStringLiteral("弹道解算收到消息 %1").arg(wParam));
        break;
    case PzPageAr3Map:
        // 原 WM_MAPGPSINFO / WM_MAPENDDH / WM_MAPCHANGE：
        // 地图页现在是原生 Qt 实现（ActiveX 版无法移植），重新按共享数据绘制即可。
        if (auto *map = qobject_cast<AR3Map *>(m_pageList.value(PageNavigation))) {
            map->reload();
        }
        break;
    case 8:   // 兼容：菜单条时钟
        m_menu->refreshClock();
        break;
    case 9:   // 兼容：报文处理列表
        if (auto *pageW = qobject_cast<MsgCtrl *>(m_pageList.value(PageMsgCtrl))) {
            pageW->retranslate();
        }
        break;
    default:
        break;
    }
}

// 原 CPzAppDlgDlg::OnInitDialog() 里那一段
//   GunInfoDlg=new CGunInfo; ... Create(...); FireCtrlDlg=...; DdjsDlg=...;
//   MsgCtrlDlg=...; InitSettingDlg=...; MenuDlg=...; pStatusDlg=...
// 6 个功能界面在程序启动时就全部建好（只是先不显示）。
void MainWindow::createAllPages()
{
    for (int i = 0; i < PageCount; ++i) {
        m_pageList.append(nullptr);
    }

    QWidget *pages[PageCount] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
    pages[PageGunInfo]     = new GunInfo(m_pages);
    pages[PageNavigation]  = new AR3Map(m_pages);
    pages[PageDdjs]        = new Ddjs(m_pages);
    pages[PageMsgCtrl]     = new MsgCtrl(m_pages);
    pages[PageFireCtrl]    = new FireCtrl(m_pages);
    pages[PageInitSetting] = new InitSetting(m_pages);

    for (int i = 0; i < PageCount; ++i) {
        QWidget *page = pages[i];
        if (page == nullptr) {
            continue;
        }
        m_pages->addPage(page);
        m_pageList[i] = page;

        // 各功能界面资源里的“退出(xxx)(&E)”按钮：原程序由各自的 OnBtnClose()
        // 隐藏窗口、把菜单按钮恢复可用、再回主界面。
        if (QPushButton *closeButton =
                page->findChild<QPushButton *>(QStringLiteral("IDC_BTN_CLOSE"))) {
            connect(closeButton, &QPushButton::clicked, this, &MainWindow::showMainPage);
        }

        // 报文处理界面没有 IDC_BTN_CLOSE，用菜单里的“退出”(IDD_MENU_QUIT) 发出的信号
        if (page->metaObject()->indexOfSignal("exitRequested()") >= 0) {
            connect(page, SIGNAL(exitRequested()), this, SLOT(showMainPage()));
        }

        // 各界面原来都是 FindWindow("StatusDlg") + SendMessage(WM_STATUS, ...) 往提示栏送文字，
        // Qt 版统一用 statusMessage(QString) 信号（GunInfo、MsgCtrl 等都有），在这里接给提示栏。
        if (page->metaObject()->indexOfSignal("statusMessage(QString)") >= 0) {
            connect(page, SIGNAL(statusMessage(QString)), m_status, SLOT(setMessage(QString)));
        }

        // “编辑报文”各属性页发送成功后原程序 SendMessage(MainDlg, WM_SENDMSG, which, 0)；
        // 报文处理界面把这几个信号转出来，这里接到主界面的发送入口。
        if (page->metaObject()->indexOfSignal("sendMessage(int)") >= 0) {
            connect(page, SIGNAL(sendMessage(int)), this, SLOT(onSendMessageRequested(int)));
        }

        // 初始设定界面里所有“按钮 → 组帧发送”的地方（原程序直接调 YCHJ_SendString 或
        // 给 MainDlg 发 WM_GDINFO 让通信层组帧）。CAN 层未移植，先统一接到记录入口；
        // 将来接 CAN 时只需实现 onCanCommandRequested() 与 onGdInfoRequested() 两个槽。
        if (page->metaObject()->indexOfSignal("sendCanCommand(QByteArray,QString)") >= 0) {
            connect(page, SIGNAL(sendCanCommand(QByteArray,QString)),
                    this, SLOT(onCanCommandRequested(QByteArray,QString)));
        }
        if (page->metaObject()->indexOfSignal("gdInfoRequested(int,int)") >= 0) {
            connect(page, SIGNAL(gdInfoRequested(int,int)),
                    this, SLOT(onGdInfoRequested(int,int)));
        }
        // 火炮信息的“取药温”按钮：原程序直接 YCHJ_SendString(4,0,pSend)，
        // 数据段固定 2 字节 {0x47, 0x01/0x02/0x03}，目的设备 Aim[2]=火控计算机。
        if (page->metaObject()->indexOfSignal("canSendRequested(int,int)") >= 0) {
            connect(page, SIGNAL(canSendRequested(int,int)),
                    this, SLOT(onGunInfoCanSend(int,int)));
        }
        // 初始设定里的“阵地定位/开始导航/结束导航”原来是给地图窗口发 WM_MAP*，
        // 地图页（AR3Map）尚未移植，这些信号暂时没有接收者（等价于原程序 FindWindow
        // 找不到地图窗口、什么都不做），等 AR3Map 移植后再接。
    }
}

void MainWindow::retranslateAllPages()
{
    // 该函数存在的唯一原因：LanguageManager::apply() 只能刷“单词条”控件，
    // 而原程序里还有一批控件的内容取决于运行时刻的状态（GunInfo 的到位/不到位、
    // MsgCtrl 的接收报文/发送报文标题、提示栏的“提示:”…）。
    // 原程序 F9 时是给每个窗口单独发 WM_xxx(100, flag)，由各自的 LanguageChangeXxx() 处理；
    // Qt 版用统一的 `void retranslate()` 槽来对应。
    //
    // 这里遍历的是“当前存在的所有窗口”，而不是只遍历 6 个常驻页面：
    // 原程序的模态子窗口（编辑报文、惯导安装误差、弹性变形、多目标输入…）在模态期间
    // 收不到 F9，所以用不着；但 Qt 的应用级事件过滤器在模态对话框打开时也能收到 F9，
    // 遍历全部窗口可以让这些对话框也实时刷新（比原程序更完整，属有意改进）。
    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget *w : widgets) {
        if ((w != nullptr) && (w->metaObject()->indexOfMethod("retranslate()") >= 0)) {
            QMetaObject::invokeMethod(w, "retranslate");
        }
    }
}

void MainWindow::layoutChildren()
{
    const int w = width();
    const int h = height();
    const int bottom = h / 20;              // 提示栏高度

    m_menu->setGeometry(0, 0, w, h / 10);
    m_main->setGeometry(0, h / 10, w, h - h / 10 - bottom);
    // 功能界面区域止于提示栏上沿，保证页面底部的“退出”按钮不被提示栏盖住
    m_pages->setGeometry(0, h / 10, w, h - h / 10 - bottom);
    m_status->setGeometry(0, h - bottom, w, bottom);
    m_status->raise();
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutChildren();
}

// 原 CPzAppDlgApp::PreTranslateMessage()：功能键在整个程序范围内生效，
// 所以用应用级事件过滤器处理，否则焦点落在按钮/编辑框时就收不到。
bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
        switch (keyEvent->key()) {
        case Qt::Key_F1:
            // 原程序显式屏蔽 F1 帮助（2019-10-31）
            return true;
        case Qt::Key_F2: onFunctionRequested(PageGunInfo);     return true;  // 火炮信息
        case Qt::Key_F3: onFunctionRequested(PageNavigation);  return true;  // 导航
        case Qt::Key_F4: onFunctionRequested(PageDdjs);        return true;  // 弹道解算
        case Qt::Key_F5: onFunctionRequested(PageMsgCtrl);     return true;  // 报文处理
        case Qt::Key_F6: onFunctionRequested(PageFireCtrl);    return true;  // 发控信息
        case Qt::Key_F7: onFunctionRequested(PageInitSetting); return true;  // 初始设定
        case Qt::Key_F9:
            // 原 CPzAppDlgApp::DealWithF9()：切换语言后通知所有界面
            // （原程序逐个 FindWindow + SendMessage(WM_xxx,100,flag)；
            //   这里因为所有界面都已创建，统一 apply() 即可覆盖）
            LanguageManager::instance().toggle();
            // apply() 会把所有界面（含提示栏的“提示:/NOTICE”标签）按新语言刷一遍
            LanguageManager::instance().apply();
            // “多词条运行期控件”（GunInfo 的到位/不到位、MsgCtrl 的接收/发送报文标题、
            // 提示栏标签等）不能由 apply() 统一刷，必须让各界面按当前状态自己重取，
            // 对应原程序给每个窗口单独发 WM_xxx(100, flag) 的那一圈 SendMessage。
            retranslateAllPages();
            m_menu->setActiveFunction(m_activeIndex);
            return true;
        case Qt::Key_F11:
            // 便于调试的附加功能（原程序没有）：全屏/还原
            isFullScreen() ? showNormal() : showFullScreen();
            return true;
        case Qt::Key_Escape:
            // 原程序把 ESC 直接吞掉（PreTranslateMessage 返回 TRUE），防止对话框被关掉。
            // Qt 版功能界面是页面切换、没有“关闭”动作，这里让 ESC 等价于“退出”回主界面，
            // 方便调试；要严格照原程序可以改成 return true 屏蔽掉。
            if (m_activeIndex >= 0) {
                showMainPage();
            }
            return true;
        default:
            break;
        }

        // ---------------------------------------------------------------
        // 裸字母键 = 退出按钮的助记符。
        //
        // 原程序的按钮标题写成“退出弹道解算(&E)”，MFC 里这只能 Alt+E 触发；
        // 用户反馈“屏幕上的 E 退出按下去没反应”，所以这里补一条更直观的规则：
        // 当前界面里“退出/关闭”类按钮的助记符字母，**不用按 Alt** 也能触发。
        //
        // 触发条件：
        //   1) 没有 Ctrl/Alt/Meta 组合键（Shift 允许，便于打大写）；
        //   2) 当前界面里确实存在一个“退出/关闭”按钮，且它的助记符就是这个字母；
        //   3) 焦点在输入框上时：
        //        * 助记符是 'E' → **仍然响应**。本程序所有输入框收的都是数字/坐标，
        //          不需要字母 E（DDmubiao 的 %E 只是输出格式），所以 E 不会和录入冲突；
        //        * 其它字母 → 不响应，避免和录入抢键。
        // 其它按钮（自检、取药温等）仍然只认 Alt+字母，保持原程序的语义不变。
        // ---------------------------------------------------------------
        const Qt::KeyboardModifiers mods = keyEvent->modifiers();
        const bool plainLetter = (keyEvent->key() >= Qt::Key_A && keyEvent->key() <= Qt::Key_Z)
                                 && (mods & (Qt::ControlModifier | Qt::AltModifier
                                             | Qt::MetaModifier)) == 0;
        if (plainLetter) {
            QWidget *scope = (m_activeIndex >= 0 && m_activeIndex < m_pageList.size())
                                 ? m_pageList.at(m_activeIndex)
                                 : static_cast<QWidget *>(m_main);
            QChar mnemonic;
            QPushButton *exitButton = findExitButton(scope, &mnemonic);
            if (exitButton != nullptr && !mnemonic.isNull()
                && mnemonic == QChar(keyEvent->key()).toUpper()) {
                const bool isExitLetter = (mnemonic == QLatin1Char('E'));
                if (isExitLetter || !isTextEntryFocused()) {
                    exitButton->click();
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}


// ============================================================================
// 冒烟测试：给 Linux（含 QT_QPA_PLATFORM=offscreen 无显示环境）和 CI 用。
// 只验证用户关心的两件事：① 界面能正常创建/显示；② 地图底图能加载并渲染。
// ============================================================================
bool MainWindow::pzSmokeTest(const QString &outPngPath)
{
    showFunctionPage(PageNavigation);
    QCoreApplication::processEvents();

    AR3Map *map = qobject_cast<AR3Map *>(m_pageList.value(PageNavigation));
    if (map == nullptr) {
        qWarning() << "[SMOKE] 找不到导航页(AR3Map)";
        return false;
    }

    // 数据目录与"大小写不敏感解析"自检（Linux 上这两行最关键）
    qInfo() << "[SMOKE] 数据目录:" << pzDataDir();
    qInfo() << "[SMOKE] 大小写解析 xz.dat ->" << pzDataFile(QStringLiteral("xz.dat"))
            << "| SG.exe ->" << pzDataFile(QStringLiteral("SG.exe"));

    // 允许用 PZ_SMOKE_WKS 指定底图（CI 用精简数据 Rwanda_ci.wks，约 0.5MB + 20MB sqlite）
    QString wks = qEnvironmentVariable("PZ_SMOKE_WKS");
    if (wks.isEmpty()) {
        wks = pzDataFile(QStringLiteral("map/Rwanda_StdVec.wks"));
    }
    qInfo() << "[SMOKE] 底图路径:" << wks << "存在:" << QFileInfo::exists(wks);
    map->setBaseMap(wks);
    map->reload();

    // 给底图/图层缓存留出渲染时间（Windows 上约 1~2 秒，Linux 上慢一些）
    for (int i = 0; i < 30; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(100);
    }

    const PzBaseMap *baseMap = map->baseMap();
    if (baseMap != nullptr) {
        qInfo() << "[SMOKE] 底图图层数:" << baseMap->layerCount()
                << "已绘制图层:" << baseMap->stats().layersDrawn
                << "路径元素:" << baseMap->stats().pathElements
                << "标注:" << baseMap->stats().labelsDrawn;
    } else {
        qWarning() << "[SMOKE] 底图对象为空";
    }

    const QPixmap shot = grab();
    const bool saved = !shot.isNull() && shot.save(outPngPath);
    qInfo() << "[SMOKE] 截图:" << outPngPath << "尺寸:" << shot.size() << "保存成功:" << saved;
    return saved;
}

void MainWindow::showMainPage()
{
    m_activeIndex = -1;
    m_pages->hide();
    m_main->show();
    m_main->raise();
    // 原 OnMainDlg() 最后一句 ((CPzAppDlgDlg *)pWnd)->SetFocus()
    m_main->setFocus();
    // 原各子界面 OnBtnClose() 里的 PostMessage(MenuDlg, WM_BTNMSG, n, 0)：按钮恢复可用
    m_menu->setActiveFunction(-1);
    m_status->raise();
}

// 原 CPzAppDlgDlg::OnSendMsg(WPARAM wp, LPARAM lp)：各属性页把数据写进共享内存后
// 用 SendMessage(MainDlg, WM_SENDMSG, which, 0) 通知主界面把对应报文组帧发出去。
// 原函数的 wParam 编号（与各页一致）：
//   0 弹药条件  1 开始诸元  2 当前位置  3 自由报文  4 分队状况
//   5 完成任务情况  6 瞄准点分划  7 制导初始数据
// CAN 通信层（YchjCanApp.dll / CMSComm）尚未移植，这里按原编号给出提示，
// 并把“该发哪条报文”留给将来的通信模块。
void MainWindow::onSendMessageRequested(int which)
{
    static const char *const kSendNames[] = {
        "弹药条件", "开始诸元", "当前位置", "自由报文",
        "分队状况", "完成任务情况", "瞄准点分划", "制导初始数据"
    };
    const int count = static_cast<int>(sizeof(kSendNames) / sizeof(kSendNames[0]));
    const QString name = (which >= 0 && which < count)
                             ? QString::fromUtf8(kSendNames[which])
                             : QString::number(which);

    const bool zh = LanguageManager::instance().isChinese();
    m_status->setMessage(zh ? QStringLiteral("待发送报文：%1（通信模块未接入）").arg(name)
                            : QStringLiteral("Pending message: %1 (comm module not connected)").arg(name));
}

void MainWindow::onCanCommandRequested(const QByteArray &frame, const QString &what)
{
    // 原程序这些地方直接调 YCHJ_SendString(4, 0, pSend)。
    // 目的设备（pSend.Aim[]）按原工程的写法是“对应下标置 1”，对应关系固定在协议里，
    // 这里按命令字首字节判定（各调用处注释里写明了原来的 Aim 下标）：
    //   0xA9 …  → Aim[5] = GNSS 定位装置
    //   0xA0~0xA6 → Aim[4] = 惯性导航装置
    //   其它    → 不设 Aim（原程序个别帧就是 Aim 全 0）
    int aimIndex = -1;
    if (!frame.isEmpty()) {
        const quint8 head = static_cast<quint8>(frame.at(0));
        if (head == 0xA9) {
            aimIndex = 5;
        } else if (head >= 0xA0 && head <= 0xA6) {
            aimIndex = 4;
        }
    }

    PzCan &can = PzCan::instance();
    if (!can.isOpen()) {
        // 原程序：YCHJ_SendString 返回非 1 → AfxMessageBox("send data error!")。
        // Qt 版改成提示栏，避免每个按钮都弹窗（CAN 未接入时点什么都弹就不可用了）。
        m_status->setMessage(QStringLiteral("%1：CAN 未连接，命令未发送（%2）")
                                 .arg(what, can.lastError()));
        return;
    }
    if (can.sendFrame(aimIndex, frame)) {
        m_status->setMessage(QStringLiteral("%1：已发送 %2")
                                 .arg(what, QString::fromLatin1(frame.toHex(' ').toUpper())));
    } else {
        m_status->setMessage(QStringLiteral("%1：发送失败 %2").arg(what, can.lastError()));
    }
}

void MainWindow::onGdInfoRequested(int wParam, int lParam)
{
    // 原 CPzAppDlgDlg::RSMSG(WM_GDINFO, wParam, lParam)：按 lParam 组惯导命令帧，
    // 目的设备 Aim[4] = 惯性导航装置。各命令的数据段：
    //   lParam 0 → 0xA0                惯导自检
    //   lParam 1 → 0xA1 + 11 字节      发送校正坐标（经度/纬度 各 4 字节小端，高程 2 字节）
    //   lParam 2 → 0xA2                惯导寻北
    //   lParam 3 → 0xA3 + 13 字节      发送安装误差（lcxs/awwca..awwce 各 2 字节小端）
    //   lParam 4 → 0xA4                取回安装误差
    //   lParam 5 → 0xA5                取导航信息
    //   lParam 6 → 0xA6                结束导航
    // 说明：带数据段的 1/3 需要界面侧的数值，原程序是主界面从共享内存里取的；
    // 这两条暂留 TODO（应由 InitSetting 按上面字节布局组帧后走 sendCanCommand）。
    Q_UNUSED(wParam)
    QByteArray frame;
    switch (lParam) {
    case 0: frame.append(static_cast<char>(0xA0)); break;
    case 2: frame.append(static_cast<char>(0xA2)); break;
    case 4: frame.append(static_cast<char>(0xA4)); break;
    case 5: frame.append(static_cast<char>(0xA5)); break;
    case 6: frame.append(static_cast<char>(0xA6)); break;
    case 1:
    case 3:
        m_status->setMessage(QStringLiteral("惯导命令 %1：带数据段的帧需由初始设定界面组帧（待接）")
                                 .arg(lParam));
        return;
    default:
        return;
    }
    onCanCommandRequested(frame, QStringLiteral("惯导命令 %1").arg(lParam));
}

void MainWindow::onGunInfoCanSend(int data0, int data1)
{
    // 原 CGunInfo 三个“取药温”按钮：pSend.Data[0]=0x47、Data[1]=0x01/0x02/0x03，
    // 目的设备 Aim[2] = 火控计算机。
    QByteArray frame;
    frame.append(static_cast<char>(data0));
    frame.append(static_cast<char>(data1));

    PzCan &can = PzCan::instance();
    if (!can.isOpen()) {
        // 原程序 CAN 不通时弹 “send data error!”，这里改为提示栏
        m_status->setMessage(QStringLiteral("取药温：CAN 未连接（%1）").arg(can.lastError()));
        return;
    }
    if (can.sendFrame(2, frame)) {
        m_status->setMessage(QStringLiteral("取药温：已发送 %1")
                                 .arg(QString::fromLatin1(frame.toHex(' ').toUpper())));
    } else {
        m_status->setMessage(QStringLiteral("取药温：发送失败 %1").arg(can.lastError()));
    }
}

void MainWindow::showFunctionPage(int index)
{
    if (index < 0 || index >= m_pageList.size()) {
        return;
    }
    QWidget *page = m_pageList.at(index);
    if (page == nullptr) {
        return;
    }

    m_activeIndex = index;
    m_pages->activatePage(page);
    m_pages->show();
    m_pages->raise();
    m_main->hide();
    m_status->raise();

    // 原 CMenuDlg::OnBtnXxx() 开头：把当前界面对应的菜单按钮置灰
    m_menu->setActiveFunction(index);
}

// 原 CMenuDlg::OnBtnNavigation() → SendMessage(MainDlg, WM_INITPAGE, 6, 0)
// → CPzAppDlgDlg::OnInitPage() case 6：问“是否启动地图，进入发射阵地建议不启动地图”。
bool MainWindow::confirmStartMap()
{
    const bool zh = LanguageManager::instance().isChinese();
    return PzMsg::confirm(
        this,
        zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
        zh ? QStringLiteral("是否启动地图，进入发射阵地建议不启动地图")
           : QStringLiteral("Start-up map Yes or No?Advise No when position is fire position!"));
}

void MainWindow::onFunctionRequested(int index)
{
    if (index < 0 || index >= PageCount) {
        return;
    }

    // 原程序再点一次同一个菜单键 = 把该窗口 BringWindowToTop，不会回主界面。
    // 因此这里不做“切换回主界面”的处理，只有各界面自己的“退出”才回主界面。
    if (index == PageNavigation) {
        // 导航：原程序并不直接显示地图窗口，而是先询问是否启动地图
        if (!confirmStartMap()) {
            return;
        }
    }

    showFunctionPage(index);
}

void MainWindow::onExitRequested()
{
    // 原 CMenuDlg::OnExit()：AfxMessageBox("Exit the System?", MB_OKCANCEL|MB_ICONQUESTION)，
    // 确认后关闭程序（原程序还会调用 ExitWindowsEx 关掉 Windows，Qt 版只退出程序）。
    const bool zh = LanguageManager::instance().isChinese();
    if (PzMsg::confirm(this,
                       zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       zh ? QStringLiteral("是否退出程序？") : QStringLiteral("Exit the System?"))) {
        close();
    }
}

// 对应原 CMsgCtrl::OnMsgCtrl(WM_MSGCTRL, 1, 0)：通信线程收到报文后转给 CMsgCtrl。
// 原程序 FindWindow 找不到窗口就不发；Qt 版界面启动时已创建，所以总能收到。
void MainWindow::dispatchMessage(int cmdCode, const QString &content)
{
    if (m_pageList.size() > PageMsgCtrl) {
        if (MsgCtrl *msgCtrl = qobject_cast<MsgCtrl *>(m_pageList.at(PageMsgCtrl))) {
            msgCtrl->appendReceivedMessage(cmdCode, content);
        }
    }
}

// 对应原 CFireCtrl::OnFireCtrlMsg(WM_FIREINFO)：地面发控通过 CAN 上报的装订参数/流程状态。
void MainWindow::dispatchFireInfo(int wParam, int lParam)
{
    if (m_pageList.size() > PageFireCtrl) {
        if (FireCtrl *fireCtrl = qobject_cast<FireCtrl *>(m_pageList.at(PageFireCtrl))) {
            fireCtrl->onFireInfoMessage(wParam, lParam);
        }
    }
}

// 对应原 CPzAppDlgDlg::OnSelfCheck(WM_SELFCHECK)：各单体自检结果 → 主界面指示灯
void MainWindow::dispatchSelfCheck(int which, int state)
{
    m_main->onSelfCheck(which, state);
}

// 对应原 CPzAppDlgDlg::OnInitPage(WM_INITPAGE)：main 界面的数据刷新入口。
// 下面几个转发函数与原来的 switch(wParam) 各分支一一对应，数据仍由 CAN 模块提供。
void MainWindow::dispatchGunTilt(double hengQing, double zongQing)
{
    m_main->updateGunTilt(hengQing, zongQing);
}

void MainWindow::dispatchGunFeedback(double dxgfw, double dxgbc)
{
    m_main->updateGunFeedback(dxgfw, dxgbc);
}

void MainWindow::dispatchNavigationResult(long gdNavX, long gdNavY, short gdNavH,
                                          unsigned int dingxiangjiao)
{
    m_main->updateNavigationResult(gdNavX, gdNavY, gdNavH, dingxiangjiao);
}

void MainWindow::dispatchBaseFireDirection(int jzsx)
{
    m_main->updateBaseFireDirection(jzsx);
}

void MainWindow::dispatchShootCommand(int positionNum, const QString &targetNum,
                                      int rocketNum, const QString &rocketTypeName)
{
    m_main->updateShootCommand(positionNum, targetNum, rocketNum, rocketTypeName);
}
