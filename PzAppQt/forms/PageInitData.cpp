#include "PageInitData.h"
#include "ui_PageInitData.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include <cstring>

PageInitData::PageInitData(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageInitData)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 弹种下拉框（原资源 IDD_PROPERTYPAGE_INITDATA 的 DLGINIT 段）：只有两项
    //   IDC_COMBO_TYPE = BRC4 / BRC3
    // 顺序不能改 —— 原程序拿 GetCurSel() 直接当 sys->Report_kl[0].bomb（0/1）。
    // 英文型号，中英文环境下写法相同，不参与语言切换。
    ui->IDC_COMBO_TYPE->clear();
    ui->IDC_COMBO_TYPE->addItems(PzText::ammoTypeTexts().mid(0, 2));
    ui->IDC_COMBO_TYPE->setCurrentIndex(-1);   // 原资源 CBS_DROPDOWNLIST 初始无选中项

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    //               ON_CBN_SELCHANGE(IDC_COMBO_SJSJ, OnSelchangeComboSjsj)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageInitData::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageInitData::onExit);
    connect(ui->IDC_COMBO_SJSJ, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PageInitData::onSelchangeComboSjsj);

    retranslate();
}

PageInitData::~PageInitData()
{
    delete ui;
}

// 原 OnInitDialog()（PageInitData.cpp 第 439 行）
void PageInitData::reload()
{
    // 原程序开头：GetDlgItem(IDC_SEC)->SetWindowText(str)（str 此时为空）—— 先把秒清空
    ui->IDC_SEC->setText(QString());

    // 原第 445~458 行：把弹道计算完的结果直接显示出来（2012-8-1 起不用人工输入）
    const REPORT_ELAZ &rep = pzSys()->Report_kl[0];
    ui->IDC_BIAOCHI->setText(QString::asprintf("%1.1f", rep.EL_AZ.EL));            // 表尺
    ui->IDC_FANGWEI->setText(QString::asprintf("%1.1f", rep.EL_AZ.AZ));            // 方向
    ui->IDC_K1->setText(QString::asprintf("%1.3f", rep.EL_AZ.K1));
    ui->IDC_K2->setText(QString::asprintf("%1.3f", rep.EL_AZ.K2));
    ui->IDC_FAI->setText(QString::asprintf("%1.1f", rep.EL_AZ.count_valu));
    ui->IDC_KAICANGTIME->setText(QString::asprintf("%1.1f", rep.EL_AZ.Open_time));

    // 原第 461~488 行：从最后一个子母弹口令带出目标/弹种/弹数/发射方式/射击时机/时间
    // （口令个数为 0 时原程序下标是 -1，这里先清零再取）
    PLAN_SHOOT_KL zmdkl;
    std::memset(&zmdkl, 0, sizeof(zmdkl));
    const int zmdklnum = pzSys()->id_num.plan_shoot_kl_num;
    if (zmdklnum > 0) {
        zmdkl = pzSys()->plan_shoot_kl[zmdklnum - 1];
    }

    if (pzSys()->id_num.RMessage_num == 1) {
        ui->IDC_EDIT_TARNUM->setText(pzCharToUnicode(zmdkl.taskkl.task_target,
                                                    static_cast<int>(sizeof(zmdkl.taskkl.task_target))));
        ui->IDC_COMBO_TYPE->setCurrentIndex(zmdkl.taskkl.bomb);
        ui->IDC_DANSHU->setText(QString::asprintf("%d", zmdkl.taskkl.bomb_num));

        // 原程序这里写的是 GetDlgItem(IDC_FASHI) / GetDlgItem(IDC_SHEJI)：
        //   IDC_SHEJI(1037) 与 IDC_COMBO_SJSJ(1037) 是同一个控件，没问题；
        //   但 IDC_FASHI(1167) 在 IDD_PROPERTYPAGE_INITDATA 里没有对应控件
        //   （资源里发射方式那个框的 ID 是 IDC_COMBO_SHOOTTYPE=1036），GetDlgItem 返回
        //   NULL，一旦收到口令（RMessage_num==1）打开本页就会空指针崩溃 —— 原程序缺陷。
        //   Qt 版按发送数据时用的控件 ID（IDC_COMBO_SHOOTTYPE）取下拉框。
        ui->IDC_COMBO_SHOOTTYPE->setCurrentIndex(zmdkl.taskkl.shootstyle);
        ui->IDC_COMBO_SJSJ->setCurrentIndex(zmdkl.taskkl.fire_id);

        ui->IDC_HOUR->setText(QString::asprintf("%d", zmdkl.taskkl.fire_time.hour));
        ui->IDC_MIN->setText(QString::asprintf("%d", zmdkl.taskkl.fire_time.min));
        ui->IDC_SEC->setText(QString::asprintf("%d", zmdkl.taskkl.fire_time.sec));
    } else {
        ui->IDC_SEC->setText(QStringLiteral("0"));
    }

    // 原 SetWindowText(_T("InitDataDlg"))：Qt 版页面是子控件，没有标题栏，忽略。

    // 原第 493~503 行的字符数限制
    ui->IDC_EDIT_TARNUM->setMaxLength(4);   // 目标编号 4 位
    ui->IDC_DANSHU->setMaxLength(2);
    ui->IDC_HOUR->setMaxLength(2);
    ui->IDC_MIN->setMaxLength(2);
    ui->IDC_SEC->setMaxLength(2);
    ui->IDC_BIAOCHI->setMaxLength(6);
    ui->IDC_FANGWEI->setMaxLength(6);
    ui->IDC_K1->setMaxLength(5);
    ui->IDC_K2->setMaxLength(5);
    ui->IDC_FAI->setMaxLength(5);
    ui->IDC_KAICANGTIME->setMaxLength(5);

    // 原资源里的 ES_NUMBER：只允许数字（表尺/方向/K1/K2/泛函/开仓时间是浮点，不加限制）
    pzLimitDigits(ui->IDC_EDIT_UNITCODE);
    pzLimitDigits(ui->IDC_DANSHU);
    pzLimitDigits(ui->IDC_HOUR);
    pzLimitDigits(ui->IDC_MIN);
    pzLimitDigits(ui->IDC_SEC);

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    ui->IDC_EDIT_TARNUM->setFocus();   // 原 m_mubiao.SetFocus()
}

