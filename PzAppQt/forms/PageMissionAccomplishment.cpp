#include "PageMissionAccomplishment.h"
#include "ui_PageMissionAccomplishment.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include <cstring>

PageMissionAccomplishment::PageMissionAccomplishment(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageMissionAccomplishment)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageMissionAccomplishment::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageMissionAccomplishment::onExit);

    retranslate();
}

PageMissionAccomplishment::~PageMissionAccomplishment()
{
    delete ui;
}

// 原 OnInitDialog()（PageMissionAccomplishment.cpp 第 343 行）
void PageMissionAccomplishment::reload()
{
    // 原 SetWindowText(_T("MissAccDlg"))：Qt 版页面是子控件，没有标题栏，忽略。

    // 原 m_mubiao 4 位；年 4 位；月/日/时/分/秒/弹药消耗各 2 位
    ui->IDC_MUBIAO->setMaxLength(4);
    ui->IDC_YEAR->setMaxLength(4);
    ui->IDC_MONTH->setMaxLength(2);
    ui->IDC_DAY->setMaxLength(2);
    ui->IDC_HOUR->setMaxLength(2);
    ui->IDC_MIN->setMaxLength(2);
    ui->IDC_SEC->setMaxLength(2);
    ui->IDC_DYXH->setMaxLength(2);

    // 原资源的输入限制：这些框都是 ES_NUMBER（只允许数字），IDC_UNICODE 是 ES_READONLY
    pzLimitDigits(ui->IDC_UNICODE);
    pzLimitDigits(ui->IDC_YEAR);
    pzLimitDigits(ui->IDC_MONTH);
    pzLimitDigits(ui->IDC_DAY);
    pzLimitDigits(ui->IDC_HOUR);
    pzLimitDigits(ui->IDC_MIN);
    pzLimitDigits(ui->IDC_SEC);
    pzLimitDigits(ui->IDC_DYXH);

    // 原程序取“最后一个子母弹口令 / 最后一个制导弹口令”，个数为 0 时下标是 -1
    // （原程序缺陷），这里先清零再取。
    PLAN_SHOOT_KL zmdkl;
    std::memset(&zmdkl, 0, sizeof(zmdkl));
    const int zmdklnum = pzSys()->id_num.plan_shoot_kl_num;
    if (zmdklnum > 0) {
        zmdkl = pzSys()->plan_shoot_kl[zmdklnum - 1];
    }

    PLAN_LS_TASK_KL370 ls;
    std::memset(&ls, 0, sizeof(ls));
    const int kl_num = pzSys()->id_num.ls_shoot_kl_num;
    if (kl_num > 0) {
        ls = pzSys()->kl370[kl_num - 1];
    }

    // 目标编号：从收到的口令报文带出来
    //   子母弹口令：zmdkl.taskkl.task_target（PLAN_TASK_KL 里的 char[5]）
    //   制导弹口令：ls.usebomb[0].target_code（TAR_BOMB_NUM 里的 char[5]）
    if (pzSys()->id_num.RMessage_num == 1) {
        ui->IDC_MUBIAO->setText(pzCharToUnicode(zmdkl.taskkl.task_target,
                                               static_cast<int>(sizeof(zmdkl.taskkl.task_target))));
    } else if (pzSys()->id_num.RMessage_num == 2) {
        ui->IDC_MUBIAO->setText(pzCharToUnicode(ls.usebomb[0].target_code,
                                               static_cast<int>(sizeof(ls.usebomb[0].target_code))));
    }

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_UNICODE->setText(QString::asprintf("%x", byUnitCode));

    ui->IDC_MUBIAO->setFocus();   // 原 m_mubiao.SetFocus()
}

// 原 LanguageChangePageComplish(lParam)（PageMissionAccomplishment.cpp 第 399 行）
void PageMissionAccomplishment::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_Mission->setText(lang.entry("EditMsgPage", 50));        // 原 lang[8].MenuUnit[50]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));        // 原 [1]
    ui->IDC_STATIC_TargetBH->setText(lang.entry("EditMsgPage", 11));       // 原 [11]
    ui->IDC_STATIC_Complish->setText(lang.entry("EditMsgPage", 51));       // 原 [51]
    ui->IDC_STATIC_ComplishTime->setText(lang.entry("EditMsgPage", 58));   // 原 [58]
    ui->IDC_STATIC_year->setText(lang.entry("EditMsgPage", 59));           // 原 [59]
    ui->IDC_STATIC_Month->setText(lang.entry("EditMsgPage", 60));          // 原 [60]
    ui->IDC_STATIC_Day->setText(lang.entry("EditMsgPage", 61));            // 原 [61]
    ui->IDC_STATIC_Hour->setText(lang.entry("EditMsgPage", 62));           // 原 [62]
    ui->IDC_STATIC_Min->setText(lang.entry("EditMsgPage", 63));            // 原 [63]
    ui->IDC_STATIC_Sec->setText(lang.entry("EditMsgPage", 64));            // 原 [64]
    ui->IDC_STATIC_DYXH->setText(lang.entry("EditMsgPage", 65));           // 原 [65]

    // 原 m_combo_wcqk.ResetContent() + 6 个 AddString（原 [52]~[57]）
    pzRefillCombo(ui->IDC_COMBO_WCQK,
                  QStringList() << lang.entry("EditMsgPage", 52)
                                << lang.entry("EditMsgPage", 53)
                                << lang.entry("EditMsgPage", 54)
                                << lang.entry("EditMsgPage", 55)
                                << lang.entry("EditMsgPage", 56)
                                << lang.entry("EditMsgPage", 57));

    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));   // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                   // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageMissionAccomplishment.cpp 第 90 行）
