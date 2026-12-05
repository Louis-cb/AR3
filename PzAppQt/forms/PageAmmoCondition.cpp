#include "PageAmmoCondition.h"
#include "ui_PageAmmoCondition.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pzutil.h"

#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>

#include <cstdio>
#include <cstring>

PageAmmoCondition::PageAmmoCondition(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageAmmoCondition)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 弹种下拉框的 5 个候选项来自原资源 IDD_PROPERTYPAGE_AMMOCONDITION 的 DLGINIT 段：
    //   BRC4 / BRC3 / FD140 / FD220 / FD280
    // 顺序不能改 —— 原程序直接拿 GetCurSel() 当 sys->dan_yao[0].ammo_type
    // （0-BRC4 1-BRC3 2-BRE3(FD140) 3-BRE6(FD220) 4-BRE8(FD280)），
    // 与 PzText::ammoTypeTexts() 完全一致，所以直接用那张公共表。
    // 这 5 项在中英文环境下写法相同，不参与 LanguageChangePageAmmo()。
    ui->IDC_COMBO_BOMBTYPE->clear();
    ui->IDC_COMBO_BOMBTYPE->addItems(PzText::ammoTypeTexts());
    ui->IDC_COMBO_BOMBTYPE->setCurrentIndex(-1);   // 原资源 CBS_DROPDOWNLIST 初始无选中项

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageAmmoCondition::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageAmmoCondition::onExit);

    retranslate();
}

PageAmmoCondition::~PageAmmoCondition()
{
    delete ui;
}

// 原 OnInitDialog()（PageAmmoCondition.cpp 第 295 行）
void PageAmmoCondition::reload()
{
    // 原 SetWindowText(_T("AmmoConditionDlg"))：Qt 版页面是子控件，没有标题栏，忽略。
    // 原 LanguageChangePageAmmo(sysconfig->lang_flg-1) 在 retranslate() 里。

    // 原程序先取“最后一个子母弹口令 / 最后一个制导弹口令”，只在 RMessage_num 为
    // 1 或 2 时用到。这里先把两个结构体清零，避免口令个数为 0 时读到越界数据
    // （原程序直接取 sys->plan_shoot_kl[num-1]，num 为 0 时下标是 -1）。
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

    // 原 m_BombWeightEdit.SetLimitText(6) / ChargeWeight 6 / ChargeTemp 5
    ui->IDC_EDIT_BOMBWEIGHT->setMaxLength(6);
    ui->IDC_EDIT_CHARGEWEIGHT->setMaxLength(6);
    ui->IDC_EDIT_CHARGETEMP->setMaxLength(5);

    // 原程序这段又读了一次 Addr.add 并更新站码：
    //   fpAddr = fopen("Addr.add","r"); fscanf(...); sysconfig->selfinfo.bzzhan = lianhao*16+paohao;
    // fopen 失败时原程序的 lianhao/paohao 是未初始化值（原程序缺陷），这里保持站码不变。
    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QByteArray raw = file.readAll().trimmed();
        file.close();
        int yinghao = 0;
        int lianhao = 0;
        int paohao = 0;
        int fangshi = 0;
        if (std::sscanf(raw.constData(), "%d-%d-%d-%d", &yinghao, &lianhao, &paohao, &fangshi) >= 3) {
            pzSysConfig()->selfinfo.bzzhan = static_cast<BYTE>(lianhao * 16 + paohao);
        }
    }

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    // 弹种：从收到的口令报文带出来
    if (pzSys()->id_num.RMessage_num == 1) {
        ui->IDC_COMBO_BOMBTYPE->setCurrentIndex(zmdkl.taskkl.bomb);
    } else if (pzSys()->id_num.RMessage_num == 2) {
        ui->IDC_COMBO_BOMBTYPE->setCurrentIndex(ls.bomb);
    }

    // 药温：原 str.Format(_T("%3.1f"), sys->yaowen.yao_temp/10.0);
    ui->IDC_EDIT_CHARGETEMP->setText(QString::asprintf("%3.1f", pzSys()->yaowen.yao_temp / 10.0));

    ui->IDC_COMBO_BOMBTYPE->setFocus();   // 原 m_comboBombType.SetFocus()
}

// 原 LanguageChangePageAmmo(lParam)（PageAmmoCondition.cpp 第 358 行）
void PageAmmoCondition::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_AmmoCondition->setText(lang.entry("EditMsgPage", 0));   // 原 lang[8].MenuUnit[0]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));        // 原 [1]
    ui->IDC_STATIC_BOMBTYPE->setText(lang.entry("EditMsgPage", 2));        // 原 [2]
    ui->IDC_STATIC_BOMBWEIGHT->setText(lang.entry("EditMsgPage", 3));      // 原 [3]
    ui->IDC_STATIC_CHARGEWEIGHT->setText(lang.entry("EditMsgPage", 4));    // 原 [4]
    ui->IDC_STATIC_CHARGETEMP->setText(lang.entry("EditMsgPage", 5));      // 原 [5]
    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));           // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                           // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageAmmoCondition.cpp 第 74 行）
