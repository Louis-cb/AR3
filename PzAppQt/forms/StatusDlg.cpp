#include "StatusDlg.h"
#include "ui_StatusDlg.h"
#include "language.h"
#include "pzfont.h"

#include <QTimer>

StatusDlg::StatusDlg(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::StatusDlg)
    , m_clearTimer(new QTimer(this))
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 CStatusDlg::OnTimer(nIDEvent==0)：清空 IDC_STATIC_NEIRONG。
    // 原程序用 SetTimer(0,30000,NULL)，同一个 ID 再次 SetTimer 会重置计时，
    // 效果就是“最后一条提示显示 30 秒后自动消失”，这里用单次定时器等价实现。
    m_clearTimer->setSingleShot(true);
    m_clearTimer->setInterval(30000);
    connect(m_clearTimer, &QTimer::timeout, this, &StatusDlg::clearMessage);

    // 原 OnInitDialog 里没给这两个标签设初值，资源里 IDC_STATIC_TAG 固定写的是“提示:”
    setTagFromLanguage(0);
}

StatusDlg::~StatusDlg()
{
    delete ui;
}

void StatusDlg::setMessage(const QString &text)
{
    ui->IDC_STATIC_NEIRONG->setText(text);
    // 有内容才启动 30 秒自动清除（原 OnStatusMsg 末尾 SetTimer）
    if (text.isEmpty()) {
        m_clearTimer->stop();
    } else {
        m_clearTimer->start();
    }
}

void StatusDlg::clearMessage()
{
    // 原 OnTimer：GetDlgItem(IDC_STATIC_NEIRONG)->SetWindowText(_T(""))
    ui->IDC_STATIC_NEIRONG->clear();
}

void StatusDlg::setTagText(const QString &text)
{
    ui->IDC_STATIC_TAG->setText(text);
    pzFitText(ui->IDC_STATIC_TAG);
}

void StatusDlg::setTagFromLanguage(int index)
{
    // 原 OnNaviMsg：SetDlgItemText(IDC_STATIC_TAG, lang[7].MenuUnit[0][lParam])
    const QString text =
        LanguageManager::instance().text("StatusDlg", "IDC_STATIC_TAG", index);
    if (!text.isEmpty()) {
        setTagText(text);
    }
}

// F9：原 DealWithF9() 会给 StatusDlg 发 WM_NAVI(100, flag)，
// OnNaviMsg 里取的是 lang[7].MenuUnit[0]（“提示:”/“NOTICE”）这一条。
void StatusDlg::retranslate()
{
    setTagFromLanguage(0);
}
