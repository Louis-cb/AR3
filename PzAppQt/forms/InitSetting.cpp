#include "InitSetting.h"
#include "ui_InitSetting.h"
#include "Gdazwc.h"
#include "MenuDlg.h"
#include "StatusDlg.h"
#include "TanXingBianXing.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QFile>
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTimer>

// ============================================================================
// 文件级工具
// ============================================================================
namespace {

// 原代码里到处是 sysconfig->lang_flg-1==0 判中文
bool isChinese()
{
    return pzLangId() == 0;
}

// 原程序 MessageBox / AfxMessageBox 的标题：中文“提示”，英文“NOTICE”
QString messageTitle()
{
    return isChinese() ? QStringLiteral("提示") : QStringLiteral("NOTICE");
}

// 原程序里重复出现无数次的“主惯导故障!”提示
QString gdErrorText()
{
    return isChinese() ? QStringLiteral("主惯导故障!")
                       : QStringLiteral("Inertial navigation system error!");
}

// 组一帧 GNSS 定位装置命令的数据段。对应原代码里反复出现的这段：
//     YCHJ_APP_OBJ pSend;
//     memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
//     pSend.CANInd=0; pSend.Level=0; pSend.Source=0;
//     pSend.Aim[5]=1;            // 0010,0000：GNSS 定位装置
//     pSend.DataLen=3;
//     pSend.Data[0]=0xA9;
//     pSend.Data[1]=cmd;         // F6 取导航信息 / F7 结束导航 / F8 取校正点坐标
//     if(danflag==2) pSend.Data[2]=0xbe;   // FD140（原 BRE3A）
//     else           pSend.Data[2]=0x37;   // FD220 / FD280（原 BRE6 / BRE8）
// CANInd/Level/Source/Aim 是帧头寻址信息，由通信层补，这里只返回 Data[0..2]。
QByteArray gnssCommandFrame(unsigned char cmd)
{
    QByteArray frame;
    frame.append(static_cast<char>(0xA9));
    frame.append(static_cast<char>(cmd));
    frame.append(static_cast<char>(danflag == 2 ? 0xBE : 0x37));
    return frame;
}

// ---- 语言表刷新用的小工具（见 InitSetting::retranslate）----
// 语言表查不到词条时 entry() 返回空串，这时保持控件原文字，避免把界面刷成空白。
void setLabelText(QLabel *label, const QString &text)
{
    if (label != nullptr && !text.isEmpty()) {
        label->setText(text);
        pzFitText(label);
    }
}

void setGroupTitle(QGroupBox *box, const QString &text)
{
    if (box != nullptr && !text.isEmpty()) {
        box->setTitle(text);
        pzFitText(box);
    }
}

void setButtonText(QAbstractButton *button, const QString &text)
{
    if (button != nullptr && !text.isEmpty()) {
        button->setText(text);
        pzFitText(button);
    }
}

// 原 LanguageChangeInit 末尾的 ResetContent() + AddString()：重建下拉框候选项。
// 原程序重建后没有恢复选中项（变成没有选择），Qt 的 QComboBox 总有一项被选中，
// 这里保留用户原来的选择；程序内 setCurrentIndex 不应触发 activated，
// 但仍然屏蔽信号，避免以后误接 currentIndexChanged 时发出 CAN 命令。
void refillCombo(QComboBox *combo, const QStringList &texts)
{
    if (combo == nullptr || texts.isEmpty()) {
        return;
    }
    const int current = combo->currentIndex();
    QSignalBlocker blocker(combo);
    combo->clear();
    for (const QString &text : texts) {
        combo->addItem(text);
    }
    if (current >= 0 && current < combo->count()) {
        combo->setCurrentIndex(current);
    }
}


} // namespace

