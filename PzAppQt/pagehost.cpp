#include "pagehost.h"

#include <QColor>
#include <QPalette>

PageHost::PageHost(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, false);
    setAutoFillBackground(true);

    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(0xF0, 0xF0, 0xF0));
    setPalette(pal);
}

void PageHost::addPage(QWidget *page)
{
    // 这些界面是从 QDialog 来的，默认是顶层窗口，必须先降成普通子控件
    page->setWindowFlags(Qt::Widget);
    page->setParent(this);
    page->move(0, 0);
    page->hide();
    m_pages.append(page);
}

void PageHost::activatePage(QWidget *page)
{
    if (!page || !m_pages.contains(page)) {
        return;
    }

    for (int i = 0; i < m_pages.size(); ++i) {
        m_pages[i]->setVisible(m_pages[i] == page);
    }
    m_current = m_pages.indexOf(page);
    page->raise();
}
