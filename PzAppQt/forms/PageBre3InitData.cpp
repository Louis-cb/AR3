#include "PageBre3InitData.h"
#include "ui_PageBre3InitData.h"

#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzutil.h"

#include <QComboBox>
#include <QLineEdit>
#include <QPushButton>

#include <cstring>

PageBre3InitData::PageBre3InitData(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PageBre3InitData)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 弹种下拉框（原资源 IDD_PROPERTYPAGE_BRE3INITDATA 的 DLGINIT 段）：只有三项
    //   IDC_COMBO_danzhong = FD140 / FD220 / FD280
    // 这是制导弹界面，界面上没有 BRC3/BRC4，所以原程序用 GetCurSel()+2 换算成
    // sys->Report_brekl[0].bomb（2=FD140 3=FD220 4=FD280）。
    // 英文型号，中英文环境下写法相同，不参与语言切换。
    ui->IDC_COMBO_danzhong->clear();
    ui->IDC_COMBO_danzhong->addItems(PzText::ammoTypeTexts().mid(2, 3));
    ui->IDC_COMBO_danzhong->setCurrentIndex(-1);   // 原资源 CBS_DROPDOWN 初始无选中项

    // 原消息映射：ON_BN_CLICKED(IDC_BTN_SENDDATA) / ON_BN_CLICKED(IDC_Btn_Exit)
    //               ON_CBN_SELCHANGE(IDC_COMBO_SJSJ, OnSelchangeComboSjsj)
    connect(ui->IDC_BTN_SENDDATA, &QPushButton::clicked, this, &PageBre3InitData::onSendData);
    connect(ui->IDC_Btn_Exit, &QPushButton::clicked, this, &PageBre3InitData::onExit);
    connect(ui->IDC_COMBO_SJSJ, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PageBre3InitData::onSelchangeComboSjsj);

    retranslate();
}

PageBre3InitData::~PageBre3InitData()
{
    delete ui;
}

// 原 OnInitDialog()（PageBre3InitData.cpp 第 139 行）
void PageBre3InitData::reload()
{
    // 原 SetWindowText(_T("Bre3InitDataDlg"))：Qt 版页面是子控件，没有标题栏，忽略。

    // 原第 146 行 readdata()：从共享内存取数填表
    readdata();

    // 原第 147~152 行：弹道计算的结果直接显示到界面上
    ui->IDC_EDIT_FangXiang->setText(QString::asprintf("%4.2f", bre_zhuyuan.FangXiang));
    ui->IDC_EDIT_BIAOCHI->setText(QString::asprintf("%4.2f", bre_zhuyuan.BiaoChi));
    ui->IDC_EDIT_HangXiangJiao->setText(QString::asprintf("%4.2f", bre_zhuyuan.HangXiangJiao));

    // 原第 154~163 行：目标编号框各 4 位
    ui->IDC_EDIT_MBBH->setMaxLength(4);
    ui->IDC_EDIT_MBBH2->setMaxLength(4);
    ui->IDC_EDIT_MBBH3->setMaxLength(4);
    ui->IDC_EDIT_MBBH4->setMaxLength(4);
    ui->IDC_EDIT_MBBH5->setMaxLength(4);
    ui->IDC_EDIT_MBBH6->setMaxLength(4);
    ui->IDC_EDIT_MBBH7->setMaxLength(4);
    ui->IDC_EDIT_MBBH8->setMaxLength(4);
    ui->IDC_EDIT_MBBH9->setMaxLength(4);
    ui->IDC_EDIT_MBBH10->setMaxLength(4);

    // 原资源里这一页的编辑框都是 ES_AUTOHSCROLL（不限制字符类型），
    // 只有单位编码框是 ES_READONLY。
    pzLimitDigits(ui->IDC_EDIT_UNITCODE);
}

