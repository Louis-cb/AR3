#include "PageUnitCondition.h"
#include "ui_PageUnitCondition.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include <cstring>

PageUnitCondition::PageUnitCondition(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageUnitCondition)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 弹种下拉框（原资源 IDD_PROPERTYPAGE_UNITCONDITION 的 DLGINIT 段）：
    //   IDC_COMBO_POSNO2 = BRC4 / BRC3 / FD140 / FD220 / FD280
    // 原程序直接拿 GetCurSel() 当 usedata->fdzk_data[0].Now_Dtype（0~4），
    // 与 PzText::ammoTypeTexts() 一致，中英文写法相同，不参与语言切换。
    ui->IDC_COMBO_POSNO2->clear();
    ui->IDC_COMBO_POSNO2->addItems(PzText::ammoTypeTexts());
    ui->IDC_COMBO_POSNO2->setCurrentIndex(-1);   // 原资源 CBS_DROPDOWN 初始无选中项

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageUnitCondition::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageUnitCondition::onExit);

    retranslate();
}

PageUnitCondition::~PageUnitCondition()
{
    delete ui;
}

// 原 OnInitDialog()（PageUnitCondition.cpp 第 297 行）
void PageUnitCondition::reload()
{
    // 原 SetWindowText(_T("UnitConditionDlg"))：Qt 版页面是子控件，没有标题栏，忽略。

    // 原 m_Editx 7 位 / m_Edity 8 位（2017-9-25 起 Y 带带号）/ m_Edith 5 位
    //   弹数 2 位 / 人数 1 位 / 油料 3 位 / 阵地编号 2 位
    ui->IDC_X->setMaxLength(7);
    ui->IDC_Y->setMaxLength(8);
    ui->IDC_H->setMaxLength(5);
    ui->IDC_EDIT_DANSHU->setMaxLength(2);
    ui->IDC_EDIT_RENSHU->setMaxLength(1);
    ui->IDC_EDIT_OILNUM->setMaxLength(3);
    ui->IDC_EDIT_POSNUM->setMaxLength(2);

    // 原资源的输入限制：ES_NUMBER 只允许数字；IDC_Y / IDC_H 在资源里是 CMyEdit
    // （OnChar 额外放行 '-'），所以这两个可以输入负号。
    pzLimitDigits(ui->IDC_EDIT_UNITCODE);
    pzLimitDigits(ui->IDC_EDIT_POSNUM);
    pzLimitDigits(ui->IDC_X);
    pzLimitDigits(ui->IDC_Y, true);
    pzLimitDigits(ui->IDC_H, true);
    pzLimitDigits(ui->IDC_EDIT_DANSHU);
    pzLimitDigits(ui->IDC_EDIT_RENSHU);
    pzLimitDigits(ui->IDC_EDIT_OILNUM);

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

    // 阵地类型：从收到的口令报文带出来
    if (pzSys()->id_num.RMessage_num == 1) {
        ui->IDC_COMBO_POSTYPE->setCurrentIndex(zmdkl.taskkl.firepos_type);
    } else if (pzSys()->id_num.RMessage_num == 2) {
        ui->IDC_COMBO_POSTYPE->setCurrentIndex(ls.firepos_type);
    }

    // 原程序这里用的是惯导结果（navig_result），不是 GNSS（PageCurrentPos 用的是 GNSS）
    const double jingdu = static_cast<double>(navig_result.GDNAVIGX) / 1000000.0;
    const double weidu = static_cast<double>(navig_result.GDNAVIGY) / 1000000.0;
    if (jingdu != 0 || weidu != 0) {   // 2017-2-11：有一个不为 0 就换算
        double utmx = 0.0;
        double utmy = 0.0;
        PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

        // 2017-9-25 XY 正过来了：X 取 utmx，Y 取 utmy
        ui->IDC_X->setText(QString::asprintf("%ld", static_cast<long>(utmx + 0.5)));
        ui->IDC_Y->setText(QString::asprintf("%ld", static_cast<long>(utmy + 0.5)));
        ui->IDC_H->setText(QString::asprintf("%d", navig_result.GDNAVIGH));
    }

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    ui->IDC_COMBO_EQUIPCONDITION->setFocus();   // 原 m_comboEquitCon.SetFocus()
}

