#ifndef EDITMSG_H
#define EDITMSG_H

#include <QDialog>
#include <QList>
#include <QString>
#include <QStringList>

#include "language.h"

class QComboBox;
class QEvent;
class QKeyEvent;
class QLineEdit;
class QResizeEvent;
class QStackedWidget;
class QWidget;

class PageAmmoCondition;
class PageAPS;
class PageBre3InitData;
class PageCurrentPos;
class PageFreeMsg;
class PageInitData;
class PageMissionAccomplishment;
class PageUnitCondition;

namespace Ui {
class EditMsg;
}

// ============================================================================
// 8 个属性页的公共接口（原工程是 8 个独立的 CDialog 子对话框）
//
// 原程序的做法：
//   CEditMsg::OnInitDialog() 里 m_pageXxx.Create(IDD_PROPERTYPAGE_XXX, this) 把 8 个
//   页面一次全部创建出来（都是 WS_CHILD 子对话框，创建时走各自的 OnInitDialog()）；
//   ActivatePage(nIndex) 用 ::ShowWindow 一次只显示一个，末尾 MoveChilds() 把 8 个
//   页面统一 MoveWindow 到 IDC_DIALOG_AREA 的矩形上；
//   语言切换时主界面给本窗口 SendMessage(WM_EditMsg, 100, flag)，OnEditMsg() 再逐个
//   调各页的 LanguageChangePageXxx(flag)。
//
// Qt 版：8 个页面都是 QWidget（见各自 .ui），由 EditMsg 放进 QStackedWidget 里一次
// 只显示一个。每个页面都实现本接口的三件事，EditMsg 就能一视同仁地处理它们：
//   retranslate()  原 LanguageChangePageXxx(lParam)
//   reload()       原 OnInitDialog() 里“从共享内存取数填表”那一段（切换页面时也调）
//   asWidget()     把自己当 QWidget 交给 QStackedWidget
//
// 原各页 OnBtnSenddata() 末尾的
//   pWnd->SendMessage(WM_SENDMSG, n, 0);            // 通知主界面发报文
//   ::SendMessage(StatusDlg, WM_STATUS, &mess, 0);  // 通知提示栏
// 在 Qt 版里改由各页面发同名信号（每个页面都声明）：
//   void sendMessage(int which);             // 原 WM_SENDMSG 的 wParam
//   void statusMessage(const QString &);     // 原 WM_STATUS 的提示文字
//   void exitRequested();                    // 原 OnBtnExit() 回 EditMsg
// EditMsg 再把前两个原样转发出去，不再 FindWindow/SendMessage。
// ============================================================================
class PzEditPage
{
public:
    virtual ~PzEditPage() {}

    // 原 LanguageChangePageXxx(lParam)：中英文切换
    virtual void retranslate() = 0;
    // 原 OnInitDialog() 里的取数填表
    virtual void reload() = 0;
    // 交给 QStackedWidget 用
    virtual QWidget *asWidget() = 0;
};

// ---------------------------------------------------------------------------
// 原 UpdateData(TRUE) 的等价物：DDX_Text 里“控件 → 成员变量”的那一半。
// 原程序的 DDX_Text 遇到空字符串或非数字文本会失败（UpdateData 返回 FALSE），
// 这里同样返回 false 并且不改动 *value，调用方照原程序决定是 return 还是继续用旧值
// （PageAPS / PageMissionAccomplishment 原来就不检查返回值）。
// 与原程序的细微差别：MFC 用 _stscanf("%d")，"12abc" 会被解析成 12；这里要求整个
// 文本都是数字，输入非法时直接判失败（更严格，但不会再偷偷把脏数据写进共享内存）。
//
// 另外注意“作战单位编码”那几个只读框：原程序用 Format("%x") 把本站站码写成十六进制，
// 站码 ≥ 10 时会显示成 a~f，而 DDX_Text(BYTE) 是按十进制解析的 → UpdateData(TRUE)
// 返回 FALSE → 各个 OnBtnSenddata() 直接 return（连提示都没有）。原程序确实存在这个
// “站码 ≥ 10 就发不出报文”的毛病，移植时保持一致，不去偷偷修掉。
// ---------------------------------------------------------------------------
namespace PzDdx {

bool readInt(const QLineEdit *edit, int *value);
bool readShort(const QLineEdit *edit, short *value);
bool readLong(const QLineEdit *edit, int *value);              // 原 long（PZLONG，32 位）
bool readFloat(const QLineEdit *edit, float *value);
bool readUByte(const QLineEdit *edit, unsigned char *value);   // 原 BYTE

} // namespace PzDdx

// 原各属性页“退出”按钮的文案 lang[4].MenuUnit[15]（中文“退出(&E)”/英文“Exit(&E)”）。
// Qt 的 langdata.cpp 里这句挂在 IDD_MENU_QUIT 名下（措辞完全相同），按 ID 取，
// 不依赖节内序号。
inline QString pzPageExitText()
{
    const QString text = LanguageManager::instance().text("MsgCtrl", "IDD_MENU_QUIT", 0);
    return text.isEmpty() ? QStringLiteral("Exit(&E)") : text;
}