// 原 LanguageChangePageBre3(lParam)（PageBre3InitData.cpp 第 577 行）
void PageBre3InitData::retranslate()
{
    LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_Bre3InitData->setText(lang.entry("EditMsgPage", 9));       // 原 lang[8].MenuUnit[9]
    ui->IDC_STATIC_UNITCODE->setText(lang.entry("EditMsgPage", 1));           // 原 [1]
    ui->IDC_STATIC_TARGETNUM->setText(lang.entry("EditMsgPage", 10));         // 原 [10]
    ui->IDC_STATIC_TargetBH->setText(lang.entry("EditMsgPage", 11));          // 原 [11]
    ui->IDC_STATIC_SYDS->setText(lang.entry("EditMsgPage", 12));              // 原 [12]
    ui->IDC_STATIC_DanNum->setText(lang.entry("EditMsgPage", 13));            // 原 [13]
    ui->IDC_STATIC_BOMBTYPE->setText(lang.entry("EditMsgPage", 2));           // 原 [2]
    ui->IDC_STATIC_SHOOTTYPE->setText(lang.entry("EditMsgPage", 14));         // 原 [14]
    ui->IDC_STATIC_SJSJ->setText(lang.entry("EditMsgPage", 15));              // 原 [15]
    ui->IDC_STATIC_FangXiang->setText(lang.entry("EditMsgPage", 16));         // 原 [16]
    ui->IDC_STATIC_BiaoChi->setText(lang.entry("EditMsgPage", 17));           // 原 [17]
    ui->IDC_STATIC_HangXiangJiao->setText(lang.entry("EditMsgPage", 18));     // 原 [18]
    ui->IDC_STATIC_ZDFS->setText(lang.entry("EditMsgPage", 19));              // 原 [19]

    // 原 m_ShootType.ResetContent() + 2 个 AddString（原 [20][21]）
    pzRefillCombo(ui->IDC_COMBO_SHOOTTYPE,
                  QStringList() << lang.entry("EditMsgPage", 20)
                                << lang.entry("EditMsgPage", 21));

    // 原 m_SJSJ.ResetContent() + 2 个 AddString（原 [22][23]）
    pzRefillCombo(ui->IDC_COMBO_SJSJ,
                  QStringList() << lang.entry("EditMsgPage", 22)
                                << lang.entry("EditMsgPage", 23));

    // 原 m_ZDFS.ResetContent() + 2 个 AddString（原 [24][25]）
    pzRefillCombo(ui->IDC_COMBO_ZDFS,
                  QStringList() << lang.entry("EditMsgPage", 24)
                                << lang.entry("EditMsgPage", 25));

    ui->IDC_BTN_SENDDATA->setText(lang.entry("EditMsgPage", 6));   // 原 [6]
    ui->IDC_Btn_Exit->setText(pzPageExitText());                   // 原 lang[4].MenuUnit[15]

    pzFitChildTexts(this);
}