// 构造函数：完成原 CInitSetting::OnInitDialog()（原文件第 133 行）里的全部界面初始化。
InitSetting::InitSetting(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::InitSetting)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog：SetWindowText(_T("InitSettingDlg"))
    setWindowTitle(QStringLiteral("InitSettingDlg"));

    // 原资源用 WS_GROUP 划出两组互斥单选按钮，Qt 中需要显式分组
    QButtonGroup *posGroup = new QButtonGroup(this);
    posGroup->addButton(ui->IDC_GNSS_RADIO);
    posGroup->addButton(ui->IDC_NAVI_RADIO);

    QButtonGroup *dhGroup = new QButtonGroup(this);
    dhGroup->addButton(ui->IDC_RADIO_ZHDH);
    dhGroup->addButton(ui->IDC_RADIO_CGDDH);

    // 语言文案 + 两个下拉框的候选项（对应原资源 DLGINIT 段里的 COMBOBOX 初始项）
    retranslate();

    // 原 OnInitDialog 的字符数限制：营/连/炮号各 1 位，坐标 X/Y 8 位、H 5 位
    ui->IDC_YINGHAO->setMaxLength(1);
    ui->IDC_LIANHAO->setMaxLength(1);
    ui->IDC_PAOHAO->setMaxLength(1);
    ui->IDC_NAVI_X->setMaxLength(8);
    ui->IDC_NAVI_Y->setMaxLength(8);
    ui->IDC_NAVI_H->setMaxLength(5);

    // 原 OnInitDialog：读 Addr.add → m_yinghao/m_lianhao/m_paohao +
    // IDC_COMBO_TXFS->SetCurSel(fangshi) + sysconfig->selfinfo.bzzhan
    loadSettings();

    // 原 OnInitDialog 紧接着一句 this->UpdateData(0)：把构造函数里初始化为 0 的 DDX 成员
    // 写回控件，所以这些编辑框一打开显示的是 "0" 而不是空白。
    // （MFC 的 DDX_Text 对 float/double 用 "%.*g"（6/15 位有效数字），0 就显示成 "0"）
    {
        const QString zero = QStringLiteral("0");
        ui->IDC_NAVI_X->setText(zero);              // m_navi_x     long
        ui->IDC_NAVI_Y->setText(zero);              // m_navi_y     long
        ui->IDC_NAVI_H->setText(zero);              // m_navi_h     int
        ui->IDC_EDIT_GuanDaoX->setText(zero);       // m_GuanDaoX   long
        ui->IDC_EDIT_GuanDaoY->setText(zero);       // m_GuanDaoY   long
        ui->IDC_EDIT_GuanDaoH->setText(zero);       // m_GuanDaoH   short
        ui->IDC_EDIT_GuanDaoB->setText(zero);       // m_guandaoB   double
        ui->IDC_EDIT_GuanDaoL->setText(zero);       // m_guandaoL   double
        ui->IDC_EDIT_HangXiangJiao->setText(zero);  // m_HangXiangJiao float
        ui->IDC_EDIT_DingXiangJiao->setText(zero);  // m_DingXiangJiao float
        ui->IDC_EDIT_HENGQING->setText(zero);       // m_HengQing   float
        ui->IDC_EDIT_ZONGQING->setText(zero);       // m_ZongQing   float
        ui->IDC_EDIT_LC->setText(zero);             // m_LC         long
        // 其余编辑框（GNSS 信息那一组、安装误差那一组）在原程序里没有 DDX_Text 绑定，
        // OnInitDialog 不会给它们赋值，保持空白——这里同样不动。
    }

    // 原 OnInitDialog 末尾：
    //   ((CButton*)GetDlgItem(IDC_GNSS_RADIO))->SetCheck(TRUE);
    //   daohang.Mode=0;//GNSS=0,惯导=1
    //   ((CButton*)GetDlgItem(IDC_RADIO_ZHDH))->SetCheck(TRUE);
    ui->IDC_GNSS_RADIO->setChecked(true);
    daohang.Mode = 0;
    ui->IDC_RADIO_ZHDH->setChecked(true);

    // 原程序 “初始坐标来源” 下拉框在资源里没有 SetCurSel（GetCurSel() 返回 -1），
    // 而 X/Y/H 三个输入框在资源里是 WS_DISABLED。Qt 的下拉框填完项后默认选中第 0 项，
    // 正好就是“GNSS获取 + 输入框灰显”的状态，这里不需要再动作。
    // 注意：下面统一在最后 connect，构造期的 setCurrentIndex/clear 都不会触发槽函数。
    ui->IDC_COMBO_CHECKTYPE->setCurrentIndex(0);

    // 原 ON_BN_CLICKED(...) 消息映射逐条接上
    connect(ui->IDC_BTN_SAVEINFO, &QPushButton::clicked, this, &InitSetting::onSaveSettings);
    connect(ui->IDC_BTN_STARTGD, &QPushButton::clicked, this, &InitSetting::onBtnStartgd);
    connect(ui->IDC_BTN_GDFINDNORTH, &QPushButton::clicked, this, &InitSetting::onBtnGdfindnorth);
    connect(ui->IDC_BTN_GUANDAOCHECK, &QPushButton::clicked, this, &InitSetting::onBtnGuandaocheck);
    connect(ui->IDC_BTN_GETNAV, &QPushButton::clicked, this, &InitSetting::onBtnGetnav);
    connect(ui->IDC_BTN_ENDNAV, &QPushButton::clicked, this, &InitSetting::onBtnEndnav);
    connect(ui->IDC_BUTTON_GETWC, &QPushButton::clicked, this, &InitSetting::onButtonGetwc);
    connect(ui->IDC_BUTTON_SENDWC, &QPushButton::clicked, this, &InitSetting::onButtonSendwc);
    connect(ui->IDC_BUTTON_TANXINGXIUZHENG, &QPushButton::clicked,
            this, &InitSetting::onButtonTanxingxiuzheng);
    connect(ui->IDC_GNSS_RADIO, &QRadioButton::clicked, this, &InitSetting::onGnssRadio);
    connect(ui->IDC_NAVI_RADIO, &QRadioButton::clicked, this, &InitSetting::onNaviRadio);
    connect(ui->IDC_RADIO_ZHDH, &QRadioButton::clicked, this, &InitSetting::onRadioZhdh);
    connect(ui->IDC_RADIO_CGDDH, &QRadioButton::clicked, this, &InitSetting::onRadioCgddh);
    connect(ui->IDC_BTN_DingWei, &QPushButton::clicked, this, &InitSetting::onDingWei);
    connect(ui->IDC_BtnBeginDH, &QPushButton::clicked, this, &InitSetting::onBtnBeginDH);

    // 原 ON_CBN_KILLFOCUS(IDC_COMBO_CHECKTYPE, OnKillfocusComboChecktype)。
    // 用 activated 而不是 currentIndexChanged：只有用户真的在下拉框里选了才触发，
    // LanguageManager::apply() 在 F9 时 clear()+addItem() 重建候选项不会误发 CAN 帧。
    // 与原程序的差别：原程序是“失焦”才处理，Qt 是“选中”就处理（少一次失焦，行为更直观）。
    connect(ui->IDC_COMBO_CHECKTYPE, QOverload<int>::of(&QComboBox::activated),
            this, &InitSetting::onCheckTypeChanged);

    // IDC_BTN_CLOSE（原 OnBtnClose：隐藏本窗口 + 恢复菜单按钮 + 回主界面）由
    // MainWindow::createAllPages() 统一连接到 showMainPage()，这里不再重复处理。
}

InitSetting::~InitSetting()
{
    delete ui;
}

// 对应原 CInitSetting::OnCancel()（原文件第 178 行）：空实现，作用是屏蔽 ESC 键，
// 防止误按 ESC 关掉“初始设定”窗口。
void InitSetting::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

