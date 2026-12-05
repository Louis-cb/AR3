#include "TanXingBianXing.h"
#include "ui_TanXingBianXing.h"
#include "language.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pztypes.h"
#include "pzutil.h"

#include <QFile>
#include <QLineEdit>

// ============================================================================
// 本文件对应原 TanXingBianXing.cpp（482 行）：CTanXingBianXing 弹性变形修正对话框。
// 60 个输入框的编号规律是 “IDC_EDIT_<行><角度>”，行 1~10、角度 15/25/35/45/55/65，
// 与原资源 ID 一致；数组顺序就是原程序的 m_n115、m_n125、…、m_n1065（行优先）。
// ============================================================================
namespace {

const int kValueCount = 60;   // 原程序 float xzl[60]

// 把 60 个编辑框按原程序的 m_n*** 顺序排成数组，下标 = (行-1)*6 + 列
void collectEdits(Ui::TanXingBianXing *ui, QLineEdit **edits)
{
    QLineEdit *const rows[10][6] = {
        // 第 1 行
        { ui->IDC_EDIT_115, ui->IDC_EDIT_125, ui->IDC_EDIT_135,
          ui->IDC_EDIT_145, ui->IDC_EDIT_155, ui->IDC_EDIT_165 },
        // 第 2 行
        { ui->IDC_EDIT_215, ui->IDC_EDIT_225, ui->IDC_EDIT_235,
          ui->IDC_EDIT_245, ui->IDC_EDIT_255, ui->IDC_EDIT_265 },
        // 第 3 行
        { ui->IDC_EDIT_315, ui->IDC_EDIT_325, ui->IDC_EDIT_335,
          ui->IDC_EDIT_345, ui->IDC_EDIT_355, ui->IDC_EDIT_365 },
        // 第 4 行
        { ui->IDC_EDIT_415, ui->IDC_EDIT_425, ui->IDC_EDIT_435,
          ui->IDC_EDIT_445, ui->IDC_EDIT_455, ui->IDC_EDIT_465 },
        // 第 5 行
        { ui->IDC_EDIT_515, ui->IDC_EDIT_525, ui->IDC_EDIT_535,
          ui->IDC_EDIT_545, ui->IDC_EDIT_555, ui->IDC_EDIT_565 },
        // 第 6 行
        { ui->IDC_EDIT_615, ui->IDC_EDIT_625, ui->IDC_EDIT_635,
          ui->IDC_EDIT_645, ui->IDC_EDIT_655, ui->IDC_EDIT_665 },
        // 第 7 行
        { ui->IDC_EDIT_715, ui->IDC_EDIT_725, ui->IDC_EDIT_735,
          ui->IDC_EDIT_745, ui->IDC_EDIT_755, ui->IDC_EDIT_765 },
        // 第 8 行
        { ui->IDC_EDIT_815, ui->IDC_EDIT_825, ui->IDC_EDIT_835,
          ui->IDC_EDIT_845, ui->IDC_EDIT_855, ui->IDC_EDIT_865 },
        // 第 9 行
        { ui->IDC_EDIT_915, ui->IDC_EDIT_925, ui->IDC_EDIT_935,
          ui->IDC_EDIT_945, ui->IDC_EDIT_955, ui->IDC_EDIT_965 },
        // 第 10 行
        { ui->IDC_EDIT_1015, ui->IDC_EDIT_1025, ui->IDC_EDIT_1035,
          ui->IDC_EDIT_1045, ui->IDC_EDIT_1055, ui->IDC_EDIT_1065 }
    };

    for (int row = 0; row < 10; ++row) {
        for (int col = 0; col < 6; ++col) {
            edits[row * 6 + col] = rows[row][col];
        }
    }
}

// 显示格式：原程序用 DDX_Text(float)，MFC 显示是 “能短则短”，这里 'g' + 15 位有效数字
QString formatValue(double value)
{
    return QString::number(value, 'g', 15);
}

// 空串/非数字返回 false（对应原 DDX 转换失败 → UpdateData() 返回 FALSE）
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

TanXingBianXing::TanXingBianXing(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::TanXingBianXing)
{
    ui->setupUi(this);
    pzApplyFixedFont(this);

    // 原 OnInitDialog：SetWindowText(_T("TanXBXDlg"))
    setWindowTitle(QStringLiteral("TanXBXDlg"));

    // 原 OnInitDialog 的三个动作：读文件 → UpdateData(FALSE) → LanguageChangeTXBX(lang_flg-1)
    loadDeformationFile();
    retranslate();

    // 原对话框的 OnOK 没有重载（回车会走 CDialog::OnOK 关闭窗口），这里保持默认行为，
    // 只把“保存/退出”接上。
    connect(ui->IDC_BUTTON_SAVETXBX, &QPushButton::clicked, this, &TanXingBianXing::onSave);
    // 原 ON_BN_CLICKED(IDC_BUTTON_ClOSE, OnBUTTONClOSE) → CDialog::OnCancel()
    connect(ui->IDC_BUTTON_ClOSE, &QPushButton::clicked, this, &TanXingBianXing::reject);
}

TanXingBianXing::~TanXingBianXing()
{
    delete ui;
}

// 原程序：(sys->define).dantype==0 读 "xz.dat"，否则读 "zcxz.dat"
// （COMMANDER.dantype：0 BRC4、1 BRC3，见 pztypes.h 注释）
QString TanXingBianXing::dataFileName() const
{
    return (pzSys()->define.dantype == 0) ? QStringLiteral("xz.dat")
                                          : QStringLiteral("zcxz.dat");
}

// 对应原 CTanXingBianXing::OnInitDialog()（原文件第 92 行）：
//   for(i=0;i<60;i++) xzl[i]=0.0;
//   fp = fopen(dantype==0 ? "xz.dat" : "zcxz.dat", "r");
//   if(fp!=NULL) 60 次 fscanf(fp,"%f,",&xzl[i]);
//   m_n115=xzl[0]; m_n125=xzl[1]; … m_n1065=xzl[59]; UpdateData(FALSE);
void TanXingBianXing::loadDeformationFile()
{
    double values[kValueCount];
    for (int i = 0; i < kValueCount; ++i) {
        values[i] = 0.0;
    }

    QFile file(pzDataFile(dataFileName()));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QStringList fields = QString::fromLocal8Bit(file.readAll())
                                       .trimmed()
                                       .split(QLatin1Char(','));
        file.close();

        int index = 0;
        for (const QString &field : fields) {
            if (index >= kValueCount) {
                break;
            }
            const QString trimmed = field.trimmed();
            if (trimmed.isEmpty()) {
                continue;   // 跳过首尾多余的分隔符/空行
            }
            bool ok = false;
            const double value = trimmed.toDouble(&ok);
            if (!ok) {
                break;      // 与原程序 fscanf 失败后停止读取一致
            }
            values[index++] = value;
        }
    }
    // 文件不存在时全部保持 0（原程序同样如此）
    writeValues(values);
}

