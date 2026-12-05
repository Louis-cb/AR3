#include "language.h"
#include "pzdata.h"
#include "pzfont.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QFontMetrics>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QMenu>
#include <QStringList>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVector>
#include <QWidget>

// 原 ReadIniFile() 里的 section[] 顺序：每个窗口用哪一节语言表
static QString sectionsForClass(const QString &className)
{
    if (className == QLatin1String("PzAppDlgDlg")) return QStringLiteral("mainpage");
    if (className == QLatin1String("MenuDlg"))     return QStringLiteral("mainmenu");
    if (className == QLatin1String("StatusDlg"))   return QStringLiteral("StatusDlg");
    if (className == QLatin1String("GunInfo"))     return QStringLiteral("GunInfo");
    if (className == QLatin1String("MsgCtrl"))     return QStringLiteral("MsgCtrl");
    if (className == QLatin1String("Ddjs"))        return QStringLiteral("DDJS");
    if (className == QLatin1String("FireCtrl"))    return QStringLiteral("FireCtrl");
    if (className == QLatin1String("InitSetting")) return QStringLiteral("InitSetting");
    if (className == QLatin1String("QueryData"))   return QStringLiteral("QueryData,QueryData2");
    if (className == QLatin1String("EditMsg") || className.startsWith(QLatin1String("Page")))
        return QStringLiteral("EditMsgPage");
    return QString();
}

static const QHash<QString, QVector<const LangEntry *> > &lookupTable()
{
    static QHash<QString, QVector<const LangEntry *> > table;
    if (table.isEmpty()) {
        for (int i = 0; i < kLangTableSize; ++i) {
            const LangEntry *entry = &kLangTable[i];
            const QString key = QString::fromLatin1(entry->section)
                                + QLatin1Char('|') + QString::fromLatin1(entry->id);
            table[key].append(entry);
        }
    }
    return table;
}

LanguageManager &LanguageManager::instance()
{
    static LanguageManager manager;
    return manager;
}

void LanguageManager::toggle()
{
    // 原 DealWithF9()：flag >= languagenum 时归零，这里语言数为 2
    m_index = (m_index + 1) % 2;
    // 原程序里到处是 sysconfig->lang_flg-1，这里同步一份，
    // 让从原代码照抄过来的 `pzLangId()` 立刻拿到新值。
    PzDataStore::instance().setLangId(m_index);
}

// 按“节 + 控件 ID + 第几条”取当前语言的文字。
// 原程序用 lang[节].MenuUnit[下标][lang_flg] 的方式取运行时字符串，
// 这里把同样顺序的条目按出现次序排队，nth 就是原来 MenuUnit 的下标。
QString LanguageManager::text(const char *section, const char *id, int nth) const
{
    if ((section == nullptr) || (id == nullptr) || (nth < 0)) {
        return QString();
    }

    const QString wantSection = QString::fromLatin1(section);
    const QString wantId = QString::fromLatin1(id);
    int seen = 0;
    for (int i = 0; i < kLangTableSize; ++i) {
        const LangEntry &entry = kLangTable[i];
        if (wantSection != QLatin1String(entry.section) || wantId != QLatin1String(entry.id)) {
            continue;
        }
        if (seen == nth) {
            return QString::fromUtf8(isChinese() ? entry.zh : entry.en);
        }
        ++seen;
    }
    return QString();
}

// 原 lang[节].MenuUnit[nth][lang_flg]：节内第 nth 条，与控件 ID 无关。
QString LanguageManager::entry(const char *section, int nth) const
{
    if ((section == nullptr) || (nth < 0)) {
        return QString();
    }

    const QString wantSection = QString::fromLatin1(section);
    int seen = 0;
    for (int i = 0; i < kLangTableSize; ++i) {
        const LangEntry &e = kLangTable[i];
        if (wantSection != QLatin1String(e.section)) {
            continue;
        }
        if (seen == nth) {
            return QString::fromUtf8(isChinese() ? e.zh : e.en);
        }
        ++seen;
    }
    return QString();
}

// 原 CPzAppDlgDlg::ReadIniFile() 里的 section[] 数组，顺序不能改
const char *LanguageManager::sectionName(int index)
{
    static const char *const kSections[] = {
        "mainpage", "mainmenu", "InitSetting", "GunInfo", "MsgCtrl", "DDJS",
        "FireCtrl", "StatusDlg", "EditMsgPage", "QueryData", "QueryData2", "MessageData"
    };
    const int count = static_cast<int>(sizeof(kSections) / sizeof(kSections[0]));
    if ((index < 0) || (index >= count)) {
        return "";
    }
    return kSections[index];
}

int LanguageManager::sectionIndex(const char *section)
{
    if (section == nullptr) {
        return -1;
    }
    for (int i = 0; i < 12; ++i) {
        if (qstrcmp(section, sectionName(i)) == 0) {
            return i;
        }
    }
    return -1;
}