// 原 readdata()（PageBre3InitData.cpp 第 663 行）：“从界面读取数据”其实是把最后一个
// 制导弹射击口令 sys->kl370[ls_shoot_kl_num-1] 的内容填到界面上。
void PageBre3InitData::readdata()
{
    PLAN_LS_TASK_KL370 mytask;
    std::memset(&mytask, 0, sizeof(mytask));

    // 原程序直接取 sys->kl370[num-1]，口令个数为 0 时下标是 -1（原程序缺陷），
    // 这里先清零再取。
    const int kl_num = pzSys()->id_num.ls_shoot_kl_num;
    if (kl_num > 0) {
        mytask = pzSys()->kl370[kl_num - 1];
    }

    QLineEdit *const targetEdits[10] = {
        ui->IDC_EDIT_MBBH, ui->IDC_EDIT_MBBH2, ui->IDC_EDIT_MBBH3, ui->IDC_EDIT_MBBH4,
        ui->IDC_EDIT_MBBH5, ui->IDC_EDIT_MBBH6, ui->IDC_EDIT_MBBH7, ui->IDC_EDIT_MBBH8,
        ui->IDC_EDIT_MBBH9, ui->IDC_EDIT_MBBH10
    };
    QLineEdit *const bombNumEdits[10] = {
        ui->IDC_EDIT_SYDS, ui->IDC_EDIT_SYDS2, ui->IDC_EDIT_SYDS3, ui->IDC_EDIT_SYDS4,
        ui->IDC_EDIT_SYDS5, ui->IDC_EDIT_SYDS6, ui->IDC_EDIT_SYDS7, ui->IDC_EDIT_SYDS8,
        ui->IDC_EDIT_SYDS9, ui->IDC_EDIT_SYDS10
    };

    // 赋站码（原程序用 %x 显示）
    const BYTE byUnitCode = pzSysConfig()->selfinfo.bzzhan;
    ui->IDC_EDIT_UNITCODE->setText(QString::asprintf("%x", byUnitCode));

    // 目标个数
    ui->IDC_EDIT_TARGETNUM->setText(QString::asprintf("%d", mytask.tar_num));
    const int my_mbgs = mytask.tar_num;

    // 原第 681~690 行：10 个目标编号框先全部填 "NULL"
    for (int i = 0; i < 10; ++i) {
        targetEdits[i]->setText(QStringLiteral("NULL"));
    }

    // 原第 692~777 行：按目标个数填编号和使用弹数。
    // 原程序在这里是一大段 if(my_mbgs>=1) ... if(my_mbgs==10)，内容基本相同，
    // 这里用循环等价实现；第 9/10 个目标只在 BRE3A 弹（bomb==2）时才显示，
    // 否则编号填 "NULL"、使用弹数填 "0"（与原程序一致）。
    // 另外原程序给第 9/10 个目标格式化时用了 "%c%x%x%x\r\n"（多一个回车换行，编辑框里
    // 会看到空行），这是原程序的笔误，这里不再带 "\r\n"。
    for (int i = 0; i < my_mbgs && i < 10; ++i) {
        if (i >= 8 && mytask.bomb != 2) {
            bombNumEdits[i]->setText(QStringLiteral("0"));
            continue;
        }
        const TAR_BOMB_NUM &usebomb = mytask.usebomb[i];
        targetEdits[i]->setText(QString::asprintf("%c%x%x%x",
                                                 static_cast<char>(usebomb.target_code[0]),
                                                 usebomb.target_code[1] - '0',
                                                 usebomb.target_code[2] - '0',
                                                 usebomb.target_code[3] - '0'));
        bombNumEdits[i]->setText(QString::asprintf("%d", usebomb.bomb_num));
    }

    // 原第 1106~1127 行：弹种（界面上没有 BRC3/BRC4，所以索引减 2）、弹数、
    // 发射方式、射击时机、射击时间、制导方式
    ui->IDC_COMBO_danzhong->setCurrentIndex(mytask.bomb - 2);
    ui->IDC_EDIT_DANSHU->setText(QString::asprintf("%d", mytask.bomb_num));
    ui->IDC_COMBO_SHOOTTYPE->setCurrentIndex(mytask.shootstyle);
    ui->IDC_COMBO_SJSJ->setCurrentIndex(mytask.fire_id);

    if (mytask.fire_id == 1) {
        ui->IDC_HOUR->setText(QString::asprintf("%d", mytask.fire_time.hour));
        ui->IDC_MIN->setText(QString::asprintf("%d", mytask.fire_time.min));
        ui->IDC_SEC->setText(QString::asprintf("%d", mytask.fire_time.sec));
    } else {
        ui->IDC_HOUR->setEnabled(false);
        ui->IDC_MIN->setEnabled(false);
        ui->IDC_SEC->setEnabled(false);
    }

    ui->IDC_COMBO_ZDFS->setCurrentIndex(mytask.guidemode - 1);   // 原程序减 1
}

