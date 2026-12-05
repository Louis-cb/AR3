#include "PageFreeMsg.h"
#include "ui_PageFreeMsg.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"

#include <QPlainTextEdit>
#include <QPushButton>

#include <cstring>

PageFreeMsg::PageFreeMsg(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageFreeMsg)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageFreeMsg::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageFreeMsg::onExit);

    retranslate();
}

PageFreeMsg::~PageFreeMsg()
{
    delete ui;
}

// 原 OnInitDialog()（PageFreeMsg.cpp 第 68 行）：
//   SetWindowText(_T("FreeMsgDlg"));                 // Qt 版页面是子控件，没有标题栏，忽略
//   LanguageChangePageFree(sysconfig->lang_flg-1);   // -> retranslate()
// 这一页没有“取数填表”：它只是把用户输入的自由报文写进共享内存，界面不预填。
void PageFreeMsg::reload()
{
}

// 原 LanguageChangePageFree(lParam)（PageFreeMsg.cpp 第 127 行）
void PageFreeMsg::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_FreeMsg->setText(lang.entry("EditMsgPage", 39));   // 原 lang[8].MenuUnit[39]
    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));      // 原 lang[8].MenuUnit[6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                      // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageFreeMsg.cpp 第 85 行）
void PageFreeMsg::onSendData()
{
    // 原程序：
    //   GetDlgItem(IDC_EDIT_FREEMSGINPUT)->GetWindowText(str);
    //   UnicodeToChar(str, freemsg, 301);
    //   strlength = strlen(freemsg);  freemsg[strlength] = 0;
    //   memcpy(sysconfig->free_buffer, freemsg, (LPARAM)strlength);
    // 注意原程序这里没有调 UpdateData(TRUE)，所以 DoDataExchange() 里的
    // DDV_MaxChars(...,300) 实际上从来没有生效，超长靠 UnicodeToChar 的 301 字节上限截断。
    char freemsg[301];
    std::memset(freemsg, 0, sizeof(freemsg));
    pzUnicodeToChar(ui->IDC_EDIT_FREEMSGINPUT->toPlainText(), freemsg, static_cast<int>(sizeof(freemsg)));

    const int strlength = static_cast<int>(std::strlen(freemsg));

    std::memcpy(pzSysConfig()->free_buffer, freemsg, static_cast<size_t>(strlength));
    // 原程序只拷 length 个字节、不补结尾 0，长度靠 WM_SENDMSG 的 lParam 传下去；
    // Qt 版的 sendMessage(int) 不带宽度的位置，这里补一个 0，接收方才能用
    // strlen(sysconfig->free_buffer) 取到报文长度（不影响原数据的语义）。
    if (strlength < static_cast<int>(sizeof(pzSysConfig()->free_buffer))) {
        pzSysConfig()->free_buffer[strlength] = 0;
    }

    // 原程序：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //         if (hWnd != NULL) { pWnd->SendMessage(WM_SENDMSG, 0, strlength); ... }
    //         else return;    // 窗口还没创建就什么都不做
    // Qt 版主界面一定存在，等价于“直接发信号”。
    const bool zh = (pzLangId() == 0);

    emit sendMessage(0);   // 原 WM_SENDMSG 的 wParam = 0（上报自由报文）

    emit statusMessage(zh ? QStringLiteral("自由报文发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageFreeMsg.cpp 第 139 行）：
// 显示 EditMsgDlg、让本页失焦后 CDialog::OnCancel() 关掉自己。
// Qt 版页面是 EditMsg 里的子控件，改为发信号让 EditMsg 切回空白显示区。
void PageFreeMsg::onExit()
{
    emit exitRequested();
}
