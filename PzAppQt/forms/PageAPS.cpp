#include "PageAPS.h"
#include "ui_PageAPS.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QLineEdit>
#include <QPushButton>

PageAPS::PageAPS(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageAPS)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageAPS::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageAPS::onExit);

    retranslate();
}

PageAPS::~PageAPS()
{
    delete ui;
}

// 原 OnInitDialog()（PageAPS.cpp 第 122 行）：
//   LanguageChangePageAPS(sysconfig->lang_flg-1);      // -> retranslate()
//   SetWindowText(_T("APSDlg"));                       // Qt 版页面是子控件，没有标题栏，忽略
//   m_editFH.LimitText(4);                             // 范围 0-6400mil，限 4 位
//   strUnitCode.Format(_T("%x"), sysconfig->selfinfo.bzzhan);  m_editUnitCode.SetWindowText(...);
//   m_editFH.SetFocus();
void PageAPS::reload()
{
    ui->IDC_EDIT_FH->setMaxLength(4);          // 原 m_editFH.LimitText(4)
    pzLimitDigits(ui->IDC_EDIT_FH);            // 原资源 ES_NUMBER

    // 赋站码（原程序用 %x 显示，所以站码 10 以上会显示成 a~f 的十六进制）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    ui->IDC_EDIT_FH->setFocus();               // 原 m_editFH.SetFocus()
}

// 原 LanguageChangePageAPS(lParam)（PageAPS.cpp 第 148 行）
void PageAPS::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_APS->setText(lang.entry("EditMsgPage", 7));       // 原 lang[8].MenuUnit[7]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));  // 原 [1]
    ui->IDC_STATIC_FH->setText(lang.entry("EditMsgPage", 8));        // 原 [8]
    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));     // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                     // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageAPS.cpp 第 68 行）
void PageAPS::onSendData()
{
    // 原程序：UpdateData(TRUE);   —— 注意它没有检查返回值：
    // 读取失败时沿用上一次的成员值（初值 0），所以这里也只是“读到了就更新”。
    PzDdx::readShort(ui->IDC_EDIT_FH, &m_shFh);
    PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_bUnitCode);

    // 原程序先写共享内存，再做范围校验（顺序照原样保留）
    pzUseData()->mzd_data[0].unit = pzSysConfig()->selfinfo.bzzhan;
    pzUseData()->mzd_data[0].fh = m_shFh;

    const bool zh = (pzLangId() == 0);

    // 原 if(m_shFh > mil || m_shFh < 0)，mil = 6000.0（StdAfx.h）
    if (m_shFh > PzCoord::MIL || m_shFh < 0) {
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("请输入瞄准点分划的正确范围[0，6000]")
                              : QStringLiteral("Aiming point graduation is over range![0，6000]"));
        return;
    }

    // 原程序：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //         if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 6, 0);  else return;
    emit sendMessage(6);   // 原 WM_SENDMSG 的 wParam = 6（上报瞄准点分划）

    emit statusMessage(zh ? QStringLiteral("瞄准点分划发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageAPS.cpp 第 163 行）：回 EditMsg（Qt 版由 EditMsg 切回空白显示区）
void PageAPS::onExit()
{
    emit exitRequested();
}