// 原 GetMubiao()（PageBre3InitData.cpp 第 1129 行）：把界面上的目标/弹数/射击参数
// 写回 sys->Report_brekl[0]（注意原程序是在弹种等校验之前调用的，数据先落地）。
void PageBre3InitData::GetMubiao()
{
    pzSys()->Report_brekl[0].fire_unit = pzSysConfig()->selfinfo.bzzhan;   // 站码
    pzSys()->Report_brekl[0].mbgs = static_cast<char>(m_by_mbgs);          // 目标个数

    const QString targetCodes[10] = {
        m_str_mubiao, m_str_mbbh2, m_str_mbbh3, m_str_mbbh4, m_str_mbbh5,
        m_str_mbbh6, m_str_mbbh7, m_str_mbbh8, m_str_mbbh9, m_str_mbbh10
    };
    const unsigned char bombNums[10] = {
        m_Syds, m_syds2, m_syds3, m_syds4, m_syds5,
        m_syds6, m_syds7, m_syds8, m_syds9, m_syds10
    };

    // 原第 1137~1196 行：按目标个数逐个拷 4 字节目标编号 + 使用弹数
    for (int i = 0; i < m_by_mbgs && i < 10; ++i) {
        char cFilename[4];
        std::memset(cFilename, 0, sizeof(cFilename));
        pzUnicodeToChar(targetCodes[i], cFilename, static_cast<int>(sizeof(cFilename)));
        std::memcpy(pzSys()->Report_brekl[0].usebomb[i].target_code, cFilename,
                    sizeof(pzSys()->Report_brekl[0].usebomb[i].target_code));
        pzSys()->Report_brekl[0].usebomb[i].bomb_num = bombNums[i];   // 使用弹数
    }

    // 原第 1464~1488 行：弹种（+2）、总弹数、发射方式、射击时机、射击时间、
    // 弹道计算出的方向/表尺/航向角、制导方式（+1）
    pzSys()->Report_brekl[0].bomb =
        static_cast<unsigned char>(ui->IDC_COMBO_danzhong->currentIndex() + 2);
    pzSys()->Report_brekl[0].all_num = m_zongdanshu;
    pzSys()->Report_brekl[0].shoot_style =
        static_cast<unsigned char>(ui->IDC_COMBO_SHOOTTYPE->currentIndex());
    pzSys()->Report_brekl[0].fire_id =
        static_cast<unsigned char>(ui->IDC_COMBO_SJSJ->currentIndex());
    pzSys()->Report_brekl[0].fire_time.hour = static_cast<char>(m_hour);
    pzSys()->Report_brekl[0].fire_time.min = static_cast<char>(m_min);
    pzSys()->Report_brekl[0].fire_time.sec = static_cast<char>(m_sec);
    pzSys()->Report_brekl[0].command_sign = 0;

    pzSys()->Report_brekl[0].zhuyuan.FangXiang = m_fangxiang;        // 弹道计算结果
    pzSys()->Report_brekl[0].zhuyuan.BiaoChi = m_biaochi;
    pzSys()->Report_brekl[0].zhuyuan.HangXiangJiao = m_hangxiangjiao;

    pzSys()->Report_brekl[0].zdfs =
        static_cast<char>(ui->IDC_COMBO_ZDFS->currentIndex() + 1);   // 制导方式 +1
}