// 对应原 CInitSetting::LanguageChangeInit()（原文件第 1642 行）：
// 原函数在 F9 切语言后由 MainWindow 通过 SendMessage(WM_xxx, 100, flag) 调到，
// 逐条 SetDlgItemText(IDC_xxx, lang[2].MenuUnit[n][lParam])，最后重建两个下拉框。
// Qt 版：MainWindow 在 F9 后对每个页面调用 retranslate()，这里 1:1 照原顺序重设。
// 说明：IDC_STATIC_* 中有 4 个在原资源里是 GROUPBOX（导航数据源自/GNSS信息/…），
//       对它们要改的是标题而不是文字，所以下面用 setGroupTitle。
void InitSetting::retranslate()
{
    const LanguageManager &lang = LanguageManager::instance();

    // lang[2].MenuUnit[0] ~ [5]
    setLabelText(ui->IDC_STATIC_YingHao, lang.entry("InitSetting", 0));
    setLabelText(ui->IDC_STATIC_LianHao, lang.entry("InitSetting", 1));
    setLabelText(ui->IDC_STATIC_PaoHao, lang.entry("InitSetting", 2));
    setLabelText(ui->IDC_STATIC_TongXin, lang.entry("InitSetting", 3));
    setButtonText(ui->IDC_BTN_SAVEINFO, lang.entry("InitSetting", 4));
    setButtonText(ui->IDC_BUTTON_TANXINGXIUZHENG, lang.entry("InitSetting", 5));

    // [6] ~ [9]：导航数据源
    setGroupTitle(ui->IDC_STATIC_DaoH_From, lang.entry("InitSetting", 6));
    setButtonText(ui->IDC_NAVI_RADIO, lang.entry("InitSetting", 7));
    setButtonText(ui->IDC_BtnBeginDH, lang.entry("InitSetting", 8));
    setButtonText(ui->IDC_BTN_ENDNAV, lang.entry("InitSetting", 9));

    // [10] ~ [12]：FD140 制导方式
    setGroupTitle(ui->IDC_STATIC_ZhiDaoMode, lang.entry("InitSetting", 10));
    setButtonText(ui->IDC_RADIO_ZHDH, lang.entry("InitSetting", 11));
    setButtonText(ui->IDC_RADIO_CGDDH, lang.entry("InitSetting", 12));

    // [13] ~ [19]：退出 / 初始坐标来源 / 惯导命令按钮
    setButtonText(ui->IDC_BTN_CLOSE, lang.entry("InitSetting", 13));
    setLabelText(ui->IDC_STATIC_InitDate_From, lang.entry("InitSetting", 14));
    setButtonText(ui->IDC_BTN_DingWei, lang.entry("InitSetting", 15));
    setButtonText(ui->IDC_BTN_GUANDAOCHECK, lang.entry("InitSetting", 16));
    setButtonText(ui->IDC_BTN_STARTGD, lang.entry("InitSetting", 17));
    setButtonText(ui->IDC_BTN_GDFINDNORTH, lang.entry("InitSetting", 18));
    setButtonText(ui->IDC_BTN_GETNAV, lang.entry("InitSetting", 19));

    // [20] ~ [25]：惯导信息
    setGroupTitle(ui->IDC_STATIC_GDInfo, lang.entry("InitSetting", 20));
    setLabelText(ui->IDC_STATIC_Orientation_Angle, lang.entry("InitSetting", 21));
    setLabelText(ui->IDC_STATIC_Direction_Angle, lang.entry("InitSetting", 22));
    setLabelText(ui->IDC_STATIC_Vertical_Angle, lang.entry("InitSetting", 23));
    setLabelText(ui->IDC_STATIC_Horizontal_Angle, lang.entry("InitSetting", 24));
    setLabelText(ui->IDC_STATIC_Mileage, lang.entry("InitSetting", 25));

    // [26] ~ [36]：GNSS 信息 + 安装误差
    setGroupTitle(ui->IDC_STATIC_GNSSInfo, lang.entry("InitSetting", 26));
    setLabelText(ui->IDC_STATIC_Latitude, lang.entry("InitSetting", 27));
    setLabelText(ui->IDC_STATIC_Longitude, lang.entry("InitSetting", 28));
    setLabelText(ui->IDC_STATIC_Coefficient_Mileage, lang.entry("InitSetting", 29));
    setLabelText(ui->IDC_STATIC_Install_ErrorA, lang.entry("InitSetting", 30));
    setLabelText(ui->IDC_STATIC_Install_ErrorB, lang.entry("InitSetting", 31));
    setLabelText(ui->IDC_STATIC_Install_ErrorC, lang.entry("InitSetting", 32));
    setLabelText(ui->IDC_STATIC_Install_ErrorD, lang.entry("InitSetting", 33));
    setLabelText(ui->IDC_STATIC_Install_ErrorE, lang.entry("InitSetting", 34));
    setButtonText(ui->IDC_BUTTON_GETWC, lang.entry("InitSetting", 35));
    setButtonText(ui->IDC_BUTTON_SENDWC, lang.entry("InitSetting", 36));

    // [37]/[38] 通信方式（有线/无线）；[39]/[40]/[41] 校正点坐标来源
    // （GNSS获取/指挥车获取/手动输入）。原函数末尾就是 ResetContent + AddString。
    refillCombo(ui->IDC_COMBO_TXFS,
                QStringList() << lang.entry("InitSetting", 37)
                              << lang.entry("InitSetting", 38));
    refillCombo(ui->IDC_COMBO_CHECKTYPE,
                QStringList() << lang.entry("InitSetting", 39)
                              << lang.entry("InitSetting", 40)
                              << lang.entry("InitSetting", 41));

    // 英文比中文长，重新按字宽自适应
    pzFitChildTexts(this);
}

// 对应原 CInitSetting::OnInitDialog() 中读取 Addr.add 的部分：
// 文件格式为 "营-连-炮-通信方式"，例如 "1-2-3-0"（原程序 fscanf("%d-%d-%d-%d")）。
void InitSetting::loadSettings()
{
    // 原程序里 yinghao/lianhao/paohao/fangshi 是未初始化的局部变量，文件打不开时
    // 会把垃圾值写进界面（原程序缺陷）；Qt 版按 0 处理。
    int yinghao = 0;
    int lianhao = 0;
    int paohao = 0;
    int fangshi = 0;

    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;   // 首次运行没有文件时保持空白
    }
    const QStringList parts = QString::fromLocal8Bit(file.readAll()).trimmed()
                                  .split(QLatin1Char('-'));
    file.close();
    if (parts.size() < 3) {
        return;
    }

    yinghao = parts.at(0).toInt();
    lianhao = parts.at(1).toInt();
    paohao = parts.at(2).toInt();
    ui->IDC_YINGHAO->setText(QString::number(yinghao));
    ui->IDC_LIANHAO->setText(QString::number(lianhao));
    ui->IDC_PAOHAO->setText(QString::number(paohao));

    // 第 4 个字段是通信方式（0 有线 / 1 无线），原程序 SetCurSel(fangshi)
    if (parts.size() >= 4) {
        fangshi = parts.at(3).toInt();
        if (fangshi == 0 || fangshi == 1) {
            ui->IDC_COMBO_TXFS->setCurrentIndex(fangshi);
        }
    }

    // 原 OnInitDialog 紧接着的一句（各界面都读这个站码）：
    //   sysconfig->selfinfo.bzzhan=lianhao*16+paohao;
    pzSysConfig()->selfinfo.bzzhan = static_cast<BYTE>(lianhao * 16 + paohao);
}

