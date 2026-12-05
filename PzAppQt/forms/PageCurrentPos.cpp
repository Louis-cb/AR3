#include "PageCurrentPos.h"
#include "ui_PageCurrentPos.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include <cstring>

PageCurrentPos::PageCurrentPos(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageCurrentPos)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageCurrentPos::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageCurrentPos::onExit);

    retranslate();
}

PageCurrentPos::~PageCurrentPos()
{
    delete ui;
}

// 原 OnInitDialog()（PageCurrentPos.cpp 第 171 行）
void PageCurrentPos::reload()
{
    // 原 SetWindowText(_T("CurrentPosDlg"))：Qt 版页面是子控件，没有标题栏，忽略。

    // 原 m_editUnitCode.LimitText(2) / m_editPosNum.LimitText(2)
    //    m_editCoorX.LimitText(8) / m_editCoorY.LimitText(8)（2017-2-11 起允许负号）
    //    m_editCoorH.LimitText(5)
    ui->IDC_EDIT_UNITCODE->setMaxLength(2);
    ui->IDC_EDIT_POSNUM->setMaxLength(2);
    ui->IDC_EDIT_COORX->setMaxLength(8);
    ui->IDC_EDIT_COORY->setMaxLength(8);
    ui->IDC_EDIT_COORH->setMaxLength(5);

    // 原资源的输入限制：ES_NUMBER 只允许数字；IDC_EDIT_COORY / IDC_EDIT_COORH 在资源里
    // 是 CMyEdit（OnChar 里额外放行 '-'），所以这两个可以输入负号。
    pzLimitDigits(ui->IDC_EDIT_UNITCODE);
    pzLimitDigits(ui->IDC_EDIT_POSNUM);
    pzLimitDigits(ui->IDC_EDIT_COORX);
    pzLimitDigits(ui->IDC_EDIT_COORY, true);
    pzLimitDigits(ui->IDC_EDIT_COORH, true);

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

    // 原程序 2017-2-17 起用 GNSS 导航结果（navig_result_gnss）填当前坐标：
    //   jingdu = GDNAVIGX/1000000.0（经度，单位 0.000001 度）
    //   weidu  = GDNAVIGY/1000000.0（纬度）
    //   BLtoXY(weidu, jingdu, &utmx, &utmy) 换算成北向/东向，再四舍五入成整米。
    // 注意 H 用的是惯导结果 navig_result.GDNAVIGH（原程序如此，见 bug 说明）。
    const double jingdu = static_cast<double>(navig_result_gnss.GDNAVIGX) / 1000000.0;
    const double weidu = static_cast<double>(navig_result_gnss.GDNAVIGY) / 1000000.0;
    if (jingdu != 0 || weidu != 0) {   // 2017-2-11：有一个不为 0 就换算
        double utmx = 0.0;
        double utmy = 0.0;
        PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

        // 2017-9-25 XY 正过来了：X 取 utmx，Y 取 utmy
        ui->IDC_EDIT_COORX->setText(QString::asprintf("%ld", static_cast<long>(utmx + 0.5)));
        ui->IDC_EDIT_COORY->setText(QString::asprintf("%ld", static_cast<long>(utmy + 0.5)));
        ui->IDC_EDIT_COORH->setText(QString::asprintf("%d", navig_result.GDNAVIGH));
    }

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    ui->IDC_COMBO_POSTYPE->setFocus();   // 原 m_comboPosType.SetFocus()
}

// 原 LanguageChangePageCurPos(lParam)（PageCurrentPos.cpp 第 311 行）
void PageCurrentPos::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_CurrentPos->setText(lang.entry("EditMsgPage", 31));   // 原 lang[8].MenuUnit[31]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));      // 原 [1]
    ui->IDC_STATIC_POSTYPE->setText(lang.entry("EditMsgPage", 32));      // 原 [32]
    ui->IDC_STATIC_POSBH->setText(lang.entry("EditMsgPage", 33));        // 原 [33]
    ui->IDC_STATIC_PosZuoBiao->setText(lang.entry("EditMsgPage", 34));   // 原 [34]

    // 原 m_comboPosType.ResetContent() + 4 个 AddString（原 [35]~[38]）
    pzRefillCombo(ui->IDC_COMBO_POSTYPE,
                  QStringList() << lang.entry("EditMsgPage", 35)
                                << lang.entry("EditMsgPage", 36)
                                << lang.entry("EditMsgPage", 37)
                                << lang.entry("EditMsgPage", 38));

    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));   // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                   // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 OnBtnSenddata()（PageCurrentPos.cpp 第 82 行）
void PageCurrentPos::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原 i = UpdateData(TRUE); if(i == 0) return;
    if (!PzDdx::readUByte(ui->IDC_EDIT_POSNUM, &m_bPosNum)
        || !PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_byUnitCode)
        || !PzDdx::readShort(ui->IDC_EDIT_COORH, &m_shCoorH)
        || !PzDdx::readLong(ui->IDC_EDIT_COORX, &m_lCoorX)
        || !PzDdx::readLong(ui->IDC_EDIT_COORY, &m_lCoorY)) {
        return;
    }

    // 原程序先把界面值写进共享内存，再逐项校验（顺序照原样）
    pzSys()->position[0].POS_type = static_cast<char>(ui->IDC_COMBO_POSTYPE->currentIndex());
    pzSys()->position[0].POS_ON = static_cast<char>(m_bPosNum);
    // 2017-9-25 XY 正过来了：界面 X → xyh.x，界面 Y → xyh.y
    pzSys()->position[0].xyh.x = m_lCoorX;
    pzSys()->position[0].xyh.y = m_lCoorY;
    pzSys()->position[0].xyh.h = m_shCoorH;
    pzSys()->position[0].station_code = pzSysConfig()->selfinfo.bzzhan;

    // 原第 100~111 行：阵地类型 0~3
    if (!(pzSys()->position[0].POS_type >= 0 && pzSys()->position[0].POS_type <= 3)) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择阵地类型") : QStringLiteral("Please choose position type!"));
        return;
    }

    // 原第 113~124 行：Y 坐标范围（带号 + 非带号部分）
    if (m_lCoorY < 1000000 || m_lCoorY > 60833979 || (m_lCoorY % 1000000) > 833979) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入Y坐标数据的正确范围[1000000,60833979],非带号部分不大于833979!")
                              : QStringLiteral("Range of Y error!Y[1000000,60833979]"));
        return;
    }

    // 原第 126~137 行：H 坐标范围
    if (m_shCoorH < -200 || m_shCoorH > 5000) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入H坐标数据的正确范围[-200,5000]!")
                              : QStringLiteral("Range of H error![-200,5000]"));
        return;
    }

    // 原第 139~163 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 4, 0);  else return;
    emit sendMessage(4);   // 原 WM_SENDMSG 的 wParam = 4（上报当前位置）

    emit statusMessage(zh ? QStringLiteral("报告当前位置发送完成!") : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageCurrentPos.cpp 第 342 行）：回 EditMsg
void PageCurrentPos::onExit()
{
    emit exitRequested();
}