// 原 OnBtnSenddata()（PageBre3InitData.cpp 第 173 行）
void PageBre3InitData::onSendData()
{
    const bool zh = (pzLangId() == 0);
    const QString title = zh ? QStringLiteral("提示") : QStringLiteral("NOTICE");

    // 原 i = UpdateData(TRUE); if(i == 0) return;
    //
    // 这里与原程序有一处**有意的差别**：原程序只要有一个数值框是空的，UpdateData(TRUE)
    // 就整体失败、OnBtnSenddata() 直接 return（连提示都没有）。本页有 10 个“使用弹数”框
    // 和 3 个时间框：目标个数小于 10 时后面几个弹数框本来就是空的，射击时机选“按指挥
    // 信号放”时 3 个时间框也是空的 —— 这两种正常操作在原程序里都会卡住（“发送数据”
    // 点了没反应）。所以本页改成逐框宽容读取：读不出来就保留原值（初值 0），
    // 再走原程序那一整套范围校验，该提示的照样提示（例如“目标个数[1,10]”）。
    PzDdx::readUByte(ui->IDC_EDIT_UNITCODE, &m_UnitCode);
    PzDdx::readUByte(ui->IDC_EDIT_TARGETNUM, &m_by_mbgs);
    PzDdx::readUByte(ui->IDC_EDIT_DANSHU, &m_zongdanshu);
    PzDdx::readInt(ui->IDC_HOUR, &m_hour);
    PzDdx::readInt(ui->IDC_MIN, &m_min);
    PzDdx::readInt(ui->IDC_SEC, &m_sec);
    PzDdx::readFloat(ui->IDC_EDIT_BIAOCHI, &m_biaochi);
    PzDdx::readFloat(ui->IDC_EDIT_FangXiang, &m_fangxiang);
    PzDdx::readFloat(ui->IDC_EDIT_HangXiangJiao, &m_hangxiangjiao);

    // 10 个“打击目标使用弹数”框：没启用（或没填）的槽位按 0 处理，
    // GetMubiao() 只把前 m_by_mbgs 个写进共享内存。
    {
        QLineEdit *const bombNumEdits[10] = {
            ui->IDC_EDIT_SYDS, ui->IDC_EDIT_SYDS2, ui->IDC_EDIT_SYDS3, ui->IDC_EDIT_SYDS4,
            ui->IDC_EDIT_SYDS5, ui->IDC_EDIT_SYDS6, ui->IDC_EDIT_SYDS7, ui->IDC_EDIT_SYDS8,
            ui->IDC_EDIT_SYDS9, ui->IDC_EDIT_SYDS10
        };
        unsigned char *const bombNumMembers[10] = {
            &m_Syds, &m_syds2, &m_syds3, &m_syds4, &m_syds5,
            &m_syds6, &m_syds7, &m_syds8, &m_syds9, &m_syds10
        };
        for (int i = 0; i < 10; ++i) {
            PzDdx::readUByte(bombNumEdits[i], bombNumMembers[i]);   // 读不出来就保持原值
        }
    }

    // 目标编号字符串（原 DDX_Text 的 CString 成员）
    m_str_mubiao = ui->IDC_EDIT_MBBH->text();
    m_str_mbbh2 = ui->IDC_EDIT_MBBH2->text();
    m_str_mbbh3 = ui->IDC_EDIT_MBBH3->text();
    m_str_mbbh4 = ui->IDC_EDIT_MBBH4->text();
    m_str_mbbh5 = ui->IDC_EDIT_MBBH5->text();
    m_str_mbbh6 = ui->IDC_EDIT_MBBH6->text();
    m_str_mbbh7 = ui->IDC_EDIT_MBBH7->text();
    m_str_mbbh8 = ui->IDC_EDIT_MBBH8->text();
    m_str_mbbh9 = ui->IDC_EDIT_MBBH9->text();
    m_str_mbbh10 = ui->IDC_EDIT_MBBH10->text();

    // 原第 184~188 行：目标个数范围。
    // 原程序的提示文案没有中英文分支（英文界面下也是中文），照原样保留。
    if (m_by_mbgs > 10 || m_by_mbgs < 1) {
        PzMsg::information(this, title, QStringLiteral("目标个数[1,10]"));
        return;
    }

    // 原第 196~373 行：逐个目标编号检查“首位必须是 M/Y/F”，
    // 出错时把该框改成默认值 M00x 并把焦点放回去，然后 return。
    // （原程序是 10 段几乎一样的代码，这里用循环等价实现。）
    QLineEdit *const targetEdits[10] = {
        ui->IDC_EDIT_MBBH, ui->IDC_EDIT_MBBH2, ui->IDC_EDIT_MBBH3, ui->IDC_EDIT_MBBH4,
        ui->IDC_EDIT_MBBH5, ui->IDC_EDIT_MBBH6, ui->IDC_EDIT_MBBH7, ui->IDC_EDIT_MBBH8,
        ui->IDC_EDIT_MBBH9, ui->IDC_EDIT_MBBH10
    };
    for (int i = 0; i < m_by_mbgs && i < 10; ++i) {
        const QString first = targetEdits[i]->text().left(1);
        if (first != QStringLiteral("M") && first != QStringLiteral("Y")
            && first != QStringLiteral("F")) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入目标编号正确格式Mxxx或者Yxxx或者Fxxx")
                                  : QStringLiteral("Serial number of target Mxxx or Yxxx or Fxxx"));
            targetEdits[i]->setText(QString::asprintf("M%03d", i + 1));   // 原 M001..M010
            targetEdits[i]->setFocus();
            return;   // 目标不正确不让发送数据
        }
    }

    // 原第 380 行：往共享内存赋值（在校验弹种之前，和原程序一致）
    GetMubiao();

    // 原第 381~394 行：界面选择弹种（0~2，对应 FD140/FD220/FD280）
    const int flag = ui->IDC_COMBO_danzhong->currentIndex();
    if (flag > 2 || flag < 0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择弹种") : QStringLiteral("Please choose Rocket type!"));
        return;
    }

    // 原第 396~425 行：总弹数范围（FD140 是 1~10，FD220/FD280 是 1~8）
    if (pzSys()->Report_brekl[0].bomb < 3) {   // BRE3A(FD140)
        if (m_zongdanshu > 10 || m_zongdanshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入FD140火箭弹的正确弹数范围[1，10]")
                                  : QStringLiteral("Quantity of rockets is over range! FD140 [1，10]"));
            return;
        }
    } else if (pzSys()->Report_brekl[0].bomb == 3 || pzSys()->Report_brekl[0].bomb == 4) {
        if (m_zongdanshu > 8 || m_zongdanshu < 1) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入FD220/FD280火箭弹的正确弹数范围[1，8]")
                                  : QStringLiteral("Quantity of rockets is over range! FD220/FD280[1，8]"));
            return;
        }
    }

    // 原第 427~438 行：发射方式 0~1
    // （原程序写的是 !(x >= 0 && x <= 1)，x 是无符号 char，>=0 恒成立，这里只判上界；
    //   下拉框没选中时 GetCurSel() 返回 -1，赋给无符号 char 是 255，同样会被判为超界。）
    if (pzSys()->Report_brekl[0].shoot_style > 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择发射方式") : QStringLiteral("Please choose Firing Mode!"));
        return;
    }

    // 原第 440~451 行：射击时机 0~1（同上）
    if (pzSys()->Report_brekl[0].fire_id > 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择射击时机") : QStringLiteral("Please choose Fire window!"));
        return;
    }

    // 原第 453~492 行：按规定时间放（fire_id==1）时才校验时/分/秒
    if (pzSys()->Report_brekl[0].fire_id == 1) {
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
        if (m_sec > 59 || m_sec < 0) {
            PzMsg::information(this, title,
                               zh ? QStringLiteral("请输入秒数的正确范围[0，59]")
                                  : QStringLiteral("Second is over range![0，59]"));
            return;
        }
    }

    // 原第 494~531 行：表尺/方位/航向角（用的是弹道计算结果 bre_zhuyuan，不是界面值）
    if (bre_zhuyuan.BiaoChi > 6000.0 || bre_zhuyuan.BiaoChi < 0.0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入表尺的正确范围[0.0，6000.0]")
                              : QStringLiteral("Elevation is over range![0.0，6000.0]"));
        return;
    }
    if (bre_zhuyuan.FangXiang > 6000.0 || bre_zhuyuan.FangXiang < 0.0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入方位的正确范围[0.0，6000.0]")
                              : QStringLiteral("Azimuth is over range![0.0，6000.0]"));
        return;
    }
    // 2017-6-14：航向角上限由 6400 改为 6000
    if (bre_zhuyuan.HangXiangJiao > 6000.0 || bre_zhuyuan.HangXiangJiao < 0.0) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请输入航向角的正确范围[0.0，6000.0]")
                              : QStringLiteral("Course angle is over range![0.0，6000.0]"));
        return;
    }

    // 原第 532~543 行：制导方式 1~2
    if (pzSys()->Report_brekl[0].zdfs > 2 || pzSys()->Report_brekl[0].zdfs < 1) {
        PzMsg::information(this, title,
                           zh ? QStringLiteral("请选择制导方式") : QStringLiteral("Please choose navigation mode!"));
        return;
    }

    // 原第 545~569 行：hWnd = ::FindWindow(NULL, _T("MainDlg"));
    //                    if (hWnd != NULL) pWnd->SendMessage(WM_SENDMSG, 7, 0);  else return;
    emit sendMessage(7);   // 原 WM_SENDMSG 的 wParam = 7（上报开始诸元 FD140/FD220/FD280）

    emit statusMessage(zh ? QStringLiteral("报告开始诸元（FD140/FD220/FD280）发送完成!")
                          : QStringLiteral("Send finish!"));
}

// 原 OnBtnExit()（PageBre3InitData.cpp 第 627 行）：回 EditMsg
void PageBre3InitData::onExit()
{
    emit exitRequested();
}

// 原 OnSelchangeComboSjsj()（PageBre3InitData.cpp 第 644 行，2015-7-27 加）：
//   射击时机选“按指挥信号放”(0) 时，时/分/秒三个框不可用。
void PageBre3InitData::onSelchangeComboSjsj(int)
{
    const int flag = ui->IDC_COMBO_SJSJ->currentIndex();
    const bool enabled = (flag != 0);
    ui->IDC_HOUR->setEnabled(enabled);
    ui->IDC_MIN->setEnabled(enabled);
    ui->IDC_SEC->setEnabled(enabled);
}