// 对应原 CInitSetting::OnBtnSaveinfo()（原文件第 722 行）：
// 1) 取界面上的营/连/炮号；2) 按原程序的范围校验（营 1~2、连 1~3、炮 1~6）；
// 3) 写 Addr.add、算出本车站号；4) 刷新菜单条；5) 提示 "Save OK!"。
void InitSetting::onSaveSettings()
{
    const int yinghao = ui->IDC_YINGHAO->text().toInt();
    const int lianhao = ui->IDC_LIANHAO->text().toInt();
    const int paohao = ui->IDC_PAOHAO->text().toInt();

    // 原程序用 MB_YESNO/OK 的标准消息框，这里统一用 PzMsg（按钮文字与原中文 Windows 一致）
    if (yinghao > 2 || yinghao < 1) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("营号超界")
                                       : QStringLiteral("Battalion over range"));
        return;
    }
    if (lianhao > 3 || lianhao < 1) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("连号超界")
                                       : QStringLiteral("Battery over range"));
        return;
    }
    if (paohao > 6 || paohao < 1) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("炮号超界")
                                       : QStringLiteral("Launcher over range"));
        return;
    }

    const int fangshi = ui->IDC_COMBO_TXFS->currentIndex();
    if (fangshi != 0 && fangshi != 1) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("请选择通信方式!")
                                       : QStringLiteral("Please choose Communication!"));
        return;
    }

    // 原程序：fprintf(fpAddr,"%d-%d-%d-%d",yinghao, lianhao, paohao, fangshi)
    QFile file(pzDataFile(QStringLiteral("Addr.add")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        PzMsg::information(this, QStringLiteral("Addr.add"),
                           isChinese() ? QStringLiteral("配置文件写入失败")
                                       : QStringLiteral("Cannot write Addr.add"));
        return;
    }
    file.write(QStringLiteral("%1-%2-%3-%4")
                   .arg(yinghao).arg(lianhao).arg(paohao).arg(fangshi)
                   .toLocal8Bit());
    file.close();

    // 原程序：sysconfig->selfinfo.bzzhan=lianhao*16+paohao;
    pzSysConfig()->selfinfo.bzzhan = static_cast<BYTE>(lianhao * 16 + paohao);

    // 原程序随后向 MainDlg 发 WM_SHEZHI，通知通信模块重新设置本车地址；
    // Qt 版暂无通信模块，这里只刷新顶部菜单条的显示。
    updateMenuAddress(yinghao, lianhao, paohao);

    // 原程序这一句两个语言下都是 "Save OK!"，没有翻译
    PzMsg::information(this, messageTitle(), QStringLiteral("Save OK!"));
}

// 对应原 OnBtnSaveinfo() 里 GetDlgItem(FindWindow("MenuDlg"), IDC_YING/LIAN/PAO)
// + ::SetWindowText()：在原程序里是跨窗口改文字，Qt 里直接找同一个主窗口下的菜单条对象。
void InitSetting::updateMenuAddress(int ying, int lian, int pao)
{
    if (QWidget *top = window()) {
        if (MenuDlg *menu = top->findChild<MenuDlg *>()) {
            menu->setAddressDisplay(ying, lian, pao);
        }
    }
}

// 原程序里到处出现的
//   hWnd = ::FindWindow(NULL, _T("StatusDlg"));
//   if(hWnd!=NULL) ::SendMessage(hWnd, WM_STATUS, (WPARAM)&mess, 0);
// Qt 版的提示栏就是同一个主窗口下的 StatusDlg 子对象，直接调用即可。
void InitSetting::showStatus(const QString &text)
{
    if (QWidget *top = window()) {
        if (StatusDlg *status = top->findChild<StatusDlg *>()) {
            status->setMessage(text);
        }
    }
}

// 原 OnDingWei() 末尾那段（原文件第 1316 行注释“2017-2-17 add 把初始设置按钮弹起”）：
//   ::ShowWindow(hWnd, SW_SHOWNORMAL); pWnd->BringWindowToTop();
//   pWnd->PostMessage(WM_BTNMSG, 5, 0);//发送消息
void InitSetting::restoreMenuButton()
{
    if (QWidget *top = window()) {
        if (MenuDlg *menu = top->findChild<MenuDlg *>()) {
            menu->setActiveFunction(-1);   // -1：6 个功能键全部恢复可用
        }
    }
}

