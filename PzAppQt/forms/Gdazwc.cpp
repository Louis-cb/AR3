#include "Gdazwc.h"
#include "ui_Gdazwc.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QFile>
#include <QStringList>

// ============================================================================
// 本文件对应原 Gdazwc.cpp（248 行）：CGdazwc 惯导安装误差对话框。
// 数据文件 gdwc.dat 的格式完全保持原样：
//   "%.4f,%.2f,%.2f,%.2f,%.2f,%.2f,"   —— 里程系数,A,B,C,D,E
// ============================================================================
namespace {

// 编辑框数值的显示格式：
//   原程序用 DDX_Text(pDX, IDC_EDIT_AZWCA, float) 把 float 取/写到控件，
//   MFC 显示时是按 "%g" 这种“能短则短”的方式（0 显示成 "0"、0.1 显示成 "0.1"），
//   这里用 'g' + 15 位有效数字，观感与原程序一致，也不会丢精度。
QString formatValue(double value)
{
    return QString::number(value, 'g', 15);
}

// 解析数字：空串或非数字返回 false（对应原 DDX_Text 转换失败 → UpdateData() 返回 FALSE）
bool parseValue(const QString &text, double *value)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    bool ok = false;
    const double parsed = trimmed.toDouble(&ok);
    if (!ok) {
        return false;
    }
    *value = parsed;
    return true;
}

} // namespace

Gdazwc::Gdazwc(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::Gdazwc)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog：SetWindowText(_T("GDWCDlg"))
    setWindowTitle(QStringLiteral("GDWCDlg"));

    // 原 OnInitDialog 的三个动作：读文件 → UpdateData(FALSE) → LanguageChangeWC(lang_flg-1)
    loadErrorFile();
    retranslate();

    // 原 OnOK() 是空实现（回车不会关窗口），OnCancel() 才是关闭；
    // Qt 里把三个按钮的 autoDefault 关掉，回车就不会误触发“保存/发送”。
    ui->IDC_BUTTON_SAVEAZWC->setAutoDefault(false);
    ui->IDC_BUTTON_SENDAZWC->setAutoDefault(false);
    ui->IDCANCEL->setAutoDefault(false);

    connect(ui->IDC_BUTTON_SAVEAZWC, &QPushButton::clicked, this, &Gdazwc::onSave);
    connect(ui->IDC_BUTTON_SENDAZWC, &QPushButton::clicked, this, &Gdazwc::onSend);
    connect(ui->IDCANCEL, &QPushButton::clicked, this, &Gdazwc::reject);   // 原 OnCancel()
}

Gdazwc::~Gdazwc()
{
    delete ui;
}

// 对应原 CGdazwc::OnInitDialog() 里读 gdwc.dat 的部分（原文件第 178 行）：
//   for(i=0;i<6;i++) xzl[i]=0.0;
//   fp=fopen("gdwc.dat","r");
//   if(fp!=NULL) 6 次 fscanf(fp,"%f,",&xzl[i]);
//   m_Lcxs=xzl[0]; m_Wca=xzl[1]; ... m_Wce=xzl[5]; UpdateData(FALSE);
void Gdazwc::loadErrorFile()
{
    double values[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };

    QFile file(pzDataFile(QStringLiteral("gdwc.dat")));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 原文件是纯 ASCII 数字，用 fromLocal8Bit 读不会出错（与老文件编码无关）
        const QStringList fields = QString::fromLocal8Bit(file.readAll())
                                       .trimmed()
                                       .split(QLatin1Char(','));
        file.close();
        int index = 0;
        for (const QString &field : fields) {
            if (index >= 6) {
                break;
            }
            const QString trimmed = field.trimmed();
            if (trimmed.isEmpty()) {
                continue;   // 跳过首尾多余的分隔符/空行
            }
            bool ok = false;
            const double value = trimmed.toDouble(&ok);
            if (!ok) {
                break;      // 与原程序 fscanf 失败后停止读取的行为一致
            }
            values[index++] = value;
        }
    }
    // 文件不存在时保持全 0（原程序同样如此）
    writeValues(values);
}

// 对应原 CGdazwc::LanguageChangeWC()（原文件第 220 行）：
//   节 2（InitSetting）的 MenuUnit[29]~[34] 是 6 个标签，[42]/[43]/[44] 是三个按钮。
void Gdazwc::retranslate()
{
    const LanguageManager &lang = LanguageManager::instance();

    ui->IDC_STATIC_LCXS->setText(lang.entry("InitSetting", 29));    // 里程系数：
    ui->IDC_STATIC_AZWC_A->setText(lang.entry("InitSetting", 30));  // 安装误差A：
    ui->IDC_STATIC_AZWC_B->setText(lang.entry("InitSetting", 31));  // 安装误差B：
    ui->IDC_STATIC_AZWC_C->setText(lang.entry("InitSetting", 32));  // 安装误差C：
    ui->IDC_STATIC_AZWC_D->setText(lang.entry("InitSetting", 33));  // 安装误差D：
    ui->IDC_STATIC_AZWC_E->setText(lang.entry("InitSetting", 34));  // 安装误差E：

    ui->IDC_BUTTON_SAVEAZWC->setText(lang.entry("InitSetting", 42)); // 保存(&V)
    ui->IDC_BUTTON_SENDAZWC->setText(lang.entry("InitSetting", 43)); // 发送(&S)
    ui->IDCANCEL->setText(lang.entry("InitSetting", 44));            // 退出(&E)

    // 控件文字变了以后重新按字宽自适应（语言表里的英文比中文长）
    pzFitChildTexts(this);
}