// 原 CComboBox::ResetContent() + AddString(...)：语言切换时重填下拉框的候选项。
// 原程序 ResetContent 之后选中项会丢（再发数据就报“请选择…”），这里保留当前选中项，
// 和 language.cpp 里 LanguageManager::apply() 处理下拉框的做法一致。
void pzRefillCombo(QComboBox *combo, const QStringList &items);

// 原 StdAfx.cpp 的 UnicodeToChar(strIn, pchOut, nCharLen)：
// QString → 定长 char 数组（GBK 字节串），长度截到 nCharLen，
// 所以可能不带结尾 0——原程序就是这么用的（例如 memcpy(dst, buf, 4)）。
void pzUnicodeToChar(const QString &text, char *out, int charLen);

// 原 StdAfx.cpp 的 CharToUnicode(pchIn, &pstrOut)：定长 char 数组 → QString（遇 0 结束）。
QString pzCharToUnicode(const char *buf, int maxLen);

// 原资源里的 ES_NUMBER（只允许数字）；allowMinus 对应 CMyEdit::OnChar（数字和负号）。
void pzLimitDigits(QLineEdit *edit, bool allowMinus = false);

// ============================================================================
// 对应原 MFC 类：CEditMsg（资源 IDD_DLG_EDITMSG，源文件 EditMsg.cpp/.h）
//
// 容器：顶部“发报类型”下拉框 8 项 ↔ 8 个属性页（原 ActivatePage() 的 case 0~7），
// “PutIn(&I)”按钮把当前下拉框选中的页面显示到报文模板区域，
// “退出发报界面(&E)”关闭本对话框。
// 控件对象名（ui->IDC_xxx）与原对话框资源 ID 完全一致。
// ============================================================================
class EditMsg : public QDialog
{
    Q_OBJECT

public:
    explicit EditMsg(QWidget *parent = nullptr);
    ~EditMsg() override;

    // 原 CEditMsg::ActivatePage(nIndex)：显示第 nIndex 个属性页
    // （序号与发报类型下拉框的 8 项一一对应，见 EditMsg.cpp 的 createPages()）
    void ActivatePage(int nIndex);
    // 原 CEditMsg::MoveChilds()：把页面摆到 IDC_DIALOG_AREA 上
    void MoveChilds();

public slots:
    // 原 CEditMsg::OnEditMsg(WM_EditMsg, 100, flag) / LanguageChangeEditMsg(lParam)：
    // F9 切换语言后刷新本对话框（发报类型下拉框、各静态文字、按钮）并逐个通知 8 个页面。
    //
    // 全工程统一的“语言刷新槽”接口：void retranslate();
    // （MainWindow::retranslateAllPages() 用 metaObject()->indexOfMethod("retranslate()")
    //   + QMetaObject::invokeMethod 调用，因此这里必须声明成 slot。）
    // 语言序号每次调用时现取 pzLangId()（= 原 sysconfig->lang_flg-1，与
    // LanguageManager::instance().index() 由 toggle() 同步维护、两者恒等），不做缓存，
    // 所以连按 F9 也不会错位。
    //
    // 与原程序的差别（有意的改进）：原程序 EditMsg 是 CEditMsg dlg; dlg.DoModal() 打开的，
    // 模态期间主界面的 F9 处理（CPzAppDlgApp::PreTranslateMessage → 给各窗口
    // SendMessage(WM_EditMsg, 100, flag)）实际上进不来 —— 那是一条死路径，所以原程序
    // 打开“编辑报文”后按 F9 换语言，本对话框的文案要等下一次打开才会变。
    // Qt 版 MainWindow 装的是应用级事件过滤器，模态对话框打开时也能收到 F9，
    // 因此这里实现了真正生效的刷新（比原程序完整）。
    void retranslate();
    // 原各页 OnBtnExit() 里的 FindWindow("EditMsgDlg") + ShowWindow + SetFocus
    void deactivatePage();

signals:
    // 原 pWnd->SendMessage(WM_SENDMSG, which, 0)：交给主界面去发报文
    void sendMessage(int which);
    // 原 ::SendMessage(StatusDlg, WM_STATUS, &mess, 0)：提示栏文字
    void statusMessage(const QString &text);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void OnBtnClose();              // 原 OnBtnClose()
    void OnBTNPutInBW();            // 原 OnBTNPutInBW()
    void OnDropdownComboMsgtype();  // 原 OnDropdownComboMsgtype()

private:
    void createPages();
    void readAddrFile();
    void refreshMsgTypeCombo();
    PzEditPage *pageAt(int index) const;

    Ui::EditMsg *ui;
    QStackedWidget *m_stack = nullptr;   // 相当于 IDC_DIALOG_AREA 那块显示区
    QWidget *m_blankPage = nullptr;      // 还没选报文类型 / 各页退出后显示的空白区
    QList<PzEditPage *> m_pageList;      // 顺序 = 发报类型下拉框序号
    int m_currentIndex = -1;             // 当前显示第几页（-1 = 空白区）
};

#endif // EDITMSG_H
