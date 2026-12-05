#include "pzlight.h"

#include "pzpaths.h"

#include <QFile>
#include <QHash>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QWidget>

// ============================================================================
// 指示灯图片的加载与显示。
//
// 原程序对应代码（CPzAppDlgDlg::SetFontPic / CGunInfo::SetFontPic）：
//     temp1 = (HBITMAP)::LoadImage(0, GRAYLIGHT_DIRECT, IMAGE_BITMAP, 0, 0,
//                                  LR_CREATEDIBSECTION | LR_DEFAULTSIZE | LR_LOADFROMFILE);
//     pWnd->SetBitmap(temp1);
// Qt 里没有 HBITMAP，直接用 QPixmap 读同一个 bmp 文件即可——格式完全兼容。
// 唯一要注意的是：原程序那张图是 20x20，而界面上的静态控件比它大（例如 72x23），
// MFC 的 SS_BITMAP 是左上角原尺寸贴图，这里改为按控件高度等比缩放并居中，视觉上更整齐。
// ============================================================================

namespace {

// 四种状态对应的文件名（与原宏一致）
const char *lightFile(int state)
{
    switch (state) {
    case PzLightGreen:  return "green.bmp";
    case PzLightRed:    return "red.bmp";
    case PzLightYellow: return "yellow.bmp";
    case PzLightGray:
    default:            return "gray.bmp";
    }
}

// 兜底颜色（图片缺失时画个圆点，保证界面不出现空白控件）
QColor lightColor(int state)
{
    switch (state) {
    case PzLightGreen:  return QColor(0, 200, 0);
    case PzLightRed:    return QColor(220, 0, 0);
    case PzLightYellow: return QColor(230, 200, 0);
    case PzLightGray:
    default:            return QColor(160, 160, 160);
    }
}

// 状态 -> 图片缓存（QHash 的 key 就是 state，0~3）
QHash<int, QPixmap> &cache()
{
    static QHash<int, QPixmap> c;
    return c;
}

// 依次在几个候选位置找图片：数据目录/AR3hh/res、数据目录/res、exe/AR3hh/res
QString findLightFile(int state)
{
    const QString name = QString::fromLatin1(lightFile(state));
    const QStringList candidates = {
        pzDataFile(QStringLiteral("AR3hh/res/") + name),   // 发布结构：data/AR3hh/res
        pzDataFile(QStringLiteral("res/") + name),         // 简化结构：data/res
        pzDataFile(name),                                  // 直接放数据目录
    };
    for (const QString &path : candidates) {
        if (QFile::exists(path)) {
            return path;
        }
    }
    return QString();
}

} // namespace

QPixmap pzLightPixmap(int state)
{
    if (cache().contains(state)) {
        return cache().value(state);
    }

    QPixmap pixmap;
    const QString path = findLightFile(state);
    if (!path.isEmpty()) {
        pixmap.load(path);
    }

    if (pixmap.isNull()) {
        // 图片缺失：画一个 20x20 的实心圆，颜色对应状态。
        // 只打印一次警告，避免每次刷新灯都刷屏。
        static QSet<int> warned;
        if (!warned.contains(state)) {
            warned.insert(state);
            qWarning("pzlight: 找不到灯图片 %s，使用内置色块代替（数据目录=%s）",
                     lightFile(state), qPrintable(pzDataDir()));
        }
        pixmap = QPixmap(20, 20);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(lightColor(state));
        p.drawEllipse(1, 1, 18, 18);
        p.end();
    }

    cache().insert(state, pixmap);
    return pixmap;
}

void pzSetLight(QLabel *label, int state)
{
    if (label == nullptr) {
        return;
    }

    const QPixmap src = pzLightPixmap(state);
    if (src.isNull()) {
        return;
    }

    // 目标显示尺寸：取控件的内容区高度（高度不够时再按宽度约束），保持等比。
    const int w = qMax(8, label->contentsRect().width());
    const int h = qMax(8, label->contentsRect().height());
    const int side = qMin(w, h);
    QPixmap scaled = src.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    label->setPixmap(scaled);
    label->setAlignment(Qt::AlignCenter);
    label->setScaledContents(false);
    // 原来的实色背景（颜色块方案留下的 styleSheet）要去掉，否则会在图片周围描一圈
    label->setStyleSheet(QString());
    label->setText(QString());
}

void pzSetLightByName(QWidget *root, const char *name, int state)
{
    if (root == nullptr) {
        return;
    }
    pzSetLight(root->findChild<QLabel *>(QString::fromLatin1(name)), state);
}