// 原 LanguageChangePageBrc3(lParam)（PageInitData.cpp 第 521 行）
void PageInitData::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_Brc3InitData->setText(lang.entry("EditMsgPage", 9));    // 原 lang[8].MenuUnit[9]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));        // 原 [1]
    ui->IDC_STATIC_TargetBH->setText(lang.entry("EditMsgPage", 11));       // 原 [11]
    ui->IDC_STATIC_DanNum->setText(lang.entry("EditMsgPage", 13));         // 原 [13]
    ui->IDC_STATIC_BOMBTYPE->setText(lang.entry("EditMsgPage", 2));        // 原 [2]
    ui->IDC_STATIC_SHOOTTYPE->setText(lang.entry("EditMsgPage", 14));      // 原 [14]
    ui->IDC_STATIC_SJSJ->setText(lang.entry("EditMsgPage", 15));           // 原 [15]
    ui->IDC_STATIC_BiaoChi->setText(lang.entry("EditMsgPage", 17));        // 原 [17]
    ui->IDC_STATIC_ZuoBiaoFW->setText(lang.entry("EditMsgPage", 26));      // 原 [26]
    ui->IDC_STATIC_K1->setText(lang.entry("EditMsgPage", 27));             // 原 [27]
    ui->IDC_STATIC_K2->setText(lang.entry("EditMsgPage", 28));             // 原 [28]
    ui->IDC_STATIC_Fai->setText(lang.entry("EditMsgPage", 29));            // 原 [29]
    ui->IDC_STATIC_KaiCT->setText(lang.entry("EditMsgPage", 30));          // 原 [30]

    // 原 m_ShootType.ResetContent() + 2 个 AddString（原 [20][21]）
    pzRefillCombo(ui->IDC_COMBO_SHOOTTYPE,
                  QStringList() << lang.entry("EditMsgPage", 20)
                                << lang.entry("EditMsgPage", 21));

    // 原 m_SJSJ.ResetContent() + 2 个 AddString（原 [22][23]）
    pzRefillCombo(ui->IDC_COMBO_SJSJ,
                  QStringList() << lang.entry("EditMsgPage", 22)
                                << lang.entry("EditMsgPage", 23));

    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));   // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                   // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata() 第 116~153 行的目标编号校验：
//   首位必须是 M/Y/F，否则提示“请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx”，
//   把编辑框改成默认值 M001 并把焦点放回去，返回 false（调用方直接 return）。
//   后 3 位不能出现 M/Y/F，处理方式同上。
// 注意：原程序这一段还把 nLen != 4 的检查注释掉了（第 131~137 行），这里同样不检查长度。
bool PageInitData::checkTargetCode(bool zh, const QString &title)
{
    const QString first = m_str_mubiao.left(1);
    if (first != QStringLiteral("M") && first != QStringLiteral("Y") && first != QStringLiteral("F")) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx")
                              : QStringLiteral("Serial number of target Mxxx or Yxxx or Fxxx"));
        ui->IDC_EDIT_TARNUM->setText(QStringLiteral("M001"));
        ui->IDC_EDIT_TARNUM->setFocus();
        return false;
    }

    const QString last = m_str_mubiao.right(3);
    if (last.contains(QLatin1Char('M')) || last.contains(QLatin1Char('Y'))
        || last.contains(QLatin1Char('F'))) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx")
                              : QStringLiteral("Serial number of target Mxxx or Yxxx or Fxxx"));
        ui->IDC_EDIT_TARNUM->setText(QStringLiteral("M001"));
        ui->IDC_EDIT_TARNUM->setFocus();
        return false;
    }
    return true;
}

