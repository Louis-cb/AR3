#include "Ddjs.h"
#include <QFocusEvent>
#include <QTimer>
#include <QDir>
#include <QApplication>
#include "ui_Ddjs.h"
#include "DDmubiao.h"
#include "language.h"
#include "pzdata.h"
#include "pzddjs.h"     // PzDdjs：原 Ddjs.cpp 的弹道解算部分（DDbegin/DDend/各弹种解算）
#include "pzddxz.h"     // PzDdxz：原 Ddxz.cpp 的弹道射角修正（已平移）
#include "pzfont.h"
#include "pzpaths.h"
#include "pzprotocol.h" // PzProtocol：协议层（原 CPzAppDlgDlg，含 requestRefresh 信号）
#include "pzutil.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QFileInfo>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>

#include <cstdio>
#include <cstring>

// 弹种下拉框的 5 个选项：来自原资源 PzAppDlg.rc 的 IDD_DLG_DDJS DLGINIT 段，
// 顺序不能改——原程序用下拉框索引判断弹种（0 BRC3、1 BRC4、2 FD140、3 FD220、4 FD280）。
static const char *kAmmoTypes[] = { "BRC3", "BRC4", "FD140", "FD220", "FD280" };

// 构造函数：完成原 CDdjs::OnInitDialog() 里与界面显示有关的全部初始化，
// 并把 6 个按钮接到弹道解算类 PzDdjs 上（原消息映射里的 ON_BN_CLICKED）。
Ddjs::Ddjs(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::Ddjs)
    , m_pzddjs(new PzDdjs(this))
{

    ui->setupUi(this);
    pzApplyFixedFont(this);
    std::memset(&m_ddin, 0, sizeof(m_ddin));

    // 1) 先建列表框列头（列数确定后 LanguageManager 才能按语言表刷新列标题）
    initFileList();

    // 2) 填充弹种下拉框。其余下拉框（气象/目标/阵地/数据获取方式）的候选项在
    //    Language.ini 的语言表里有对应词条，由 LanguageManager::apply() 统一填充。
    initAmmoTypeCombo();
    LanguageManager::instance().apply();

    // 3) 原 OnInitDialog 的默认值与灰显设置
    initDefaults();

    // 4) 原消息映射里的三个交互：
    //    ON_CBN_SELCHANGE(IDC_COMBO_danzhong, OnSelchangeCOMBOdanzhong)
    //    ON_CBN_SELCHANGE(IDC_COMBO_zhendi,   OnSelchangeCOMBOzhendi)
    //    ON_CBN_KILLFOCUS(IDC_COMBO_tyle,     OnKillfocusCOMBOtyle)
    connect(ui->IDC_COMBO_danzhong, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &Ddjs::onAmmoTypeChanged);
    connect(ui->IDC_COMBO_zhendi, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &Ddjs::onZhendiSourceChanged);
    // Qt 没有“组合框失去焦点”信号，用 activated（用户选择后触发）等价实现：
    // 原程序的 KILLFOCUS 也是在用户选完、焦点移开时执行一次自动获取/手动输入流程。
    // 原程序是 CBN_KILLFOCUS（离开下拉框才触发），不是选中即触发。
    // 这里改为给下拉框装事件过滤器，在 FocusOut 时调用 onDataGetModeChanged()，
    // 语义与原程序一致（选完"手动输入数据"后点别处才弹多目标输入对话框）。
    ui->IDC_COMBO_tyle->installEventFilter(this);
    // 原程序只有 CBN_KILLFOCUS；Qt 里"从列表选中"后焦点往往仍停在该下拉框，
    // 点别处不一定有 FocusOut，所以选中时也立即执行一次（force=true）。
    connect(ui->IDC_COMBO_tyle, QOverload<int>::of(&QComboBox::activated),
            this, [this](int) {
                // 延迟一拍：让下拉弹层先关闭，再从信号里起模态对话框，避免重入引起的怪现象
                QTimer::singleShot(0, this, [this]() { applyDataGetMode(true); });
            });
    connect(ui->IDC_Btn_LookMet0, &QPushButton::clicked, this, &Ddjs::onLookMet);

    // 5) 原消息映射里的 6 个按钮（原来一个都没接，所以界面算不出结果）：
    //    ON_BN_CLICKED(IDC_BUTTON_DDCSJS,  OnDDbeginDll)      弹道参数计算(P)
    //    ON_BN_CLICKED(IDC_BUTTON_DDJS,    OnDDJiSuan)        弹道解算(C)
    //    ON_BN_CLICKED(IDC_BUTTON_BuildFile, Onfile)          生成装定文件(B)
    //    ON_BN_CLICKED(IDC_BUTTON_SendFile, OnSendFile)       发送装定数据(S)
    //    ON_BN_CLICKED(IDC_BUTTON_SendData, OnSendPaoData)    发送调炮数据(Q)
    //    ON_BN_CLICKED(IDC_BUTTON_SendDzDs, OnBUTTONSendDzDs) 发送弹种弹数(W)
    connect(ui->IDC_BUTTON_DDCSJS, &QPushButton::clicked, this, &Ddjs::onDdBeginClicked);
    connect(ui->IDC_BUTTON_DDJS, &QPushButton::clicked, this, &Ddjs::onDdJiSuanClicked);
    connect(ui->IDC_BUTTON_BuildFile, &QPushButton::clicked, this, &Ddjs::onBuildFileClicked);
    connect(ui->IDC_BUTTON_SendFile, &QPushButton::clicked, this, &Ddjs::onSendFileClicked);
    connect(ui->IDC_BUTTON_SendData, &QPushButton::clicked, this, &Ddjs::onSendPaoDataClicked);
    connect(ui->IDC_BUTTON_SendDzDs, &QPushButton::clicked, this, &Ddjs::onSendDzDsClicked);

    // 6) 弹道解算类 → 界面：提示栏 / 结果刷新 / 火炮信息刷新
    connect(m_pzddjs, &PzDdjs::statusMessage, this, &Ddjs::statusMessage);
    connect(m_pzddjs, &PzDdjs::resultsReady, this, &Ddjs::applyOutput);
    // 原 PzDdxz 里给 GunInfoDlg 发 WM_GUNINFO(16,1)：本界面不处理，交给主界面的提示栏
    // （GunInfo 页现在由 MainWindow 统一刷新）。

    // 7) 原 ON_MESSAGE(WM_DDJS, OnDDJSMsg)：协议层收到 0x68/0x69/0x6b/0x6c/0x6d 回执后
    //    会发 requestRefresh((PzPageDdjs<<16)|wParam, lParam)——等价于原程序
    //    FindWindow("DdjsDlg")+SendMessage(WM_DDJS,wParam,lParam)。
    connect(&PzProtocol::instance(), &PzProtocol::requestRefresh,
            this, &Ddjs::onProtocolRefresh);

    // 8) 原 ON_NOTIFY(NM_DBLCLK, IDC_LIST_ShowFile, OnDblclkLISTShowFile)：双击用记事本打开
    connect(ui->IDC_LIST_ShowFile, &QTableWidget::cellDoubleClicked,
            this, &Ddjs::onFileListDoubleClicked);





    // 按当前语言刷一遍。4 个下拉框（气象/数据获取方式/阵地坐标/目标）的候选内容由
    // retranslate() 按原 LanguageChangeDDJS() 重建（第一个是空串占位项）；
    // 不能只靠 LanguageManager::apply()——它只按 langdata 词条填，没有空占位项，
    // 也不设置 currentIndex，会把 IDC_COMBO_tyle 变成 2 项且 index=-1，
    // 导致 OnKillfocusCOMBOtyle 的"自动/手动"分支都进不去。
    retranslate();
}

Ddjs::~Ddjs()
{
    delete ui;
}

// 对应原 CDdjs::ListShow()：
// 原程序用 CListCtrl::InsertColumn 建立 4 列；Qt 用 QTableWidget 的列头实现。
// 文字与语言表 IDC_LIST_ShowFile 前 4 条一致，按当前语言填写，F9 时由 LanguageManager 再刷新。
void Ddjs::initFileList()
{
    QTableWidget *list = ui->IDC_LIST_ShowFile;
    list->clear();
    list->setColumnCount(4);
    list->setRowCount(0);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 原列表是只读的
    list->setSelectionBehavior(QAbstractItemView::SelectRows);   // LVS_EX_FULLROWSELECT
    list->setShowGrid(true);                                     // LVS_EX_GRIDLINES
    list->verticalHeader()->setVisible(false);

    const QStringList headers = QStringList()
        << QStringLiteral("弹种")
        << QStringLiteral("编号")
        << QStringLiteral("生成文件名")
        << QStringLiteral("返回结果(H清空)");
    for (int col = 0; col < headers.size(); ++col) {
        list->setHorizontalHeaderItem(col, new QTableWidgetItem(headers.at(col)));
    }
    // 原程序列宽：80 / 50 / 200 / 280
    list->setColumnWidth(0, 80);
    list->setColumnWidth(1, 50);
    list->setColumnWidth(2, 200);
    list->setColumnWidth(3, 280);
}