// ============================================================================
// 惯导消息：对应原 CInitSetting::OnGDInfoMsg()（原文件第 295 行）
// 原程序由通信层 PostMessage(MainDlg, WM_GDINFO, 1, 类别) → MainDlg 再转给本窗口。
// 这里做成公有槽，由 MainWindow/通信层调用，类别的含义与原程序完全相同。
// ============================================================================
void InitSetting::onGdInfoMsg(int wParam, int lParam)
{
    if (wParam != 1) {
        return;   // 原程序只在 wParam==1（读惯导返回值）时处理
    }

    switch (lParam) {
    case 0:   // 自检
        switch (static_cast<unsigned char>(gd_selfcheck.GDZhuangTai)) {
        case 0x0F:
            switch (static_cast<unsigned char>(gd_selfcheck.GDGZZT)) {
            case 0x01:   // 惯导正在启动
                showStatus(isChinese() ? QStringLiteral("惯导正在启动!")
                                       : QStringLiteral("Inertial navigation system is starting!"));
                break;
            case 0x02:   // 惯导启动完成
                showStatus(isChinese() ? QStringLiteral("惯导启动完成!")
                                       : QStringLiteral("Start inertial navigation system over!"));
                break;
            case 0x03:   // 惯导正在寻北
                showStatus(isChinese() ? QStringLiteral("惯导正在寻北!")
                                       : QStringLiteral("Inertial navigation system is North finding!"));
                break;
            case 0x04:   // 惯导正在导航
                showStatus(isChinese() ? QStringLiteral("惯导正在导航!")
                                       : QStringLiteral("Inertial navigation system is navigating!"));
                break;
            default:
                break;
            }
            break;
        case 0xFF:   // 主惯导故障
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 1:   // 启动
        switch (static_cast<unsigned char>(gd_start.GDZhuangTai)) {
        case 0:
            switch (static_cast<unsigned char>(gd_start.GDQingDongJieGuo)) {
            case 0xFF:   // 惯导启动完成
                showStatus(isChinese() ? QStringLiteral("惯导启动完成!")
                                       : QStringLiteral("Start inertial navigation system over!"));
                break;
            default:
                break;
            }
            break;
        case 0xFF:   // 主惯导故障
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 2:   // 寻北
        switch (static_cast<unsigned char>(gd_findnorth.GDZhuangTai)) {
        case 0:
            switch (static_cast<unsigned char>(gd_findnorth.GDXunbeiJieGuo)) {
            case 0x0F:   // 惯导正在寻北
                showStatus(isChinese() ? QStringLiteral("惯导正在寻北!")
                                       : QStringLiteral("Inertial navigation system is North finding!"));
                break;
            case 0xFF:   // 惯导寻北完成
                showStatus(isChinese() ? QStringLiteral("惯导寻北完成!")
                                       : QStringLiteral("North finding over!"));
                break;
            default:
                break;
            }
            break;
        case 0xFF:   // 主惯导故障
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 3:   // 里程系数和安装误差的应答
        switch (static_cast<unsigned char>(gd_answer.GDZhuangTai)) {
        case 0:
            switch (static_cast<unsigned char>(gd_answer.GDXunbeiJieGuo)) {
            case 0x00:
                showStatus(isChinese()
                               ? QStringLiteral("惯导接收里程系数和安装误差正确!")
                               : QStringLiteral("Mileage coefficient and Installation error receive OK!"));
                break;
            case 0xFF:
                showStatus(isChinese()
                               ? QStringLiteral("惯导接收里程系数和安装误差错误!")
                               : QStringLiteral("Mileage coefficient and Installation error receive error!"));
                break;
            default:
                break;
            }
            break;
        case 0xFF:
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 4:   // 导航结果 → 显示到“惯导信息”那一组编辑框
        switch (static_cast<unsigned char>(navig_result.GDZhuangTai)) {
        case 0: {
            // 单位 0.000001 度
            const double jingdu = static_cast<double>(navig_result.GDNAVIGX) / 1000000.0;
            const double weidu = static_cast<double>(navig_result.GDNAVIGY) / 1000000.0;

            ui->IDC_EDIT_GuanDaoB->setText(QString::asprintf("%4.6lf", weidu));
            ui->IDC_EDIT_GuanDaoL->setText(QString::asprintf("%4.6lf", jingdu));

            // 原程序：BLtoXY(weidu,jingdu,utmx,utmy)（经纬度 → UTM，Y 带带号）
            double utmx = 0.0;
            double utmy = 0.0;
            PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

            ui->IDC_EDIT_GuanDaoX->setText(
                QString::asprintf("%ld", static_cast<long>(utmx + 0.5)));
            ui->IDC_EDIT_GuanDaoY->setText(
                QString::asprintf("%ld", static_cast<long>(utmy + 0.5)));
            ui->IDC_EDIT_GuanDaoH->setText(
                QString::asprintf("%d", static_cast<int>(navig_result.GDNAVIGH)));

            // 原程序：角度值 = 原始值/1000*mil/360，mil = 6000
            ui->IDC_EDIT_HangXiangJiao->setText(
                QString::asprintf("%1.1f", static_cast<float>(navig_result.hangxiangjiao)
                                               / 1000.0 * PzCoord::MIL / 360.0));
            ui->IDC_EDIT_DingXiangJiao->setText(
                QString::asprintf("%1.1f", static_cast<float>(navig_result.dingxiangjiao)
                                               / 1000.0 * PzCoord::MIL / 360.0));
            ui->IDC_EDIT_HENGQING->setText(
                QString::asprintf("%1.1f", static_cast<float>(navig_result.hengqing)
                                               / 1000.0 * PzCoord::MIL / 360.0));
            ui->IDC_EDIT_ZONGQING->setText(
                QString::asprintf("%1.1f", static_cast<float>(navig_result.zongqing)
                                               / 1000.0 * PzCoord::MIL / 360.0));
            ui->IDC_EDIT_LC->setText(
                QString::asprintf("%ld", static_cast<long>(navig_result.lc)));
            break;
        }
        case 0xFF:   // 主惯导故障
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 5:   // 安装误差（里程系数 + 安装误差 A~E）
        switch (static_cast<unsigned char>(gd_wc.GDZhuangTai)) {
        case 0:
            ui->IDC_EDIT_LICHENGXISHU->setText(
                QString::asprintf("%1.4f", static_cast<float>(gd_wc.lcxs / 10000.0)));
            ui->IDC_EDIT_ANZHUANGWUCHAA->setText(
                QString::asprintf("%1.2f", static_cast<float>(gd_wc.awwca / 10.0)));
            ui->IDC_EDIT_ANZHUANGWUCHAB->setText(
                QString::asprintf("%1.2f", static_cast<float>(gd_wc.awwcb / 10.0)));
            ui->IDC_EDIT_ANZHUANGWUCHAC->setText(
                QString::asprintf("%1.2f", static_cast<float>(gd_wc.awwcc / 10.0)));
            ui->IDC_EDIT_ANZHUANGWUCHAD->setText(
                QString::asprintf("%1.2f", static_cast<float>(gd_wc.awwcd / 10.0)));
            ui->IDC_EDIT_ANZHUANGWUCHAE->setText(
                QString::asprintf("%1.2f", static_cast<float>(gd_wc.awwce / 10.0)));
            break;
        case 0xFF:   // 主惯导故障
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    case 6: {   // 指挥车发过来校正坐标
        // 原程序 ((CComboBox*)GetDlgItem(IDC_COMBO_CHECKTYPE))->SetCurSel(1);
        // SetCurSel 不会触发 CBN_KILLFOCUS，所以这里也要屏蔽下拉框的信号
        QSignalBlocker blocker(ui->IDC_COMBO_CHECKTYPE);
        ui->IDC_COMBO_CHECKTYPE->setCurrentIndex(1);

        const int count = static_cast<int>(pzUseData()->usedata_num.jzdot_data_num);
        // 原程序没判断个数，jzdot_data_num==0 时会读 jzdot_data[-1]（越界，原程序缺陷）。
        // 这里补上判断：没有校正点就什么都不填。
        if (count >= 1) {
            const JZDOT_DATA &jz = pzUseData()->jzdot_data[count - 1];
            ui->IDC_NAVI_X->setText(QString::asprintf("%ld", static_cast<long>(jz.xyh.x)));
            ui->IDC_NAVI_Y->setText(QString::asprintf("%ld", static_cast<long>(jz.xyh.y)));
            ui->IDC_NAVI_H->setText(QString::asprintf("%d", static_cast<int>(jz.xyh.h)));
        }
        break;
    }

    case 7:   // 惯导接收校正点
        switch (static_cast<unsigned char>(gd_answer.GDZhuangTai)) {
        case 0:
            switch (static_cast<unsigned char>(gd_answer.GDJiaoZD)) {
            case 0x00:
                showStatus(isChinese() ? QStringLiteral("惯导接收校正点正确!")
                                       : QStringLiteral("Calibration point receives OK!"));
                break;
            case 0xFF:
                showStatus(isChinese() ? QStringLiteral("惯导接收校正点错误!")
                                       : QStringLiteral("Calibration point receives error!"));
                break;
            default:
                break;
            }
            break;
        case 0xFF:
            showStatus(gdErrorText());
            break;
        default:
            break;
        }
        break;

    default:
        break;
    }
}

// ============================================================================
// GNSS 消息：对应原 CInitSetting::OnGNSSMsg()（原文件第 1451 行）
//   wParam 0 → 校正点坐标（navig_result_gnss）填 IDC_NAVI_X/Y/H
//   wParam 1 → GNSS 信息（sysconfig->GpsInfo）填 IDC_EDIT_GNSSX/Y/H/WeiDu/JingDu
//   wParam 100 → 语言切换（原 LanguageChangeInit(lParam)）
// ============================================================================
void InitSetting::onGnssMsg(int wParam, int lParam)
{
    switch (wParam) {
    case 0: {
        double utmx = 0.0;
        double utmy = 0.0;
        // 原程序：只有经纬度都非 0 才换算；否则 utmx/utmy 是未初始化的值（原程序缺陷），
        // 这里初始化为 0，后面照原样写进编辑框。
        if (navig_result_gnss.GDNAVIGX != 0 && navig_result_gnss.GDNAVIGY != 0) {
            const double jingdu = static_cast<double>(navig_result_gnss.GDNAVIGX) / 1000000.0;
            const double weidu = static_cast<double>(navig_result_gnss.GDNAVIGY) / 1000000.0;
            PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);
        }
        ui->IDC_NAVI_X->setText(QString::asprintf("%ld", static_cast<long>(utmx + 0.5)));
        ui->IDC_NAVI_Y->setText(QString::asprintf("%ld", static_cast<long>(utmy + 0.5)));
        ui->IDC_NAVI_H->setText(
            QString::asprintf("%d", static_cast<int>(navig_result_gnss.GDNAVIGH)));
        break;
    }
    case 1: {
        // 注意：GpsInfo.GpsLongitude/GpsLatitude 在结构体里是 double，但原程序实际存的是
        // “度 × 1000000”的整数（见 PzAppDlgDlg.cpp 里 GpsLongitude=juli.a），所以这里照抄 /1e6。
        const double jingdu = static_cast<double>(pzSysConfig()->GpsInfo.GpsLongitude) / 1000000.0;
        const double weidu = static_cast<double>(pzSysConfig()->GpsInfo.GpsLatitude) / 1000000.0;

        double utmx = 0.0;
        double utmy = 0.0;
        PzCoord::BLtoXY(weidu, jingdu, &utmx, &utmy);

        ui->IDC_EDIT_GNSSX->setText(QString::asprintf("%ld", static_cast<long>(utmx + 0.5)));
        ui->IDC_EDIT_GNSSY->setText(QString::asprintf("%ld", static_cast<long>(utmy + 0.5)));
        ui->IDC_EDIT_GNSSH->setText(
            QString::asprintf("%d", static_cast<int>(pzSysConfig()->GpsInfo.GpsHeight)));
        ui->IDC_EDIT_GNSSWeiDu->setText(QString::asprintf("%6.6lf", weidu));
        ui->IDC_EDIT_GNSSJingDu->setText(QString::asprintf("%6.6lf", jingdu));
        break;
    }
    case 100:
        // 原程序 LanguageChangeInit(lParam)：把 lang[2].MenuUnit[0..41] 重新套到各控件、
        // 并重建两个下拉框的候选项。
        Q_UNUSED(lParam);
        retranslate();
        break;
    default:
        break;
    }
}

// ============================================================================
// 惯导命令按钮
// ============================================================================

// 对应原 CInitSetting::OnBtnStartgd()（原文件第 883 行）：发送校正坐标，即启动惯导。
// 原程序把界面上的校正点坐标（X/Y/H）写进全局 navig_result，校验 Y/H 范围后
// 向 MainDlg 发 WM_GDINFO(0,1)，由通信层组 0xA1 帧（见下面注释）。
void InitSetting::onBtnStartgd()
{
    const int navi_x = ui->IDC_NAVI_X->text().toInt();
    const long navi_y = ui->IDC_NAVI_Y->text().toLong();
    const int navi_h = ui->IDC_NAVI_H->text().toInt();

    // 原程序 UpdateData() 之后立刻落库（即使后面的范围校验不通过也不回滚）
    navig_result.GDNAVIGX = static_cast<PZLONG>(navi_x);
    navig_result.GDNAVIGY = static_cast<PZLONG>(navi_y);
    navig_result.GDNAVIGH = static_cast<short>(navi_h);

    // 范围：Y[1000000,60833979]，且去掉带号后不大于 833979
    if (navi_y < 1000000 || navi_y > 60833979 || (navi_y % 1000000) > 833979) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("Y坐标数据范围不正确!Y[1000000,60833979]")
                                       : QStringLiteral("Range of Y error!Y[1000000,60833979]"));
        return;
    }
    if (navi_h < -200 || navi_h > 5000) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("H坐标数据范围不正确!")
                                       : QStringLiteral("Range of H error!"));
        return;
    }

    // 原程序 pWnd->SendMessage(WM_GDINFO, 0, 1)。通信层据此组帧（CPzAppDlgDlg::RSMSG lp==1）：
    //   send[0] = 0xA1
    //   XYtoBL(navig_result.GDNAVIGX, navig_result.GDNAVIGY, B, L)   ← 校正点 XY → 经纬度
    //   send[1..4] = 经度 L*1000000 的 4 字节（小端）
    //   send[5..8] = 纬度 B*1000000 的 4 字节（小端）
    //   send[9..10]= 高程 navig_result.GDNAVIGH 的 2 字节（小端）
    //   共 11 字节，Aim[4]=1（惯性导航装置）
    emit gdInfoRequested(0, 1);
}

// 对应原 CInitSetting::OnBtnGdfindnorth()（原文件第 935 行）：惯导寻北。
void InitSetting::onBtnGdfindnorth()
{
    // 原程序 SendMessage(WM_GDINFO, 0, 2) → RSMSG 组 1 字节帧：
    //   0xA2，Aim[4]=1（惯性导航装置）
    emit gdInfoRequested(0, 2);
}

// 对应原 CInitSetting::OnBtnGuandaocheck()（原文件第 957 行）：惯导自检。
void InitSetting::onBtnGuandaocheck()
{
    // 原程序先弹一句“请到主界面对惯导进行自检!”，再转给 MainDlg 来自检
    PzMsg::information(this, messageTitle(),
                       isChinese() ? QStringLiteral("请到主界面对惯导进行自检!")
                                   : QStringLiteral("Please go to main dialog for self_check!"));
    // 原程序 SendMessage(WM_GDINFO, 0, 0) → RSMSG 组 1 字节帧：
    //   0xA0，Aim[4]=1（惯性导航装置）
    emit gdInfoRequested(0, 0);
}

// 对应原 CInitSetting::OnBtnGetnav()（原文件第 988 行）：取导航信息。
// 原程序两个 if 是并列的（不是 else if），两个都没选时什么也不做。
void InitSetting::onBtnGetnav()
{
    const bool gnssChecked = ui->IDC_GNSS_RADIO->isChecked();
    const bool naviChecked = ui->IDC_NAVI_RADIO->isChecked();

    if (naviChecked) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("导航数据源:惯导数据！")
                                       : QStringLiteral("Navi_From:Inertial navigation system "));
        // 原程序 SendMessage(WM_GDINFO, 0, 5) → RSMSG 组 1 字节帧：
        //   0xA5，Aim[4]=1（惯性导航装置）
        emit gdInfoRequested(0, 5);
    }
    if (gnssChecked) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("导航数据源:GNSS数据！")
                                       : QStringLiteral("Navi_From:GNSS "));
        // 原程序直接组帧发送：A9 F6 xx（xx：FD140=0xBE，FD220/FD280=0x37），
        // Aim[5]=1（GNSS 定位装置），DataLen=3
        emit sendCanCommand(gnssCommandFrame(0xF6),
                            isChinese() ? QStringLiteral("GNSS 取导航信息(0xA9 0xF6)")
                                        : QStringLiteral("GNSS FetchNav (0xA9 0xF6)"));
    }
}