// 原 OnBtnSenddata()（PageInitData.cpp 第 99 行）
void PageInitData::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原 i = UpdateData(TRUE); if(i == 0) return;
    if (!PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_byUnitCode)
        || !PzDdx::readInt(ui->IDC_DANSHU, &m_danshu)
        || !PzDdx::readInt(ui->IDC_HOUR, &m_hour)
        || !PzDdx::readInt(ui->IDC_MIN, &m_min)
        || !PzDdx::readFloat(ui->IDC_BIAOCHI, &m_biaochi)
        || !PzDdx::readFloat(ui->IDC_FANGWEI, &m_fangwei)
        || !PzDdx::readFloat(ui->IDC_K1, &m_k1)
        || !PzDdx::readFloat(ui->IDC_K2, &m_k2)
        || !PzDdx::readFloat(ui->IDC_FAI, &m_fai)
        || !PzDdx::readFloat(ui->IDC_KAICANGTIME, &m_kctime)
        || !PzDdx::readInt(ui->IDC_SEC, &m_sec1)) {
        return;
    }

    // 原 m_mubiao.GetWindowText(m_str_mubiao) + 目标编号格式校验
    m_str_mubiao = ui->IDC_EDIT_TARNUM->text();
    if (!checkTargetCode(zh, title)) {
        return;   // 目标不正确不让发送数据
    }

    // ---------- 往共享内存赋值（原第 155~181 行）----------
    pzSys()->Report_kl[0].fire_unit = pzSysConfig()->selfinfo.bzzhan;   // 站码

    char cFilename[5];
    std::memset(cFilename, 0, sizeof(cFilename));
    pzUnicodeToChar(m_str_mubiao, cFilename, 4);
    cFilename[4] = 0;
    std::memcpy(pzSys()->Report_kl[0].task_target, cFilename,
                sizeof(pzSys()->Report_kl[0].task_target));

    pzSys()->Report_kl[0].bomb = static_cast<unsigned char>(ui->IDC_COMBO_TYPE->currentIndex());   // 简控弹
    pzSys()->Report_kl[0].bomb_num = static_cast<unsigned char>(m_danshu);
    pzSys()->Report_kl[0].command_sign = 0;
    pzSys()->Report_kl[0].shoot_style =
        static_cast<unsigned char>(ui->IDC_COMBO_SHOOTTYPE->currentIndex());   // 发射方式
    pzSys()->Report_kl[0].fire_id =
        static_cast<unsigned char>(ui->IDC_COMBO_SJSJ->currentIndex());        // 射击时机
    pzSys()->Report_kl[0].fire_time.hour = static_cast<char>(m_hour);
    pzSys()->Report_kl[0].fire_time.min = static_cast<char>(m_min);
    pzSys()->Report_kl[0].fire_time.sec = static_cast<char>(m_sec1);
    pzSys()->Report_kl[0].EL_AZ.EL = m_biaochi;     // 表尺
    pzSys()->Report_kl[0].EL_AZ.AZ = m_fangwei;    // 方向
    pzSys()->Report_kl[0].EL_AZ.K1 = m_k1;
    pzSys()->Report_kl[0].EL_AZ.K2 = m_k2;
    pzSys()->Report_kl[0].EL_AZ.count_valu = m_fai;
    pzSys()->Report_kl[0].EL_AZ.Open_time = m_kctime;

    // 原第 184~195 行：弹种 0~4
    // （原程序写的是 !(x >= 0 && x <= 4)，bomb 是无符号 char，>=0 恒成立，这里只判上界；
    //   下拉框没选中时 GetCurSel() 返回 -1，存成无符号 char 是 255，同样算超界。）
    if (pzSys()->Report_kl[0].bomb > 4) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择弹种") : QStringLiteral("Please choose Rocket type!"));
        return;
    }

    // 原第 198~227 行：弹数范围
    if (pzSys()->Report_kl[0].bomb < 3) {
        if (m_danshu > 10 || m_danshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC4或BRC3火箭弹的正确弹数范围[1，10]")
                                  : QStringLiteral("Quantity of rockets is over range! BRC4|BRC3 [1，10]"));
            return;
        }
    } else if (pzSys()->Report_kl[0].bomb == 3 || pzSys()->Report_kl[0].bomb == 4) {
        if (m_danshu > 8 || m_danshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入FD220/FD280火箭弹的正确弹数范围[1，8]")
                                  : QStringLiteral("Quantity of rockets is over range! FD220/FD280[1，8]"));
            return;
        }
    }

    // 原第 229~240 行：发射方式 0~1（同上，只判上界）
    if (pzSys()->Report_kl[0].shoot_style > 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择发射方式") : QStringLiteral("Please choose Firing Mode!"));
        return;
    }

    // 原第 242~253 行：射击时机 0~1（同上，只判上界）
    if (pzSys()->Report_kl[0].fire_id > 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择射击时机") : QStringLiteral("Please choose Fire window!"));
        return;
    }

    // 原第 255~294 行：按规定时间放（fire_id==1）时才校验时/分/秒
    if (pzSys()->Report_kl[0].fire_id == 1) {
        if (m_hour > 23 || m_hour < 0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入小时数的正确范围[0，23]")
                                  : QStringLiteral("Hour is over range![0，23]"));
            return;
        }
        if (m_min > 59 || m_min < 0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入分钟数的正确范围[0，59]")
                                  : QStringLiteral("Minute is over range![0，59]"));
            return;
        }
        if (m_sec1 > 59 || m_sec1 < 0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入秒数的正确范围[0，59]")
                                  : QStringLiteral("Second is over range![0，59]"));
            return;
        }
    }

    // 原第 296~308 行：表尺
    if (m_biaochi > 977.8 || m_biaochi < 266.7) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入表尺的正确范围[266.7，977.8]")
                              : QStringLiteral("Elevation is over range![266.7，977.8]"));
        return;
    }

    // 原第 310~321 行：方向
    if (m_fangwei > 6000.0 || m_fangwei < 0.0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入方位的正确范围[0.0，6000.0]")
                              : QStringLiteral("Azimuth is over range![0.0，6000.0]"));
        return;
    }

    // 原第 323~334 行：K1
    if (m_k1 > 0.352 || m_k1 < 0.008) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入K1的正确范围[0.008，0.352]")
                              : QStringLiteral("K1 is over range![0.008，0.352]"));
        return;
    }

    // 原第 336~347 行：K2
    if (m_k2 > 5.0 || m_k2 < 0.0469) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入K2的正确范围[0.047，5.0]")
                              : QStringLiteral("K2 is over range! [0.047，5.0]"));
        return;
    }

    // 原第 350~405 行：泛函计算值/开仓时间（BRC4 与 BRC3 范围不同）
    if (pzSys()->Report_kl[0].bomb == 0) {
        if (m_fai > 650.0 || m_fai < 5.0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC4火箭弹泛函计算值的正确范围[5.0，650.0]")
                                  : QStringLiteral("Fai is over range!BRC4[5.0，650.0]"));
            return;
        }
        if (m_kctime > 249.9 || m_kctime < 15.0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC4火箭弹开仓时间的正确范围[15.0，249.9]")
                                  : QStringLiteral("T is over range!BRC4[15.0，249.9]"));
            return;
        }
    } else if (pzSys()->Report_kl[0].bomb == 1) {
        if (m_fai > 500.0 || m_fai < 5.0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC3火箭弹泛函计算值的正确范围[5.0，500.0]")
                                  : QStringLiteral("Fai is over range! BRC3[5.0，500.0]"));
            return;
        }
        if (m_kctime > 199.9 || m_kctime < 15.0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC3火箭弹开仓时间的正确范围[15.0，199.9]")
                                  : QStringLiteral("T is over range! BRC3[15.0，199.9]"));
            return;
        }
    }

    // 原第 406~430 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 3, 0);  else return;
    emit sendMessage(3);   // 原 WM_SENDMSG 的 wParam = 3（上报开始诸元 BRC3/BRC4）

    emit statusMessage(zh ? QStringLiteral("报告开始诸元(BRC3/BRC4)发送完成!")
                          : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageInitData.cpp 第 568 行）：回 EditMsg
void PageInitData::onExit()
{
    emit exitRequested();
}

// 原 OnSelchangeComboSjsj()（PageInitData.cpp 第 586 行，2015-7-27 加）：
//   射击时机选“按指挥信号放”(0) 时，时/分/秒三个框不可用。
void PageInitData::onSelchangeComboSjsj(int)
{
    const int flag = ui->IDC_COMBO_SJSJ->currentIndex();
    const bool enabled = (flag != 0);
    ui->IDC_HOUR->setEnabled(enabled);
    ui->IDC_MIN->setEnabled(enabled);
    ui->IDC_SEC->setEnabled(enabled);
}
