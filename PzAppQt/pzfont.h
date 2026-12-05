#ifndef PZFONT_H
#define PZFONT_H

#include <QAbstractButton>
#include <QCheckBox>
#include <QFont>
#include <QFontMetrics>
#include <QGroupBox>
#include <QLabel>
#include <QList>
#include <QRadioButton>
#include <QRect>
#include <QVariant>
#include <QWidget>

// 界面坐标全部是按 96 DPI 换算的像素值，字号也必须固定成像素，
// 否则 Windows 缩放 150% 时 Qt 会按 144 DPI 把 pt 放大 1.5 倍，文字撑破控件。
//
// 资源里的控件宽度是按当年的字宽画的，中文/英文文案或系统字体稍有差异就会
// 显示不全，所以再补一道“文字自适应”：右侧有空位就加宽（顶到邻居为止），
// 实在放不下才把该控件自己的字号调小。原始宽度/字号记在动态属性里，切回中文时还原。
inline void pzFitText(QWidget *widget)
{
    QString text;
    int margin = 0;

    if (QGroupBox *box = qobject_cast<QGroupBox *>(widget)) {
        text = box->title();
        margin = 12;
    } else if (QCheckBox *check = qobject_cast<QCheckBox *>(widget)) {
        text = check->text();
        margin = 24;   // 勾选框本身约占 20px，要留出来
    } else if (QRadioButton *radio = qobject_cast<QRadioButton *>(widget)) {
        text = radio->text();
        margin = 24;
    } else if (QAbstractButton *button = qobject_cast<QAbstractButton *>(widget)) {
        text = button->text();
        margin = 8;
    } else if (QLabel *label = qobject_cast<QLabel *>(widget)) {
        if (!label->styleSheet().isEmpty()) {
            return;   // 指示灯占位标签
        }
        text = label->text();
        margin = 2;
    } else {
        return;
    }

    if (text.isEmpty()) {
        return;
    }

    const char *kBaseWidth = "pzBaseWidth";
    const char *kBaseFont  = "pzBaseFont";
    if (!widget->property(kBaseWidth).isValid()) {
        widget->setProperty(kBaseWidth, widget->width());
        widget->setProperty(kBaseFont, widget->font());
    }

    const int baseWidth = widget->property(kBaseWidth).toInt();
    const QFont baseFont = widget->property(kBaseFont).value<QFont>();
    widget->setFont(baseFont);

    int need = QFontMetrics(baseFont).horizontalAdvance(text) + margin;
    int target = qMax(baseWidth, need);

    // 右侧可用边界：父窗口右沿，或右边最近的同级控件的左沿
    int limit = widget->parentWidget() ? widget->parentWidget()->width() : target;
    if (widget->parentWidget()) {
        const QRect self = widget->geometry();
        const QList<QWidget *> siblings =
            widget->parentWidget()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
        for (QWidget *sibling : siblings) {
            if (sibling == widget) {
                continue;
            }
            const QRect rect = sibling->geometry();
            if (rect.left() <= self.left()) {
                continue;
            }
            if (rect.top() >= self.bottom() || rect.bottom() <= self.top()) {
                continue;
            }
            limit = qMin(limit, rect.left() - 2);
        }
    }

    const int maxWidth = qMax(baseWidth, limit - widget->x());
    if (target > maxWidth) {
        target = maxWidth;
    }
    if (target != widget->width()) {
        widget->resize(target, widget->height());
    }

    // 加宽后仍放不下（差值超过 2px 才算）：只缩小这个控件的字号，最低 15px
    if (need > target + 2) {
        int pixelSize = baseFont.pixelSize() > 0 ? baseFont.pixelSize()
                                                 : qRound(baseFont.pointSizeF() * 96.0 / 72.0);
        while (need > target && pixelSize > 15) {
            --pixelSize;
            QFont smaller = baseFont;
            smaller.setPixelSize(pixelSize);
            need = QFontMetrics(smaller).horizontalAdvance(text) + margin;
            if (need <= target) {
                widget->setFont(smaller);
            }
        }
    }
}

inline void pzFitChildTexts(QWidget *root)
{
    const QList<QWidget *> children = root->findChildren<QWidget *>();
    for (QWidget *child : children) {
        pzFitText(child);
    }
}

// 每个界面构造函数里 ui->setupUi(this) 之后调用一次（子控件自动继承字号）
inline void pzApplyFixedFont(QWidget *widget)
{
    QFont font = widget->font();
    const qreal pointSize = font.pointSizeF();
    if (pointSize > 0.0) {
        font.setPixelSize(qRound(pointSize * 96.0 / 72.0));
        widget->setFont(font);
    }
    pzFitChildTexts(widget);
}

#endif // PZFONT_H