// 原 UpdateData(TRUE)：6 个成员 m_Lcxs / m_Wca ~ m_Wce 从控件取值
bool Gdazwc::readValues(double *values) const
{
    bool ok = true;
    ok = parseValue(ui->IDC_EDIT_LCXS->text(), &values[0]) && ok;
    ok = parseValue(ui->IDC_EDIT_AZWCA->text(), &values[1]) && ok;
    ok = parseValue(ui->IDC_EDIT_AZWCB->text(), &values[2]) && ok;
    ok = parseValue(ui->IDC_EDIT_AZWCC->text(), &values[3]) && ok;
    ok = parseValue(ui->IDC_EDIT_AZWCD->text(), &values[4]) && ok;
    ok = parseValue(ui->IDC_EDIT_AZWCE->text(), &values[5]) && ok;
    return ok;
}

// 原 UpdateData(FALSE)：6 个成员写回控件
void Gdazwc::writeValues(const double *values)
{
    ui->IDC_EDIT_LCXS->setText(formatValue(values[0]));
    ui->IDC_EDIT_AZWCA->setText(formatValue(values[1]));
    ui->IDC_EDIT_AZWCB->setText(formatValue(values[2]));
    ui->IDC_EDIT_AZWCC->setText(formatValue(values[3]));
    ui->IDC_EDIT_AZWCD->setText(formatValue(values[4]));
    ui->IDC_EDIT_AZWCE->setText(formatValue(values[5]));
}

// 对应原 CGdazwc::OnButtonSaveazwc()（原文件第 72 行）：
//   wc[0]=m_Lcxs; wc[1]=m_Wca; ... wc[5]=m_Wce;
//   fp=fopen("gdwc.dat","w");
//   fprintf(fp,"%.4f,",wc[0]);           // 里程系数 4 位小数
//   for(i=1;i<6;i++) fprintf(fp,"%.2f,",wc[i]);   // 安装误差 2 位小数
//   fclose(fp); AfxMessageBox("Save Ok!");
void Gdazwc::onSave()
{
    double wc[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    if (!readValues(wc)) {
        // 原程序这里直接 return，连提示都没有（"请确认输入数据的合法性!" 被注释掉了）
        return;
    }

    QFile file(pzDataFile(QStringLiteral("gdwc.dat")));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        // 原程序 fopen 失败后照样 fclose(fp)（fp 为 NULL），VC6 上会崩；这里给个提示
        PzMsg::information(this,
                           pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           pzLangId() == 0 ? QStringLiteral("文件写入失败")
                                           : QStringLiteral("Cannot write gdwc.dat"));
        return;
    }

    // 文件格式与原 fprintf 完全一致：先 "%.4f,"，再 5 个 "%.2f,"
    QByteArray content;
    content += QString::asprintf("%.4f,", wc[0]).toLatin1();
    for (int i = 1; i < 6; ++i) {
        content += QString::asprintf("%.2f,", wc[i]).toLatin1();
    }
    file.write(content);
    file.close();

    // 原程序这一句两个语言下都是 "Save Ok!"
    PzMsg::information(this,
                       pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       QStringLiteral("Save Ok!"));
}

// 对应原 CGdazwc::OnButtonSendazwc()（原文件第 107 行）：
//   里程系数：gd_wc.lcxs=(short)(m_Lcxs*10000.0);        ← 原程序没有四舍五入
//   安装误差：>=0 时 (short)(v*10.0+0.5)，<0 时 (short)(v*10.0-0.5)（扩大 10 倍再四舍五入）
//   然后 SendMessage(MainDlg, WM_GDINFO, 0, 3)，由通信层组 0xA3 帧：
//     send[0]=0xA3
//     send[1..2]  = gd_wc.lcxs  的 2 字节（小端）
//     send[3..4]  = gd_wc.awwca 的 2 字节
//     send[5..6]  = gd_wc.awwcb
//     send[7..8]  = gd_wc.awwcc
//     send[9..10] = gd_wc.awwcd
//     send[11..12]= gd_wc.awwce
//   共 13 字节，Aim[4]=1（惯性导航装置）。
void Gdazwc::onSend()
{
    double wc[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    if (!readValues(wc)) {
        return;   // 同原程序：取数失败就什么都不做
    }

    gd_wc.lcxs = static_cast<short>(wc[0] * 10000.0);

    // 原程序对 A~E 逐个判断符号再四舍五入，这里照抄（不能用 round()：
    // 原实现对负数是 “-0.5 再截断”，与 round 的舍入方向不同）
    gd_wc.awwca = static_cast<short>(wc[1] >= 0 ? (wc[1] * 10.0 + 0.5) : (wc[1] * 10.0 - 0.5));
    gd_wc.awwcb = static_cast<short>(wc[2] >= 0 ? (wc[2] * 10.0 + 0.5) : (wc[2] * 10.0 - 0.5));
    gd_wc.awwcc = static_cast<short>(wc[3] >= 0 ? (wc[3] * 10.0 + 0.5) : (wc[3] * 10.0 - 0.5));
    gd_wc.awwcd = static_cast<short>(wc[4] >= 0 ? (wc[4] * 10.0 + 0.5) : (wc[4] * 10.0 - 0.5));
    gd_wc.awwce = static_cast<short>(wc[5] >= 0 ? (wc[5] * 10.0 + 0.5) : (wc[5] * 10.0 - 0.5));

    // 原程序：FindWindow("MainDlg") 找到才发，找不到直接 return；
    // Qt 版主界面启动时必然存在，所以直接发信号给上层通信层。
    emit gdInfoRequested(0, 3);

    // 原程序发完才提示 "Send Finish!"（两个语言下都是英文）
    PzMsg::information(this,
                       pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       QStringLiteral("Send Finish!"));
}