// 原 LanguageChangePageUnit(lParam)（PageUnitCondition.cpp 第 436 行）
void PageUnitCondition::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_FenDui->setText(lang.entry("EditMsgPage", 40));           // 原 lang[8].MenuUnit[40]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));          // 原 [1]
    ui->IDC_STATIC_EQUIPCONDITION->setText(lang.entry("EditMsgPage", 41));   // 原 [41]
    ui->IDC_STATIC_POSTYPE->setText(lang.entry("EditMsgPage", 32));          // 原 [32]
    ui->IDC_STATIC_POSBH->setText(lang.entry("EditMsgPage", 33));            // 原 [33]
    ui->IDC_STATIC_PosZuoBiao->setText(lang.entry("EditMsgPage", 34));       // 原 [34]
    ui->IDC_STATIC_BOMBTYPE->setText(lang.entry("EditMsgPage", 2));          // 原 [2]
    ui->IDC_STATIC_DanNum->setText(lang.entry("EditMsgPage", 13));           // 原 [13]
    ui->IDC_STATIC_RenShu->setText(lang.entry("EditMsgPage", 42));           // 原 [42]
    ui->IDC_STATIC_OILNUM->setText(lang.entry("EditMsgPage", 43));           // 原 [43]

    // 原 m_comboEquitCon.ResetContent() + 2 个 AddString（原 [48][49]）
    pzRefillCombo(ui->IDC_COMBO_EQUIPCONDITION,
                  QStringList() << lang.entry("EditMsgPage", 48)
                                << lang.entry("EditMsgPage", 49));

    // 原 m_comboPosType.ResetContent() + 4 个 AddString（原 [35]~[38]）
    pzRefillCombo(ui->IDC_COMBO_POSTYPE,
                  QStringList() << lang.entry("EditMsgPage", 35)
                                << lang.entry("EditMsgPage", 36)
                                << lang.entry("EditMsgPage", 37)
                                << lang.entry("EditMsgPage", 38));

    // 原 m_comboOil.ResetContent() + 4 个 AddString（原 [44]~[47]）
    pzRefillCombo(ui->IDC_COMBO_POSNO3,
                  QStringList() << lang.entry("EditMsgPage", 44)
                                << lang.entry("EditMsgPage", 45)
                                << lang.entry("EditMsgPage", 46)
                                << lang.entry("EditMsgPage", 47));

    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));   // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                   // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageUnitCondition.cpp 第 93 行）