// 弹种下拉框：原 DLGINIT 的 5 项都是英文型号，中英文环境下内容相同。
// 这里直接补进去，保证即使不经过 LanguageManager 也不会是空框。
void Ddjs::initAmmoTypeCombo()
{
    ui->IDC_COMBO_danzhong->clear();
    for (const char *ammo : kAmmoTypes) {
        ui->IDC_COMBO_danzhong->addItem(QString::fromLatin1(ammo));
    }
}

// 对应原 CDdjs::OnInitDialog() 中除窗口定位外的全部初始化：
// 各种输入框的字符数限制、按钮灰显、弹种/弹数/复选框/下拉框的初值。
void Ddjs::initDefaults()
{
    // 目标坐标 X/Y 允许负号，限 8 位；高程限 5 位（原 LimitText）
    ui->IDC_EDIT_mubiaoX->setMaxLength(8);
    ui->IDC_EDIT_mubiaoY->setMaxLength(8);
    ui->IDC_EDIT_mubiaoH->setMaxLength(5);
    ui->IDC_EDIT_zhendiX->setMaxLength(8);
    ui->IDC_EDIT_zhendiY->setMaxLength(8);
    ui->IDC_EDIT_zhendiH->setMaxLength(5);

    // 原程序启动时这些按钮都不可用，等弹种选择/计算完成后才逐步放开
    ui->IDC_BUTTON_DDCSJS->setEnabled(false);       // 弹道参数计算
    ui->IDC_Btn_LookMet0->setEnabled(false);        // 查看气象
    ui->IDC_BUTTON_DDJS->setEnabled(false);         // 弹道解算
    ui->IDC_BUTTON_BuildFile->setEnabled(false);    // 生成装定文件
    ui->IDC_BUTTON_SendFile->setEnabled(false);     // 发送装定数据
    ui->IDC_BUTTON_SendData->setEnabled(false);     // 发送调炮数据
    ui->IDC_BUTTON_SendDzDs->setEnabled(false);     // 发送弹种弹数

    // 弹种默认 FD280（索引 4），弹数默认 1，是否计算系数/是否有控默认勾选
    ui->IDC_COMBO_danzhong->setCurrentIndex(4);
    ui->IDC_EDIT_danNum->setText(QStringLiteral("1"));
    ui->IDC_CHECK_YouKong->setChecked(true);
    ui->IDC_CHECK_K1K2->setChecked(true);

    // 气象默认“标准气象”，数据获取方式默认空项
    ui->IDC_COMBO_QX->setCurrentIndex(0);
    ui->IDC_COMBO_tyle->setCurrentIndex(0);

    // 遮蔽物高/炮遮距离初值
    ui->IDC_EDIT_zhebiGao->setText(QStringLiteral("5"));
    ui->IDC_EDIT_paozheJuLi->setText(QStringLiteral("3000"));

    // 炮目距离/炮目方向/地理纬度初值
    ui->IDC_EDIT_JuLi->setText(QStringLiteral("0"));
    ui->IDC_EDIT_FangXiang->setText(QStringLiteral("0"));
    ui->IDC_EDIT_weidu->setText(QStringLiteral("0"));


    // 执行一次弹种切换逻辑，让界面状态与默认弹种一致
    onAmmoTypeChanged();
    // 【临时诊断】把初始化后的使能状态写文件，确认 resetForAmmoType 生效

}

// 原 CDdjs::DeleteData() 里与界面有关的部分：清空上一次的解算结果。
// 原函数还会删掉多目标/气象的临时数据文件，那部分属于弹道库，未迁。
void Ddjs::clearResults()
{
    ui->IDC_K1->clear();
    ui->IDC_Outk2->clear();
    ui->IDC_FAI->clear();
    ui->IDC_T->clear();
    ui->IDC_EDIT_OutShexiang->clear();
    ui->IDC_EDIT_OutShejiao->clear();
    ui->IDC_EDIT_zuobiaobei->clear();
    ui->IDC_EDIT_bianwei->clear();
    ui->IDC_EDIT_bianxing->clear();
}

// 对应原 CDdjs::OnSelchangeCOMBOdanzhong()：
// 弹种变化后清空上一次的计算结果，并按弹种决定“数据获取方式”等控件的可用性。
// 对应原 CDdjs::DeleteData()（原 Ddjs.cpp 第 2856~2972 行）。
// 原函数名叫 DeleteData，实际做两件事：
//   1) **按弹种放开/禁止输入区**——这是本函数存在的根本原因，原程序靠它决定
//      "目标/阵地 X/Y/H 能不能手动输入"：
//        danflag 2/3/4（FD140/FD220/FD280，原 BRE3A/BRE6/BRE8）：全部禁止
//        danflag 0/1  （BRC3/BRC4，简控弹）                          ：全部放开
//   2) 把上一次解算留下的所有输入/输出清空（坐标清零、弹数=1、遮蔽高=5、炮遮距离=3000…）
// 原程序在 OnSelchangeCOMBOdanzhong() 的第一行就调它，所以这里也必须在弹种切换时先调。
// 原程序是 MFC 控件，禁用后文字自动变灰；Qt 默认样式下 QLineEdit 禁用态和可用态
// 差别很小（本界面里几乎看不出来），所以这里显式给一个灰底灰字，避免误以为可以输入。
static void pzSetEditable(QLineEdit *edit, bool on)
{
    if (edit == nullptr) {
        return;
    }
    edit->setReadOnly(!on);
    edit->setEnabled(on);
    edit->setStyleSheet(on ? QString()
                           : QStringLiteral("QLineEdit{background:#e6e6e6;color:#808080;}"));
}

