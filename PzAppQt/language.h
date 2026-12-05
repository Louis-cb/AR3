#ifndef LANGUAGE_H
#define LANGUAGE_H

#include <QString>

// 一条语言词条，对应 Conf/Language.ini 里的 UnitN=中文,English 行
struct LangEntry
{
    const char *section;   // 原 ini 节名
    const char *id;        // 对应控件资源 ID（为空表示运行时字符串）
    const char *zh;
    const char *en;
};

extern const LangEntry kLangTable[];
extern const int kLangTableSize;

// 对应原 CPzAppDlgApp::DealWithF9() + 各窗口的 LanguageChange()：
// F9 在中/英之间循环，然后把 Language.ini 的文案重新套到所有已创建的窗口上。
class LanguageManager
{
public:
    static LanguageManager &instance();

    int index() const { return m_index; }   // 0 = 中文，1 = English
    bool isChinese() const { return m_index == 0; }
    void toggle();
    void apply();

    // 原程序里有大量“不是控件标题、而是运行时才显示”的词条，例如
    //   MsgCtrl   : IDC_STATIC_MSGTYPE 的第 2/3 条 = 发送报文 / 接收报文
    //   StatusDlg : IDC_STATIC_TAG     的第 2 条起 = WM_NAVI 带过来的提示标签
    // 这些在 C 代码里是按 lang[节].MenuUnit[下标][lang_flg] 取的，
    // Qt 版统一用本函数按“节 + 控件 ID + 第几条”取当前语言的文字。
    // nth 从 0 开始；越界时返回空字符串。
    QString text(const char *section, const char *id, int nth) const;

    // 直接对应原代码的 lang[节].MenuUnit[nth][lang_flg]：
    // 按“节 + 该节第几条”取词条，不管它挂在哪个控件 ID 上。
    // 各 Show*/Page* 界面的表头、下拉项几乎都是这么取的（例如 ShowTarget 用
    // lang[9].MenuUnit[17] 作“目标正面(m)”列头），移植时照抄下标即可。
    QString entry(const char *section, int nth) const;

    // 原 ReadIniFile() 里 section[] 的顺序 → 节名：
    //   0 mainpage 1 mainmenu 2 InitSetting 3 GunInfo 4 MsgCtrl 5 DDJS
    //   6 FireCtrl 7 StatusDlg 8 EditMsgPage 9 QueryData 10 QueryData2 11 MessageData
    static const char *sectionName(int index);
    // 节名 → 下标（越界返回 -1）
    static int sectionIndex(const char *section);

    // 取“当前语言”的序号：原程序 sysconfig->lang_flg-1，0 中文 1 英文
    int langFlag() const { return m_index; }

private:
    LanguageManager() : m_index(0) {}
    int m_index;
};

#endif // LANGUAGE_H