void LanguageManager::apply()
{
    const bool en = (m_index != 0);
    const QHash<QString, QVector<const LangEntry *> > &table = lookupTable();

    const QWidgetList widgets = QApplication::allWidgets();
    for (QWidget *w : widgets) {
        const QString name = w->objectName();
        if (name.isEmpty()) {
            continue;
        }

        // 向上找到所属的原对话框，决定用哪一节语言表
        QString sections;
        for (QObject *obj = w; obj != nullptr; obj = obj->parent()) {
            QWidget *pw = qobject_cast<QWidget *>(obj);
            if (!pw) {
                continue;
            }
            sections = sectionsForClass(QString::fromLatin1(pw->metaObject()->className()));
            if (!sections.isEmpty()) {
                break;
            }
        }
        if (sections.isEmpty()) {
            continue;
        }

        // 菜单项（QAction）不是 QWidget，原程序用 ModifyMenu 单独改文案，
        // 这里对每个控件下挂的直接 QAction 也按对象名查一次语言表。
        const QList<QAction *> actions =
            w->findChildren<QAction *>(QString(), Qt::FindDirectChildrenOnly);
        for (QAction *action : actions) {
            if (action->objectName().isEmpty()) {
                continue;
            }
            const QVector<const LangEntry *> actionHits =
                table.value(sections + QLatin1Char('|') + action->objectName());
            if (!actionHits.isEmpty()) {
                action->setText(QString::fromUtf8(en ? actionHits.first()->en
                                                     : actionHits.first()->zh));
            }
        }

        QVector<const LangEntry *> hits;
        const QStringList secList = sections.split(QLatin1Char(','));
        for (const QString &sec : secList) {
            hits += table.value(sec + QLatin1Char('|') + name);
        }
        if (hits.isEmpty()) {
            continue;
        }

        // 菜单标题（原 ModifyMenu 按位置改 POPUP 文案）
        if (QMenu *menu = qobject_cast<QMenu *>(w)) {
            menu->setTitle(QString::fromUtf8(en ? hits.first()->en : hits.first()->zh));
            continue;
        }

        // 表格列头：原程序在 LanguageChangeXxx() 里 DeleteColumn/InsertColumn 重设
        if (QTableWidget *tableWidget = qobject_cast<QTableWidget *>(w)) {
            const int count = qMin(hits.size(), tableWidget->columnCount());
            for (int col = 0; col < count; ++col) {
                QTableWidgetItem *item = tableWidget->horizontalHeaderItem(col);
                if (!item) {
                    item = new QTableWidgetItem;
                    tableWidget->setHorizontalHeaderItem(col, item);
                }
                item->setText(QString::fromUtf8(en ? hits.at(col)->en : hits.at(col)->zh));
            }
            continue;
        }

        // 同一 ID 连续出现多条 = 下拉框的候选项
        if (QComboBox *combo = qobject_cast<QComboBox *>(w)) {
            if (hits.size() > 1) {
                // 原程序里各下拉框的候选文案是由界面自己的 LanguageChangeXxx() 用
                // ResetContent + AddString 重建的，而且**多数下拉框的第 0 项是空串占位**
                // （Ddjs 的"目标/数据获取方式"、MsgCtrl 的类型框等都是这样）。
                // 这里若直接 clear() + addItem() 会把"空占位项"和当前选中项一起弄丢：
                // 实测 Ddjs 的 IDC_COMBO_tyle 被重建成 2 项、currentIndex 变成 -1，
                // 于是 OnKillfocusCOMBOtyle 的两个分支（自动=1 / 手动=2）都进不去，
                // 表现为"选了手动输入数据却什么都不发生"。
                // 修法：项数与词条数匹配时就地改文本，不破坏结构，也不动 currentIndex。
                const bool hasLeadingEmpty = (combo->count() == hits.size() + 1)
                                             && combo->itemText(0).isEmpty();
                if ((combo->count() == hits.size()) || hasLeadingEmpty) {
                    const int offset = hasLeadingEmpty ? 1 : 0;
                    for (int k = 0; k < hits.size(); ++k) {
                        combo->setItemText(offset + k,
                                           QString::fromUtf8(en ? hits.at(k)->en : hits.at(k)->zh));
                    }
                } else {
                    const int current = combo->currentIndex();
                    combo->clear();
                    for (const LangEntry *entry : hits) {
                        combo->addItem(QString::fromUtf8(en ? entry->en : entry->zh));
                    }
                    if ((current >= 0) && (current < combo->count())) {
                        combo->setCurrentIndex(current);
                    }
                }
            }
            continue;
        }

        // 其余多值 ID：第一条是该控件的标题，后面若干条是运行时字符串
        //
        // 注意：多词条（hits.size()>1）的 QLabel / QGroupBox 属于“运行时才有内容”的控件，
        // 例如 GunInfo 的 IDC_STATIC_DWZH（到位/不到位）、StatudDlg 的 IDC_STATIC_TAG、
        // MsgCtrl 的 IDC_STATIC_MSGTYPE（接收/发送报文）。原程序在 F9 时是由各界面自己的
        // LanguageChangeXxx() 按“当前状态”重设这些文字的（GunInfo 甚至分三种情况），
        // 统一套第一条会把它刷成固定值（例如把“到位”刷成“调炮不到位”）。
        // 因此这里跳过它们，由各界面实现 retranslate() 自己处理；MainWindow 在 F9 后
        // 会依次调用各页面的 retranslate()。
        if (hits.size() > 1) {
            continue;
        }

        const QString text = QString::fromUtf8(en ? hits.first()->en : hits.first()->zh);
        if (QGroupBox *box = qobject_cast<QGroupBox *>(w)) {
            box->setTitle(text);
            pzFitText(box);
        } else if (QAbstractButton *button = qobject_cast<QAbstractButton *>(w)) {
            button->setText(text);
            pzFitText(button);
        } else if (QLabel *label = qobject_cast<QLabel *>(w)) {
            // 指示灯占位标签带样式表，保持灰底不写文字
            if (label->styleSheet().isEmpty()) {
                label->setText(text);
                pzFitText(label);
            }
        }
    }
}