void Ddjs::resetForAmmoType()
{
    const int flag = ui->IDC_COMBO_danzhong->currentIndex();   // 原 GetCurSel()

    if (flag == 3 || flag == 2 || flag == 4) {
        // 制导弹（原 BRE6/BRE3A/BRE8）：只能用多目标界面给定诸元，本页输入全部禁止
        ui->IDC_CHECK_YouKong->setEnabled(false);
        ui->IDC_CHECK_TeZhengDian->setEnabled(false);
        ui->IDC_CHECK_K1K2->setEnabled(false);
        ui->IDC_CHECK_Shejiao->setEnabled(false);
        ui->IDC_EDIT_zhebiGao->setEnabled(false);
        ui->IDC_EDIT_paozheJuLi->setEnabled(false);
        ui->IDC_EDIT_givenShejiao->setEnabled(false);
        pzSetEditable(ui->IDC_EDIT_mubiaoX, false);
        pzSetEditable(ui->IDC_EDIT_mubiaoY, false);
        pzSetEditable(ui->IDC_EDIT_mubiaoH, false);
        pzSetEditable(ui->IDC_EDIT_zhendiX, false);
        pzSetEditable(ui->IDC_EDIT_zhendiY, false);
        pzSetEditable(ui->IDC_EDIT_zhendiH, false);
    } else if (flag == 1 || flag == 0) {
        // 简控弹（原 BRC3/BRC4）：本页手动输入，坐标框必须可用
        ui->IDC_CHECK_YouKong->setEnabled(true);
        ui->IDC_CHECK_TeZhengDian->setEnabled(true);
        ui->IDC_CHECK_K1K2->setEnabled(true);
        ui->IDC_CHECK_Shejiao->setEnabled(true);
        ui->IDC_EDIT_zhebiGao->setEnabled(true);
        ui->IDC_EDIT_paozheJuLi->setEnabled(true);
        ui->IDC_EDIT_givenShejiao->setEnabled(true);
        pzSetEditable(ui->IDC_EDIT_mubiaoX, true);
        pzSetEditable(ui->IDC_EDIT_mubiaoY, true);
        pzSetEditable(ui->IDC_EDIT_mubiaoH, true);
        pzSetEditable(ui->IDC_EDIT_zhendiX, true);
        pzSetEditable(ui->IDC_EDIT_zhendiY, true);
        pzSetEditable(ui->IDC_EDIT_zhendiH, true);
    }

    // ---- 清空（原 2898~2958）----
    ui->IDC_EDIT_mubiaoX->setText(QStringLiteral("0"));
    ui->IDC_EDIT_mubiaoY->setText(QStringLiteral("0"));
    ui->IDC_EDIT_mubiaoH->setText(QStringLiteral("0"));
    ui->IDC_EDIT_zhendiX->setText(QStringLiteral("0"));
    ui->IDC_EDIT_zhendiY->setText(QStringLiteral("0"));
    ui->IDC_EDIT_zhendiH->setText(QStringLiteral("0"));

    ui->IDC_EDIT_danzhong->setText(QStringLiteral("0"));
    ui->IDC_EDIT_yaozhong->setText(QStringLiteral("0"));
    ui->IDC_EDIT_yaowen->setText(QStringLiteral("0.0"));

    ui->IDC_EDIT_danNum->setText(QStringLiteral("1"));
    ui->IDC_EDIT_JuLi->setText(QStringLiteral("0"));
    ui->IDC_EDIT_FangXiang->setText(QStringLiteral("0"));
    ui->IDC_EDIT_weidu->setText(QStringLiteral("0"));
    ui->IDC_EDIT_zhebiGao->setText(QStringLiteral("5"));
    ui->IDC_EDIT_paozheJuLi->setText(QStringLiteral("3000"));
    ui->IDC_EDIT_givenShejiao->setText(QStringLiteral("0"));
    ui->IDC_EDIT_OutShejiao->setText(QStringLiteral("0"));
    ui->IDC_EDIT_OutShexiang->setText(QStringLiteral("0"));
    ui->IDC_K1->setText(QStringLiteral("0"));
    ui->IDC_Outk2->setText(QStringLiteral("0"));
    ui->IDC_FAI->setText(QStringLiteral("0"));
    ui->IDC_T->setText(QStringLiteral("0"));
    ui->IDC_EDIT_bianxing->setText(QStringLiteral("0"));
    ui->IDC_EDIT_bianwei->setText(QStringLiteral("0"));
    ui->IDC_EDIT_zuobiaobei->setText(QStringLiteral("0"));

    // 原程序 SetCurSel 不触发 CBN_SELCHANGE；Qt 的 setCurrentIndex 会，
    // 所以这里必须屏蔽信号，否则会递归回到本函数 / onDataGetModeChanged()。
    {
        const QSignalBlocker b1(ui->IDC_COMBO_tyle);
        const QSignalBlocker b2(ui->IDC_COMBO_QX);
        const QSignalBlocker b3(ui->IDC_COMBO_mubiao);
        ui->IDC_COMBO_tyle->setCurrentIndex(0);
        ui->IDC_COMBO_QX->setCurrentIndex(0);
        ui->IDC_COMBO_mubiao->setCurrentIndex(0);
    }

    // 【合理化修正 1】原程序在"手动 + 制导弹"里会把 目标 / 阵地坐标 / 遮蔽顶 三个下拉禁用，
    // 但切回"自动获取数据"时只恢复"阵地坐标"，"目标"和"遮蔽顶"会一直是灰的。
    // 这里在每次重进数据获取流程时把三个下拉以及"弹数"框一并恢复（弹数框由自动/手动分支再决定是否禁用）。
    ui->IDC_COMBO_mubiao->setEnabled(true);
    ui->IDC_COMBO_zhendi->setEnabled(true);
    // 遮蔽顶下拉保持原程序行为：.rc 里没有条目、代码里只有 EnableWindow(FALSE)，永远灰显
    ui->IDC_COMBO_zhebiding->setEnabled(false);
    ui->IDC_EDIT_danNum->setEnabled(true);

    ui->IDC_STATIC_Infor->setText(QString());
    ui->IDC_LIST_ShowFile->setRowCount(0);      // 原 m_pList->DeleteAllItems()

    // 原 2963~2969：清完之后所有解算/发送类按钮重新变灰
    ui->IDC_BUTTON_DDCSJS->setEnabled(false);
    ui->IDC_Btn_LookMet0->setEnabled(false);
    ui->IDC_BUTTON_DDJS->setEnabled(false);
    ui->IDC_BUTTON_BuildFile->setEnabled(false);
    ui->IDC_BUTTON_SendFile->setEnabled(false);
    ui->IDC_BUTTON_SendData->setEnabled(false);
    ui->IDC_BUTTON_SendDzDs->setEnabled(false);
}

void Ddjs::onAmmoTypeChanged()
{
    const int danflag = ui->IDC_COMBO_danzhong->currentIndex();

    // 原 CDdjs::OnSelchangeCOMBOdanzhong()（原 Ddjs.cpp 第 288~327 行）
    //   danflag = ((CComboBox*)GetDlgItem(IDC_COMBO_danzhong))->GetCurSel();
    //   DeleteData();                                  // ← 第 1 步，清空 + 按弹种放开/禁止输入
    //   GetDlgItem(IDC_COMBO_zhendi)->EnableWindow(true);
    //   ...
    // danflag 是工程级全局量（DDmubiao / 取点方式 / InitSetting 都读它），定义在 pzdata.cpp。
    ::danflag = danflag;

    // 第 1 步：清空 + 使能（原 DeleteData()）——这一步之前漏了，导致坐标框永远是灰的
    resetForAmmoType();
    // 弹种变了：清掉"数据获取方式"去重记录，让下次失焦/选中重新执行一遍
    m_lastTyle = -1;
    m_lastZhendi = -1;

    ui->IDC_COMBO_zhendi->setEnabled(true);   // 原 293：阵地坐标来源始终可选

    if (danflag == 0) {
        // BRC3
        { const QSignalBlocker b(ui->IDC_COMBO_tyle); ui->IDC_COMBO_tyle->setCurrentIndex(2); }
        ui->IDC_COMBO_tyle->setEnabled(true);
        ui->IDC_BUTTON_DDCSJS->setEnabled(true);
    } else if (danflag == 1) {
        // BRC4
        { const QSignalBlocker b(ui->IDC_COMBO_tyle); ui->IDC_COMBO_tyle->setCurrentIndex(2); }
        ui->IDC_COMBO_tyle->setEnabled(true);
        ui->IDC_BUTTON_DDCSJS->setEnabled(true);
    } else if (danflag == 2) {
        // FD140（原 BRE3A）
        ui->IDC_COMBO_tyle->setEnabled(true);
    } else if (danflag == 3) {
        // FD220（原 BRE6）
        ui->IDC_COMBO_tyle->setEnabled(true);
    } else if (danflag == 4) {
        // FD280（原 BRE8）
        ui->IDC_COMBO_tyle->setEnabled(true);
    }

    ui->IDC_EDIT_danNum->setEnabled(true);    // 原 326
}

// 对应原 CDdjs::OnSelchangeCOMBOzhendi()：
// 记下阵地坐标来源（zdflagGNSS，跨界面共享），并按来源发一条取坐标命令：
//   0 = GNSS  → 0xA9 0xF8 (danflag==2 ? 0xBE : 0x37)   给 GNSS 定位装置（Aim[5]）
//   1 = 惯导  → 0xA5                                   给惯性导航装置（Aim[4]）
void Ddjs::onZhendiSourceChanged()
{
    const int zdflagin = ui->IDC_COMBO_zhendi->currentIndex();
    ::zdflagGNSS = zdflagin;   // 原第 3179 行：zdflagGNSS=zdflagin;

    QByteArray frame;
    QString what;
    if (zdflagin == 0) {
        // 原 pSend.Data[0]=0xA9; Data[1]=0xF8; Data[2] 由弹种决定
        frame.append(static_cast<char>(0xA9));
        frame.append(static_cast<char>(0xF8));
        frame.append(static_cast<char>((::danflag == 2) ? 0xBE : 0x37));
        what = QStringLiteral("取 GNSS 阵地坐标");
    } else if (zdflagin == 1) {
        // 原 pSend.Data[0]=0xA5;（取导航信息）
        frame.append(static_cast<char>(0xA5));
        what = QStringLiteral("取惯导导航信息");
    } else {
        return;   // 其他选项原程序不发帧
    }
    emit sendCanCommand(frame, what);
}

// 原 CDdjs::OnKillfocusCOMBOtyle()：
//   1 = 自动获取数据：从共享内存取阵地/目标数据，判断安全区、同步弹种与弹数；
//   2 = 手动输入数据：制导弹（FD140/220/280）打开“弹道多目标数据输入”界面，
//                     简控弹（BRC3/BRC4）直接用 GNSS/惯导的定位结果填阵地坐标。
void Ddjs::onDataGetModeChanged()
{
    applyDataGetMode(true);   // 外部显式调用（兼容旧入口）一律强制执行
}