// 对应原 CTanXingBianXing::LanguageChangeTXBX()（原文件第 460 行）：
//   IDC_STATIC_num      = lang[0].MenuUnit[19]（节 0 mainpage）
//   IDC_BUTTON_SAVETXBX = lang[2].MenuUnit[42]（节 2 InitSetting）
//   IDC_BUTTON_ClOSE    = lang[2].MenuUnit[44]
void TanXingBianXing::retranslate()
{
    const LanguageManager &lang = LanguageManager::instance();
    ui->IDC_STATIC_num->setText(lang.entry("mainpage", 19));
    ui->IDC_BUTTON_SAVETXBX->setText(lang.entry("InitSetting", 42));
    ui->IDC_BUTTON_ClOSE->setText(lang.entry("InitSetting", 44));
    pzFitChildTexts(this);
}

bool TanXingBianXing::readValues(double *values) const
{
    QLineEdit *edits[kValueCount];
    collectEdits(ui, edits);

    bool ok = true;
    for (int i = 0; i < kValueCount; ++i) {
        if (!parseValue(edits[i]->text(), &values[i])) {
            ok = false;
        }
    }
    return ok;
}

void TanXingBianXing::writeValues(const double *values)
{
    QLineEdit *edits[kValueCount];
    collectEdits(ui, edits);

    for (int i = 0; i < kValueCount; ++i) {
        edits[i]->setText(formatValue(values[i]));
    }
}

// 对应原 CTanXingBianXing::OnButtonSavetxbx()（原文件第 329 行）：
//   1) UpdateData(TRUE)，失败直接 return（原程序连提示都没有）；
//   2) 60 个值逐个校验 0<=v<=10，超界提示
//        "第%d行----第%d列----Data Out!" / "row_%d----col_%d----Data Out!"；
//   3) 按 "%.2f," 写 60 个值到 xz.dat / zcxz.dat；
//   4) 提示 "Save OK!"。
void TanXingBianXing::onSave()
{
    double values[kValueCount];
    if (!readValues(values)) {
        return;   // 原程序 UpdateData(TRUE)==0 时直接 return
    }

    // 超界检查。注意原程序的 row/col 算法：
    //   int row=(j+1)/6;  int col=(j+1)%6;  提示里用的是 row+1 和 col
    // 结果列号会从 0 开始、且第 6 个值显示成“第2行-第0列”（原程序缺陷，这里原样保留，
    // 否则提示文字和原程序对不上）。
    for (int j = 0; j < kValueCount; ++j) {
        const int row = (j + 1) / 6;
        const int col = (j + 1) % 6;
        if (values[j] > 10 || values[j] < 0) {
            const QString text = (pzLangId() == 0)
                ? QStringLiteral("第%1行----第%2列----Data Out!").arg(row + 1).arg(col)
                : QStringLiteral("row_%1----col_%2----Data Out!").arg(row + 1).arg(col);
            PzMsg::information(this,
                               pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                               text);
            return;
        }
    }

    QFile file(pzDataFile(dataFileName()));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        PzMsg::information(this,
                           pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           pzLangId() == 0 ? QStringLiteral("文件写入失败")
                                           : QStringLiteral("Cannot write data file"));
        return;
    }

    // 原程序：for(i=0;i<60;i++) fprintf(fp,"%.2f,",xz[i]);
    QByteArray content;
    for (int i = 0; i < kValueCount; ++i) {
        content += QString::asprintf("%.2f,", values[i]).toLatin1();
    }
    file.write(content);
    file.close();

    // 原程序这一句两个语言下都是 "Save OK!"
    PzMsg::information(this,
                       pzLangId() == 0 ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       QStringLiteral("Save OK!"));
}