void PageMissionAccomplishment::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原程序同样先取口令报文（本函数里没用到），再 UpdateData(TRUE) —— 注意这里也
    // 没有检查返回值：读取失败的框沿用上一次的成员值。
    PLAN_SHOOT_KL zmdkl;
    std::memset(&zmdkl, 0, sizeof(zmdkl));
    const int zmdklnum = pzSys()->id_num.plan_shoot_kl_num;
    if (zmdklnum > 0) {
        zmdkl = pzSys()->plan_shoot_kl[zmdklnum - 1];
    }

    PLAN_LS_TASK_KL370 ls;
    std::memset(&ls, 0, sizeof(ls));
    const int kl_num = pzSys()->id_num.ls_shoot_kl_num;
    if (kl_num > 0) {
        ls = pzSys()->kl370[kl_num - 1];
    }

    PzDdx::readUByte(ui->IDC_UNICODE, &m_byUnitCode);
    PzDdx::readShort(ui->IDC_YEAR, &m_year);
    PzDdx::readUByte(ui->IDC_MONTH, &m_month);
    PzDdx::readUByte(ui->IDC_DAY, &m_day);
    PzDdx::readUByte(ui->IDC_HOUR, &m_hour);
    PzDdx::readUByte(ui->IDC_MIN, &m_min);
    PzDdx::readUByte(ui->IDC_SEC, &m_sec);
    PzDdx::readUByte(ui->IDC_DYXH, &m_dyxh);

    // 原 m_mubiao.GetWindowText(m_str_mubiao)
    m_str_mubiao = ui->IDC_MUBIAO->text();

    // 原第 111~117 行：目标编号必须是 4 个字符（原提示被注释掉，只把内容清空）
    if (m_str_mubiao.length() != 4) {
        ui->IDC_MUBIAO->setText(QString());
        ui->IDC_MUBIAO->setFocus();
        return;
    }

    // 原第 119~133 行：首位必须是 M / Y / F
    QString strTemp = m_str_mubiao.left(1);
    if (strTemp != QStringLiteral("M") && strTemp != QStringLiteral("Y")
        && strTemp != QStringLiteral("F")) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx")
                              : QStringLiteral("Serial number of target Mxxx or Yxxx or Fxxx"));
        ui->IDC_MUBIAO->setText(QStringLiteral("M001"));
        ui->IDC_MUBIAO->setFocus();
        return;
    }

    // 原第 135~149 行：后 3 位不能再出现 M / Y / F
    strTemp = m_str_mubiao.right(3);
    if (strTemp.contains(QLatin1Char('M')) || strTemp.contains(QLatin1Char('Y'))
        || strTemp.contains(QLatin1Char('F'))) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx")
                              : QStringLiteral("Serial number of target Mxxx or Yxxx or Fxxx"));
        ui->IDC_MUBIAO->setText(QStringLiteral("M001"));
        ui->IDC_MUBIAO->setFocus();
        return;
    }

    // ---------- 往共享内存赋值（原第 151~171 行）----------
    pzUseData()->task_data[0].unit = pzSysConfig()->selfinfo.bzzhan;   // 站码

    // 原程序：
    //   char cFilename[5]; UnicodeToChar(m_str_mubiao, cFilename, 4); cFilename[4] = 0;
    //   memcpy(usedata->task_data[0].tar_code, cFilename, 5);
    // 注意原程序拷了 5 个字节，而 Task_state::tar_code 只有 4 个字节，
    // 第 5 个字节写进了后面的 finish_flg（原程序的越界缺陷，这里只拷 4 个字节）。
    char cFilename[5];
    std::memset(cFilename, 0, sizeof(cFilename));
    pzUnicodeToChar(m_str_mubiao, cFilename, 4);
    std::memcpy(pzUseData()->task_data[0].tar_code, cFilename,
                sizeof(pzUseData()->task_data[0].tar_code));

    pzUseData()->task_data[0].finish_flg = static_cast<BYTE>(ui->IDC_COMBO_WCQK->currentIndex());

    pzUseData()->task_data[0].date_time.date.year = m_year;
    pzUseData()->task_data[0].date_time.date.month = static_cast<char>(m_month);
    pzUseData()->task_data[0].date_time.date.day = static_cast<char>(m_day);
    pzUseData()->task_data[0].date_time.time.hour = static_cast<char>(m_hour);
    pzUseData()->task_data[0].date_time.time.min = static_cast<char>(m_min);
    pzUseData()->task_data[0].date_time.time.sec = static_cast<char>(m_sec);
    pzUseData()->task_data[0].used_danyao = m_dyxh;

    // 原第 173~184 行：完成情况 0~5
    // （原程序写的是 !(x >= 0 && x <= 5)，finish_flg 是无符号 char，>=0 恒成立，
    //   这里只判上界；下拉框没选中时 GetCurSel() 返回 -1，存成无符号 char 是 255，同样算超界。）
    if (pzUseData()->task_data[0].finish_flg > 5) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择完成情况")
                              : QStringLiteral("Please choose Mission accomplishment condition!"));
        return;
    }

    // 原第 186~197 行：年份
    if (m_year > 2099 || m_year < 2000) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入年份的正确范围[2000，2099]")
                              : QStringLiteral("Year is over range! [2000，2099]"));
        return;
    }

    // 原第 198~199 行：闰年判断
    int leap = 0;
    if ((m_year % 4 == 0 && m_year % 100 != 0) || (m_year % 400 == 0)) {
        leap = 1;
    } else {
        leap = 0;
    }

    // 原第 200~211 行：月份
    if (m_month > 12 || m_month < 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入月份的正确范围[1，12]")
                              : QStringLiteral("Month is over range![1，12]"));
        return;
    }

    // 原第 212~223 行：日期（大小月、闰年 2 月）
    if (((leap == 1) && (m_month == 2) && (m_day > 29))
        || ((leap == 0) && (m_month == 2) && (m_day > 28))
        || ((m_month == 4 || m_month == 6 || m_month == 9 || m_month == 11) && (m_day > 30))
        || ((m_day > 31)
            && (m_month == 1 || m_month == 3 || m_month == 5 || m_month == 7
                || m_month == 8 || m_month == 10 || m_month == 12))
        || m_day < 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入正确日期") : QStringLiteral("Day error!"));
        return;
    }

    // 原第 225~236 行：小时
    // （m_hour 是无符号 char，原程序里的 m_hour < 0 恒不成立，这里只判上界）
    if (m_hour > 23) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入小时数的正确范围[0，23]")
                              : QStringLiteral("Hour is over range![0，23]"));
        return;
    }

    // 原第 237~248 行：分钟（同上，只看上界）
    if (m_min > 59) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入分钟数的正确范围[0，59]")
                              : QStringLiteral("Minute is over range![0，59]"));
        return;
    }

    // 原第 250~261 行：秒（同上，只看上界）
    if (m_sec > 59) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入秒数的正确范围[0，59]")
                              : QStringLiteral("Second is over range![0，59]"));
        return;
    }

    // 原第 263~310 行：弹药消耗（弹数）范围，与口令报文里的弹种有关
    if (pzSys()->id_num.RMessage_num == 1) {
        if (m_dyxh > 10 || m_dyxh < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC4或BRC3火箭弹的正确弹数范围[1，10]")
                                  : QStringLiteral("Quantity of rockets is over range! BRC4|BRC3[1，10]"));
            return;
        }
    } else if (pzSys()->id_num.RMessage_num == 2) {
        if (ls.bomb == 2) {
            if (m_dyxh > 10 || m_dyxh < 1) {
                PzMsg::information(this, title,
                                   zh ? QStringLiteral("请输入FD140火箭弹的正确弹数范围[1，10]")
                                      : QStringLiteral("Quantity of rockets is over range! FD140[1，10]"));
                return;
            }
        } else if (ls.bomb == 3 || ls.bomb == 4) {
            if (m_dyxh > 8 || m_dyxh < 1) {
                PzMsg::information(this, title,
                                   zh ? QStringLiteral("请输入FD220/FD280火箭弹的正确弹数范围[1，8]")
                                      : QStringLiteral("Quantity of rockets is over range! FD220/FD280[1，8]"));
                return;
            }
        }
    }

    // 原第 311~335 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 5, 0);  else return;
    emit sendMessage(5);   // 原 WM_SENDMSG 的 wParam = 5（上报任务完成情况）

    emit statusMessage(zh ? QStringLiteral("报告任务完成情况发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageMissionAccomplishment.cpp 第 438 行）：回 EditMsg
void PageMissionAccomplishment::onExit()
{
    emit exitRequested();
}
