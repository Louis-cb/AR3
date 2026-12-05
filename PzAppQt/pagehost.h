#ifndef PAGEHOST_H
#define PAGEHOST_H

#include <QList>
#include <QWidget>

// 主界面中间区域的页面容器：一次只显示一个功能界面，默认显示主页面。
// 原程序里这些界面是独立的 WS_POPUP 窗口，移植后改为在同一区域内切换。
// 页面按资源里的原始尺寸放在 (0,0)，超出区域的部分按 MFC 的方式被裁掉
// （原程序在 1024×768 的 XP 机器上，弹道解算窗口同样是显示不全的）。
class PageHost : public QWidget
{
    Q_OBJECT

public:
    explicit PageHost(QWidget *parent = nullptr);

    void addPage(QWidget *page);
    void activatePage(QWidget *page);   // 页面是懒创建的，序号不固定，按指针切换

private:
    QList<QWidget *> m_pages;
    int m_current = -1;
};

#endif // PAGEHOST_H