// 对应原 CInitSetting::OnBtnEndnav()（原文件第 1062 行）：结束导航。
void InitSetting::onBtnEndnav()
{
    const bool gnssChecked = ui->IDC_GNSS_RADIO->isChecked();
    const bool naviChecked = ui->IDC_NAVI_RADIO->isChecked();

    if (naviChecked) {
        // 原程序 SendMessage(WM_GDINFO, 0, 6) → RSMSG 组 1 字节帧：
        //   0xA6，Aim[4]=1（惯性导航装置）
        emit gdInfoRequested(0, 6);
    }
    if (gnssChecked) {
        // 原程序直接组帧发送：A9 F7 xx（弹种不同第三字节不同），Aim[5]=1，DataLen=3
        emit sendCanCommand(gnssCommandFrame(0xF7),
                            isChinese() ? QStringLiteral("GNSS 结束导航(0xA9 0xF7)")
                                        : QStringLiteral("GNSS NaviEnd (0xA9 0xF7)"));
    }

    // 原程序：Sleep(1000); 然后 FindWindow("AR3MapDlg") 发 WM_MAPENDDH。
    // Qt 版不能用 Sleep 卡界面（会把整个界面冻住 1 秒），改成 1 秒后发信号，
    // 时序与原程序一致：先结束导航命令，1 秒后通知地图结束导航。
    QTimer::singleShot(1000, this, [this]() { emit mapEndNavigationRequested(); });
}