void Ddjs::applyDataGetMode(bool force)
{
    // 去重：选中(activated) 与 失焦(FocusOut) 两个入口都会进来，
    // 若两个下拉框的值与上次处理时相同，就不再重复执行（否则会反复弹多目标对话框）。
    {
        const int tyleNow = ui->IDC_COMBO_tyle->currentIndex();
        const int zdNow = ui->IDC_COMBO_zhendi->currentIndex();
        if (!force && (tyleNow == m_lastTyle) && (zdNow == m_lastZhendi)) {
            return;
        }
        m_lastTyle = tyleNow;
        m_lastZhendi = zdNow;
    }

    // 防重入（见头文件 m_inDataGetMode 注释）：模态对话框会让本下拉框再收到 FocusOut。
    if (m_inDataGetMode) {
        return;
    }
    struct PzDataGetModeGuard {
        bool *flag;
        explicit PzDataGetModeGuard(bool *f) : flag(f) { *flag = true; }
        ~PzDataGetModeGuard() { *flag = false; }
    } pzDataGetModeGuard(&m_inDataGetMode);

    const int tyleflag = ui->IDC_COMBO_tyle->currentIndex();
    const int zdflagin = ui->IDC_COMBO_zhendi->currentIndex();

    // 原 DeleteData() + m_danshu=0，并把两个下拉框的选中项复位
    const int keepTyle = tyleflag;
    const int keepZhendi = zdflagin;
    clearResults();
    m_danshu = 0;
    ui->IDC_COMBO_tyle->setCurrentIndex(keepTyle);
    ui->IDC_COMBO_zhendi->setCurrentIndex(keepZhendi);

    // 【合理化修正 1（入口版）】原程序只在"切弹种"时走 DeleteData()，切"数据获取方式"时
    // 不会恢复"手动 + 制导弹"里被禁用的 目标 / 阵地坐标 / 遮蔽顶 三个下拉，于是它们一直灰着。
    // 这里在每次进入本流程时先把三个下拉和弹数框全部放开，再由下面的分支按需要收紧。
    ui->IDC_COMBO_mubiao->setEnabled(true);
    ui->IDC_COMBO_zhendi->setEnabled(true);
    // 遮蔽顶下拉保持原程序行为：无条目、永久灰显（原代码只有一句 EnableWindow(FALSE)）
    ui->IDC_COMBO_zhebiding->setEnabled(false);
    ui->IDC_EDIT_danNum->setEnabled(true);

    if (tyleflag == 1) {
        // ---- 自动获取数据 ----

        // 原第 3365~3378 行：if(zdflagin<0 ||zdflagin>3) { 提示；SetCurSel(0); return; }
        if (zdflagin < 0 || zdflagin > 3) {
            const bool zh = LanguageManager::instance().isChinese();
            PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                               zh ? QStringLiteral("请选择阵地坐标的来源")
                                  : QStringLiteral("Please source of Position"));
            ui->IDC_COMBO_tyle->setCurrentIndex(0);   // 防止忘记选择“自动获取数据”
            return;
        }

        // ------------------------------------------------------------------
        // 原第 3379~3381 行：
        //     dandxz =new CDdxz();	///弹道射角修正20101203
        //     ddin=dandxz->GetSharedData(zdflagin);
        //     delete dandxz;//2016-8-5
        // PzDdxz 是普通类（不需要单例），这里在栈上构造、出作用域自动析构，
        // 与原来的 new/delete 等价；GetSharedData() 按 zdflagin 从 pzSys()
        // （原共享内存 sys）与 navig_result/navig_result_gnss 里汇总出
        // “阵地坐标 + 各目标坐标 + 各目标弹数”，即原来的 ddin。
        // ------------------------------------------------------------------
        {
            PzDdxz ddxz;
            // 原 GetSharedData() 里那些 AfxMessageBox（无GNSS获取的阵地数据 /
            // 无报文数据! / 无此目标编号对应的目标坐标! …）已改成信号，
            // 这里直接转到本界面的 statusMessage（MainWindow 接提示栏）。
            connect(&ddxz, &PzDdxz::statusMessage, this, &Ddjs::statusMessage);
            m_ddin = ddxz.GetSharedData(zdflagin);   // 原 ddin=dandxz->GetSharedData(zdflagin);
        }

        // 原第 3383 行：DealWithSafeArea(ddin);//2015-7-30 add yunshuijing
        dealWithSafeArea(m_ddin);

        // 原第 3385~3397 行：把报文里的弹种换算成火控这边的弹种顺序
        // 注意:指挥车的弹种顺序BRC4，BRC3、BRE3A。。。火控的顺序是BRC3、BRC4、BRE3...
        ::danflag = dm_state.danzhong;
        if (dm_state.danzhong == 0) {
            ::danflag = 1;
        } else if (dm_state.danzhong == 1) {
            ::danflag = 0;
        } else {
            ::danflag = dm_state.danzhong;
        }

        // 原第 3398~3414 行。//////2017-2-17 add 用来判断ddin是否有数据
        //
        // 注意：原程序用 CComboBox::SetCurSel()，它**不会**发 CBN_SELCHANGE；
        // 而 Qt 的 setCurrentIndex() 会发 currentIndexChanged（→ onAmmoTypeChanged()：
        // 再清一次结果、并把“数据获取方式”改成 2），所以这里用 QSignalBlocker
        // 屏蔽信号，保持和原程序一样“只改显示、不触发弹种切换流程”。
        {
            const QSignalBlocker blocker(ui->IDC_COMBO_danzhong);
            if (m_ddin.mubiaoNum == 0) {
                ui->IDC_COMBO_danzhong->setCurrentIndex(4);
            } else {
                ui->IDC_COMBO_danzhong->setCurrentIndex(::danflag);   //////设定为报文弹种
                ui->IDC_COMBO_zhendi->setEnabled(true);//设置
                for (int i = 0; i < m_ddin.mubiaoNum; i++) {
                    m_danshu = m_danshu + m_ddin.danNum[i];
                }
                m_zhendiX = m_ddin.zhendiX;
                m_zhendiY = m_ddin.zhendiY;
                m_zhendiH = m_ddin.zhendiH;
                ui->IDC_EDIT_danNum->setEnabled(false);//设置
            }
        }

        // 原第 3416 行：UpdateData(FALSE);	//界面刷新
        refreshFromDdin();
        finishDataGetMode();   // 原第 3519~3542 行（放行“弹道参数计算”）
        return;
    }

    if (tyleflag != 2) {
        // 0 = 空项：原程序不进任何分支，但仍会走到第 3519 行的收尾代码
        finishDataGetMode();
        return;
    }

    // ---- 手动输入数据 ----
    if (::danflag == 2 || ::danflag == 3 || ::danflag == 4) {
        // 制导弹：进“弹道多目标数据输入”界面，回来读 multiobjective.txt
        openMultiTargetDialog();

        ui->IDC_COMBO_mubiao->setEnabled(false);
        ui->IDC_COMBO_zhendi->setEnabled(false);
        ui->IDC_COMBO_zhebiding->setEnabled(false);
        // 【合理化修正 2】原程序手动+制导弹时不禁用"弹数"框，而 ReadMubiaoFile()
        // 会把弹数写成各目标弹数之和（原 ReadMubiaoFile 里 EnableWindow(FALSE) 那句
        // 注释说明"放到调用前处理"，但调用前并没有处理手动分支）。这里补上禁用，
        // 让弹数框只作为求和结果的只读显示。
        ui->IDC_EDIT_danNum->setEnabled(false);
        readMubiaoFile();
    } else if (::danflag == 0 || ::danflag == 1) {
        // 简控弹：没有多目标，直接用 GNSS / 惯导的定位结果当阵地坐标
        const bool zh = LanguageManager::instance().isChinese();

        if (zdflagin == 0) {
            // GNSS：经度/纬度（单位 0.000001 度）→ UTM
            const double jingdu = static_cast<double>(navig_result_gnss.GDNAVIGX) / 1000000.0;
            const double weidu = static_cast<double>(navig_result_gnss.GDNAVIGY) / 1000000.0;
            if (jingdu == 0.0 && weidu == 0.0) {
                PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                                   zh ? QStringLiteral("无GNSS获取的阵地数据")
                                      : QStringLiteral("No position coordinate from GNSS"));
                return;
            }
            double utmx = 0.0;
            double utmy = 0.0;
            PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);
            m_zhendiX = utmx + 0.5;   // 阵地 X
            m_zhendiY = utmy + 0.5;   // 阵地 Y
            m_zhendiH = navig_result_gnss.GDNAVIGH;
        } else if (zdflagin == 1) {
            // 惯导：同样是 0.000001 度的经纬度
            const double jingdu = static_cast<double>(navig_result.GDNAVIGX) / 1000000.0;
            const double weidu = static_cast<double>(navig_result.GDNAVIGY) / 1000000.0;
            if (jingdu == 0.0 && weidu == 0.0) {
                PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                                   zh ? QStringLiteral("无惯导获取的阵地数据")
                                      : QStringLiteral("No position coordinate from INS"));
                return;
            }
            double utmx = 0.0;
            double utmy = 0.0;
            PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);
            m_zhendiX = utmx + 0.5;
            m_zhendiY = utmy + 0.5;
            m_zhendiH = navig_result.GDNAVIGH;
        }
        refreshFromDdin();
    }

    // "阵地坐标"下拉框切到"手动"。
    // 原程序这一段的代码是：
    //   3506 // ((CComboBox*)GetDlgItem(IDC_COMBO_zhendi))->SetCurSel(3);//改为手动输入 2015-7-9
    //   3507 if(zdflagin==0 || zdflagin==1) SetCurSel(zdflagin); else SetCurSel(3);
    // 也就是说 2015-7-9 的版本是**无条件切手动**，2017-2-18 后来加了条件。
    // 用户实测原程序（就是 2015/2017 那份）在"手动输入数据"下阵地坐标显示为"手动"，
    // 因此这里按无条件切 3 处理：先按来源(GNSS/惯导/指挥车)取一次坐标，之后统一视为手动。
    {
        const QSignalBlocker blocker(ui->IDC_COMBO_zhendi);
        ui->IDC_COMBO_zhendi->setCurrentIndex(3);   // 3 = 手动（DDJS Unit52）
    }
    finishDataGetMode();   // 原第 3519~3542 行（放行“弹道参数计算”）
}