void PageAmmoCondition::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原 i = UpdateData(TRUE); if(i == 0) return;  —— 任何一个数值框读不出来就静默返回
    if (!PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_btUnitCode)
        || !PzDdx::readFloat(ui->IDC_EDIT_BOMBWEIGHT, &m_nBombWeight)
        || !PzDdx::readFloat(ui->IDC_EDIT_CHARGEWEIGHT, &m_nChargeWeight)
        || !PzDdx::readFloat(ui->IDC_EDIT_CHARGETEMP, &m_nChargeTemp)) {
        return;
    }

    // 数据写入共享内存（原程序第 86~90 行）
    pzSys()->dan_yao[0].unit = pzSysConfig()->selfinfo.bzzhan;                  // 作战单位/本站站码
    pzSys()->dan_yao[0].ammo_type = static_cast<char>(ui->IDC_COMBO_BOMBTYPE->currentIndex());
    pzSys()->dan_yao[0].bomb_weight = static_cast<int>(m_nBombWeight * 100 + 0.5);   // 弹重
    pzSys()->dan_yao[0].yao_weight = static_cast<int>(m_nChargeWeight * 100 + 0.5);  // 药重

    // 原第 91~102 行：弹种
    if (!(pzSys()->dan_yao[0].ammo_type >= 0 && pzSys()->dan_yao[0].ammo_type <= 4)) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择弹种") : QStringLiteral("Please choose Rocket type!"));
        return;
    }

    // 原第 103~110 行：药温（负值要向下取整，所以减 0.5）
    if (m_nChargeTemp > 0) {
        pzSys()->dan_yao[0].yao_temp = static_cast<int>(m_nChargeTemp * 10 + 0.5);
    } else {
        pzSys()->dan_yao[0].yao_temp = static_cast<int>(m_nChargeTemp * 10 - 0.5);
    }

    // 原第 112~116 行：同一条件的第二次判断（原程序如此，照抄）
    if (!(pzSys()->dan_yao[0].ammo_type >= 0 && pzSys()->dan_yao[0].ammo_type <= 4)) {
        return;
    }

    // 原第 118~147 行：BRC4(0)/FD140(2) 子母弹和 BRE3 制导弹的弹重、药重范围
    if (pzSys()->dan_yao[0].ammo_type == 0 || pzSys()->dan_yao[0].ammo_type == 2) {
        if ((m_nBombWeight < 807.5) || (m_nBombWeight > 817.5)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("弹重超界!BRC4/FD140 [807.5,817.5]")
                                  : QStringLiteral("Rocket Weight is over range! BRC4/FD140 [807.5,817.5]"));
            ui->IDC_EDIT_BOMBWEIGHT->setFocus();   // 原 m_BombWeightEdit.SetFocus()
            return;
        }
        if ((m_nChargeWeight < 376.0) || (m_nChargeWeight > 380.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("药重超界!BRC4/FD140 [376.0,380.0]")
                                  : QStringLiteral("Charge weight is over range! BRC4/FD140 [376.0,380.0]"));
            ui->IDC_EDIT_CHARGEWEIGHT->setFocus();
            return;
        }
    }
    // 原第 148~179 行：BRC3 子母弹
    else if (pzSys()->dan_yao[0].ammo_type == 1) {
        if ((m_nBombWeight < 794.0) || (m_nBombWeight > 809.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("弹重超界!BRC3 [794.0,809.0]")
                                  : QStringLiteral("Rocket Weight is over range! BRC3[794.0，809.0]"));
            ui->IDC_EDIT_BOMBWEIGHT->setFocus();
            return;
        }
        if ((m_nChargeWeight < 331.0) || (m_nChargeWeight > 335.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("药重超界!BRC3 [331.0,335.0]")
                                  : QStringLiteral("Charge weight is over range! BRC3[331.0，335.0]"));
            ui->IDC_EDIT_CHARGEWEIGHT->setFocus();
            return;
        }
    }
    // 原第 180~211 行：BRE6(FD220) 制导弹
    else if (pzSys()->dan_yao[0].ammo_type == 3) {
        if ((m_nBombWeight < 1165.0) || (m_nBombWeight > 1175.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("弹重超界!FD220 [1165.0,1175]")
                                  : QStringLiteral("Rocket Weight is over range! FD220[1165.0，1175.0]"));
            ui->IDC_EDIT_BOMBWEIGHT->setFocus();
            return;
        }
        if ((m_nChargeWeight < 597.0) || (m_nChargeWeight > 602.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("药重超界!FD220[597.0,602.0]")
                                  : QStringLiteral("Charge weight is over range! FD220[597.0，602.0]"));
            ui->IDC_EDIT_CHARGEWEIGHT->setFocus();
            return;
        }
    }
    // 原第 212~243 行：BRE8(FD280)
    else if (pzSys()->dan_yao[0].ammo_type == 4) {
        if ((m_nBombWeight < 1230.0) || (m_nBombWeight > 1240.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("弹重超界!FD280 [1230.0,1240.0]")
                                  : QStringLiteral("Rocket Weight is over range! FD280[1230.0，1240.0]"));
            ui->IDC_EDIT_BOMBWEIGHT->setFocus();
            return;
        }
        if ((m_nChargeWeight < 692.0) || (m_nChargeWeight > 696.0)) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("药重超界!FD280 [692.0,696.0]")
                                  : QStringLiteral("Charge weight is over range! FD280[692.0，696.0]"));
            ui->IDC_EDIT_CHARGEWEIGHT->setFocus();
            return;
        }
    }

    // 原第 248~261 行：药温范围
    if (m_nChargeTemp < -40.0 || m_nChargeTemp > 55.0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("药温超界![-40.0,55.0]")
                              : QStringLiteral("Charge temperature is over range! [-40.0,55.0]"));
        ui->IDC_EDIT_CHARGETEMP->setFocus();
        return;
    }

    // 原第 263~287 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 1, 0);  else return;
    emit sendMessage(1);   // 原 WM_SENDMSG 的 wParam = 1（上报弹药条件）

    emit statusMessage(zh ? QStringLiteral("报告弹药条件发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageAmmoCondition.cpp 第 376 行）：回 EditMsg
void PageAmmoCondition::onExit()
{
    emit exitRequested();
}