// 对应原 CInitSetting::OnButtonGetwc()（原文件第 1134 行）：取回安装误差。
void InitSetting::onButtonGetwc()
{
    // 原程序 SendMessage(WM_GDINFO, 0, 4) → RSMSG 组 1 字节帧：
    //   0xA4，Aim[4]=1（惯性导航装置）
    emit gdInfoRequested(0, 4);
}

// 对应原 CInitSetting::OnButtonSendwc()（原文件第 1158 行）：
// 先确认“安装误差对惯导精度有影响”，再打开 GDWCDlg（CGdazwc）模态对话框。
void InitSetting::onButtonSendwc()
{
    const bool ok = PzMsg::confirm(
        this, messageTitle(),
        isChinese()
            ? QStringLiteral("安装误差对惯导精度有影响，需谨慎操作!")
            : QStringLiteral("Install_Error makes a difference to Inertia system! Please careful operation!"));
    if (!ok) {
        return;
    }

    Gdazwc dlg(this);
    // 子对话框里的“发送”按原程序发 WM_GDINFO(0,3)，这里把信号接到本界面的信号上，
    // 由上层（通信层）统一处理。
    connect(&dlg, &Gdazwc::gdInfoRequested, this, &InitSetting::gdInfoRequested);
    dlg.exec();
}

// 对应原 CInitSetting::OnButtonTanxingxiuzheng()（原文件第 1183 行）：弹性变形修正。
void InitSetting::onButtonTanxingxiuzheng()
{
    // 原程序用 try{...}catch(...){AfxMessageBox("error");} 包住 DoModal；
    // Qt 的 exec() 本身不抛异常，读文件失败时对话框按 0 显示（与原程序文件缺失时一致）。
    TanXingBianXing dlg(this);
    dlg.exec();
}

// 对应原 CInitSetting::OnGnssRadio()（原文件第 1204 行）
void InitSetting::onGnssRadio()
{
    daohang.Mode = 0;   // GNSS=0，惯导=1
    // 阵地坐标来源：0 GNSS / 1 惯导 / 2 手动（原程序由报文的“阵地类型”写入，
    // Qt 版没有报文，改由这里的“导航数据源自”单选按钮写入，供 Ddjs/DDmubiao 使用）
    zdflagGNSS = 0;
}

// 对应原 CInitSetting::OnNaviRadio()（原文件第 1215 行）
void InitSetting::onNaviRadio()
{
    daohang.Mode = 1;
    zdflagGNSS = 1;
}