// 原 OnKillfocusCOMBOtyle() 的收尾（原 Ddjs.cpp 第 3519~3542 行）：
//   GetDlgItem(IDC_BUTTON_DDCSJS)->EnableWindow(TRUE);          // 放行弹道参数计算(P)
//   按 ddin.mubiaoNum 把“目标”下拉框设成 空/单目标/多目标
//   FindWindow("DdjsDlg") + ShowWindow + SetFocus，最后把焦点放到“弹数”编辑框
//
// ⚠ 这段是“6 个按钮能用起来”的关键：制导弹（FD140/FD220/FD280）初始状态下
//   IDC_BUTTON_DDCSJS 是灰的，只有选完“数据获取方式”（自动/手动）走到这里才放行；
//   原 Qt 版漏了这一步，所以 F4 界面上一路是灰的、根本点不下去。
void Ddjs::finishDataGetMode()
{
    ui->IDC_BUTTON_DDCSJS->setEnabled(true);   // 设置

    {
        // 原 CComboBox::SetCurSel 不发 CBN_SELCHANGE；Qt 会发，这里屏蔽
        const QSignalBlocker blocker(ui->IDC_COMBO_mubiao);
        if (m_ddin.mubiaoNum == 1) {
            ui->IDC_COMBO_mubiao->setCurrentIndex(1);   // 设为单目标2012-2-15
        } else if (m_ddin.mubiaoNum > 1) {
            ui->IDC_COMBO_mubiao->setCurrentIndex(2);   // 设为多目标2012-2-15
        } else {
            ui->IDC_COMBO_mubiao->setCurrentIndex(0);   // 设为空2012-2-15
        }
    }

    // 原程序 2012-9-17 加这一段是为了“处理快捷键：进入多目标界面后，再返回弹道界面”：
    //   FindWindow("DdjsDlg") → ShowWindow(SW_SHOWNORMAL) + SetFocus，
    //   再把焦点放到 IDC_EDIT_danNum（使得下一个焦点在“弹道参数计算”）。
    // Qt 版页面本身就在前台，只需要把焦点放好。
    ui->IDC_EDIT_danNum->setFocus();
}

// 原 UpdateData(FALSE)：把成员变量刷回界面（这里只涉及阵地坐标三项）
void Ddjs::refreshFromDdin()
{
    ui->IDC_EDIT_zhendiX->setText(QString::number(static_cast<long>(m_zhendiX)));
    ui->IDC_EDIT_zhendiY->setText(QString::number(static_cast<long>(m_zhendiY)));
    ui->IDC_EDIT_zhendiH->setText(QString::number(static_cast<long>(m_zhendiH)));
    if (m_danshu > 0) {
        ui->IDC_EDIT_danNum->setText(QString::number(m_danshu));
    }
}

// 原 CDdjs::DealWithSafeArea(DDIN ddin)（原 Ddjs.cpp 第 3680 行，第 3680~3743 行）
// 功能：判断安全区。目标点逐个用“射线法（奇偶规则）”与每个安全区多边形比较，
//       落在哪个安全区里就拼一条提示，最后一次性送到提示栏。
// 原程序的数据来源是 usedata（安全区表 safe_data[]），Qt 版是 pzUseData()；
// 原程序末尾的 FindWindow("StatusDlg") + SendMessage(WM_STATUS,(WPARAM)&temp,0)
// 改成 emit statusMessage(temp)。
void Ddjs::dealWithSafeArea(const DDIN &ddin)
{
    QString mess;
    QString temp;
    const int mysafe_num = pzUseData()->usedata_num.safe_data_num;//安全区的个数
    for (int s = 0; s < ddin.mubiaoNum; s++)//目标点个数
    {
        XYH_COOR pt;	//目标点
        pt.x = ddin.mubiaoX[s];////8位
        pt.y = ddin.mubiaoY[s];////7位
        pt.h = static_cast<short>(ddin.mubiaoH[s]);//

        for (int h = 0; h < mysafe_num; h++)
        {
            XYH_COOR polygon[10];//初始化,安全区的点
            int polysides = 0;
            for (int t = 0; t < pzUseData()->safe_data[h].Dot_num; t++)
            {
                polygon[t].x = pzUseData()->safe_data[h].xyh[t].y;//8位	//给测试值赋值,安全区的数据
                polygon[t].y = pzUseData()->safe_data[h].xyh[t].x;//7位
                polygon[t].h = pzUseData()->safe_data[h].xyh[t].h;//
            }
            polysides = pzUseData()->safe_data[h].Dot_num;//多变形的边的个数
            //开始判断
            bool oddNodes = false;
            int i(0),j = polysides - 1;
            for(i= 0; i != polysides; ++i)
            {
               if( (polygon[i].y < pt.y) && (polygon[j].y >= pt.y)
                 ||(polygon[j].y < pt.y) && (polygon[i].y >= pt.y)) //判断在不在多边形内
               {
                  double tempyi = pt.y - polygon[i].y;
                  double tempjiy = polygon[j].y - polygon[i].y;
                  double tempjix = polygon[j].x - polygon[i].x;

                  if( polygon[i].x + tempyi/tempjiy*tempjix < pt.x)//判断在不在多边形内
                  {
                     oddNodes = !oddNodes;
                  }
               }
               j = i;
            }
            if(oddNodes == true)
            {
                // 原：mess.Format(_T("请注意：目标[%d,%d,%d]在安全区编号%d内"), 目标Y, 目标X, 目标H, h+1);
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess = QStringLiteral("请注意：目标[%1,%2,%3]在安全区编号%4内")
                               .arg(ddin.mubiaoY[s]).arg(ddin.mubiaoX[s])
                               .arg(ddin.mubiaoH[s]).arg(h+1);
                }
                else
                {
                    mess = QStringLiteral("Notice：Target[%1,%2,%3] is in Safety zone %4")
                               .arg(ddin.mubiaoY[s]).arg(ddin.mubiaoX[s])
                               .arg(ddin.mubiaoH[s]).arg(h+1);
                }
                temp+=mess;
            }//显示内容

        }
    }
    // 原：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
    //     if(hWnd!=NULL) ::SendMessage(hWnd,WM_STATUS,(WPARAM)&temp,0);	//发送到对话框
    // （没有安全区命中时 temp 为空串，与原程序发一条空内容消息等价。）
    emit statusMessage(temp);
}

// 原 OnKillfocusCOMBOtyle() 第 3421~3424 行：
//   if(danflag==2 || danflag==3 || danflag==4) { CDDmubiao DlgDDmubiao; DlgDDmubiao.DoModal(); … }
void Ddjs::openMultiTargetDialog()
{
    DDmubiao dialog(this);
    dialog.exec();
}

// 原 CDdjs::ReadMubiaoFile()（原文件第 334 行）：
// 从 multiobjective.txt 读回多目标界面录入的数据：
//   第 1 行：阵地 X / Y / H
//   第 2 行：目标个数 n
//   之后 n 行：目标 X / Y / H / 使用弹数
void Ddjs::readMubiaoFile()
{
    const QString path = pzDataFile(QStringLiteral("multiobjective.txt"));
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const bool zh = LanguageManager::instance().isChinese();
        PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("多目标文件multiobjective.txt为空")
                              : QStringLiteral("multiobjective.txt is empty"));
        return;
    }

    const QByteArray raw = file.readAll();
    file.close();

    // 原程序用 fscanf("%d%d%d" / "%d" / "%d%d%d%d")，即按空白分隔的整数流。
    // 这里用 sscanf 保持完全相同的解析行为（含容错）。
    const char *p = raw.constData();
    int n = 0;
    std::memset(&m_ddin, 0, sizeof(m_ddin));
    if (std::sscanf(p, "%d%d%d", &m_ddin.zhendiX, &m_ddin.zhendiY, &m_ddin.zhendiH) != 3) {
        return;
    }
    // 跳到第三个数之后
    int consumed = 0;
    for (int i = 0; i < 3; ++i) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') { ++p; }
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') { ++p; }
        ++consumed;
    }
    if (std::sscanf(p, "%d", &m_ddin.mubiaoNum) != 1) {
        return;
    }
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') { ++p; }
    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') { ++p; }

    if (m_ddin.mubiaoNum > 10) {
        m_ddin.mubiaoNum = 10;   // 原程序不校验，mubiaoX[10] 会越界；这里按数组容量截断
    }
    m_danshu = 0;
    for (int i = 0; i < m_ddin.mubiaoNum; ++i) {
        if (std::sscanf(p, "%d%d%d%d", &m_ddin.mubiaoX[i], &m_ddin.mubiaoY[i],
                        &m_ddin.mubiaoH[i], &m_ddin.danNum[i]) != 4) {
            break;
        }
        m_danshu += m_ddin.danNum[i];
        for (int k = 0; k < 4; ++k) {
            while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') { ++p; }
            while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') { ++p; }
        }
        n = i + 1;
    }
    m_ddin.mubiaoNum = n;

    m_zhendiX = m_ddin.zhendiX;
    m_zhendiY = m_ddin.zhendiY;
    m_zhendiH = m_ddin.zhendiH;
    refreshFromDdin();
}