void PageUnitCondition::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原 i = UpdateData(TRUE); if(i == 0) return;
    if (!PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_byUnitCode)
        || !PzDdx::readLong(ui->IDC_X, &m_x)
        || !PzDdx::readLong(ui->IDC_Y, &m_y)
        || !PzDdx::readUByte(ui->IDC_EDIT_DANSHU, &m_danshu)
        || !PzDdx::readUByte(ui->IDC_EDIT_RENSHU, &m_renshu)
        || !PzDdx::readShort(ui->IDC_EDIT_OILNUM, &m_oilnum)
        || !PzDdx::readUByte(ui->IDC_EDIT_POSNUM, &m_byPosNum)
        || !PzDdx::readInt(ui->IDC_H, &m_h)) {
        return;
    }

    // ---------- 往共享内存赋值（原第 104~128 行）----------
    pzUseData()->fdzk_data[0].Fdzk_unit = pzSysConfig()->selfinfo.bzzhan;   // 站码
    pzUseData()->fdzk_data[0].unit_state =
        static_cast<BYTE>(ui->IDC_COMBO_EQUIPCONDITION->currentIndex());    // 装备状况
    pzUseData()->fdzk_data[0].POS_type =
        static_cast<BYTE>(ui->IDC_COMBO_POSTYPE->currentIndex());           // 阵地类型
    pzUseData()->fdzk_data[0].POS_ON = m_byPosNum;                          // 阵地编号 00~99
    pzUseData()->fdzk_data[0].xyh.x = m_x;                                  // 阵地坐标
    pzUseData()->fdzk_data[0].xyh.y = m_y;
    pzUseData()->fdzk_data[0].xyh.h = static_cast<short>(m_h);
    pzUseData()->fdzk_data[0].Now_Dtype =
        static_cast<BYTE>(ui->IDC_COMBO_POSNO2->currentIndex());            // 现存弹种
    pzUseData()->fdzk_data[0].Now_DTotal = m_danshu;
    pzUseData()->fdzk_data[0].Peop_num = m_renshu;
    pzUseData()->fdzk_data[0].Oil_type =
        static_cast<BYTE>(ui->IDC_COMBO_POSNO3->currentIndex());            // 现存油料种类
    pzUseData()->fdzk_data[0].Oil_Weight = m_oilnum;                        // 油料

    // 原第 130~141 行：装备状况 0~1
    // （原程序写的是 !(x >= 0 && x <= 1)，这些都存成无符号 char，>=0 恒成立，这里只判上界；
    //   下拉框没选中时 GetCurSel() 返回 -1，存成无符号 char 是 255，同样算超界。）
    if (pzUseData()->fdzk_data[0].unit_state > 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择装备状况")
                              : QStringLiteral("Please choose Equipment condition!"));
        return;
    }

    // 原第 143~154 行：阵地类型 0~3（同上，只判上界）
    if (pzUseData()->fdzk_data[0].POS_type > 3) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择阵地类型") : QStringLiteral("Please choose position type!"));
        return;
    }

    // 原第 156~167 行：Y 坐标范围（带号 + 非带号部分）
    if (m_y < 1000000 || m_y > 60833979 || (m_y % 1000000) > 833979) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入Y坐标数据的正确范围[1000000,60833979],非带号部分不大于833979!")
                              : QStringLiteral("Y is over range!Y[1000000,60833979]"));
        return;
    }

    // 原第 169~180 行：H 坐标范围
    if (m_h < -200 || m_h > 5000) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入H坐标数据的正确范围[-200,5000]!")
                              : QStringLiteral("H is over range![-200,5000]"));
        return;
    }

    // 原第 182~193 行：现存弹种类型 0~4（同上，只判上界）
    if (pzUseData()->fdzk_data[0].Now_Dtype > 4) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择现存弹种类型")
                              : QStringLiteral("Please choose Rocket type!"));
        return;
    }

    // 原第 195~224 行：弹数范围（BRC4/BRC3/FD140 是 1~10，FD220/FD280 是 1~8）
    if (pzUseData()->fdzk_data[0].Now_Dtype < 3) {
        if (m_danshu > 10 || m_danshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入BRC4或BRC3或FD140火箭弹的正确弹数范围[1，10]")
                                  : QStringLiteral("Quantity of rockets is over range! BRC4|BRC3|FD140[1，10]"));
            return;
        }
    } else if (pzUseData()->fdzk_data[0].Now_Dtype == 3 || pzUseData()->fdzk_data[0].Now_Dtype == 4) {
        if (m_danshu > 8 || m_danshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入FD220/FD280火箭弹的正确弹数范围[1，8]")
                                  : QStringLiteral("Quantity of rockets is over range! FD220/FD280[1，8]"));
            return;
        }
    }

    // 原第 226~237 行：人数 1~7
    if (m_renshu > 7 || m_renshu < 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入人数的正确范围[1，7]")
                              : QStringLiteral("Number of persons is over range![1，7]"));
        return;
    }

    // 原第 239~250 行：现存油料类型 0~3（同上，只判上界）
    if (pzUseData()->fdzk_data[0].Oil_type > 3) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择现存油料类型")
                              : QStringLiteral("Oil type is over range![0,3]"));
        return;
    }

    // 原第 252~263 行：油料数 0~600
    if (m_oilnum > 600 || m_oilnum < 0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入油料数的正确范围[0，600]")
                              : QStringLiteral("Oil (litre) is over range![0，600]"));
        return;
    }

    // 原第 265~289 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 2, 0);  else return;
    emit sendMessage(2);   // 原 WM_SENDMSG 的 wParam = 2（上报分队状况）

    emit statusMessage(zh ? QStringLiteral("报告分队状况发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageUnitCondition.cpp 第 489 行）：回 EditMsg
void PageUnitCondition::onExit()
{
    emit exitRequested();
}