// 对应原 CInitSetting::OnRadioZhdh()（原文件第 1226 行）：组合导航
void InitSetting::onRadioZhdh()
{
    zhdh = 0;
}

// 对应原 CInitSetting::OnRadioCgddh()（原文件第 1237 行）：纯惯导
void InitSetting::onRadioCgddh()
{
    zhdh = 1;
}

// 对应原 CInitSetting::OnDingWei()（原文件第 1248 行）：
// 把校正点 XY 换算成经纬度（原程序算了却没用，只保留可能的超界提示），
// 然后在图上标绘阵地位置（原 SendMessage(AR3MapDlg, WM_MAPGPSINFO, m_navi_x, m_navi_y)）。
void InitSetting::onDingWei()
{
    const int navi_x = ui->IDC_NAVI_X->text().toInt();
    const int navi_y = ui->IDC_NAVI_Y->text().toInt();

    if (navi_x == 0 && navi_y == 0) {
        PzMsg::information(this, messageTitle(),
                           isChinese() ? QStringLiteral("无定位数据")
                                       : QStringLiteral("No Data! "));
        return;
    }

    // 原程序：XYtoBL(m_navi_x,m_navi_y,B,L)（UTM → 经纬度）。
    // 原函数在 X 超界时会自己弹消息框，然后照常返回；PzCorrd::XYtoBL 改成返回 false +
    // 错误文字，这里把提示补上，流程保持一致。
    double B = 0.0;
    double L = 0.0;
    QString error;
    if (!PzCoord::XYtoBL(static_cast<double>(navi_x), static_cast<double>(navi_y),
                         &B, &L, &error)) {
        PzMsg::information(this, messageTitle(), error);
    }
    Q_UNUSED(B);
    Q_UNUSED(L);   // 原程序换算出来的 B/L 没有被使用

    // 原程序 FindWindow("AR3MapDlg") 找不到就提示“请先启动地图!”；
    // Qt 版地图界面随程序启动一起创建（MainWindow::createAllPages），这里只发定位请求。
    emit mapPositionRequested(navi_x, navi_y);

    // 原程序最后把菜单上的“初始设定”按钮弹起（见 restoreMenuButton 注释）
    restoreMenuButton();
}

// 对应原 CInitSetting::OnBtnBeginDH()（原文件第 1507 行）：开始导航。
void InitSetting::onBtnBeginDH()
{
    // 原程序“地图窗口不存在”时会问一句“是否启动地图，进入发射阵地建议不启动地图”，
    // 同意才 new 一个地图窗口。Qt 版地图界面启动时已经建好（MainWindow 在切到导航页时
    // 也已经问过同样的问题），所以这里不再重复询问，直接把导航方式发给地图。
    if (ui->IDC_GNSS_RADIO->isChecked()) {
        emit mapBeginNavigationRequested(0);   // 原 SendMessage(WM_MAPBEGINDH, 0, 0)：GNSS 导航
    } else if (ui->IDC_NAVI_RADIO->isChecked()) {
        emit mapBeginNavigationRequested(1);   // 原 SendMessage(WM_MAPBEGINDH, 1, 0)：惯导导航
    }
}

// 对应原 CInitSetting::OnKillfocusComboChecktype()（原文件第 1716 行）：
// 校正点坐标来源变化 → 清 0、按来源决定输入框是否可编辑、必要时取指挥车校正点并发命令帧。
void InitSetting::onCheckTypeChanged()
{
    applyCheckType(ui->IDC_COMBO_CHECKTYPE->currentIndex(), true);
}

// applyCheckType 的 sendFrame 参数：true 表示真的发 0xA9F8 命令帧。
// 原程序只在 CBN_KILLFOCUS 里发帧，初始化时不发，构造期调用一律传 false。
void InitSetting::applyCheckType(int checktype, bool sendFrame)
{
    // 原程序每次都先把三个编辑框清成 "0"
    ui->IDC_NAVI_X->setText(QStringLiteral("0"));
    ui->IDC_NAVI_Y->setText(QStringLiteral("0"));
    ui->IDC_NAVI_H->setText(QStringLiteral("0"));

    if (checktype == 0) {   // GNSS 获取
        ui->IDC_NAVI_X->setEnabled(false);
        ui->IDC_NAVI_Y->setEnabled(false);
        ui->IDC_NAVI_H->setEnabled(false);

        if (sendFrame) {
            // 原程序直接组帧发送：A9 F8 xx（Aim[5]=1 GNSS 定位装置，DataLen=3）
            emit sendCanCommand(gnssCommandFrame(0xF8),
                                isChinese() ? QStringLiteral("GNSS 取校正点坐标(0xA9 0xF8)")
                                            : QStringLiteral("GNSS GetDot (0xA9 0xF8)"));
        }
    } else if (checktype == 1) {   // 指挥车获取
        ui->IDC_NAVI_X->setEnabled(false);
        ui->IDC_NAVI_Y->setEnabled(false);
        ui->IDC_NAVI_H->setEnabled(false);

        const int count = static_cast<int>(pzUseData()->usedata_num.jzdot_data_num);
        if (count >= 1) {
            // 2017-9-25 之后原程序这里也是 X 取 xyh.x、Y 取 xyh.y
            const JZDOT_DATA &jz = pzUseData()->jzdot_data[count - 1];
            ui->IDC_NAVI_X->setText(QString::asprintf("%ld", static_cast<long>(jz.xyh.x)));
            ui->IDC_NAVI_Y->setText(QString::asprintf("%ld", static_cast<long>(jz.xyh.y)));
            ui->IDC_NAVI_H->setText(QString::asprintf("%d", static_cast<int>(jz.xyh.h)));
        } else {
            PzMsg::information(this, messageTitle(),
                               isChinese() ? QStringLiteral("无指挥车校正点数据!")
                                           : QStringLiteral("No Calibration point!"));
            return;
        }
    } else if (checktype == 2) {   // 手动输入
        ui->IDC_NAVI_X->setEnabled(true);
        ui->IDC_NAVI_Y->setEnabled(true);
        ui->IDC_NAVI_H->setEnabled(true);

        // 手动输入 = 阵地坐标来源“手动”（原程序由报文写 zdflagGNSS=2，Qt 版在这里写）
        zdflagGNSS = 2;
    } else {
        // 原程序这里也是空分支（下拉框没有选择时什么都不做）
    }
}