// 原 CDdjs::OnLookMet0()（原文件第 3745 行）：
//   气象下拉框选 1 → 打开 met0.dat；选 2 → 打开 qixiang.txt；其它什么都不做。
// 原程序用 WinExec("notepad.exe …")，Qt 用 QDesktopServices 交给系统默认程序（Linux 同样有效）。
void Ddjs::onLookMet()
{
    const int qxflag = ui->IDC_COMBO_QX->currentIndex();
    QString name;
    if (qxflag == 1) {
        name = QStringLiteral("met0.dat");        // met0 文件
    } else if (qxflag == 2) {
        name = QStringLiteral("qixiang.txt");     // 气象文件
    } else {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(pzDataFile(name)));
}

// 原 CDdjs::PreTranslateMessage()（原文件第 2976 行）：
//   按下 'H' → 把 m_pList（生成文件列表框）第 3 列的 12 行清空，即“清掉上一次发送的返回结果”。
//   原程序里 'E' 退出那段是注释掉的（`/* if(... 'E') OnBtnClose(); */`），所以这里也不处理 E，
//   退出仍走按钮（Alt+E 或鼠标点击）。
void Ddjs::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_H
        && (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) == 0) {
        QTableWidget *list = ui->IDC_LIST_ShowFile;
        const int rows = qMin(12, list->rowCount());   // 原程序固定清 12 行
        for (int i = 0; i < rows; ++i) {
            if (QTableWidgetItem *item = list->item(i, 3)) {
                item->setText(QString());
            }
        }
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

// 原 CDdjs::LanguageChangeDDJS(LPARAM lParam)，下标即 lang[5].MenuUnit[n]。
// 这里按“节 + 下标”取（DDJS 节），保持与原程序相同的下标顺序。
void Ddjs::retranslate()
{
    // 本函数逐行对应原 CDdjs::LanguageChangeDDJS()（原 Ddjs.cpp 第 3210~3338 行）。
    // 下标的含义就是原代码里的 lang[5].MenuUnit[n]，顺序不能改：
    //   0 目标 / 1 阵地坐标 / 2 遮蔽顶 / 3 弹种 / 4 弹数 / 5 数据获取方式 / 6 弹道参数计算(P)
    //   7 是否指定射角 / 8 是否有控 / 9 是否输出特征点 / 10 是否计算系数
    //   11 炮目距离 / 12 炮目方向 / 13 地理纬度 / 14 气象 / 15 遮蔽物高 / 16 炮遮距离
    //   17 弹重 / 18 药温 / 19 药重 / 20 指定射角值 / 21 弹道解算(C)
    //   22 射向 / 23 射角 / 24 射角(变位) / 25 表尺(EL) / 26 方位(AZ)
    //   27 生成装定文件(B) / 28 发送弹种弹数(W) / 29 发送调炮数据(Q) / 30 发送装定数据(S)
    //   31 退出弹道解算(E) / 42 查看气象报文(L) / 43~46 列表 4 个列头
    struct Entry { const char *widget; int nth; };
    static const Entry kEntries[] = {
        { "IDC_STATIC_Target",         0  },   // 目标
        { "IDC_STATIC_Position",       1  },   // 阵地坐标
        { "IDC_STATIC_ZBDing",         2  },   // 遮蔽顶
        { "IDC_STATIC_Roc_Type",       3  },   // 弹种
        { "IDC_STATIC_Roc_Num",        4  },   // 弹数
        { "IDC_STATIC_DataGetMode",    5  },   // 数据获取方式
        { "IDC_BUTTON_DDCSJS",         6  },   // 弹道参数计算(P)
        { "IDC_CHECK_Shejiao",         7  },   // 是否指定射角
        { "IDC_CHECK_YouKong",         8  },   // 是否有控
        { "IDC_CHECK_TeZhengDian",     9  },   // 是否输出特征点
        { "IDC_CHECK_K1K2",            10 },   // 是否计算系数
        { "IDC_STATIC_JuLi",           11 },   // 炮目距离
        { "IDC_STATIC_FangXiang",      12 },   // 炮目方向
        { "IDC_STATIC_DanZhong",       13 },   // 弹重
        { "IDC_STATIC_Weather",        14 },   // 气象
        { "IDC_STATIC_WeiDu",          15 },   // 地理纬度
        { "IDC_STATIC_ZheBiGao",       16 },   // 遮蔽物高
        { "IDC_STATIC_YaoZhong",       17 },   // 药重
        { "IDC_STATIC_YaoWen",         18 },   // 药温
        { "IDC_STATIC_PaoZheJuLi",     19 },   // 炮遮距离
        { "IDC_STATIC_GivenShejiao",   20 },   // 指定射角值
        { "IDC_BUTTON_DDJS",           21 },   // 弹道解算(C)
        { "IDC_STATIC_OutSheXiang",    22 },   // 射向
        { "IDC_STATIC_OutShejiao",     23 },   // 射角
        { "IDC_STATIC_ZuoBiaoBei",     24 },   // 射角(变位)
        { "IDC_STATIC_BianWei",        25 },   // 表尺(EL)
        { "IDC_STATIC_BianXing",       26 },   // 方位(AZ)
        { "IDC_BUTTON_BuildFile",      27 },   // 生成装定文件(B)
        { "IDC_BUTTON_SendFile",       28 },   // 发送装定数据(S)
        { "IDC_BUTTON_SendData",       29 },   // 发送调炮数据(Q)
        { "IDC_BUTTON_SendDzDs",       30 },   // 发送弹种弹数(W)
        { "IDC_BTN_CLOSE",             31 },   // 退出弹道解算(E)
        { "IDC_Btn_LookMet0",          42 },   // 查看气象报文(L)
    };
    const int count = static_cast<int>(sizeof(kEntries) / sizeof(kEntries[0]));
    for (int i = 0; i < count; ++i) {
        QWidget *w = findChild<QWidget *>(QString::fromLatin1(kEntries[i].widget));
        const QString text = LanguageManager::instance().entry("DDJS", kEntries[i].nth);
        if ((w == nullptr) || text.isEmpty()) {
            continue;
        }
        if (QAbstractButton *button = qobject_cast<QAbstractButton *>(w)) {
            button->setText(text);
        } else if (QLabel *label = qobject_cast<QLabel *>(w)) {
            label->setText(text);
        }
    }

    // ---- 四个下拉框的内容（原代码用 ResetContent + AddString 重建）----
    // 注意：Qt 的 clear()/addItem() 会发 currentIndexChanged，进而触发
    // onDataGetModeChanged()/onZhendiSourceChanged() 把刚填好的内容又冲掉
    // （原程序 ResetContent 不发 CBN_SELCHANGE）。这里统一屏蔽信号。
    const QSignalBlocker blockQX(ui->IDC_COMBO_QX);
    const QSignalBlocker blockMb(ui->IDC_COMBO_mubiao);
    const QSignalBlocker blockZd(ui->IDC_COMBO_zhendi);
    const QSignalBlocker blockTyle(ui->IDC_COMBO_tyle);
    // 气象：32 标准气象 / 33 实际气象 / 34 自动气象
    const int qxCur = ui->IDC_COMBO_QX->currentIndex();
    ui->IDC_COMBO_QX->clear();
    ui->IDC_COMBO_QX->addItem(LanguageManager::instance().entry("DDJS", 32));
    ui->IDC_COMBO_QX->addItem(LanguageManager::instance().entry("DDJS", 33));
    ui->IDC_COMBO_QX->addItem(LanguageManager::instance().entry("DDJS", 34));
    ui->IDC_COMBO_QX->setCurrentIndex(qxCur >= 0 ? qxCur : 0);

    // 目标列表：空 + 35 + 36
    const int mbCur = ui->IDC_COMBO_mubiao->currentIndex();
    ui->IDC_COMBO_mubiao->clear();
    ui->IDC_COMBO_mubiao->addItem(QString());
    ui->IDC_COMBO_mubiao->addItem(LanguageManager::instance().entry("DDJS", 35));
    ui->IDC_COMBO_mubiao->addItem(LanguageManager::instance().entry("DDJS", 36));
    ui->IDC_COMBO_mubiao->setCurrentIndex(mbCur >= 0 ? mbCur : 0);

    // 阵地坐标来源：37 / 38 / 39 + 52（原文 2015-7-9 追加的第 4 项）
    const int zdCur = ui->IDC_COMBO_zhendi->currentIndex();
    ui->IDC_COMBO_zhendi->clear();
    ui->IDC_COMBO_zhendi->addItem(LanguageManager::instance().entry("DDJS", 37));
    ui->IDC_COMBO_zhendi->addItem(LanguageManager::instance().entry("DDJS", 38));
    ui->IDC_COMBO_zhendi->addItem(LanguageManager::instance().entry("DDJS", 39));
    ui->IDC_COMBO_zhendi->addItem(LanguageManager::instance().entry("DDJS", 52));
    ui->IDC_COMBO_zhendi->setCurrentIndex(zdCur >= 0 ? zdCur : 0);

    // 数据获取方式：空 + 40 手动输入数据 + 41 自动获取数据
    const int tyleCur = ui->IDC_COMBO_tyle->currentIndex();
    ui->IDC_COMBO_tyle->clear();
    ui->IDC_COMBO_tyle->addItem(QString());
    ui->IDC_COMBO_tyle->addItem(LanguageManager::instance().entry("DDJS", 40));
    ui->IDC_COMBO_tyle->addItem(LanguageManager::instance().entry("DDJS", 41));
    ui->IDC_COMBO_tyle->setCurrentIndex(tyleCur >= 0 ? tyleCur : 0);

    // ---- 列表的 4 个列头（原 DeleteColumn x4 + InsertColumn 43~46）----
    if (ui->IDC_LIST_ShowFile->columnCount() >= 4) {
        for (int c = 0; c < 4; ++c) {
            QTableWidgetItem *item = ui->IDC_LIST_ShowFile->horizontalHeaderItem(c);
            const QString text = LanguageManager::instance().entry("DDJS", 43 + c);
            if ((item != nullptr) && !text.isEmpty()) {
                item->setText(text);
            }
        }
    }

    // 原 3335~3336：m_Static_Infor.Format(""); UpdateData(FALSE);
    // IDC_STATIC_Infor 在语言表里没有词条（原文就是清空），这里照原文清空。
    ui->IDC_STATIC_Infor->setText(QString());

    pzFitChildTexts(this);
}

// ===========================================================================
//                     弹道解算：界面 ↔ PzDdjs 的桥
// ===========================================================================
// 从这里往下都是“原来的界面 ↔ 计算”接线：
//   原程序靠 DoDataExchange/UpdateData 在控件和成员变量之间搬数据，本类改成显式两份：
//     collectInput()  ← 原 UpdateData(TRUE) + 各 GetDlgItem(...)->GetWindowText()/GetCheck()
//     applyOutput()   ← 原 UpdateData(FALSE) + 各 SetWindowText()/EnableWindow()
// 这样 PzDdjs 里没有一行 ui->，可以脱离界面单独测试（见 pzddjs 的独立测试程序）。

// 原 GetDlgItem(IDC_X)->EnableWindow(...) 的控件对应表
static QWidget *ddjsEnableWidget(Ui::Ddjs *ui, int flag)
{
    switch (flag) {
    case PzEnDdcsjs:    return ui->IDC_BUTTON_DDCSJS;    // 弹道参数计算(P)
    case PzEnLookMet0:  return ui->IDC_Btn_LookMet0;      // 查看气象报文(L)
    case PzEnDdjs:      return ui->IDC_BUTTON_DDJS;       // 弹道解算(C)
    case PzEnBuildFile: return ui->IDC_BUTTON_BuildFile;  // 生成装定文件(B)
    case PzEnSendFile:  return ui->IDC_BUTTON_SendFile;   // 发送装定数据(S)
    case PzEnSendData:  return ui->IDC_BUTTON_SendData;   // 发送调炮数据(Q)
    case PzEnSendDzDs:  return ui->IDC_BUTTON_SendDzDs;   // 发送弹种弹数(W)
    case PzEnDanNum:    return ui->IDC_EDIT_danNum;       // 弹数
    default:            return nullptr;
    }
}

// 原 UpdateData(TRUE) + 各处 GetWindowText/GetCheck/GetCurSel：
// 把界面上的值收成一份 DDJS_IN 交给 PzDdjs。
//
// 目标/阵地 X/Y/H 的来源与原程序完全一致：
//   * 制导弹（FD140/FD220/FD280，danflag 2/3/4）：由“弹道多目标数据输入”界面写
//     multiobjective.txt，本类的 readMubiaoFile() 读进 m_ddin，这里整体转交；
//   * 简控弹（BRC3/BRC4，danflag 0/1）且数据获取方式=手动：直接用输入框里的
//     X/Y/H（PzDdjs 的 brc3DdBegin/brc4DdBegin 会按原程序用这些值覆盖 ddin）；
//   * 数据获取方式=自动：m_ddin 来自 PzDdxz::GetSharedData()（报文/共享数据）。
DDJS_IN Ddjs::collectInput() const
{
    DDJS_IN in;

    in.danflag = ui->IDC_COMBO_danzhong->currentIndex();   // 原全局 danflag
    in.tyleIndex = ui->IDC_COMBO_tyle->currentIndex();     // 数据获取方式
    in.qxIndex = ui->IDC_COMBO_QX->currentIndex();         // 气象

    // 原 DDX_Text 成员
    in.danshu = ui->IDC_EDIT_danNum->text().toInt();
    in.danzhong = ui->IDC_EDIT_danzhong->text();
    in.yaozhong = ui->IDC_EDIT_yaozhong->text();
    in.yaowen = ui->IDC_EDIT_yaowen->text();
    in.givenShejiao = ui->IDC_EDIT_givenShejiao->text().toDouble();
    in.zhebihaiba = ui->IDC_EDIT_zhebiGao->text().toDouble();
    in.zhebijuli = ui->IDC_EDIT_paozheJuLi->text().toDouble();
    in.mubiaoX = ui->IDC_EDIT_mubiaoX->text().toInt();
    in.mubiaoY = ui->IDC_EDIT_mubiaoY->text().toInt();
    in.mubiaoH = ui->IDC_EDIT_mubiaoH->text().toInt();
    in.zhendiX = ui->IDC_EDIT_zhendiX->text().toInt();
    in.zhendiY = ui->IDC_EDIT_zhendiY->text().toInt();
    in.zhendiH = ui->IDC_EDIT_zhendiH->text().toInt();
    in.shexiang = ui->IDC_EDIT_FangXiang->text();
    in.juli = ui->IDC_EDIT_JuLi->text();
    in.weidu = ui->IDC_EDIT_weidu->text();

    // 原 GetCheck()
    in.youKong = ui->IDC_CHECK_YouKong->isChecked();
    in.tezhengdian = ui->IDC_CHECK_TeZhengDian->isChecked();
    in.jisuanxishu = ui->IDC_CHECK_K1K2->isChecked();
    in.zhidingshejiao = ui->IDC_CHECK_Shejiao->isChecked();

    // 原全局 ddin
    in.ddin = m_ddin;

    // 发送类按钮要读的界面文本（原 GetDlgItem(IDC_X)->GetWindowText）
    in.outShexiang = ui->IDC_EDIT_OutShexiang->text();
    in.k1 = ui->IDC_K1->text();
    in.k2 = ui->IDC_Outk2->text();
    in.fai = ui->IDC_FAI->text();
    in.t = ui->IDC_T->text();
    in.bianxing = ui->IDC_EDIT_bianxing->text();
    in.zuobiaobei = ui->IDC_EDIT_zuobiaobei->text();

    return in;
}

// 原 UpdateData(FALSE) + 各 SetWindowText/EnableWindow：把 PzDdjs 的结果刷回控件。
// PzDdjs 每算完一步就 emit resultsReady()，这里被调一次。
void Ddjs::applyOutput()
{
    const DDJS_OUT out = m_pzddjs->output();

    // ---- 原 UpdateData(FALSE)：DDX 成员 → 控件 ----
    ui->IDC_STATIC_Infor->setText(out.statusInfor);          // 原 m_Static_Infor
    ui->IDC_EDIT_FangXiang->setText(out.shexiang);           // 炮目方向（射向）
    ui->IDC_EDIT_JuLi->setText(out.juli);                    // 炮目距离
    ui->IDC_EDIT_weidu->setText(out.weidu);                  // 地理纬度
    ui->IDC_EDIT_danzhong->setText(out.danzhong);            // 弹重
    ui->IDC_EDIT_yaozhong->setText(out.yaozhong);            // 药重
    ui->IDC_EDIT_yaowen->setText(out.yaowen);                // 药温
    ui->IDC_EDIT_OutShejiao->setText(out.outShejiao);        // 射角
    ui->IDC_EDIT_OutShexiang->setText(out.outShexiang);      // 射向
    ui->IDC_EDIT_zuobiaobei->setText(out.outZuobiaobei);     // 坐标北
    ui->IDC_EDIT_bianwei->setText(out.outBianwei);           // 变位
    ui->IDC_EDIT_bianxing->setText(out.outBianxing);         // 变形
    ui->IDC_K1->setText(out.k1);                             // K1
    ui->IDC_Outk2->setText(out.k2);                          // K2
    ui->IDC_FAI->setText(out.fai);                           // Φ
    ui->IDC_T->setText(out.t);                               // T

    ui->IDC_EDIT_mubiaoX->setText(QString::number(out.mubiaoX));
    ui->IDC_EDIT_mubiaoY->setText(QString::number(out.mubiaoY));
    ui->IDC_EDIT_mubiaoH->setText(QString::number(out.mubiaoH));
    ui->IDC_EDIT_zhendiX->setText(QString::number(out.zhendiX));
    ui->IDC_EDIT_zhendiY->setText(QString::number(out.zhendiY));
    ui->IDC_EDIT_zhendiH->setText(QString::number(out.zhendiH));
    if (out.danNum > 0) {
        ui->IDC_EDIT_danNum->setText(QString::number(out.danNum));
    }
    m_danshu = out.danNum;
    m_zhendiX = out.zhendiX;
    m_zhendiY = out.zhendiY;
    m_zhendiH = out.zhendiH;

    // ---- 原 GetDlgItem(IDC_X)->EnableWindow()：只改本次被改过的按钮 ----
    for (int i = 0; i < PzEnCount; ++i) {
        const quint32 bit = (1u << i);
        if ((out.enableValidMask & bit) == 0) {
            continue;
        }
        if (QWidget *w = ddjsEnableWidget(ui, i)) {
            w->setEnabled((out.enableMask & bit) != 0);
        }
    }

    // ---- 原 FileName()/OnDDJSMsg() 对列表框的 InsertItem/SetItemText ----
    if (out.listRebuilt || !out.fileList.isEmpty()) {
        QTableWidget *list = ui->IDC_LIST_ShowFile;
        const int rows = out.fileList.size();
        if (list->rowCount() != rows) {
            list->setRowCount(rows);
        }
        for (int r = 0; r < rows; ++r) {
            const QStringList &line = out.fileList.at(r);
            for (int c = 0; c < 4; ++c) {
                QTableWidgetItem *item = list->item(r, c);
                if (item == nullptr) {
                    item = new QTableWidgetItem;
                    list->setItem(r, c, item);
                }
                item->setText(line.value(c));
            }
        }
    }
}

// 原 OnDDbeginDll()（原 Ddjs.cpp 第 371 行）——**弹道参数计算(P)** 按钮。
// 按弹种调用 BRE6DDbegin / BRE3DDbegin / BRC4DDbegin / BRC3DDbegin
// （现在都在 PzDdjs::computeBegin 里）。
void Ddjs::onDdBeginClicked()
{
    const int flag = ui->IDC_COMBO_danzhong->currentIndex();
    ::danflag = flag;   // 原 OnDDbeginDll 第一行：danflag=GetCurSel()

    m_pzddjs->setInput(collectInput());
    QString err;
    const bool ok = m_pzddjs->computeBegin(flag, &err);
    m_ddin = m_pzddjs->ddin();   // XXXDDbegin 会改 ddin（单目标覆盖/平均目标）
    applyOutput();
    if (ok) {
        ui->IDC_EDIT_JuLi->setFocus();   // 原 m_editjuli.SetFocus();
    }
}

// 原 OnDDJiSuan()（原 Ddjs.cpp 第 1258 行）——**弹道解算(C)** 按钮。
// 组 sg.dat → 按弹种检查气象/配置文件 → 起 SG/SG130/ZD130/AR370/AR295.exe
// → 轮询结果文件 DDJG.dat → 填射角/射向/坐标北/变位/变形/K1/K2/Φ/T。
// 注意：与原程序一样是**同步等待**（最多 100 秒），期间界面不响应。
void Ddjs::onDdJiSuanClicked()
{
    const int flag = ui->IDC_COMBO_danzhong->currentIndex();
    ::danflag = flag;

    m_pzddjs->setInput(collectInput());
    QString err;
    m_pzddjs->computeByAmmo(flag, &err);
    m_ddin = m_pzddjs->ddin();
    applyOutput();
}

// 原 Onfile()（原 Ddjs.cpp 第 2278 行）——**生成装定文件(B)** 按钮。
// 制导弹调 DDend() 写 NN.txt；BRE3A 用 MakeGdFile() 写 gdNN.txt；
// 最后 FileName() 重建“生成文件”列表框。
void Ddjs::onBuildFileClicked()
{
    ::danflag = ui->IDC_COMBO_danzhong->currentIndex();
    m_pzddjs->setInput(collectInput());
    m_pzddjs->buildFile();
    applyOutput();
}

// 原 OnSendFile()（原 Ddjs.cpp 第 2625 行）——**发送装定数据(S)** 按钮。
void Ddjs::onSendFileClicked()
{
    ::danflag = ui->IDC_COMBO_danzhong->currentIndex();
    m_pzddjs->setInput(collectInput());
    m_pzddjs->sendFile();
    applyOutput();
}

// 原 OnSendPaoData()（原 Ddjs.cpp 第 2791 行）——**发送调炮数据(Q)** 按钮。
void Ddjs::onSendPaoDataClicked()
{
    ::danflag = ui->IDC_COMBO_danzhong->currentIndex();
    m_pzddjs->setInput(collectInput());
    m_pzddjs->sendPaoData();
    applyOutput();
}

// 原 OnBUTTONSendDzDs()（原 Ddjs.cpp 第 2827 行）——**发送弹种弹数(W)** 按钮。
void Ddjs::onSendDzDsClicked()
{
    ::danflag = ui->IDC_COMBO_danzhong->currentIndex();
    m_pzddjs->setInput(collectInput());
    m_pzddjs->sendDzDs();
    applyOutput();
}

// 原 ON_MESSAGE(WM_DDJS, OnDDJSMsg)：CAN 回传的“文件接收结果”
// （2 字节：data[0]=原 wParam 消息类型，data[1]=原 lParam 序号）。
void Ddjs::onCanResult(const unsigned char *data, int len)
{
    m_pzddjs->onCanResult(data, len);
}

// 协议层回执转发：PzProtocol 收到 0x68/0x69/0x6b/0x6c/0x6d 后发
//   requestRefresh((PzPageDdjs<<16)|wParam, lParam)
// 等价于原程序 FindWindow("DdjsDlg") + SendMessage(WM_DDJS, wParam, lParam)。
void Ddjs::onProtocolRefresh(int which, int param)
{
    if ((which >> 16) != PzPageDdjs) {
        return;
    }
    const int wParam = which & 0xFFFF;
    if (wParam == 100) {
        // 原 WM_DDJS,100,flag 是语言切换（LanguageChangeDDJS），Qt 版 F9 走
        // LanguageManager + retranslate() 的统一链路，这里不再重复处理。
        return;
    }
    m_pzddjs->onDdJsMsg(wParam, param);
}

// 原 OnDblclkLISTShowFile()（原 Ddjs.cpp 第 2586 行）：
// 双击列表 → WinExec("notepad.exe PWD\文件名")，Qt 用系统默认程序打开。
void Ddjs::onFileListDoubleClicked(int row, int column)
{
    Q_UNUSED(column)
    const bool zh = LanguageManager::instance().isChinese();
    QTableWidgetItem *item = (row >= 0) ? ui->IDC_LIST_ShowFile->item(row, 2) : nullptr;
    const QString name = (item != nullptr) ? item->text() : QString();
    if (name.isEmpty()) {
        // 原 AfxMessageBox("未选中文件！"/"No select file!")
        PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("未选中文件！") : QStringLiteral("No select file!"));
        return;
    }
    const QString path = pzDataFile(name);
    if (!QFileInfo::exists(path)) {
        PzMsg::information(this, zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("文件不存在：%1").arg(path)
                              : QStringLiteral("File not found: %1").arg(path));
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// 原 CDdjs 是 ON_CBN_KILLFOCUS(IDC_COMBO_tyle, OnKillfocusCOMBOtyle)：
// 焦点**离开**"数据获取方式"下拉框时才执行（所以原程序是"选完手动、再点弹数/别处才弹
// 多目标输入对话框"）。Qt 的 activated 是选中即触发，语义不同，故用 FocusOut 复现。
bool Ddjs::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == ui->IDC_COMBO_tyle) && (event->type() == QEvent::FocusOut)) {
        applyDataGetMode(false);   // 失焦：值没变就不重复执行（去重）
    }
    return QDialog::eventFilter(watched, event);
}
