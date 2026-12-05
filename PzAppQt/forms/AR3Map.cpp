// AR3Map.cpp —— 原生 Qt 版“导航地图”页面（替代原 ActiveX/DTIS 地图控件）
//
// ============================================================================
// 一、原实现为什么不能移植
// ============================================================================
// 原 CAR3Map（MFC，资源 IDD_DLG_Map，源文件 AR3Map.cpp 共 2702 行）整个界面建立在
// 一个**没有随工程发布的 ActiveX 控件**上：
//   * dtiso_*.cpp / dtisx_*.cpp（共 59 个文件、5635 行）是 VC6 从 .ocx 的类型库
//     机器生成的 IDispatch 包装类，真正的引擎是未发布的 DTIS 7.1 地图控件；
//   * Conf/Language.ini 里的 Map_path=BFBQ\Rwanda\Rwanda_StdVec.wks 在仓库里不存在；
//   * AR3GIS.exe 也不在仓库里。
// 所以原程序按 F3 时 new CDTISX_MapSceneWidget() + Create() 在没有注册控件的机器上
// 必然失败，紧接着 sysInf() 对空 m_lpDispatch 调 InvokeHelper 直接崩溃。
// ActiveX 版无法、也不需要移植；本文件用 QGraphicsView 自己画战术态势。
//
// ============================================================================
// 二、本实现做了什么（2026-11 菜单命令复现）
// ============================================================================
// 只用 QtWidgets（没有 charts/webengine，也没有任何 COM/ActiveX 代码），
// 从共享数据 pzSys() / pzUseData() 读出战术要素并画到 QGraphicsScene：
//
//   图元            数据源                                     画法
//   --------------  -----------------------------------------  ---------------------
//   本炮/本车位置   pzSys()->position[]（MY_POSITION_ID）       十字 + 编号
//   目标            pzSys()->target[]（TARGET_ID）             方块 + TGT_Code
//   预选阵地        pzSys()->pre_position[]（PRE_POSITION_NUM） 空心三角 + 阵地号
//   安全区          pzUseData()->safe_data[]（safe_data_num）  半透明闭合多边形
//   遮蔽顶          pzUseData()->zbd_data[]（zbd_data_num）    小圆点 + zb_code
//   校正点          pzUseData()->jzdot_data[]（jzdot_data_num）小方点 + jz_code
//   保障点          pzUseData()->bzdot_data[]（bzdot_data_num）三角点 + 地名
//   转移路线        pzSys()->pos_zy[0..4].dot[0..dot_num-1]    虚线折线
//   阵地转移(本车)  pzSys()->self_zy（Begin_Dot→dot[]→End_Dot）实线折线
//
// 坐标约定和原程序一致：XYH_COOR.x 是北向、XYH_COOR.y 是东向（含带号）。
// 屏幕 y 轴向下，所以场景坐标取 (x_scene, y_scene) = (xyh.y, -xyh.x)。
//
// 与本任务逐条对应的原函数（行号指原始 AR3Map.cpp，共 2702 行）：
//   测距 Dis              OnDisplayDis        2001（DTIS tool_Measure_dis）
//   面积 Area             OnDisplayArea       2016（DTIS tool_Measure_area）
//   方位角 Az             OnDisplayAz         2033（DTIS tool_Measure_azimuth）
//   矩形/圆/多边形标绘    OnDisplayJx/Rx/Dbx  2378/2387/2405（DTIS rgn 工具）
//   删除最后一个标绘      OnDisplayToolClear  2412（原清除量算结果 + rgnMgr.clear）
//   经纬网                OnDisplayNetLine    2222（setGeoGridVisible(Grid_flag)）
//   射击圈                OnDisplayShoot      2243（createEllipse 310000/130000）
//   逐类显示              OnDisplayZd/Mb/...  632/545/718/795/868/1015
//   显示所有目标          OnDisplaymbAll      472
//   删除各类显示符号      OnDeleteMb/Zd/...   1616~1677（只 removePlotSblByID）
//   保障点路径规划        OnDisplayGhB/E/Data/Clear  2140/2149/2651/2206
//   高差计算(G)           OnDisplayG          2051（WinExec EGM2008.exe）
//   右键选点/存数据/查数据 OnRightSaveZD/MB、OnDisplaySaveData、OnDisplayData
//                         1910/1966/2514/2068
//   清除已选点            OnDisplayMapClear   2085
//   清除全部显示          OnDisplayDelAll     1553
//
// 特别注意（与任务描述的一处差异，按“先读原函数再照抄”执行）：
//   原 OnDeleteMb() / OnDeleteZd() / OnDeleteSafeArea() / OnDeleteBzd() /
//   OnDeleteJzd() / OnDeleteYxzd()（1616~1677 行）**没有修改共享内存**，只是
//   plotDoc().removePlotSblByID(id_xxx) 把 DTIS 标绘符号删掉并清空 id 变量。
//   因此本实现把“删除某类”做成：移除该类在**本页的显示符号**（对应的
//   QGraphicsItemGroup 隐藏），共享内存 / 报文数据一个字都不改；再点该类
//   “显示”即可恢复。任务里说的“置 0 或数量减 1”在原函数里并不存在，特此说明。
//
// ============================================================================
// 三、仍然无法复现的原命令（灰置 + tooltip 写明原因）
// ============================================================================
//   * 文件/新建/打开/保存/另存工作区：写 DTIS .wks 8.0.6 私有格式（257 层符号/
//     主题引用），本工程只能读不能写；地图窗口也由 MainWindow 管理，本页不退出。
//   * 斜率（坡度）、两点通视：原程序只是 selectTool("tool_Measure_slope") /
//     ("tool_Measure_twoPtsVis")，计算在 DTIS 控件内部，需要 DEM 高程栅格；
//     本工程 .wks 的 257 层全是矢量、没有 DEM，原菜单本身也是 GRAYED。
//   * 读取当前高程：原 OnDisplayGaoDu 只 SetTimer(5,1000)，真正取高程的
//     elevationFromGeoPt() 需要 DEM，且原程序在该路径上并没有实现可用的 UI。
//   * 开始/结束导航：原 OnDisplayDhB/E 依赖 GPS/惯导定时器（SetTimer 1/2）和
//     DTIS DrawLine；本页没有实时导航数据源，灰置。
//
// 数据文件（用 pzDataFile() 定位，和原程序 PWD 下的同名文件一致）：
//   Map_GH_Data.txt        保障点路径规划“查看数据”
//   multiobjective.txt     “保存阵地目标数据”的整数格式
//   multiobjective_map.txt “保存阵地目标数据”/“查看数据”的带经纬度格式
// 高程 H 没有 DEM 可取，写 0（原程序由 DTIS measureAlgorithm().elevationFromGeoPt
// 取得）；其余字段、行序、空格/制表符按原 fprintf 格式逐字复现。
// ============================================================================

#include "AR3Map.h"
#include <QListWidget>
#include "ui_AR3Map.h"

#include "language.h"
#include "pzbasemap.h"
#include "pzdata.h"
#include "pzfont.h"
#include "pzpaths.h"
#include "pzutil.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsEllipseItem>
#include <QGraphicsItem>
#include <QGraphicsItemGroup>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsPolygonItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QList>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <cmath>

namespace {

// ---------------------------------------------------------------- 配色
// 深色底图 + 高亮战术符号，接近原 DTIS 地图（原底图是卫星/矢量图）。
const QColor kMapBackground(0x13, 0x1C, 0x24);
const QColor kColorOwn(0x4D, 0xE6, 0x8C);       // 本炮/本车：亮绿
const QColor kColorTarget(0xFF, 0x6B, 0x6B);    // 目标：红
const QColor kColorPre(0x7C, 0xC8, 0xFF);       // 预选阵地：浅蓝
const QColor kColorSafe(0xFF, 0xC4, 0x57);      // 安全区：琥珀
const QColor kColorZbd(0xC8, 0xA2, 0xFF);       // 遮蔽顶：紫
const QColor kColorJzd(0xFF, 0xD1, 0x66);       // 校正点：黄
const QColor kColorBzd(0x62, 0xE0, 0xD0);       // 保障点：青
const QColor kColorRoute(0x9A, 0xD8, 0xFF);     // 转移路线：浅蓝虚线
const QColor kColorSelfRoute(0x8C, 0xFF, 0x9E); // 本车阵地转移：绿实线
const QColor kColorMeasure(0xFF, 0xE1, 0x7A);   // 测距线：亮黄
const QColor kColorArea(0x7A, 0xFF, 0xB2);      // 面积：亮绿
const QColor kColorAz(0x9A, 0xE6, 0xFF);        // 方位角：浅青
const QColor kColorPlotRect(0xFF, 0x66, 0xD9);  // 标绘矩形：洋红
const QColor kColorPlotCircle(0x4D, 0xE6, 0xFF);// 标绘圆：青
const QColor kColorPlotPolygon(0xFF, 0xA5, 0x4D); // 标绘多边形：橙
const QColor kColorGrid(0x9F, 0xC8, 0xE8);      // 经纬网：浅蓝灰
const QColor kColorShoot(0xFF, 0x3B, 0x3B);     // 射击圈：红
const QColor kColorGh(0xFF, 0x8A, 0x3D);        // 保障点路径：橙红
const QColor kColorSelectedZd(0x7C, 0xFF, 0xC8);
const QColor kColorSelectedMb(0xFF, 0xD0, 0x60);
const QColor kNoDataColor(0xA8, 0xB8, 0xC8);    // “暂无数据”

const qreal kSymbolRadius = 7.0;

// ---------------------------------------------------------------- 字符串/坐标小工具
// 原 CharToUnicode()：按系统 ANSI（中文 Windows = GBK）转换。结构体里的 char[N]
// 不保证有结束符，所以先按长度找 '\0'。保障点地名必须这样转，不能用 QString(char*)。
QString fixedLocalText(const char *data, int maxLen)
{
    if ((data == nullptr) || (maxLen <= 0)) {
        return QString();
    }
    int len = 0;
    while ((len < maxLen) && (data[len] != '\0')) {
        ++len;
    }
    return QString::fromLocal8Bit(data, len);
}

// zb_code / POS_ON 这类 char 字段在原程序里按整数用（见 ShowZBD / ShowPrePosition），
// 但如果是可打印字符则直接显示字符，避免出现乱码/控制字符。
QString codeFromChar(char value)
{
    const unsigned char byte = static_cast<unsigned char>(value);
    if ((byte >= 0x20) && (byte < 0x7F)) {
        return QString(QChar(byte));
    }
    return QString::number(static_cast<int>(byte));
}

// XYH_COOR.x 北向、xyh.y 东向；屏幕 y 轴向下，所以纵轴取反。
QPointF scenePoint(const XYH_COOR &xyh)
{
    return QPointF(static_cast<qreal>(xyh.y), -static_cast<qreal>(xyh.x));
}


// 工具提示统一中英双语：语言切换后不需要重新解析数据。
QString formatXyh(const XYH_COOR &xyh)
{
    return QStringLiteral("X(北向/N)=%1 m  Y(东向/E)=%2 m  H=%3 m")
        .arg(static_cast<qlonglong>(xyh.x))
        .arg(static_cast<qlonglong>(xyh.y))
        .arg(static_cast<int>(xyh.h));
}

QPen cosmeticPen(const QColor &color, Qt::PenStyle style = Qt::SolidLine, qreal width = 1.6)
{
    QPen pen(color);
    pen.setCosmetic(true);   // 线宽固定为屏幕像素，不随缩放变粗
    pen.setWidthF(width);
    pen.setStyle(style);
    return pen;
}

// ---------------------------------------------------------------- 点状符号
// 用 ItemIgnoresTransformations 让符号/文字保持固定屏幕大小：缩小到全图时仍然看得见，
// 放大时也不会变成巨无霸。它的局部坐标就是“屏幕像素”，所以 boundingRect/paint
// 全部按像素算。
class PzSymbolItem : public QGraphicsItem
{
public:
    enum Symbol {
        OwnPosition = 0,
        Target,
        PrePosition,
        ZBD,
        JZD,
        BZD,
        SelectedPosition,
        SelectedTarget
    };

    PzSymbolItem(Symbol symbol, const QPointF &scenePosition, const QString &label,
                 const QString &tooltip, const QColor &color, const QFont &baseFont)
        : m_symbol(symbol)
        , m_label(label)
        , m_color(color)
    {
        setPos(scenePosition);
        setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
        // 不接收鼠标按键，否则点中图元时 QGraphicsView 的 ScrollHandDrag 拖拽平移会被吃掉
        setAcceptedMouseButtons(Qt::NoButton);
        setToolTip(tooltip);

        m_font = baseFont;
        m_font.setPixelSize(11);
        const QFontMetrics metrics(m_font);
        m_labelWidth = metrics.horizontalAdvance(m_label);
        m_textHeight = metrics.height();
    }

    QRectF boundingRect() const override
    {
        const qreal r = kSymbolRadius + 2.0;
        QRectF rect(-r, -r, r * 2.0, r * 2.0);
        if (!m_label.isEmpty()) {
            const QRectF textRect(kSymbolRadius + 5.0, -m_textHeight / 2.0,
                                  m_labelWidth + 4.0, m_textHeight);
            rect = rect.united(textRect);
        }
        return rect;
    }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::Antialiasing, true);

        QPen pen(m_color);
        pen.setWidthF(1.6);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);

        const qreal r = kSymbolRadius;
        switch (m_symbol) {
        case OwnPosition:
            // 十字（原程序用 DTIS 的“当前阵地”符号；这里用最直观的十字 + 编号）
            painter->drawLine(QPointF(-r - 2.0, 0.0), QPointF(r + 2.0, 0.0));
            painter->drawLine(QPointF(0.0, -r - 2.0), QPointF(0.0, r + 2.0));
            painter->setBrush(m_color);
            painter->drawEllipse(QPointF(0.0, 0.0), 1.8, 1.8);
            break;
        case Target:
            // 方块 + TGT_Code
            painter->drawRect(QRectF(-r, -r, r * 2.0, r * 2.0));
            break;
        case PrePosition: {
            // 空心三角
            QPolygonF triangle;
            triangle << QPointF(0.0, -r - 1.0)
                     << QPointF(-r, r + 1.0)
                     << QPointF(r, r + 1.0);
            painter->drawPolygon(triangle);
            break;
        }
        case ZBD:
            // 小圆点
            painter->setBrush(m_color);
            painter->drawEllipse(QPointF(0.0, 0.0), 4.0, 4.0);
            break;
        case JZD:
            // 小方点
            painter->setBrush(m_color);
            painter->drawRect(QRectF(-4.0, -4.0, 8.0, 8.0));
            break;
        case BZD: {
            // 三角点
            QPolygonF triangle;
            triangle << QPointF(0.0, -r - 1.0)
                     << QPointF(-r, r + 1.0)
                     << QPointF(r, r + 1.0);
            painter->setBrush(m_color);
            painter->drawPolygon(triangle);
            break;
        }
        case SelectedPosition: {
            // 右键“选择当前点为阵地”：菱形 + 十字
            QPolygonF diamond;
            diamond << QPointF(0.0, -r - 2.0)
                    << QPointF(-r - 2.0, 0.0)
                    << QPointF(0.0, r + 2.0)
                    << QPointF(r + 2.0, 0.0);
            painter->drawPolygon(diamond);
            painter->drawLine(QPointF(-r - 4.0, 0.0), QPointF(r + 4.0, 0.0));
            painter->drawLine(QPointF(0.0, -r - 4.0), QPointF(0.0, r + 4.0));
            break;
        }
        case SelectedTarget: {
            // 右键“选择当前点为目标”：实心菱形
            QPolygonF diamond;
            diamond << QPointF(0.0, -r - 2.0)
                    << QPointF(-r - 2.0, 0.0)
                    << QPointF(0.0, r + 2.0)
                    << QPointF(r + 2.0, 0.0);
            painter->setBrush(m_color);
            painter->drawPolygon(diamond);
            break;
        }
        default:
            break;
        }

        if (!m_label.isEmpty()) {
            // 注意：QPainter::drawText() 用的是 pen 颜色，不是 brush；
            // 这里如果把 pen 设成 NoPen 文字就会完全看不见。
            painter->setPen(m_color);
            painter->setBrush(Qt::NoBrush);
            painter->setFont(m_font);
            painter->drawText(QRectF(kSymbolRadius + 5.0, -m_textHeight / 2.0,
                                     m_labelWidth + 4.0, m_textHeight),
                              static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter),
                              m_label);
        }
    }

    int type() const override { return QGraphicsItem::UserType + 1; }

private:
    Symbol m_symbol;
    QString m_label;
    QColor m_color;
    QFont m_font;
    int m_labelWidth = 0;
    int m_textHeight = 0;
};

// 固定屏幕大小的文字（安全区编号、标绘标签、“暂无数据”）。局部坐标以自身中心为原点，
// 所以 setPos() 的锚点就是文字中心。
class PzTextItem : public QGraphicsItem
{
public:
    PzTextItem(const QString &text, const QColor &color, const QFont &baseFont, int pixelSize)
        : m_text(text)
        , m_color(color)
    {
        setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
        setAcceptedMouseButtons(Qt::NoButton);
        m_font = baseFont;
        m_font.setPixelSize(pixelSize);
        m_font.setBold(true);
        rebuildBounds();
    }

    void setText(const QString &text)
    {
        if (m_text == text) {
            return;
        }
        prepareGeometryChange();
        m_text = text;
        rebuildBounds();
        update();
    }

    QRectF boundingRect() const override { return m_rect; }

    void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
    {
        painter->setRenderHint(QPainter::TextAntialiasing, true);
        // 同上：drawText 只认 pen 颜色。
        painter->setPen(m_color);
        painter->setBrush(Qt::NoBrush);
        painter->setFont(m_font);
        painter->drawText(m_rect, static_cast<int>(Qt::AlignCenter), m_text);
    }

    int type() const override { return QGraphicsItem::UserType + 2; }

private:
    void rebuildBounds()
    {
        const QFontMetrics metrics(m_font);
        const qreal width = metrics.horizontalAdvance(m_text) + 6.0;
        const qreal height = metrics.height() + 2.0;
        m_rect = QRectF(-width / 2.0, -height / 2.0, width, height);
    }

    QString m_text;
    QColor m_color;
    QFont m_font;
    QRectF m_rect;
};

// ---------------------------------------------------------------- 只读文本对话框
// 原 OnDisplayData 用 notepad.exe 打开 multiobjective_map.txt；Qt 版放进只读对话框，
// 避免依赖外部程序，也便于测试（原任务要求“把它显示的文本放进只读对话框”）。
class PzReadOnlyDialog : public QDialog
{
public:
    PzReadOnlyDialog(QWidget *parent, const QString &title, const QString &text)
        : QDialog(parent)
    {
        const bool zh = LanguageManager::instance().isChinese();
        setWindowTitle(title);
        resize(560, 420);

        QPlainTextEdit *edit = new QPlainTextEdit(this);
        edit->setReadOnly(true);
        edit->setLineWrapMode(QPlainTextEdit::NoWrap);
        QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        mono.setPixelSize(13);
        edit->setFont(mono);
        edit->setPlainText(text);

        QDialogButtonBox *buttons = new QDialogButtonBox(this);
        QPushButton *ok = buttons->addButton(QDialogButtonBox::Ok);
        ok->setText(zh ? QStringLiteral("确定") : QStringLiteral("OK"));
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);

        QVBoxLayout *root = new QVBoxLayout(this);
        root->setContentsMargins(6, 6, 6, 6);
        root->addWidget(edit, 1);
        root->addWidget(buttons);
    }
};

// ---------------------------------------------------------------- 量算小工具
const qreal kPiValue = 3.14159265358979323846;

// 球面距离（haversine）。原程序用 DTIS 的 MeasureAlgorithm；这里用同一量级的球面
// 公式，卢旺达范围内与 WGS84 椭球距离的差异 < 0.5%。
qreal haversineMeters(double lat1, double lon1, double lat2, double lon2)
{
    const double toRad = kPiValue / 180.0;
    const double dLat = (lat2 - lat1) * toRad;
    const double dLon = (lon2 - lon1) * toRad;
    const double a = std::sin(dLat / 2.0) * std::sin(dLat / 2.0)
                     + std::cos(lat1 * toRad) * std::cos(lat2 * toRad)
                           * std::sin(dLon / 2.0) * std::sin(dLon / 2.0);
    const double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
    return static_cast<qreal>(6371008.8 * c);   // WGS84 平均半径
}

// 场景坐标下的方位角，单位 mil（1 圆周 = 6000 mil，与 pzutil.h 的 PzCoord::MIL 一致）。
// 场景 x = 东向，y = -北向；所以东向差 = dx，北向差 = -dy。
qreal azimuthMil(const QPointF &from, const QPointF &to)
{
    const qreal east = to.x() - from.x();
    const qreal north = -(to.y() - from.y());
    qreal deg = std::atan2(east, north) * 180.0 / kPiValue;
    if (deg < 0.0) {
        deg += 360.0;
    }
    return deg * 6000.0 / 360.0;
}

// 场景坐标（UTM 米）下两点平面距离；用于半径/矩形/多边形面积。
qreal planarMeters(const QPointF &a, const QPointF &b)
{
    return std::hypot(b.x() - a.x(), b.y() - a.y());
}

// ---------------------------------------------------------------- “图层”对话框
// 列出 wks 里的全部图层（名称 + 表名 + 比例尺范围），可以逐层开关。
// 默认勾选状态来自 wks 图例（<legendlayer checked="Qt::Checked">）。
class PzLayerDialog : public QDialog
{
public:
    PzLayerDialog(QWidget *parent, const QList<PzMapLayer> &layers, const QString &workspace)
        : QDialog(parent)
    {
        const bool zh = LanguageManager::instance().isChinese();
        setWindowTitle((zh ? QStringLiteral("图层 - %1") : QStringLiteral("Layers - %1"))
                           .arg(workspace));
        resize(470, 560);

        QWidget *content = new QWidget(this);
        QGridLayout *grid = new QGridLayout(content);
        grid->setContentsMargins(8, 4, 8, 4);
        grid->setHorizontalSpacing(10);
        grid->setVerticalSpacing(1);
        m_boxes.reserve(layers.size());
        for (int i = 0; i < layers.size(); ++i) {
            const PzMapLayer &layer = layers.at(i);
            QCheckBox *box = new QCheckBox(content);
            QString text = layer.name.isEmpty() ? layer.table : layer.name;
            if (!layer.table.isEmpty() && (layer.table != layer.name)) {
                text += QStringLiteral("   [") + layer.table + QLatin1Char(']');
            }
            box->setText(text);
            box->setChecked(layer.enabled);
            box->setEnabled(layer.usable);
            if (!layer.usable) {
                box->setToolTip(layer.problem);
            } else if (layer.scaleBasedVisibility) {
                box->setToolTip(QStringLiteral("1:%1 ~ 1:%2")
                                    .arg(qRound64(layer.minScale))
                                    .arg(qRound64(layer.maxScale)));
            }
            grid->addWidget(box, i, 0);
            m_boxes.append(box);
        }
        grid->setColumnStretch(0, 1);
        grid->setRowStretch(layers.size(), 1);

        QScrollArea *scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setWidget(content);

        QDialogButtonBox *buttons = new QDialogButtonBox(this);
        QPushButton *allButton = buttons->addButton(zh ? QStringLiteral("全部显示")
                                                      : QStringLiteral("Show all"),
                                                   QDialogButtonBox::ActionRole);
        QPushButton *noneButton = buttons->addButton(zh ? QStringLiteral("全部隐藏")
                                                       : QStringLiteral("Hide all"),
                                                    QDialogButtonBox::ActionRole);
        QPushButton *okButton = buttons->addButton(QDialogButtonBox::Ok);
        QPushButton *cancelButton = buttons->addButton(QDialogButtonBox::Cancel);
        okButton->setText(zh ? QStringLiteral("确定") : QStringLiteral("OK"));
        cancelButton->setText(zh ? QStringLiteral("取消") : QStringLiteral("Cancel"));
        connect(allButton, &QPushButton::clicked, this, [this]() { setAllChecked(true); });
        connect(noneButton, &QPushButton::clicked, this, [this]() { setAllChecked(false); });
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        QVBoxLayout *root = new QVBoxLayout(this);
        root->setContentsMargins(6, 6, 6, 6);
        root->addWidget(scroll, 1);
        root->addWidget(buttons);
    }

    QVector<bool> checkedLayers() const
    {
        QVector<bool> result;
        result.reserve(m_boxes.size());
        for (const QCheckBox *box : m_boxes) {
            result.append(box->isChecked());
        }
        return result;
    }

private:
    void setAllChecked(bool checked)
    {
        for (QCheckBox *box : m_boxes) {
            if (box->isEnabled()) {
                box->setChecked(checked);
            }
        }
    }

    QVector<QCheckBox *> m_boxes;
};

// ---------------------------------------------------------------- 数据表填充
void setTableItem(QTableWidget *table, int row, int column,
                  const QString &text, int alignment)
{
    if ((table == nullptr) || (row < 0) || (row >= table->rowCount())
        || (column < 0) || (column >= table->columnCount())) {
        return;
    }
    QTableWidgetItem *item = table->item(row, column);
    if (item == nullptr) {
        item = new QTableWidgetItem;
        table->setItem(row, column, item);
    }
    item->setText(text);
    item->setTextAlignment(alignment);
    item->setToolTip(text);   // 列宽不够时省略号显示，鼠标悬停能看到全文
}

// 关闭外部程序（Notepad / EGM2008）的测试开关：自动测试时设置 PZ_NO_OPEN=1，
// 避免弹出外部窗口影响截图；正常运行不设置，行为与原程序一致。
bool externalOpenDisabled()
{
    return qEnvironmentVariableIsSet("PZ_NO_OPEN");
}

} // namespace

// ============================================================================
// 构造/析构
// ============================================================================


AR3Map::AR3Map(QWidget *parent)
    : QDialog(parent)
    , ui(new Ui::AR3Map)
{
    // AR3Map.ui 是空对话框（只有窗口尺寸/字体），控件全部在 buildUi() 里用代码创建。
    ui->setupUi(this);
    setWindowTitle(QStringLiteral("AR3Map"));

    // 原地图窗口占满 1024×768 的屏幕；Qt 版放进 MainWindow 的页面区，
    // 这里先给 1024×(768-76-38)=1024×654，showEvent() 里再按 PageHost 实际大小铺满。
    resize(1024, 654);

    for (int i = 0; i < LayerCount; ++i) {
        m_layerVisible[i] = true;
    }

    // 底图工作空间默认路径：数据目录下的 map/Rwanda_StdVec.wks
    // （原程序 Conf/Language.ini 的 Map_path=BFBQ\Rwanda\Rwanda_StdVec.wks 指向同一份数据）。
    // 真正的解析放在 showEvent() 里懒加载，避免拖慢程序启动。
    m_baseMapPath = pzDataFile(QStringLiteral("map/Rwanda_StdVec.wks"));

    buildUi();

    // 状态栏“一次性提示”的定时器（底图跳过图层等提示 10 秒后恢复）
    m_noteTimer = new QTimer(this);
    m_noteTimer->setSingleShot(true);
    connect(m_noteTimer, &QTimer::timeout, this, [this]() {
        m_tempNote.clear();
        updateStatusText();
    });

    // 经纬网重建节流：滚轮/滚动条/窗口尺寸变化时合并到一次。
    m_gridTimer = new QTimer(this);
    m_gridTimer->setSingleShot(true);
    m_gridTimer->setInterval(40);
    connect(m_gridTimer, &QTimer::timeout, this, [this]() { updateGeoGrid(); });

    pzApplyFixedFont(this);
    retranslate();   // 菜单/工具栏/表头/占位文字按当前语言

    // 先画一遍：页面是启动时创建的，F3 显示之前 grab() 也应该有内容。
    // 注意：这时候页面还不可见，ensureBaseMap() 会被 m_baseMapAllowed 挡住，
    // 底图在 showEvent() 里才真正加载（懒加载、只加载一次）。
    if (QLayout *rootLayout = layout()) {
        rootLayout->activate();
    }
    reload();
}

AR3Map::~AR3Map()
{
    delete ui;
}

// ============================================================================
// 界面搭建（所有控件都在代码里创建，不往 .ui 里加控件）
// ============================================================================
QAction *AR3Map::createAction(const QString &objectName, const QString &text, bool checkable)
{
    QAction *action = new QAction(text, this);
    action->setObjectName(objectName);
    if (checkable) {
        action->setCheckable(true);
    }
    return action;
}

void AR3Map::buildUi()
{
    // ------------------------------------------------------------ 动作
    // 文件（全部灰置：wks 8.0.6 私有格式只能读不能写）
    m_actFileNew = createAction(QStringLiteral("ID_FILE_NEW"), QString());
    m_actFileOpen = createAction(QStringLiteral("ID_FILE_OPEN"), QString());
    m_actFileSave = createAction(QStringLiteral("ID_FILE_SAVE"), QString());
    m_actFileSaveAs = createAction(QStringLiteral("ID_FILE_SAVE_AS"), QString());
    m_actFileExit = createAction(QStringLiteral("ID_APP_EXIT"), QString());
    m_actFileNew->setEnabled(false);
    m_actFileOpen->setEnabled(false);
    m_actFileSave->setEnabled(false);
    m_actFileSaveAs->setEnabled(false);
    m_actFileExit->setEnabled(false);

    // 地图操作
    m_actNetLine = createAction(QStringLiteral("ID_DISPLAY_NetLine"), QString(), true);
    m_actShoot = createAction(QStringLiteral("ID_DISPLAY_Shoot"), QString(), true);
    m_actPlotRect = createAction(QStringLiteral("ID_DISPLAY_JX"), QString(), true);
    m_actPlotCircle = createAction(QStringLiteral("ID_DISPLAY_RX"), QString(), true);
    m_actPlotPolygon = createAction(QStringLiteral("ID_DISPLAY_DBX"), QString(), true);
    m_actPlotRegionData = createAction(QStringLiteral("ID_DISPLAY_RgnData"), QString());
    m_actPlotDelete = createAction(QStringLiteral("ID_DISPLAY_ToolClear"), QString());
    m_actShowAll = createAction(QStringLiteral("ID_DISPLAY_ALL"), QString());
    m_actShowAllTargets = createAction(QStringLiteral("ID_DISPLAYMB_ALL"), QString());
    m_actDeleteTargets = createAction(QStringLiteral("ID_DELETE_MB"), QString());
    m_actDeletePositions = createAction(QStringLiteral("ID_DELETE_ZD"), QString());
    m_actDeleteSafeArea = createAction(QStringLiteral("ID_DELETE_SafeArea"), QString());
    m_actDeleteBzd = createAction(QStringLiteral("ID_DELETE_BZD"), QString());
    m_actDeleteJzd = createAction(QStringLiteral("ID_DELETE_JZD"), QString());
    m_actDeletePrePositions = createAction(QStringLiteral("ID_DELETE_YXZD"), QString());

    // 量算
    m_actDis = createAction(QStringLiteral("ID_DISPLAY_Dis"), QString(), true);
    m_actArea = createAction(QStringLiteral("ID_DISPLAY_Area"), QString(), true);
    m_actSlope = createAction(QStringLiteral("ID_DISPLAY_Slope"), QString());
    m_actAz = createAction(QStringLiteral("ID_DISPLAY_AZ"), QString(), true);
    m_actTwoPtsVis = createAction(QStringLiteral("ID_DISPLAY_TwoPtsVis"), QString());
    m_actClearMeasure = createAction(QStringLiteral("ID_DISPLAY_Clear"), QString());
    m_actElevationG = createAction(QStringLiteral("ID_DISPLAY_G"), QString());
    m_actSlope->setEnabled(false);
    m_actTwoPtsVis->setEnabled(false);

    // 路径规划
    m_actGhStart = createAction(QStringLiteral("ID_DISPLAY_GH_B"), QString());
    m_actGhEnd = createAction(QStringLiteral("ID_DISPLAY_GH_E"), QString());
    m_actGhData = createAction(QStringLiteral("ID_DISPLAY_GH_Data"), QString());
    m_actGhClear = createAction(QStringLiteral("ID_DISPLAY_GH_Clear"), QString());
    m_actTransferRoute = createAction(QStringLiteral("ID_DISPLAY_ZY"), QString(), true);
    m_actTransferRoute->setChecked(true);

    // 显示（6 类逐类开关 + 原有放大/缩小/全部删除）
    m_actShowPositions = createAction(QStringLiteral("ID_DISPLAY_ZD"), QString(), true);
    m_actShowTargets = createAction(QStringLiteral("ID_DISPLAY_MB"), QString(), true);
    m_actShowSafeArea = createAction(QStringLiteral("ID_DISPLAY_SafeArea"), QString(), true);
    m_actShowBzd = createAction(QStringLiteral("ID_DISPLAY_BZD"), QString(), true);
    m_actShowJzd = createAction(QStringLiteral("ID_DISPLAY_JZD"), QString(), true);
    m_actShowPrePositions = createAction(QStringLiteral("ID_DISPLAY_YXZD"), QString(), true);
    m_actShowPositions->setChecked(true);
    m_actShowTargets->setChecked(true);
    m_actShowSafeArea->setChecked(true);
    m_actShowBzd->setChecked(true);
    m_actShowJzd->setChecked(true);
    m_actShowPrePositions->setChecked(true);
    m_actNavStart = createAction(QStringLiteral("ID_DISPLAY_DH_B"), QString());
    m_actNavEnd = createAction(QStringLiteral("ID_DISPLAY_DH_E"), QString());
    m_actNavStart->setEnabled(false);
    m_actNavEnd->setEnabled(false);
    m_actZoomIn = createAction(QStringLiteral("ID_DISPLAY_Zoomin"), QString());
    m_actZoomOut = createAction(QStringLiteral("ID_DISPLAY_Zoomout"), QString());
    m_actClear = createAction(QStringLiteral("ID_DISPLAY_DelAll"), QString());

    // 工具栏
    m_actCenterSelf = createAction(QStringLiteral("IDC_ACTION_CenterSelf"), QString());
    m_actDataTable = createAction(QStringLiteral("IDC_ACTION_ShowDataTable"), QString(), true);
    m_actDataTable->setChecked(true);
    m_actBaseMap = createAction(QStringLiteral("IDC_ACTION_BaseMap"), QString(), true);
    m_actBaseMap->setChecked(true);
    m_actClearPlots = createAction(QStringLiteral("IDC_ACTION_ClearPlots"), QString());
    m_actLayers = createAction(QStringLiteral("IDC_ACTION_Layers"), QString());

    // 右键菜单（原 IDR_MENU_Data）
    m_actSaveCurrentPosition = createAction(QStringLiteral("ID_Right_SaveZD"), QString());
    m_actSaveCurrentTarget = createAction(QStringLiteral("ID_Right_SaveMB"), QString());
    m_actSaveTargetData = createAction(QStringLiteral("ID_DISPLAY_SaveData"), QString());
    m_actViewData = createAction(QStringLiteral("ID_DISPLAY_Data"), QString());
    m_actElevationNow = createAction(QStringLiteral("ID_DISPLAY_GaoDu"), QString());
    m_actElevationNow->setEnabled(false);
    m_actClearSelected = createAction(QStringLiteral("ID_DISPLAY_MapClear"), QString());

    // ------------------------------------------------------------ 菜单栏
    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName(QStringLiteral("IDC_MENUBAR_Map"));
    m_menuBar->setNativeMenuBar(false);
    buildMenus();

    // ------------------------------------------------------------ 工具栏
    m_toolBar = new QToolBar(this);
    m_toolBar->setObjectName(QStringLiteral("IDC_TOOLBAR_Map"));
    m_toolBar->setMovable(false);
    m_toolBar->setFloatable(false);
    m_toolBar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_toolBar->addAction(m_actShowAll);
    m_toolBar->addAction(m_actZoomIn);
    m_toolBar->addAction(m_actZoomOut);
    m_toolBar->addAction(m_actCenterSelf);
    m_toolBar->addAction(m_actClear);
    m_toolBar->addSeparator();
    m_toolBar->addAction(m_actBaseMap);
    m_toolBar->addAction(m_actDis);          // “测距”= 原 ID_DISPLAY_Dis
    m_toolBar->addAction(m_actClearPlots);
    m_toolBar->addAction(m_actLayers);
    m_toolBar->addSeparator();
    m_toolBar->addAction(m_actDataTable);
    // 地物标注字号：小/中/大（对应 PzBaseMap::setLabelSizeFactor 0.8/1.0/1.3）
    m_toolBar->addSeparator();
    m_labelSizeCombo = new QComboBox(m_toolBar);
    m_labelSizeCombo->setObjectName(QStringLiteral("IDC_COMBO_LabelSize"));
    m_labelSizeCombo->setMinimumContentsLength(8);
    m_labelSizeCombo->addItem(QString(), 0.8);
    m_labelSizeCombo->addItem(QString(), 1.0);
    m_labelSizeCombo->addItem(QString(), 1.3);
    m_labelSizeCombo->setCurrentIndex(1);       // 默认“中”
    m_toolBar->addWidget(m_labelSizeCombo);

    connect(m_labelSizeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
                if ((m_labelSizeCombo == nullptr) || (index < 0)) {
                    return;
                }
                const double factor = m_labelSizeCombo->itemData(index).toDouble();
                if (m_baseMap != nullptr) {
                    m_baseMap->setLabelSizeFactor(factor);
                }
                if (m_baseMapItem != nullptr) {
                    m_baseMapItem->update();
                }
            });

    // ------------------------------------------------------------ 菜单连接
    connect(m_actNetLine, &QAction::toggled, this, &AR3Map::toggleNetLine);
    connect(m_actShoot, &QAction::toggled, this, &AR3Map::toggleShoot);

    const auto connectTool = [this](QAction *action) {
        connect(action, &QAction::triggered, this, [this, action]() {
            const Tool tool = toolForAction(action);
            if ((tool != ToolNone) && (m_tool == tool)) {
                finishTool(true);      // 再点一次当前工具 = 结束
            } else {
                setTool(tool);
            }
        });
    };
    connectTool(m_actDis);
    connectTool(m_actArea);
    connectTool(m_actAz);
    connectTool(m_actPlotRect);
    connectTool(m_actPlotCircle);
    connectTool(m_actPlotPolygon);

    connect(m_actPlotDelete, &QAction::triggered, this, &AR3Map::deleteLastPlot);
    connect(m_actPlotRegionData, &QAction::triggered, this, &AR3Map::showPlotRegionData);
    connect(m_actShowAll, &QAction::triggered, this, &AR3Map::showAll);
    connect(m_actShowAllTargets, &QAction::triggered, this, &AR3Map::showAllTargets);

    connect(m_actDeleteTargets, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerTargets, false); });
    connect(m_actDeletePositions, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerPositions, false); });
    connect(m_actDeleteSafeArea, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerSafeArea, false); });
    connect(m_actDeleteBzd, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerBzd, false); });
    connect(m_actDeleteJzd, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerJzd, false); });
    connect(m_actDeletePrePositions, &QAction::triggered, this,
            [this]() { setLayerVisible(LayerPrePositions, false); });

    connect(m_actClearMeasure, &QAction::triggered, this, &AR3Map::clearMeasureResults);
    connect(m_actElevationG, &QAction::triggered, this, &AR3Map::openElevationCalculator);

    connect(m_actGhStart, &QAction::triggered, this, &AR3Map::startGhPlanning);
    connect(m_actGhEnd, &QAction::triggered, this, &AR3Map::endGhPlanning);
    connect(m_actGhData, &QAction::triggered, this, &AR3Map::writeGhDataFile);
    connect(m_actGhClear, &QAction::triggered, this, &AR3Map::clearGhPlanning);
    connect(m_actTransferRoute, &QAction::toggled, this, [this](bool visible) {
        m_transferRouteVisible = visible;
        applyLayerVisibility();
        updateStatusText();
    });

    connect(m_actShowPositions, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerPositions, visible); });
    connect(m_actShowTargets, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerTargets, visible); });
    connect(m_actShowSafeArea, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerSafeArea, visible); });
    connect(m_actShowBzd, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerBzd, visible); });
    connect(m_actShowJzd, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerJzd, visible); });
    connect(m_actShowPrePositions, &QAction::toggled, this,
            [this](bool visible) { setLayerVisible(LayerPrePositions, visible); });

    connect(m_actZoomIn, &QAction::triggered, this, &AR3Map::zoomIn);
    connect(m_actZoomOut, &QAction::triggered, this, &AR3Map::zoomOut);
    connect(m_actClear, &QAction::triggered, this, &AR3Map::clearAll);
    connect(m_actCenterSelf, &QAction::triggered, this, &AR3Map::centerSelf);
    connect(m_actDataTable, &QAction::toggled, this, &AR3Map::setDataTableVisible);
    connect(m_actBaseMap, &QAction::toggled, this, &AR3Map::toggleBaseMap);
    connect(m_actClearPlots, &QAction::triggered, this, &AR3Map::clearPlots);
    connect(m_actLayers, &QAction::triggered, this, &AR3Map::showLayerDialog);

    // 右键菜单动作
    connect(m_actSaveCurrentPosition, &QAction::triggered,
            this, &AR3Map::saveCurrentPointAsPosition);
    connect(m_actSaveCurrentTarget, &QAction::triggered,
            this, &AR3Map::saveCurrentPointAsTarget);
    connect(m_actSaveTargetData, &QAction::triggered, this, &AR3Map::saveTargetData);
    connect(m_actViewData, &QAction::triggered, this, &AR3Map::viewTargetData);
    connect(m_actClearSelected, &QAction::triggered, this, &AR3Map::clearSelectedPoints);

    // ------------------------------------------------------------ 地图视图
    m_scene = new QGraphicsScene(this);
    m_scene->setObjectName(QStringLiteral("IDC_SCENE_Map"));
    m_view = new QGraphicsView(m_scene, this);
    m_view->setObjectName(QStringLiteral("IDC_GRAPHICSVIEW_Map"));
    m_view->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing
                           | QPainter::SmoothPixmapTransform);
    m_view->setDragMode(QGraphicsView::ScrollHandDrag);          // 鼠标左键拖拽平移
    m_view->setTransformationAnchor(QGraphicsView::AnchorUnderMouse);   // 滚轮以鼠标为中心缩放
    m_view->setResizeAnchor(QGraphicsView::AnchorViewCenter);
    m_view->setViewportUpdateMode(QGraphicsView::FullViewportUpdate);
    m_view->setBackgroundBrush(kMapBackground);
    m_view->setFrameShape(QFrame::StyledPanel);
    m_view->setMinimumSize(320, 220);
    m_view->setFocusPolicy(Qt::StrongFocus);
    m_view->viewport()->setMouseTracking(true);
    m_view->viewport()->installEventFilter(this);
    m_scene->setSceneRect(QRectF(-500.0, -350.0, 1000.0, 700.0));

    // 经纬网随视野平移/缩放重建（滚动条变化 + 滚轮 + resize 都覆盖）。
    connect(m_view->horizontalScrollBar(), &QScrollBar::valueChanged,
            this, &AR3Map::requestGeoGridUpdate);
    connect(m_view->verticalScrollBar(), &QScrollBar::valueChanged,
            this, &AR3Map::requestGeoGridUpdate);

    // ------------------------------------------------------------ 右侧数据表
    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("IDC_GRID_MapData"));
    m_table->setColumnCount(5);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setAlternatingRowColors(true);
    m_table->setWordWrap(false);
    m_table->setTextElideMode(Qt::ElideRight);
    m_table->setSortingEnabled(false);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setVisible(true);
    m_table->horizontalHeader()->setDefaultAlignment(Qt::AlignCenter);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setDefaultSectionSize(22);
    m_table->setMinimumWidth(380);     // 保证 类型/编号/X/Y/H 五列都能看到
    m_table->setColumnWidth(0, 100);   // 类型
    m_table->setColumnWidth(1, 80);    // 编号
    m_table->setColumnWidth(2, 72);    // X(m)
    m_table->setColumnWidth(3, 72);    // Y(m)
    m_table->setColumnWidth(4, 50);    // H(m)

    // ------------------------------------------------------------ 底部状态栏
    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(QStringLiteral("IDC_STATIC_MapInfo"));
    m_statusLabel->setFrameShape(QFrame::StyledPanel);
    m_statusLabel->setFrameShadow(QFrame::Sunken);
    m_statusLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_statusLabel->setContentsMargins(6, 0, 6, 0);
    m_statusLabel->setMinimumHeight(24);
    m_statusLabel->setTextInteractionFlags(Qt::NoTextInteraction);

    // ------------------------------------------------------------ 总布局
    QSplitter *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setObjectName(QStringLiteral("IDC_SPLITTER_Map"));
    splitter->addWidget(m_view);
    splitter->addWidget(m_table);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 0);
    splitter->setChildrenCollapsible(false);
    splitter->setSizes(QList<int>() << 612 << 400);

    // 菜单栏只占一行；原有工具按钮行保留。
    QVBoxLayout *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(4, 4, 4, 4);
    rootLayout->setSpacing(2);
    rootLayout->addWidget(m_menuBar);
    rootLayout->addWidget(m_toolBar);
    rootLayout->addWidget(splitter, 1);
    rootLayout->addWidget(m_statusLabel);
}

void AR3Map::buildMenus()
{
    // 原 IDR_MENU_Map 分组：文件 | 地图操作 | 量算(本页叫“分析”) | 路径规划 | 显示
    m_menuFile = m_menuBar->addMenu(QString());
    m_menuFile->addAction(m_actFileNew);
    m_menuFile->addAction(m_actFileOpen);
    m_menuFile->addAction(m_actFileSave);
    m_menuFile->addAction(m_actFileSaveAs);
    m_menuFile->addSeparator();
    m_menuFile->addAction(m_actFileExit);

    m_menuMap = m_menuBar->addMenu(QString());
    m_menuMap->addAction(m_actNetLine);
    m_menuMap->addAction(m_actShoot);
    m_menuPlot = m_menuMap->addMenu(QString());
    m_menuPlot->addAction(m_actPlotRect);
    m_menuPlot->addAction(m_actPlotCircle);
    m_menuPlot->addAction(m_actPlotPolygon);
    m_menuPlot->addSeparator();
    m_menuPlot->addAction(m_actPlotRegionData);
    m_menuPlot->addAction(m_actPlotDelete);
    m_menuMap->addSeparator();
    m_menuMap->addAction(m_actShowAll);
    m_menuMap->addAction(m_actShowAllTargets);
    m_menuMap->addSeparator();
    m_menuMap->addAction(m_actDeleteTargets);
    m_menuMap->addAction(m_actDeletePositions);
    m_menuMap->addAction(m_actDeleteSafeArea);
    m_menuMap->addAction(m_actDeleteBzd);
    m_menuMap->addAction(m_actDeleteJzd);
    m_menuMap->addAction(m_actDeletePrePositions);

    m_menuAnalyze = m_menuBar->addMenu(QString());
    m_menuAnalyze->addAction(m_actDis);
    m_menuAnalyze->addAction(m_actArea);
    m_menuAnalyze->addAction(m_actSlope);
    m_menuAnalyze->addAction(m_actAz);
    m_menuAnalyze->addAction(m_actTwoPtsVis);
    m_menuAnalyze->addSeparator();
    m_menuAnalyze->addAction(m_actClearMeasure);
    m_menuAnalyze->addAction(m_actElevationG);

    m_menuRoute = m_menuBar->addMenu(QString());
    m_menuGh = m_menuRoute->addMenu(QString());
    m_menuGh->addAction(m_actGhStart);
    m_menuGh->addAction(m_actGhEnd);
    m_menuGh->addAction(m_actGhData);
    m_menuGh->addAction(m_actGhClear);
    m_menuRoute->addSeparator();
    m_menuRoute->addAction(m_actTransferRoute);

    m_menuDisplay = m_menuBar->addMenu(QString());
    m_menuDisplay->addAction(m_actShowPositions);
    m_menuDisplay->addAction(m_actShowTargets);
    m_menuDisplay->addAction(m_actShowSafeArea);
    m_menuDisplay->addAction(m_actShowBzd);
    m_menuDisplay->addAction(m_actShowJzd);
    m_menuDisplay->addAction(m_actShowPrePositions);
    m_menuDisplay->addSeparator();
    m_menuDisplay->addAction(m_actNavStart);
    m_menuDisplay->addAction(m_actNavEnd);
    m_menuDisplay->addSeparator();
    m_menuDisplay->addAction(m_actZoomIn);
    m_menuDisplay->addAction(m_actZoomOut);
    m_menuDisplay->addAction(m_actClear);
}

// ============================================================================
// 语言刷新
// 术语取自原 IDR_MENU_Map / IDR_MENU_Data 与 Conf/Language.ini 的 mainmenu 节；
// 英文用可读的全称，不用 ini 里的缩写（Dis_ALL 之类不适合当菜单文字）。
// ============================================================================
void AR3Map::retranslate()
{
    if (m_actShowAll == nullptr) {
        return;
    }
    const bool zh = LanguageManager::instance().isChinese();

    const auto setAction = [zh](QAction *action, const QString &zhText,
                                const QString &enText, const QString &zhTip,
                                const QString &enTip) {
        if (action == nullptr) {
            return;
        }
        action->setText(zh ? zhText : enText);
        action->setToolTip(zh ? zhTip : enTip);
    };

    // ---------------------------------------------------------------- 菜单标题
    m_menuFile->setTitle(zh ? QStringLiteral("文件") : QStringLiteral("File"));
    m_menuMap->setTitle(zh ? QStringLiteral("地图操作") : QStringLiteral("Map"));
    m_menuPlot->setTitle(zh ? QStringLiteral("图上标绘") : QStringLiteral("Plot on Map"));
    m_menuAnalyze->setTitle(zh ? QStringLiteral("分析") : QStringLiteral("Analysis"));
    m_menuRoute->setTitle(zh ? QStringLiteral("路径规划") : QStringLiteral("Route Planning"));
    m_menuGh->setTitle(zh ? QStringLiteral("给定坐标规划")
                          : QStringLiteral("Given Coordinate Planning"));
    m_menuDisplay->setTitle(zh ? QStringLiteral("显示") : QStringLiteral("Display"));

    // ---------------------------------------------------------------- 文件
    const QString fileDisabledTip = zh
        ? QStringLiteral("原程序写 DTIS .wks 8.0.6 私有格式（含 257 层符号/主题引用），"
                         "本工程只能读取，不能写入，因此灰置。")
        : QStringLiteral("DTIS .wks 8.0.6 (257 symbol/theme layers) is a private format; "
                         "this port can read but not write it. Disabled.");
    setAction(m_actFileNew, QStringLiteral("新建工作区"),
              QStringLiteral("New Workspace"), fileDisabledTip, fileDisabledTip);
    setAction(m_actFileOpen, QStringLiteral("打开工作区"),
              QStringLiteral("Open Workspace"), fileDisabledTip, fileDisabledTip);
    setAction(m_actFileSave, QStringLiteral("保存工作区"),
              QStringLiteral("Save Workspace"), fileDisabledTip, fileDisabledTip);
    setAction(m_actFileSaveAs, QStringLiteral("工作区另存为"),
              QStringLiteral("Save Workspace As"), fileDisabledTip, fileDisabledTip);
    setAction(m_actFileExit, QStringLiteral("退出"), QStringLiteral("Exit"),
              zh ? QStringLiteral("地图页由主窗口的页面框架管理，本页不单独退出。")
                 : QStringLiteral("The map is a page of the main window; it cannot exit alone."),
              zh ? QStringLiteral("地图页由主窗口的页面框架管理，本页不单独退出。")
                 : QStringLiteral("The map is a page of the main window; it cannot exit alone."));

    // ---------------------------------------------------------------- 地图操作
    setAction(m_actNetLine,
              QStringLiteral("显示网格线"), QStringLiteral("Show Grid"),
              QStringLiteral("按当前视野绘制经纬网，间隔自动选 1/0.5/0.25/0.1 度"
                             "（原 OnDisplayNetLine 的 setGeoGridVisible 开关，默认关）"),
              QStringLiteral("Draw a 1/0.5/0.25/0.1-degree graticule for the current view "
                             "(original setGeoGridVisible toggle, default off)"));
    setAction(m_actShoot,
              QStringLiteral("显示射击圈"), QStringLiteral("Show Firing Circles"),
              QStringLiteral("以发射阵地为圆心画 310 km / 130 km 两个射击圈"
                             "（原 OnDisplayShoot 的 createEllipse 半径）"),
              QStringLiteral("Draw 310 km and 130 km firing circles around the position "
                             "(radii from original createEllipse)"));
    setAction(m_actPlotRect, QStringLiteral("矩形"), QStringLiteral("Rectangle"),
              QStringLiteral("在地图上按住左键拖出两个对角点，画醒目的虚线矩形"),
              QStringLiteral("Press and drag from one corner to the opposite corner"));
    setAction(m_actPlotCircle, QStringLiteral("圆形"), QStringLiteral("Circle"),
              QStringLiteral("先点圆心，再点半径点，画醒目的虚线圆"),
              QStringLiteral("Click the center, then a radius point"));
    setAction(m_actPlotPolygon, QStringLiteral("多边形"), QStringLiteral("Polygon"),
              QStringLiteral("依次点若干顶点，双击或右键结束，画醒目的虚线多边形"),
              QStringLiteral("Click vertices; double-click or right-click to finish"));
    setAction(m_actPlotRegionData, QStringLiteral("区域数据"),
              QStringLiteral("Region Data"),
              QStringLiteral("以只读对话框列出当前标绘/测距数据"
                             "（原 OnDisplayRgnData 把区域信息送到状态栏）"),
              QStringLiteral("Show the current plot/measure data in a read-only dialog"));
    setAction(m_actPlotDelete, QStringLiteral("删除"), QStringLiteral("Delete"),
              QStringLiteral("删除最后一个标绘图形，并同步从内部列表移除"
                             "（原菜单 ID_DISPLAY_ToolClear）"),
              QStringLiteral("Delete the last plotted shape and remove it from the list"));
    setAction(m_actShowAll, QStringLiteral("显示战场态势图"),
              QStringLiteral("Show Situation"),
              QStringLiteral("重新显示全部战术要素并全图（原 OnDisplayAll）"),
              QStringLiteral("Redraw all tactical elements and fit the view (original OnDisplayAll)"));
    setAction(m_actShowAllTargets, QStringLiteral("显示所有目标"),
              QStringLiteral("Show All Targets"),
              QStringLiteral("把所有目标 fit 进视野，不影响其它图层（原 OnDisplaymbAll）"),
              QStringLiteral("Fit all targets into the view without touching other layers"));
    const QString deleteTipZh = QStringLiteral(
        "移除本页该类显示符号；原 OnDelete*（1616~1677 行）只 removePlotSblByID，"
        "并不修改共享内存，所以这里也不改数据，再点“显示”即可恢复。");
    const QString deleteTipEn = QStringLiteral(
        "Hide this layer. The original OnDelete* only removed DTIS plot symbols by ID "
        "and never changed shared data; use the Display menu to show it again.");
    setAction(m_actDeleteTargets, QStringLiteral("删除目标"),
              QStringLiteral("Delete Targets"), deleteTipZh, deleteTipEn);
    setAction(m_actDeletePositions, QStringLiteral("删除阵地"),
              QStringLiteral("Delete Positions"), deleteTipZh, deleteTipEn);
    setAction(m_actDeleteSafeArea, QStringLiteral("删除安全区"),
              QStringLiteral("Delete Safe Areas"), deleteTipZh, deleteTipEn);
    setAction(m_actDeleteBzd, QStringLiteral("删除保障点"),
              QStringLiteral("Delete Support Points"), deleteTipZh, deleteTipEn);
    setAction(m_actDeleteJzd, QStringLiteral("删除校正点"),
              QStringLiteral("Delete Calibration Points"), deleteTipZh, deleteTipEn);
    setAction(m_actDeletePrePositions, QStringLiteral("删除预选阵地"),
              QStringLiteral("Delete Pre-positions"), deleteTipZh, deleteTipEn);

    // ---------------------------------------------------------------- 分析/量算
    setAction(m_actDis, QStringLiteral("距离"), QStringLiteral("Distance"),
              QStringLiteral("连续左键点若干点，实时显示总距离与最后两点方位(mil)，"
                             "双击/右键结束（原 OnDisplayDis）"),
              QStringLiteral("Click points to measure total distance and last azimuth (mil); "
                             "double-click/right-click to finish"));
    setAction(m_actArea, QStringLiteral("面积"), QStringLiteral("Area"),
              QStringLiteral("左键点至少 3 个点，显示多边形面积(m²/km²)，双击/右键结束"
                             "（原 OnDisplayArea）"),
              QStringLiteral("Click at least 3 points to measure polygon area; "
                             "double-click/right-click to finish"));
    setAction(m_actSlope, QStringLiteral("斜率（坡度）"),
              QStringLiteral("Slope"),
              QStringLiteral("需要 DEM 高程数据（原程序由 DTIS 提供）；本工程 wks 的 257 层"
                             "全是矢量、无 DEM，原菜单本身也是 GRAYED。"),
              QStringLiteral("Requires a DEM raster (provided by DTIS in the original); "
                             "this wks has vector layers only. Disabled."));
    setAction(m_actAz, QStringLiteral("方位角"), QStringLiteral("Azimuth"),
              QStringLiteral("点两个点，显示方位(mil)与距离（原 OnDisplayAz）"),
              QStringLiteral("Click two points to show azimuth (mil) and distance"));
    setAction(m_actTwoPtsVis, QStringLiteral("两点通视"),
              QStringLiteral("Two-point Visibility"),
              QStringLiteral("需要 DEM 高程数据（原程序由 DTIS 提供）；本工程没有高程栅格，"
                             "原菜单本身也是 GRAYED。"),
              QStringLiteral("Requires a DEM raster; this port has no elevation grid. Disabled."));
    setAction(m_actClearMeasure, QStringLiteral("清除量算结果"),
              QStringLiteral("Clear Measure Results"),
              QStringLiteral("清除距离/面积/方位角结果（原 OnDisplayClear）"),
              QStringLiteral("Clear distance/area/azimuth results"));
    setAction(m_actElevationG, QStringLiteral("高差计算器"),
              QStringLiteral("Elevation Calculator"),
              QStringLiteral("启动外部 EGM2008.exe（原 OnDisplayG 用 WinExec）"),
              QStringLiteral("Launch the external EGM2008.exe (original used WinExec)"));

    // ---------------------------------------------------------------- 路径规划
    setAction(m_actGhStart, QStringLiteral("开始"), QStringLiteral("Start"),
              QStringLiteral("清除上次取点并进入保障点取点模式，最多 10 个点"
                             "（原 OnDisplayGhB）"),
              QStringLiteral("Clear previous points and start support-point picking (max 10)"));
    setAction(m_actGhEnd, QStringLiteral("结束"), QStringLiteral("End"),
              QStringLiteral("结束取点，用直线连接各点（原程序路网寻路代码是注释掉的，"
                             "原 OnDisplayGhE 只画直线）"),
              QStringLiteral("Finish picking and join the points with straight lines "
                             "(pathfinding in the original was commented out)"));
    setAction(m_actGhData, QStringLiteral("查看数据"),
              QStringLiteral("View Data"),
              QStringLiteral("把点数与各点经纬度(L,B)写入 Map_GH_Data.txt 并用系统程序打开"
                             "（原 OnDisplayGHData 的格式）"),
              QStringLiteral("Write point count and L/B coordinates to Map_GH_Data.txt and open it"));
    setAction(m_actGhClear, QStringLiteral("清除"), QStringLiteral("Clear"),
              QStringLiteral("清除保障点路径规划的所有点与连线（原 OnDisplayGHClear）"),
              QStringLiteral("Clear all support-point route points and lines"));
    setAction(m_actTransferRoute, QStringLiteral("转移路线"),
              QStringLiteral("Transfer Route"),
              QStringLiteral("显示/隐藏 pos_zy 转移路线与本车转移路线"
                             "（原 OnDisplayZy 只画 pos_zy[1]）"),
              QStringLiteral("Show/hide the pos_zy and own transfer routes"));

    // ---------------------------------------------------------------- 显示
    setAction(m_actShowPositions, QStringLiteral("阵地坐标(P)"),
              QStringLiteral("Positions (P)"),
              QStringLiteral("显示/隐藏本炮/本车阵地（原 OnDisplayZd）"),
              QStringLiteral("Show/hide own positions (original OnDisplayZd)"));
    setAction(m_actShowTargets, QStringLiteral("打击目标(T)"),
              QStringLiteral("Targets (T)"),
              QStringLiteral("显示/隐藏目标（原 OnDisplayMb / OnDisplaymbAll）"),
              QStringLiteral("Show/hide targets"));
    setAction(m_actShowSafeArea, QStringLiteral("安全区(A)"),
              QStringLiteral("Safe Areas (A)"),
              QStringLiteral("显示/隐藏安全区（原 OnDisplaySafeArea）"),
              QStringLiteral("Show/hide safe areas"));
    setAction(m_actShowBzd, QStringLiteral("保障点(S)"),
              QStringLiteral("Support Points (S)"),
              QStringLiteral("显示/隐藏保障点（原 OnDisplayBzd）"),
              QStringLiteral("Show/hide support points"));
    setAction(m_actShowJzd, QStringLiteral("校正点(C)"),
              QStringLiteral("Calibration Points (C)"),
              QStringLiteral("显示/隐藏校正点（原 OnDisplayJzd）"),
              QStringLiteral("Show/hide calibration points"));
    setAction(m_actShowPrePositions, QStringLiteral("预选阵地(Y)"),
              QStringLiteral("Pre-positions (Y)"),
              QStringLiteral("显示/隐藏预选阵地（原 OnDisplayYxzd）"),
              QStringLiteral("Show/hide pre-positions"));
    setAction(m_actNavStart, QStringLiteral("开始导航(B)"),
              QStringLiteral("Start Navigation (B)"),
              QStringLiteral("需要实时 GPS/惯导数据；原程序 OnDisplayDhB 用 SetTimer 定时"
                             "取点画航迹，本页没有实时导航输入，灰置。"),
              QStringLiteral("Requires live GPS/INS data; the original used timers to draw "
                             "a track. Disabled in this page."));
    setAction(m_actNavEnd, QStringLiteral("结束导航(X)"),
              QStringLiteral("End Navigation (X)"),
              QStringLiteral("需要实时 GPS/惯导数据；原程序只 KillTimer(1..4)，本页没有"
                             "导航定时器，灰置。"),
              QStringLiteral("Requires live GPS/INS data (the original only called "
                             "KillTimer). Disabled."));
    setAction(m_actZoomIn, QStringLiteral("放大(+)"), QStringLiteral("Zoom In (+)"),
              QStringLiteral("放大（原 OnDisplayZoomin）"),
              QStringLiteral("Zoom in (original OnDisplayZoomin)"));
    setAction(m_actZoomOut, QStringLiteral("缩小(-)"), QStringLiteral("Zoom Out (-)"),
              QStringLiteral("缩小（原 OnDisplayZoomout）"),
              QStringLiteral("Zoom out (original OnDisplayZoomout)"));
    setAction(m_actClear, QStringLiteral("全部删除(D)"),
              QStringLiteral("Delete All (D)"),
              QStringLiteral("清除本页战术要素显示和数据表；共享内存不改，"
                             "“显示战场态势图”可恢复（原 OnDisplayDelAll 的本页等价物）"),
              QStringLiteral("Clear tactical display and the data table only; shared data is "
                             "untouched and Show Situation restores it"));

    // ---------------------------------------------------------------- 工具栏
    setAction(m_actCenterSelf, QStringLiteral("本炮居中"),
              QStringLiteral("Center Gun"),
              QStringLiteral("把本炮/本车位置移到视图中心"),
              QStringLiteral("Center the own gun/vehicle position"));
    setAction(m_actDataTable, QStringLiteral("显示数据"),
              QStringLiteral("Show Data"),
              QStringLiteral("显示/隐藏右侧数据表"),
              QStringLiteral("Show/hide the data table"));
    setAction(m_actBaseMap, QStringLiteral("底图"), QStringLiteral("Base Map"),
              QStringLiteral("显示/隐藏矢量底图（.wks 工作空间里的图层）"),
              QStringLiteral("Show/hide the vector base map (.wks layers)"));
    setAction(m_actClearPlots, QStringLiteral("清除标绘"),
              QStringLiteral("Clear Plots"),
              QStringLiteral("清除测距/面积/方位角/矩形/圆/多边形结果"
                             "（不影响战术要素、底图和保障点路径）"),
              QStringLiteral("Clear measure, area, azimuth and plot shapes"));
    setAction(m_actLayers, QStringLiteral("图层"), QStringLiteral("Layers"),
              QStringLiteral("打开 wks 图层开关对话框"),
              QStringLiteral("Open the wks layer dialog"));
    if (m_labelSizeCombo != nullptr) {
        const QSignalBlocker blocker(m_labelSizeCombo);
        m_labelSizeCombo->setItemText(0, zh ? QStringLiteral("标注：小")
                                            : QStringLiteral("Labels: Small"));
        m_labelSizeCombo->setItemText(1, zh ? QStringLiteral("标注：中")
                                            : QStringLiteral("Labels: Medium"));
        m_labelSizeCombo->setItemText(2, zh ? QStringLiteral("标注：大")
                                            : QStringLiteral("Labels: Large"));
        m_labelSizeCombo->setToolTip(
            zh ? QStringLiteral("地物标注字号倍率：小 0.8 / 中 1.0 / 大 1.3")
               : QStringLiteral("Feature label size factor: Small 0.8 / Medium 1.0 / Large 1.3"));
    }

    // ---------------------------------------------------------------- 右键菜单
    setAction(m_actSaveCurrentPosition, QStringLiteral("选择当前点为阵地"),
              QStringLiteral("Set Current Point as Position"),
              QStringLiteral("把刚才点击点的 UTM 坐标记为阵地（原 OnRightSaveZD 的 "
                             "map_zd_X/Y/B/L），并在图上标点"),
              QStringLiteral("Store the last clicked point as a position (map_zd_X/Y/B/L)"));
    setAction(m_actSaveCurrentTarget, QStringLiteral("选择当前点为目标"),
              QStringLiteral("Set Current Point as Target"),
              QStringLiteral("把刚才点击点记为目标，最多 8 个（原 OnRightSaveMB 的 "
                             "map_mb_X/Y/B/L），并在图上标点"),
              QStringLiteral("Store the last clicked point as a target (max 8)"));
    setAction(m_actSaveTargetData, QStringLiteral("保存阵地目标数据"),
              QStringLiteral("Save Position/Target Data"),
              QStringLiteral("按原 OnDisplaySaveData 格式写 multiobjective.txt 和 "
                             "multiobjective_map.txt（无 DEM，H 写 0）"),
              QStringLiteral("Write multiobjective.txt and multiobjective_map.txt in the "
                             "original format (H=0, no DEM)"));
    setAction(m_actViewData, QStringLiteral("查看数据"),
              QStringLiteral("View Data"),
              QStringLiteral("在只读对话框中查看 multiobjective_map.txt"
                             "（原 OnDisplayData 用 notepad 打开同一文件）"),
              QStringLiteral("View multiobjective_map.txt in a read-only dialog"));
    setAction(m_actElevationNow, QStringLiteral("读取当前高程"),
              QStringLiteral("Read Current Elevation"),
              QStringLiteral("原程序未实现（OnDisplayGaoDu 只 SetTimer(5,1000)，真正取高程的 "
                             "elevationFromGeoPt 需要 DEM 高程数据），灰置。"),
              QStringLiteral("Not implemented in the original (SetTimer only); reading "
                             "elevation needs a DEM. Disabled."));
    setAction(m_actClearSelected, QStringLiteral("清除已选点"),
              QStringLiteral("Clear Selected Points"),
              QStringLiteral("清除右键选的阵地/目标点及相应显示（原 OnDisplayMapClear）"),
              QStringLiteral("Clear the picked position/target points (original OnDisplayMapClear)"));

    // ---------------------------------------------------------------- 表头/占位文字
    if (m_table != nullptr) {
        QStringList headers;
        headers << (zh ? QStringLiteral("类型") : QStringLiteral("Type"))
                << (zh ? QStringLiteral("编号") : QStringLiteral("Code"))
                << QStringLiteral("X(m)")
                << QStringLiteral("Y(m)")
                << QStringLiteral("H(m)");
        m_table->setHorizontalHeaderLabels(headers);
    }

    rebuildTable();

    if (m_placeholder != nullptr) {
        static_cast<PzTextItem *>(m_placeholder)
            ->setText(zh ? QStringLiteral("暂无数据") : QStringLiteral("No data"));
    }

    // 已画出的标绘标签/已选点/射击圈也带当前语言，重新生成一遍。
    rebuildPlots();
    rebuildPending();
    drawSelectedPoints();
    rebuildGhRoute();
    rebuildShootRings(false);
    updateGeoGrid();

    updateStatusText();
}

// ============================================================================
// 数据读取 + 重绘
// ============================================================================
void AR3Map::reload()
{
    // 懒加载底图（只加载一次；页面没显示过时 ensureBaseMap 会直接返回）
    ensureBaseMap();
    syncBaseMapZone();

    clearSceneItems();   // 会 delete 场景里原有的所有图元（包括占位文字、标绘）

    m_records.clear();
    m_drawnItems = 0;
    m_contentRect = QRectF();
    m_hasContentRect = false;
    m_targetRect = QRectF();
    m_hasTargetRect = false;

    // 底图图元 zValue = -1e6，永远在战术要素下面
    attachBaseMapItem();

    // 先画面/线，再画点，点和文字压在上面。顺序本身没有语义依赖。
    drawSafeAreas();
    drawTransferRoutes();
    drawSelfRoute();
    drawOwnPositions();
    drawPrePositions();
    drawTargets();
    drawZbd();
    drawJzd();
    drawBzd();
    drawSelectedPoints();

    applyLayerVisibility();

    rebuildTable();
    rebuildPlots();       // 测距/面积/方位/矩形/圆/多边形
    rebuildGhRoute();     // 保障点路径规划
    rebuildShootRings(false);
    rebuildPending();     // 正在交互中的工具（一般没有）

    if (m_drawnItems <= 0) {
        // 没有战术要素：底图在的话就 fit 到底图范围，否则维持原来的空视图
        const QRectF baseRect = baseMapSceneRect();
        if ((m_baseMapItem != nullptr) && baseRect.isValid() && !baseRect.isEmpty()) {
            const qreal margin = qMax(baseRect.width(), baseRect.height()) * 0.05;
            const QRectF fit = baseRect.adjusted(-margin, -margin, margin, margin);
            m_scene->setSceneRect(fit);
            m_view->fitInView(fit, Qt::KeepAspectRatio);
            if (m_placeholder != nullptr) {
                m_placeholder->setVisible(false);
            }
            updateGeoGrid();
            updateStatusText();
            return;
        }
        m_scene->setSceneRect(QRectF(-500.0, -350.0, 1000.0, 700.0));
        m_view->resetTransform();
        showNoData();
        m_view->centerOn(0.0, 0.0);
        updateGeoGrid();
        updateStatusText();
        return;
    }

    // 外接矩形留 10% 边距后全显；场景矩形取同一个范围，滚动条范围才和内容匹配。
    const QRectF rect = fitRect();
    m_scene->setSceneRect(rect);
    m_view->fitInView(rect, Qt::KeepAspectRatio);
    updateGeoGrid();
    updateStatusText();
}

// 外接矩形 + 10% 边距。单个点/一条直线时给 100m 的最小视野，
// 否则 fitInView 的计算缩放会大到离谱。
QRectF AR3Map::fitRect() const
{
    QRectF box = m_contentRect.normalized();
    const qreal minSpan = 100.0;
    if (box.width() < minSpan) {
        const qreal centerX = box.center().x();
        box.setLeft(centerX - minSpan / 2.0);
        box.setRight(centerX + minSpan / 2.0);
    }
    if (box.height() < minSpan) {
        const qreal centerY = box.center().y();
        box.setTop(centerY - minSpan / 2.0);
        box.setBottom(centerY + minSpan / 2.0);
    }
    const qreal marginX = box.width() * 0.1;
    const qreal marginY = box.height() * 0.1;
    return box.adjusted(-marginX, -marginY, marginX, marginY);
}

void AR3Map::includeContentRect(const QRectF &rect)
{
    const QRectF normalized = rect.normalized();
    if (!m_hasContentRect) {
        m_contentRect = normalized;
        m_hasContentRect = true;
        return;
    }
    // 不用 united()：QRectF 对宽/高为 0 的“点矩形”算 isNull()，连续 united 会丢点。
    m_contentRect.setLeft(qMin(m_contentRect.left(), normalized.left()));
    m_contentRect.setRight(qMax(m_contentRect.right(), normalized.right()));
    m_contentRect.setTop(qMin(m_contentRect.top(), normalized.top()));
    m_contentRect.setBottom(qMax(m_contentRect.bottom(), normalized.bottom()));
}

void AR3Map::fitContent()
{
    if (m_drawnItems <= 0) {
        m_view->resetTransform();
        m_view->centerOn(0.0, 0.0);
        updateGeoGrid();
        updateStatusText();
        return;
    }
    const QRectF rect = fitRect();
    m_scene->setSceneRect(rect);
    m_view->fitInView(rect, Qt::KeepAspectRatio);
    updateGeoGrid();
    updateStatusText();
}

void AR3Map::addRecord(const QString &zhType, const QString &enType,
                       const QString &code, const XYH_COOR &xyh)
{
    MapRecord record;
    record.typeZh = zhType;
    record.typeEn = enType;
    record.code = code;
    record.x = static_cast<int>(xyh.x);
    record.y = static_cast<int>(xyh.y);
    record.h = static_cast<int>(xyh.h);
    m_records.append(record);
}

// ============================================================================
// 图层分组
// ============================================================================
QGraphicsItemGroup *AR3Map::layerGroup(Layer layer) const
{
    switch (layer) {
    case LayerPositions:     return m_groupPositions;
    case LayerTargets:       return m_groupTargets;
    case LayerSafeArea:      return m_groupSafeArea;
    case LayerBzd:           return m_groupBzd;
    case LayerJzd:           return m_groupJzd;
    case LayerPrePositions:  return m_groupPrePositions;
    default:                 return nullptr;
    }
}

QGraphicsItemGroup *AR3Map::ensureLayerGroup(Layer layer)
{
    QGraphicsItemGroup *group = layerGroup(layer);
    if (group != nullptr) {
        return group;
    }
    if (m_scene == nullptr) {
        return nullptr;
    }

    QString name;
    qreal z = 0.0;
    switch (layer) {
    case LayerPositions:
        name = QStringLiteral("IDC_GROUP_Positions");
        z = 0.0;
        break;
    case LayerTargets:
        name = QStringLiteral("IDC_GROUP_Targets");
        z = 30.0;
        break;
    case LayerSafeArea:
        name = QStringLiteral("IDC_GROUP_SafeArea");
        z = -20.0;
        break;
    case LayerBzd:
        name = QStringLiteral("IDC_GROUP_BZD");
        z = 10.0;
        break;
    case LayerJzd:
        name = QStringLiteral("IDC_GROUP_JZD");
        z = 12.0;
        break;
    case LayerPrePositions:
        name = QStringLiteral("IDC_GROUP_PrePositions");
        z = 20.0;
        break;
    default:
        return nullptr;
    }

    group = new QGraphicsItemGroup;
    group->setData(0, name);   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
    group->setData(0, QStringLiteral("group:") + name.mid(11).toLower());
    group->setZValue(z);
    group->setAcceptedMouseButtons(Qt::NoButton);
    m_scene->addItem(group);

    switch (layer) {
    case LayerPositions:    m_groupPositions = group; break;
    case LayerTargets:      m_groupTargets = group; break;
    case LayerSafeArea:     m_groupSafeArea = group; break;
    case LayerBzd:          m_groupBzd = group; break;
    case LayerJzd:          m_groupJzd = group; break;
    case LayerPrePositions: m_groupPrePositions = group; break;
    default: break;
    }
    return group;
}

void AR3Map::setLayerVisible(Layer layer, bool visible)
{
    m_layerVisible[layer] = visible;

    QAction *action = nullptr;
    switch (layer) {
    case LayerPositions:    action = m_actShowPositions; break;
    case LayerTargets:      action = m_actShowTargets; break;
    case LayerSafeArea:     action = m_actShowSafeArea; break;
    case LayerBzd:          action = m_actShowBzd; break;
    case LayerJzd:          action = m_actShowJzd; break;
    case LayerPrePositions: action = m_actShowPrePositions; break;
    default: break;
    }
    if ((action != nullptr) && (action->isChecked() != visible)) {
        QSignalBlocker blocker(action);
        action->setChecked(visible);
    }

    QGraphicsItemGroup *group = layerGroup(layer);
    if (group != nullptr) {
        group->setVisible(visible);
    }

    const bool zh = LanguageManager::instance().isChinese();
    if (!visible) {
        QString whatZh;
        QString whatEn;
        switch (layer) {
        case LayerPositions:    whatZh = QStringLiteral("阵地"); whatEn = QStringLiteral("positions"); break;
        case LayerTargets:      whatZh = QStringLiteral("目标"); whatEn = QStringLiteral("targets"); break;
        case LayerSafeArea:     whatZh = QStringLiteral("安全区"); whatEn = QStringLiteral("safe areas"); break;
        case LayerBzd:          whatZh = QStringLiteral("保障点"); whatEn = QStringLiteral("support points"); break;
        case LayerJzd:          whatZh = QStringLiteral("校正点"); whatEn = QStringLiteral("calibration points"); break;
        case LayerPrePositions: whatZh = QStringLiteral("预选阵地"); whatEn = QStringLiteral("pre-positions"); break;
        default: break;
        }
        showTemporaryNote(zh ? QStringLiteral("已删除%1的显示符号（原 OnDelete* 只删 DTIS 标绘 ID，"
                                              "共享数据未改动；可在“显示”菜单恢复）").arg(whatZh)
                             : QStringLiteral("Display symbols of %1 removed (the original only "
                                              "deleted DTIS plot IDs; shared data untouched)").arg(whatEn));
    }
    updateStatusText();
}

void AR3Map::applyLayerVisibility()
{
    for (int i = 0; i < LayerCount; ++i) {
        if (QGraphicsItemGroup *group = layerGroup(static_cast<Layer>(i))) {
            group->setVisible(m_layerVisible[i]);
        }
    }
    if (m_groupZbd != nullptr) {
        m_groupZbd->setVisible(true);
    }
    if (m_groupRoutes != nullptr) {
        m_groupRoutes->setVisible(m_transferRouteVisible);
    }
    if (m_groupShoot != nullptr) {
        m_groupShoot->setVisible(m_shootVisible);
    }
    if (m_groupGrid != nullptr) {
        m_groupGrid->setVisible(m_netLineVisible);
    }
}

void AR3Map::clearGroup(QGraphicsItemGroup *&group)
{
    if (group == nullptr) {
        return;
    }
    if ((m_scene != nullptr) && (group->scene() == m_scene)) {
        m_scene->removeItem(group);
    }
    delete group;
    group = nullptr;
}

void AR3Map::addFixedMark(QGraphicsItemGroup *group, const QPointF &pos,
                          const QString &text, const QColor &color, int pixelSize)
{
    if ((group == nullptr) || (m_scene == nullptr)) {
        return;
    }
    QGraphicsSimpleTextItem *mark = new QGraphicsSimpleTextItem(text);
    mark->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
    QFont markFont = font();
    markFont.setPixelSize(pixelSize);
    markFont.setBold(true);
    mark->setFont(markFont);
    mark->setBrush(color);
    mark->setPen(QPen(QColor(0, 0, 0, 160)));
    mark->setAcceptedMouseButtons(Qt::NoButton);
    mark->setData(0, QStringLiteral("mark"));
    mark->setZValue(950.0);
    group->addToGroup(mark);
    mark->setPos(pos);
}

// ============================================================================
// 战术要素绘制
// ============================================================================
void AR3Map::addPointSymbol(PointSymbol symbol, const XYH_COOR &xyh, const QString &label,
                            const QString &tooltip, const QColor &color,
                            QGraphicsItemGroup *group)
{
    if (group == nullptr) {
        return;
    }
    PzSymbolItem *item = new PzSymbolItem(static_cast<PzSymbolItem::Symbol>(symbol),
                                          scenePoint(xyh), label, tooltip, color, font());
    group->addToGroup(item);

    const QPointF point = scenePoint(xyh);
    includeContentRect(QRectF(point.x(), point.y(), 0.0, 0.0));
    ++m_drawnItems;
}

// ---------------------------------------------------------------- 安全区
void AR3Map::drawSafeAreas()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerSafeArea);
    if (group == nullptr) {
        return;
    }
    // 原程序直接拿 usedata_num.safe_data_num 当循环上界（可能超过 SAFENUM），这里截断。
    const int count = qMin(static_cast<int>(pzUseData()->usedata_num.safe_data_num), SAFENUM);
    for (int i = 0; i < count; ++i) {
        const SafeArea_DATA &safe = pzUseData()->safe_data[i];
        // 顶点数同样可能超过 DOT_NUM；少于 3 个点构不成闭合多边形。
        const int vertexCount = qMin(static_cast<int>(safe.Dot_num), DOT_NUM);
        if (vertexCount < 3) {
            continue;
        }

        QPolygonF polygon;
        for (int j = 0; j < vertexCount; ++j) {
            polygon << scenePoint(safe.xyh[j]);
        }

        QColor fillColor = kColorSafe;
        fillColor.setAlpha(48);
        QGraphicsPolygonItem *item = new QGraphicsPolygonItem(polygon);
        item->setPen(cosmeticPen(kColorSafe));
        item->setBrush(QBrush(fillColor));
        item->setAcceptedMouseButtons(Qt::NoButton);
        group->addToGroup(item);

        const QString code = QString::number(static_cast<int>(safe.Safe_code));
        item->setToolTip(QStringLiteral("安全区 / Safe area %1\n顶点 / Vertices: %2\n%3")
                             .arg(code)
                             .arg(vertexCount)
                             .arg(formatXyh(safe.xyh[0])));

        const QRectF polygonBounds = polygon.boundingRect();
        includeContentRect(polygonBounds);

        // 编号标在多边形上边缘中间（不用重心：重心经常和本炮符号重叠）。
        PzTextItem *label = new PzTextItem(QStringLiteral("A%1").arg(code), kColorSafe, font(), 11);
        label->setPos(polygonBounds.center().x(),
                      polygonBounds.top() + polygonBounds.height() * 0.05);
        label->setToolTip(item->toolTip());
        group->addToGroup(label);

        addRecord(QStringLiteral("安全区"), QStringLiteral("Safe area"), code, safe.xyh[0]);
        ++m_drawnItems;
    }
}

// ---------------------------------------------------------------- 转移路线（虚线）
void AR3Map::drawTransferRoutes()
{
    if (m_scene == nullptr) {
        return;
    }
    if (m_groupRoutes == nullptr) {
        m_groupRoutes = new QGraphicsItemGroup;
        m_groupRoutes->setData(0, QStringLiteral("IDC_GROUP_Routes"));   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
        m_groupRoutes->setData(0, QStringLiteral("group:routes"));
        m_groupRoutes->setZValue(-10.0);
        m_groupRoutes->setAcceptedMouseButtons(Qt::NoButton);
        m_scene->addItem(m_groupRoutes);
    }

    // pztypes.h：POS_ZY_KL dot[5]。i < 5 与原系统 pos_zy[5] 一致。
    for (int i = 0; i < 5; ++i) {
        const POS_ZY_KL &route = pzSys()->pos_zy[i];
        const int pointCount = qMin(static_cast<int>(route.dot_num), 5);
        if (pointCount < 2) {
            continue;   // 一个点画不出折线
        }

        QPainterPath path;
        path.moveTo(scenePoint(route.dot[0]));
        for (int j = 1; j < pointCount; ++j) {
            path.lineTo(scenePoint(route.dot[j]));
        }

        QGraphicsPathItem *item = new QGraphicsPathItem(path);
        item->setPen(cosmeticPen(kColorRoute, Qt::DashLine));
        item->setBrush(Qt::NoBrush);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setToolTip(QStringLiteral(
                             "转移路线 / Transfer route %1\n"
                             "转移单位 / Unit: %2\n"
                             "阵地编号 / Pos.No: %3\n"
                             "经过点 / Points: %4\n"
                             "到达时间 / Arrival: %5-%6-%7 %8:%9:%10\n"
                             "%11")
                             .arg(i + 1)
                             .arg(static_cast<int>(route.zy_unit))
                             .arg(static_cast<int>(route.zypos_num))
                             .arg(pointCount)
                             .arg(static_cast<int>(route.zy_time.date.year))
                             .arg(static_cast<int>(route.zy_time.date.month))
                             .arg(static_cast<int>(route.zy_time.date.day))
                             .arg(static_cast<int>(route.zy_time.time.hour))
                             .arg(static_cast<int>(route.zy_time.time.min))
                             .arg(static_cast<int>(route.zy_time.time.sec))
                             .arg(formatXyh(route.dot[0])));
        m_groupRoutes->addToGroup(item);

        includeContentRect(path.boundingRect());
        addRecord(QStringLiteral("转移路线"), QStringLiteral("Transfer route"),
                  QStringLiteral("R%1").arg(i + 1), route.dot[0]);
        ++m_drawnItems;
    }
}

// ---------------------------------------------------------------- 阵地转移（本车，实线）
void AR3Map::drawSelfRoute()
{
    if ((m_scene == nullptr) || (m_groupRoutes == nullptr)) {
        return;
    }
    // 原共享内存初值全 0，所以把 (0,0) 的起/终点视为“未填”，避免从原点拉一条长线。
    const SELF_ZY_DATA &self = pzSys()->self_zy;
    const int dotCount = qMin(static_cast<int>(self.dot_num), 5);
    const bool hasBegin = (self.Begin_Dot.x != 0) || (self.Begin_Dot.y != 0);
    const bool hasEnd = (self.End_Dot.x != 0) || (self.End_Dot.y != 0);
    if (!hasBegin && !hasEnd && (dotCount <= 0)) {
        return;
    }

    QVector<XYH_COOR> points;
    if (hasBegin) {
        points.append(self.Begin_Dot);
    }
    for (int j = 0; j < dotCount; ++j) {
        points.append(self.dot[j]);
    }
    if (hasEnd) {
        points.append(self.End_Dot);
    }
    if (points.size() < 2) {
        return;
    }

    QPainterPath path;
    path.moveTo(scenePoint(points.at(0)));
    for (int i = 1; i < points.size(); ++i) {
        path.lineTo(scenePoint(points.at(i)));
    }

    QGraphicsPathItem *item = new QGraphicsPathItem(path);
    item->setPen(cosmeticPen(kColorSelfRoute, Qt::SolidLine, 2.0));
    item->setBrush(Qt::NoBrush);
    item->setAcceptedMouseButtons(Qt::NoButton);
    item->setToolTip(QStringLiteral(
                         "阵地转移（本车） / Own transfer route\n"
                         "经过点 / Points: %1\n"
                         "起点 / Begin: %2\n"
                         "终点 / End: %3")
                         .arg(points.size())
                         .arg(formatXyh(points.first()))
                         .arg(formatXyh(points.last())));
    m_groupRoutes->addToGroup(item);

    includeContentRect(path.boundingRect());
    addRecord(QStringLiteral("阵地转移"), QStringLiteral("Self route"),
              QStringLiteral("SELF"), points.first());
    ++m_drawnItems;
}

// ---------------------------------------------------------------- 本炮/本车位置
void AR3Map::drawOwnPositions()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerPositions);
    if (group == nullptr) {
        return;
    }
    // 原程序：gunPosNum = sys->id_num.MY_POSITION_ID; for(j<gunPosNum)。
    // MY_POSITION_ID 是 unsigned char，position[] 容量 ZHAN_NUM，截断防止越界。
    const int count = qMin(static_cast<int>(pzSys()->id_num.MY_POSITION_ID), ZHAN_NUM);
    for (int i = 0; i < count; ++i) {
        const MY_POSITION &position = pzSys()->position[i];
        const QString code = QStringLiteral("P%1").arg(i + 1);
        const QString tooltip = QStringLiteral(
            "本炮/本车位置 / Own position %1\n"
            "阵地号 / Pos.No: %2\n"
            "阵地类型 / Type: %3\n"
            "站码 / Station code: 0x%4\n"
            "%5")
            .arg(code)
            .arg(static_cast<int>(position.POS_ON))
            .arg(PzText::positionTypeBackContent(static_cast<unsigned char>(position.POS_type)))
            .arg(static_cast<int>(position.station_code), 2, 16, QLatin1Char('0'))
            .arg(formatXyh(position.xyh));

        addPointSymbol(SymbolOwnPosition, position.xyh, code, tooltip, kColorOwn, group);
        addRecord(QStringLiteral("本炮位置"), QStringLiteral("Own position"), code, position.xyh);
    }
}

// ---------------------------------------------------------------- 预选阵地
void AR3Map::drawPrePositions()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerPrePositions);
    if (group == nullptr) {
        return;
    }
    const int count = qMin(static_cast<int>(pzSys()->id_num.PRE_POSITION_NUM), PRE_POS24);
    for (int i = 0; i < count; ++i) {
        const PRE_POSITION &pre = pzSys()->pre_position[i];
        // POS_ON 是阵地号（0~99），为 0 时用序号兜底。
        const int positionNumber = (pre.POS_ON > 0) ? static_cast<int>(pre.POS_ON) : (i + 1);
        const QString code = QStringLiteral("Y%1").arg(positionNumber);
        const QString tooltip = QStringLiteral(
            "预选阵地 / Pre-position %1\n"
            "阵地号 / Pos.No: %2\n"
            "阵地类型 / Type: %3\n"
            "%4")
            .arg(code)
            .arg(positionNumber)
            .arg(PzText::positionTypeBackContent(static_cast<unsigned char>(pre.POS_type)))
            .arg(formatXyh(pre.xyh));

        addPointSymbol(SymbolPrePosition, pre.xyh, code, tooltip, kColorPre, group);
        addRecord(QStringLiteral("预选阵地"), QStringLiteral("Pre-position"), code, pre.xyh);
    }
}

// ---------------------------------------------------------------- 目标
void AR3Map::drawTargets()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerTargets);
    if (group == nullptr) {
        return;
    }
    const int count = qMin(static_cast<int>(pzSys()->id_num.TARGET_ID), TARGET120);
    for (int i = 0; i < count; ++i) {
        const TARGET &target = pzSys()->target[i];
        // TGT_Code 是定长 char[5]，按 GBK 转（和 ShowTarget 的 CharToUnicode 一致）。
        QString code = fixedLocalText(target.TGT_Code, static_cast<int>(sizeof(target.TGT_Code)));
        if (code.isEmpty()) {
            code = QStringLiteral("T%1").arg(i + 1);
        }

        const DATE_TIME &dateTime = target.date_time;
        const QString tooltip = QStringLiteral(
            "目标 / Target %1\n"
            "性质 / Type: %2\n"
            "重要性 / Importance: %3\n"
            "正面 / Front: %4 m  纵深 / Depth: %5 m  态势 / Posture: %6 mil\n"
            "发现时间 / Found: %7-%8-%9 %10:%11:%12\n"
            "%13")
            .arg(code)
            .arg(PzText::targetPropertyName(target.type))
            .arg(PzText::targetActiveContent(target.importance))
            .arg(static_cast<int>(target.face))
            .arg(static_cast<int>(target.depth))
            .arg(static_cast<int>(target.posture))
            .arg(static_cast<int>(dateTime.date.year))
            .arg(static_cast<int>(dateTime.date.month))
            .arg(static_cast<int>(dateTime.date.day))
            .arg(static_cast<int>(dateTime.time.hour))
            .arg(static_cast<int>(dateTime.time.min))
            .arg(static_cast<int>(dateTime.time.sec))
            .arg(formatXyh(target.xyh));

        addPointSymbol(SymbolTarget, target.xyh, code, tooltip, kColorTarget, group);
        addRecord(QStringLiteral("目标"), QStringLiteral("Target"), code, target.xyh);

        // “显示所有目标”的包围盒：即使图层当前隐藏也要算出来。
        const QPointF point = scenePoint(target.xyh);
        if (!m_hasTargetRect) {
            m_targetRect = QRectF(point.x(), point.y(), 0.0, 0.0);
            m_hasTargetRect = true;
        } else {
            m_targetRect.setLeft(qMin(m_targetRect.left(), point.x()));
            m_targetRect.setRight(qMax(m_targetRect.right(), point.x()));
            m_targetRect.setTop(qMin(m_targetRect.top(), point.y()));
            m_targetRect.setBottom(qMax(m_targetRect.bottom(), point.y()));
        }
    }
}

// ---------------------------------------------------------------- 遮蔽顶
void AR3Map::drawZbd()
{
    if ((m_scene == nullptr) || (m_groupZbd == nullptr)) {
        if (m_scene == nullptr) {
            return;
        }
        m_groupZbd = new QGraphicsItemGroup;
        m_groupZbd->setData(0, QStringLiteral("IDC_GROUP_ZBD"));   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
        m_groupZbd->setData(0, QStringLiteral("group:zbd"));
        m_groupZbd->setZValue(8.0);
        m_groupZbd->setAcceptedMouseButtons(Qt::NoButton);
        m_scene->addItem(m_groupZbd);
    }
    const int count = qMin(static_cast<int>(pzUseData()->usedata_num.zbd_data_num), ZBDNUM5);
    for (int i = 0; i < count; ++i) {
        const ZBD_DATA &zbd = pzUseData()->zbd_data[i];
        const QString code = codeFromChar(zbd.zb_code);
        const QString tooltip = QStringLiteral(
            "遮蔽顶 / Crest %1\n"
            "目标编号 / Target: %2\n"
            "阵地编号 / Pos.No: %3\n"
            "遮蔽距离 / Distance: %4 m\n"
            "遮蔽顶高度 / Height: %5 m\n"
            "%6")
            .arg(code)
            .arg(fixedLocalText(zbd.tar_code, static_cast<int>(sizeof(zbd.tar_code))))
            .arg(static_cast<int>(zbd.Pos_code))
            .arg(static_cast<int>(zbd.zb_dis))
            .arg(static_cast<int>(zbd.zb_gd))
            .arg(formatXyh(zbd.xyh));

        addPointSymbol(SymbolZBD, zbd.xyh, code, tooltip, kColorZbd, m_groupZbd);
        addRecord(QStringLiteral("遮蔽顶"), QStringLiteral("Crest"), code, zbd.xyh);
    }
}

// ---------------------------------------------------------------- 校正点
void AR3Map::drawJzd()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerJzd);
    if (group == nullptr) {
        return;
    }
    const int count = qMin(static_cast<int>(pzUseData()->usedata_num.jzdot_data_num), JZDOTNUM);
    for (int i = 0; i < count; ++i) {
        const JZDOT_DATA &jzd = pzUseData()->jzdot_data[i];
        const QString code = QString::number(static_cast<int>(jzd.jz_code));
        const QString tooltip = QStringLiteral(
            "校正点 / Calibration point %1\n"
            "火炮单位 / Unit: %2\n"
            "%3")
            .arg(code)
            .arg(static_cast<int>(jzd.unit))
            .arg(formatXyh(jzd.xyh));

        addPointSymbol(SymbolJZD, jzd.xyh, code, tooltip, kColorJzd, group);
        addRecord(QStringLiteral("校正点"), QStringLiteral("Calibration point"), code, jzd.xyh);
    }
}

// ---------------------------------------------------------------- 保障点
void AR3Map::drawBzd()
{
    QGraphicsItemGroup *group = ensureLayerGroup(LayerBzd);
    if (group == nullptr) {
        return;
    }
    const int count = qMin(static_cast<int>(pzUseData()->usedata_num.bzdot_data_num), BZDOTNUM);
    for (int i = 0; i < count; ++i) {
        const BZDOT_DATA &bzd = pzUseData()->bzdot_data[i];
        // place_name[20] 是 GBK 字节串（原 CharToUnicode），必须 fromLocal8Bit。
        const QString placeName =
            fixedLocalText(bzd.place_name, static_cast<int>(sizeof(bzd.place_name)));
        const QString typeName = PzText::bzdName(bzd.GiveDot_flag);
        const QString code = placeName.isEmpty() ? QString::number(i + 1) : placeName;
        const QString label = placeName.isEmpty() ? typeName : placeName;

        const QString tooltip = QStringLiteral(
            "保障点 / Support point %1\n"
            "类型 / Type: %2\n"
            "地名 / Place: %3\n"
            "%4")
            .arg(code)
            .arg(typeName)
            .arg(placeName.isEmpty() ? QStringLiteral("--") : placeName)
            .arg(formatXyh(bzd.xyh));

        addPointSymbol(SymbolBZD, bzd.xyh, label, tooltip, kColorBzd, group);
        addRecord(QStringLiteral("保障点(%1)").arg(typeName), QStringLiteral("Support point"),
                  code, bzd.xyh);
    }
}

// ---------------------------------------------------------------- 右键已选点
void AR3Map::drawSelectedPoints()
{
    clearGroup(m_groupSelected);
    if (m_scene == nullptr) {
        return;
    }
    if (!m_selectedPosition.valid && m_selectedTargets.isEmpty()) {
        return;
    }

    m_groupSelected = new QGraphicsItemGroup;
    m_groupSelected->setData(0, QStringLiteral("IDC_GROUP_Selected"));   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
    m_groupSelected->setData(0, QStringLiteral("group:selected"));
    m_groupSelected->setZValue(300.0);
    m_groupSelected->setAcceptedMouseButtons(Qt::NoButton);
    m_scene->addItem(m_groupSelected);

    const auto addSelected = [this](const SelectedPoint &point, PointSymbol symbol,
                                    const QString &label, const QString &dataKey,
                                    const QColor &color) {
        XYH_COOR xyh;
        xyh.x = static_cast<PZLONG>(point.x);
        xyh.y = static_cast<PZLONG>(point.y);
        xyh.h = static_cast<short>(point.h);
        PzSymbolItem *item = new PzSymbolItem(static_cast<PzSymbolItem::Symbol>(symbol),
                                              scenePoint(xyh), label,
                                              QStringLiteral("B=%1  L=%2\nX=%3  Y=%4")
                                                  .arg(point.b, 0, 'f', 6)
                                                  .arg(point.l, 0, 'f', 6)
                                                  .arg(point.x)
                                                  .arg(point.y),
                                              color, font());
        item->setData(0, dataKey);
        m_groupSelected->addToGroup(item);
    };

    if (m_selectedPosition.valid) {
        addSelected(m_selectedPosition, SymbolSelectedPosition,
                    QStringLiteral("ZD"), QStringLiteral("selected:zd"), kColorSelectedZd);
    }
    for (int i = 0; i < m_selectedTargets.size(); ++i) {
        addSelected(m_selectedTargets.at(i), SymbolSelectedTarget,
                    QStringLiteral("M%1").arg(i + 1), QStringLiteral("selected:mb"),
                    kColorSelectedMb);
    }
}

// ============================================================================
// “显示数据”表格
// ============================================================================
void AR3Map::rebuildTable()
{
    if (m_table == nullptr) {
        return;
    }
    const bool zh = LanguageManager::instance().isChinese();
    m_table->setRowCount(m_records.size());
    for (int row = 0; row < m_records.size(); ++row) {
        const MapRecord &record = m_records.at(row);
        setTableItem(m_table, row, 0, zh ? record.typeZh : record.typeEn,
                     static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter));
        setTableItem(m_table, row, 1, record.code,
                     static_cast<int>(Qt::AlignCenter));
        setTableItem(m_table, row, 2, QString::number(record.x),
                     static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
        setTableItem(m_table, row, 3, QString::number(record.y),
                     static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
        setTableItem(m_table, row, 4, QString::number(record.h),
                     static_cast<int>(Qt::AlignRight | Qt::AlignVCenter));
    }
    // 原 CGridCtrl 打开时没有当前单元格；清掉，避免首行出现虚线焦点框。
    m_table->setCurrentCell(-1, -1);
}

void AR3Map::setDataTableVisible(bool visible)
{
    if (m_table != nullptr) {
        m_table->setVisible(visible);
    }
}

// ============================================================================
// 状态栏：比例尺估算 + 鼠标处 UTM 坐标 + 当前工具提示
// ============================================================================
void AR3Map::updateStatusText()
{
    if ((m_statusLabel == nullptr) || (m_view == nullptr)) {
        return;
    }

    // 一次性提示（底图加载结果/删除/存文件等）优先显示，10 秒后自动回到比例尺
    if (!m_tempNote.isEmpty()) {
        const QString shown = (m_tempNote.length() > 180)
                                  ? m_tempNote.left(177) + QStringLiteral("...")
                                  : m_tempNote;
        m_statusLabel->setText(shown);
        m_statusLabel->setToolTip(m_tempNote);
        return;
    }

    const bool zh = LanguageManager::instance().isChinese();
    const qreal scale = qAbs(m_view->transform().m11());

    // 缩放/全显后视图变换变了，鼠标没动但光标下的场景坐标已经变了，
    // 所以每次刷新状态栏都按最后一次光标位置重新换算。
    if (m_mouseInView) {
        m_lastScenePos = m_view->mapToScene(m_lastViewPos);
    }

    QString text;
    if ((scale > 0.0) && std::isfinite(scale)) {
        // 场景单位 = 米，所以 1 像素对应 1/scale 米。
        const qreal metersPerPixel = 1.0 / scale;
        qreal dpi = static_cast<qreal>(m_view->logicalDpiX());
        if (dpi <= 0.0) {
            dpi = 96.0;
        }
        // 屏幕像素 → 地图比例尺分母（按 1 英寸 = 0.0254m 估算）。
        const qreal denominator = metersPerPixel * dpi / 0.0254;

        QString metersText;
        if (metersPerPixel < 10.0) {
            metersText = QString::number(metersPerPixel, 'f', 2);
        } else if (metersPerPixel < 100.0) {
            metersText = QString::number(metersPerPixel, 'f', 1);
        } else {
            metersText = QString::number(metersPerPixel, 'f', 0);
        }

        text = zh ? QStringLiteral("比例尺 1:%1（%2 米/像素）")
                        .arg(qRound64(denominator))
                        .arg(metersText)
                  : QStringLiteral("Scale 1:%1 (%2 m/pixel)")
                        .arg(qRound64(denominator))
                        .arg(metersText);
    } else {
        text = zh ? QStringLiteral("比例尺 --") : QStringLiteral("Scale --");
    }

    text += QStringLiteral("    ");
    if (m_mouseInView) {
        // 屏幕坐标 → 场景坐标 → 北向/东向：x_scene = 东向 y，y_scene = -北向 x。
        const qlonglong north = qRound64(-m_lastScenePos.y());
        const qlonglong east = qRound64(m_lastScenePos.x());
        text += zh ? QStringLiteral("X(北向)=%1  Y(东向)=%2").arg(north).arg(east)
                   : QStringLiteral("X(N)=%1  Y(E)=%2").arg(north).arg(east);
    } else {
        text += zh ? QStringLiteral("X(北向)=--  Y(东向)=--")
                   : QStringLiteral("X(N)=--  Y(E)=--");
    }

    const QString toolText = toolLiveText();
    if (!toolText.isEmpty()) {
        text += QStringLiteral("    ") + toolText;
    }

    m_statusLabel->setText(text);
}

QString AR3Map::toolLiveText() const
{
    if (m_tool == ToolNone) {
        return QString();
    }
    const bool zh = LanguageManager::instance().isChinese();
    const QPointF cursor = m_lastScenePos;

    switch (m_tool) {
    case ToolDis: {
        if (m_pendingPoints.isEmpty()) {
            return zh ? QStringLiteral("测距：左键点起点（双击/右键结束）")
                      : QStringLiteral("Distance: click the first point");
        }
        qreal total = 0.0;
        for (int i = 1; i < m_pendingPoints.size(); ++i) {
            total += distanceMeters(m_pendingPoints.at(i - 1), m_pendingPoints.at(i));
        }
        total += distanceMeters(m_pendingPoints.last(), cursor);
        qreal mil = 0.0;
        if (m_pendingPoints.size() >= 1) {
            mil = azimuthMil(m_pendingPoints.last(), cursor);
        }
        return zh ? QStringLiteral("测距：%1 点  总长 %2  最后方位 %3 mil（双击/右键结束）")
                        .arg(m_pendingPoints.size())
                        .arg(formatDistanceText(total))
                        .arg(qRound(mil))
                  : QStringLiteral("Distance: %1 pts, total %2, last azimuth %3 mil")
                        .arg(m_pendingPoints.size())
                        .arg(formatDistanceText(total))
                        .arg(qRound(mil));
    }
    case ToolArea: {
        if (m_pendingPoints.size() < 2) {
            return zh ? QStringLiteral("面积：左键点第 %1 个点（至少 3 点，双击结束）")
                            .arg(m_pendingPoints.size() + 1)
                      : QStringLiteral("Area: click point %1 (>=3, double-click to finish)")
                            .arg(m_pendingPoints.size() + 1);
        }
        QVector<QPointF> points = m_pendingPoints;
        points.append(cursor);
        return zh ? QStringLiteral("面积：%1 点  当前 %2（双击/右键结束）")
                        .arg(points.size())
                        .arg(formatAreaText(polygonAreaM2(points)))
                  : QStringLiteral("Area: %1 pts, current %2")
                        .arg(points.size())
                        .arg(formatAreaText(polygonAreaM2(points)));
    }
    case ToolAz: {
        if (m_pendingPoints.isEmpty()) {
            return zh ? QStringLiteral("方位角：左键点起点")
                      : QStringLiteral("Azimuth: click the first point");
        }
        return zh ? QStringLiteral("方位角：%1 mil  距离 %2（点第二点完成）")
                        .arg(qRound(azimuthMil(m_pendingPoints.first(), cursor)))
                        .arg(formatDistanceText(distanceMeters(m_pendingPoints.first(), cursor)))
                  : QStringLiteral("Azimuth: %1 mil, distance %2")
                        .arg(qRound(azimuthMil(m_pendingPoints.first(), cursor)))
                        .arg(formatDistanceText(distanceMeters(m_pendingPoints.first(), cursor)));
    }
    case ToolPlotRect: {
        if (m_pendingPoints.isEmpty()) {
            return zh ? QStringLiteral("矩形：按住左键拖出两个对角点")
                      : QStringLiteral("Rectangle: drag from one corner to the opposite");
        }
        const QRectF rect(m_pendingPoints.first(), cursor);
        return zh ? QStringLiteral("矩形：%1 m × %2 m（松开左键完成）")
                        .arg(qRound(qAbs(rect.width())))
                        .arg(qRound(qAbs(rect.height())))
                  : QStringLiteral("Rectangle: %1 m x %2 m")
                        .arg(qRound(qAbs(rect.width())))
                        .arg(qRound(qAbs(rect.height())));
    }
    case ToolPlotCircle: {
        if (m_pendingPoints.isEmpty()) {
            return zh ? QStringLiteral("圆形：先左键点圆心")
                      : QStringLiteral("Circle: click the center");
        }
        return zh ? QStringLiteral("圆形：半径 %1（点半径点完成）")
                        .arg(formatDistanceText(planarMeters(m_pendingPoints.first(), cursor)))
                  : QStringLiteral("Circle: radius %1")
                        .arg(formatDistanceText(planarMeters(m_pendingPoints.first(), cursor)));
    }
    case ToolPlotPolygon: {
        return zh ? QStringLiteral("多边形：已点 %1 个顶点（双击/右键结束）")
                        .arg(m_pendingPoints.size())
                  : QStringLiteral("Polygon: %1 vertices (double-click to finish)")
                        .arg(m_pendingPoints.size());
    }
    case ToolGhPick: {
        return zh ? QStringLiteral("保障点路径规划：已取 %1/10 点（右键或“结束”完成）")
                        .arg(m_ghPoints.size())
                  : QStringLiteral("Support route: %1/10 points (right-click or End)")
                        .arg(m_ghPoints.size());
    }
    default:
        break;
    }
    return QString();
}

QRectF AR3Map::visibleSceneRect() const
{
    if ((m_view == nullptr) || (m_view->viewport() == nullptr)) {
        return QRectF();
    }
    return m_view->mapToScene(m_view->viewport()->rect()).boundingRect();
}

// ============================================================================
// 量算/标绘辅助
// ============================================================================
QString AR3Map::formatDistanceText(qreal meters)
{
    if (meters < 1000.0) {
        return QStringLiteral("%1 m").arg(meters, 0, 'f', 1);
    }
    return QStringLiteral("%1 km").arg(meters / 1000.0, 0, 'f', 2);
}

QString AR3Map::formatAreaText(qreal squareMeters)
{
    if (squareMeters < 1.0e6) {
        return QStringLiteral("%1 m²").arg(squareMeters, 0, 'f', 1);
    }
    return QStringLiteral("%1 km²").arg(squareMeters / 1.0e6, 0, 'f', 2);
}

qreal AR3Map::distanceMeters(const QPointF &a, const QPointF &b) const
{
    // 场景坐标 → UTM（北向, 东向含带号）→ 经纬度 → 球面距离
    const double north1 = -a.y();
    const double east1 = a.x();
    const double north2 = -b.y();
    const double east2 = b.x();

    double lat1 = 0.0, lon1 = 0.0, lat2 = 0.0, lon2 = 0.0;
    QString error;
    const bool ok1 = PzCoord::XYtoBL(north1, east1, &lat1, &lon1, &error);
    const bool ok2 = PzCoord::XYtoBL(north2, east2, &lat2, &lon2, &error);

    if (ok1 && ok2) {
        return haversineMeters(lat1, lon1, lat2, lon2);
    }
    // 坐标超出 XYtoBL 的适用范围时退化成平面距离（UTM 米，短距离足够）
    return planarMeters(a, b);
}

qreal AR3Map::polygonAreaM2(const QVector<QPointF> &points) const
{
    if (points.size() < 3) {
        return 0.0;
    }
    // 场景单位就是米（UTM），直接鞋带公式。卢旺达范围内与椭球面积差 < 0.1%。
    qreal twiceArea = 0.0;
    for (int i = 0; i < points.size(); ++i) {
        const QPointF &p1 = points.at(i);
        const QPointF &p2 = points.at((i + 1) % points.size());
        twiceArea += p1.x() * p2.y() - p2.x() * p1.y();
    }
    return qAbs(twiceArea) / 2.0;
}

QString AR3Map::segmentText(const QPointF &a, const QPointF &b) const
{
    const bool zh = LanguageManager::instance().isChinese();
    const qreal meters = distanceMeters(a, b);
    const qreal mil = azimuthMil(a, b);
    return zh ? QStringLiteral("距离 %1 / 方位 %2 mil")
                    .arg(formatDistanceText(meters))
                    .arg(qRound(mil))
              : QStringLiteral("%1 / %2 mil")
                    .arg(formatDistanceText(meters))
                    .arg(qRound(mil));
}

QString AR3Map::measureText(const MeasureLine &line) const
{
    // 保留原有接口：两点距离 + 方位角
    const bool zh = LanguageManager::instance().isChinese();
    return zh ? QStringLiteral("距离 %1  方位 %2 mil")
                    .arg(formatDistanceText(distanceMeters(line.a, line.b)))
                    .arg(qRound(azimuthMil(line.a, line.b)))
              : QStringLiteral("%1   %2 mil")
                    .arg(formatDistanceText(distanceMeters(line.a, line.b)))
                    .arg(qRound(azimuthMil(line.a, line.b)));
}

// ============================================================================
// 标绘/量算结果显示
// ============================================================================
void AR3Map::rebuildPlots()
{
    clearGroup(m_groupPlots);
    if (m_scene == nullptr) {
        return;
    }
    const bool zh = LanguageManager::instance().isChinese();

    m_groupPlots = new QGraphicsItemGroup;
    m_groupPlots->setData(0, QStringLiteral("IDC_GROUP_Plots"));   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
    m_groupPlots->setData(0, QStringLiteral("group:plots"));
    m_groupPlots->setZValue(700.0);
    m_groupPlots->setAcceptedMouseButtons(Qt::NoButton);
    m_scene->addItem(m_groupPlots);

    const auto addPlus = [this](const QPointF &point, const QColor &color) {
        addFixedMark(m_groupPlots, point, QStringLiteral("+"), color, 16);
    };
    const auto addText = [this](const QPointF &point, const QString &text,
                                const QColor &color, int pixelSize = 11) {
        PzTextItem *label = new PzTextItem(text, color, font(), pixelSize);
        label->setData(0, QStringLiteral("plot:label"));
        label->setZValue(960.0);
        m_groupPlots->addToGroup(label);
        label->setPos(point);
    };
    const auto addPath = [this](const QPainterPath &path, const QPen &pen,
                                const QString &dataKey) {
        QGraphicsPathItem *item = new QGraphicsPathItem(path);
        item->setPen(pen);
        item->setBrush(Qt::NoBrush);
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setData(0, dataKey);
        item->setZValue(900.0);
        m_groupPlots->addToGroup(item);
    };

    // ---------------------------------------------------------------- 连续测距
    for (int i = 0; i < m_disLines.size(); ++i) {
        const QVector<QPointF> &points = m_disLines.at(i);
        if (points.size() < 2) {
            continue;
        }
        QPainterPath path;
        path.moveTo(points.first());
        for (int j = 1; j < points.size(); ++j) {
            path.lineTo(points.at(j));
            const QPointF mid = (points.at(j - 1) + points.at(j)) / 2.0;
            addText(mid, segmentText(points.at(j - 1), points.at(j)), kColorMeasure, 10);
        }
        addPath(path, cosmeticPen(kColorMeasure, Qt::DashDotLine, 1.8),
                QStringLiteral("plot:measure"));
        qreal total = 0.0;
        for (int j = 1; j < points.size(); ++j) {
            total += distanceMeters(points.at(j - 1), points.at(j));
            addPlus(points.at(j - 1), kColorMeasure);
        }
        addPlus(points.last(), kColorMeasure);
        const QString totalText = zh
            ? QStringLiteral("测距 %1 点  总长 %2").arg(points.size()).arg(formatDistanceText(total))
            : QStringLiteral("Distance %1 pts, total %2").arg(points.size()).arg(formatDistanceText(total));
        addText(points.last(), totalText, kColorMeasure, 12);
        Q_UNUSED(i);
    }

    // ---------------------------------------------------------------- 面积
    for (int i = 0; i < m_areaPolygons.size(); ++i) {
        const QVector<QPointF> &points = m_areaPolygons.at(i);
        if (points.size() < 3) {
            continue;
        }
        QPolygonF polygon = QPolygonF(points);
        QColor fill = kColorArea;
        fill.setAlpha(45);
        QGraphicsPolygonItem *item = new QGraphicsPolygonItem(polygon);
        item->setPen(cosmeticPen(kColorArea, Qt::DashLine, 1.8));
        item->setBrush(QBrush(fill));
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setData(0, QStringLiteral("plot:area"));
        item->setZValue(890.0);
        m_groupPlots->addToGroup(item);
        for (const QPointF &point : points) {
            addPlus(point, kColorArea);
        }
        QPointF centroid(0.0, 0.0);
        for (const QPointF &point : points) {
            centroid += point;
        }
        centroid /= static_cast<qreal>(points.size());
        const QString text = zh
            ? QStringLiteral("面积 %1（%2 个顶点）").arg(formatAreaText(polygonAreaM2(points))).arg(points.size())
            : QStringLiteral("Area %1 (%2 vertices)").arg(formatAreaText(polygonAreaM2(points))).arg(points.size());
        addText(centroid, text, kColorArea, 12);
        Q_UNUSED(i);
    }

    // ---------------------------------------------------------------- 方位角
    for (const AzLine &line : m_azLines) {
        QGraphicsLineItem *item = new QGraphicsLineItem(QLineF(line.a, line.b));
        item->setPen(cosmeticPen(kColorAz, Qt::SolidLine, 1.8));
        item->setAcceptedMouseButtons(Qt::NoButton);
        item->setData(0, QStringLiteral("plot:az"));
        item->setZValue(900.0);
        m_groupPlots->addToGroup(item);
        addPlus(line.a, kColorAz);
        addPlus(line.b, kColorAz);
        addText((line.a + line.b) / 2.0,
                zh ? QStringLiteral("方位 %1 mil / %2")
                         .arg(qRound(azimuthMil(line.a, line.b)))
                         .arg(formatDistanceText(distanceMeters(line.a, line.b)))
                   : QStringLiteral("%1 mil / %2")
                         .arg(qRound(azimuthMil(line.a, line.b)))
                         .arg(formatDistanceText(distanceMeters(line.a, line.b))),
                kColorAz, 11);
    }

    // ---------------------------------------------------------------- 矩形/圆/多边形
    for (const PlotShape &shape : m_shapes) {
        const bool isRect = (shape.type == 0);
        const bool isCircle = (shape.type == 1);
        if (isRect) {
            const QRectF rect = shape.rect.normalized();
            QGraphicsRectItem *item = new QGraphicsRectItem(rect);
            QColor fill = kColorPlotRect;
            fill.setAlpha(28);
            item->setPen(cosmeticPen(kColorPlotRect, Qt::DashLine, 2.0));
            item->setBrush(QBrush(fill));
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->setData(0, QStringLiteral("plot:shape:rect"));
            item->setZValue(880.0);
            m_groupPlots->addToGroup(item);
            addPlus(rect.topLeft(), kColorPlotRect);
            addPlus(rect.topRight(), kColorPlotRect);
            addPlus(rect.bottomLeft(), kColorPlotRect);
            addPlus(rect.bottomRight(), kColorPlotRect);
            addText(rect.center(),
                    zh ? QStringLiteral("矩形 %1 m × %2 m")
                             .arg(qRound(rect.width()))
                             .arg(qRound(rect.height()))
                       : QStringLiteral("Rect %1 m x %2 m")
                             .arg(qRound(rect.width()))
                             .arg(qRound(rect.height())),
                    kColorPlotRect, 12);
        } else if (isCircle) {
            const QRectF rect(shape.center.x() - shape.radius,
                              shape.center.y() - shape.radius,
                              shape.radius * 2.0, shape.radius * 2.0);
            QGraphicsEllipseItem *item = new QGraphicsEllipseItem(rect);
            QColor fill = kColorPlotCircle;
            fill.setAlpha(28);
            item->setPen(cosmeticPen(kColorPlotCircle, Qt::DashLine, 2.0));
            item->setBrush(QBrush(fill));
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->setData(0, QStringLiteral("plot:shape:circle"));
            item->setZValue(880.0);
            m_groupPlots->addToGroup(item);
            addPlus(shape.center, kColorPlotCircle);
            addText(shape.center,
                    zh ? QStringLiteral("圆 R=%1").arg(formatDistanceText(shape.radius))
                       : QStringLiteral("Circle R=%1").arg(formatDistanceText(shape.radius)),
                    kColorPlotCircle, 12);
        } else {
            QPolygonF polygon = QPolygonF(shape.polygon);
            QColor fill = kColorPlotPolygon;
            fill.setAlpha(28);
            QGraphicsPolygonItem *item = new QGraphicsPolygonItem(polygon);
            item->setPen(cosmeticPen(kColorPlotPolygon, Qt::DashLine, 2.0));
            item->setBrush(QBrush(fill));
            item->setAcceptedMouseButtons(Qt::NoButton);
            item->setData(0, QStringLiteral("plot:shape:polygon"));
            item->setZValue(880.0);
            m_groupPlots->addToGroup(item);
            for (const QPointF &point : shape.polygon) {
                addPlus(point, kColorPlotPolygon);
            }
            QPointF centroid(0.0, 0.0);
            for (const QPointF &point : shape.polygon) {
                centroid += point;
            }
            if (!shape.polygon.isEmpty()) {
                centroid /= static_cast<qreal>(shape.polygon.size());
            }
            addText(centroid,
                    zh ? QStringLiteral("多边形 %1 点  面积 %2")
                             .arg(shape.polygon.size())
                             .arg(formatAreaText(polygonAreaM2(shape.polygon)))
                       : QStringLiteral("Polygon %1 pts, area %2")
                             .arg(shape.polygon.size())
                             .arg(formatAreaText(polygonAreaM2(shape.polygon))),
                    kColorPlotPolygon, 12);
        }
    }
}

// ============================================================================
// 交互中的临时图元
// ============================================================================
void AR3Map::clearPending()
{
    clearGroup(m_groupPending);
    m_rubberLine = nullptr;
    m_rubberClose = nullptr;
    m_rubberRect = nullptr;
    m_rubberCircle = nullptr;
    m_rubberLabel = nullptr;
    m_pendingPoints.clear();
    m_rectDragging = false;
}

void AR3Map::rebuildPending()
{
    clearGroup(m_groupPending);
    if ((m_scene == nullptr) || (m_tool == ToolNone)) {
        return;
    }

    m_groupPending = new QGraphicsItemGroup;
    m_groupPending->setData(0, QStringLiteral("IDC_GROUP_Pending"));   // QGraphicsItemGroup 不是 QObject，用 data 代替 objectName
    m_groupPending->setData(0, QStringLiteral("group:pending"));
    m_groupPending->setZValue(800.0);
    m_groupPending->setAcceptedMouseButtons(Qt::NoButton);
    m_scene->addItem(m_groupPending);

    // 已固定的点和线段
    for (int i = 0; i < m_pendingPoints.size(); ++i) {
        if (m_tool == ToolGhPick) {
            addFixedMark(m_groupPending, m_pendingPoints.at(i),
                         QString::number(i + 1), kColorGh, 14);
        } else {
            addFixedMark(m_groupPending, m_pendingPoints.at(i), QStringLiteral("+"),
                         (m_tool == ToolArea) ? kColorArea
                                              : ((m_tool == ToolPlotPolygon) ? kColorPlotPolygon
                                                                             : kColorMeasure),
                         16);
        }
        if (i > 0) {
            QGraphicsLineItem *line = new QGraphicsLineItem(
                QLineF(m_pendingPoints.at(i - 1), m_pendingPoints.at(i)));
            line->setPen(cosmeticPen((m_tool == ToolArea) ? kColorArea : kColorMeasure,
                                     Qt::DotLine, 1.2));
            line->setAcceptedMouseButtons(Qt::NoButton);
            line->setZValue(940.0);
            m_groupPending->addToGroup(line);
        }
    }

    if (m_pendingPoints.isEmpty()) {
        return;
    }

    const QPointF cursor = m_lastScenePos;
    const auto addRubberLine = [this](const QPointF &a, const QPointF &b) -> QGraphicsLineItem * {
        QGraphicsLineItem *line = new QGraphicsLineItem(QLineF(a, b));
        line->setPen(cosmeticPen(kColorMeasure, Qt::DashLine, 1.4));
        line->setAcceptedMouseButtons(Qt::NoButton);
        line->setZValue(945.0);
        m_groupPending->addToGroup(line);
        return line;
    };

    switch (m_tool) {
    case ToolDis:
    case ToolAz:
    case ToolGhPick:
        m_rubberLine = addRubberLine(m_pendingPoints.last(), cursor);
        break;
    case ToolArea:
    case ToolPlotPolygon:
        m_rubberLine = addRubberLine(m_pendingPoints.last(), cursor);
        if (m_pendingPoints.size() >= 2) {
            m_rubberClose = addRubberLine(cursor, m_pendingPoints.first());
            m_rubberClose->setPen(cosmeticPen(kColorArea, Qt::DotLine, 1.2));
        }
        break;
    case ToolPlotRect: {
        m_rubberRect = new QGraphicsRectItem(
            QRectF(m_pendingPoints.first(), cursor).normalized());
        m_rubberRect->setPen(cosmeticPen(kColorPlotRect, Qt::DashLine, 2.0));
        QColor fill = kColorPlotRect;
        fill.setAlpha(24);
        m_rubberRect->setBrush(QBrush(fill));
        m_rubberRect->setAcceptedMouseButtons(Qt::NoButton);
        m_rubberRect->setZValue(945.0);
        m_groupPending->addToGroup(m_rubberRect);
        break;
    }
    case ToolPlotCircle: {
        const qreal radius = planarMeters(m_pendingPoints.first(), cursor);
        m_rubberCircle = new QGraphicsEllipseItem(
            QRectF(m_pendingPoints.first().x() - radius,
                   m_pendingPoints.first().y() - radius,
                   radius * 2.0, radius * 2.0));
        m_rubberCircle->setPen(cosmeticPen(kColorPlotCircle, Qt::DashLine, 2.0));
        QColor fill = kColorPlotCircle;
        fill.setAlpha(24);
        m_rubberCircle->setBrush(QBrush(fill));
        m_rubberCircle->setAcceptedMouseButtons(Qt::NoButton);
        m_rubberCircle->setZValue(945.0);
        m_groupPending->addToGroup(m_rubberCircle);
        break;
    }
    default:
        break;
    }

    m_rubberLabel = new QGraphicsSimpleTextItem;
    m_rubberLabel->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
    QFont labelFont = font();
    labelFont.setPixelSize(12);
    labelFont.setBold(true);
    m_rubberLabel->setFont(labelFont);
    m_rubberLabel->setBrush(kColorMeasure);
    m_rubberLabel->setPen(QPen(QColor(0, 0, 0, 160)));
    m_rubberLabel->setAcceptedMouseButtons(Qt::NoButton);
    m_rubberLabel->setZValue(970.0);
    m_groupPending->addToGroup(m_rubberLabel);

    updateRubber(cursor);
}

void AR3Map::updateRubber(const QPointF &cursor)
{
    if ((m_tool == ToolNone) || m_pendingPoints.isEmpty() || (m_rubberLabel == nullptr)) {
        return;
    }
    const bool zh = LanguageManager::instance().isChinese();
    QPointF labelPos = cursor;
    QString labelText;

    switch (m_tool) {
    case ToolDis: {
        qreal total = 0.0;
        for (int i = 1; i < m_pendingPoints.size(); ++i) {
            total += distanceMeters(m_pendingPoints.at(i - 1), m_pendingPoints.at(i));
        }
        total += distanceMeters(m_pendingPoints.last(), cursor);
        const qreal mil = azimuthMil(m_pendingPoints.last(), cursor);
        if (m_rubberLine != nullptr) {
            m_rubberLine->setLine(QLineF(m_pendingPoints.last(), cursor));
        }
        labelText = zh ? QStringLiteral("总长 %1  方位 %2 mil")
                             .arg(formatDistanceText(total))
                             .arg(qRound(mil))
                       : QStringLiteral("Total %1  %2 mil")
                             .arg(formatDistanceText(total))
                             .arg(qRound(mil));
        labelPos = (m_pendingPoints.last() + cursor) / 2.0;
        break;
    }
    case ToolArea:
    case ToolPlotPolygon: {
        if (m_rubberLine != nullptr) {
            m_rubberLine->setLine(QLineF(m_pendingPoints.last(), cursor));
        }
        if (m_rubberClose != nullptr) {
            m_rubberClose->setLine(QLineF(cursor, m_pendingPoints.first()));
        }
        QVector<QPointF> points = m_pendingPoints;
        points.append(cursor);
        const qreal area = polygonAreaM2(points);
        labelText = (m_tool == ToolArea)
            ? (zh ? QStringLiteral("面积 %1").arg(formatAreaText(area))
                  : QStringLiteral("Area %1").arg(formatAreaText(area)))
            : (zh ? QStringLiteral("%1 点  面积 %2").arg(points.size()).arg(formatAreaText(area))
                  : QStringLiteral("%1 pts, area %2").arg(points.size()).arg(formatAreaText(area)));
        labelPos = (m_pendingPoints.last() + cursor) / 2.0;
        break;
    }
    case ToolAz: {
        if (m_rubberLine != nullptr) {
            m_rubberLine->setLine(QLineF(m_pendingPoints.first(), cursor));
        }
        labelText = zh ? QStringLiteral("方位 %1 mil  距离 %2")
                             .arg(qRound(azimuthMil(m_pendingPoints.first(), cursor)))
                             .arg(formatDistanceText(distanceMeters(m_pendingPoints.first(), cursor)))
                       : QStringLiteral("%1 mil  %2")
                             .arg(qRound(azimuthMil(m_pendingPoints.first(), cursor)))
                             .arg(formatDistanceText(distanceMeters(m_pendingPoints.first(), cursor)));
        labelPos = (m_pendingPoints.first() + cursor) / 2.0;
        break;
    }
    case ToolPlotRect: {
        if (m_rubberRect != nullptr) {
            const QRectF rect(m_pendingPoints.first(), cursor);
            m_rubberRect->setRect(rect.normalized());
            labelText = zh ? QStringLiteral("%1 m × %2 m")
                                 .arg(qRound(qAbs(rect.width())))
                                 .arg(qRound(qAbs(rect.height())))
                           : QStringLiteral("%1 m x %2 m")
                                 .arg(qRound(qAbs(rect.width())))
                                 .arg(qRound(qAbs(rect.height())));
            labelPos = rect.center();
        }
        break;
    }
    case ToolPlotCircle: {
        const qreal radius = planarMeters(m_pendingPoints.first(), cursor);
        if (m_rubberCircle != nullptr) {
            m_rubberCircle->setRect(QRectF(m_pendingPoints.first().x() - radius,
                                           m_pendingPoints.first().y() - radius,
                                           radius * 2.0, radius * 2.0));
        }
        labelText = zh ? QStringLiteral("R=%1").arg(formatDistanceText(radius))
                       : QStringLiteral("R=%1").arg(formatDistanceText(radius));
        labelPos = m_pendingPoints.first();
        break;
    }
    case ToolGhPick: {
        if (m_rubberLine != nullptr) {
            m_rubberLine->setLine(QLineF(m_pendingPoints.last(), cursor));
        }
        labelText = zh ? QStringLiteral("已取 %1/10 点").arg(m_ghPoints.size())
                       : QStringLiteral("%1/10 points").arg(m_ghPoints.size());
        labelPos = cursor;
        break;
    }
    default:
        break;
    }

    m_rubberLabel->setText(labelText);
    m_rubberLabel->setPos(labelPos);
}

// ============================================================================
// 工具切换/点击处理
// ============================================================================
AR3Map::Tool AR3Map::toolForAction(const QAction *action) const
{
    if (action == m_actDis) return ToolDis;
    if (action == m_actArea) return ToolArea;
    if (action == m_actAz) return ToolAz;
    if (action == m_actPlotRect) return ToolPlotRect;
    if (action == m_actPlotCircle) return ToolPlotCircle;
    if (action == m_actPlotPolygon) return ToolPlotPolygon;
    return ToolNone;
}

void AR3Map::updateToolCursor()
{
    if (m_view == nullptr) {
        return;
    }
    if (m_tool == ToolNone) {
        m_view->setDragMode(QGraphicsView::ScrollHandDrag);
        m_view->viewport()->unsetCursor();
    } else {
        m_view->setDragMode(QGraphicsView::NoDrag);
        m_view->viewport()->setCursor(Qt::CrossCursor);
    }
}

void AR3Map::setTool(Tool tool)
{
    if (m_tool == tool) {
        return;
    }
    clearPending();
    m_tool = tool;
    m_lastScenePos = (m_view != nullptr)
        ? m_view->mapToScene(m_view->viewport()->rect().center())
        : QPointF();

    m_actDis->setChecked(tool == ToolDis);
    m_actArea->setChecked(tool == ToolArea);
    m_actAz->setChecked(tool == ToolAz);
    m_actPlotRect->setChecked(tool == ToolPlotRect);
    m_actPlotCircle->setChecked(tool == ToolPlotCircle);
    m_actPlotPolygon->setChecked(tool == ToolPlotPolygon);

    updateToolCursor();
    if (tool != ToolNone) {
        const bool zh = LanguageManager::instance().isChinese();
        QString hint;
        switch (tool) {
        case ToolDis:
            hint = zh ? QStringLiteral("测距：左键连续点若干点，双击/右键结束")
                      : QStringLiteral("Distance: click points, double-click/right-click to finish");
            break;
        case ToolArea:
            hint = zh ? QStringLiteral("面积：左键点至少 3 点，双击/右键结束")
                      : QStringLiteral("Area: click at least 3 points, double-click/right-click to finish");
            break;
        case ToolAz:
            hint = zh ? QStringLiteral("方位角：点两个点")
                      : QStringLiteral("Azimuth: click two points");
            break;
        case ToolPlotRect:
            hint = zh ? QStringLiteral("矩形：按住左键拖出两个对角点")
                      : QStringLiteral("Rectangle: drag from one corner to the opposite");
            break;
        case ToolPlotCircle:
            hint = zh ? QStringLiteral("圆形：先点圆心，再点半径点")
                      : QStringLiteral("Circle: click the center, then a radius point");
            break;
        case ToolPlotPolygon:
            hint = zh ? QStringLiteral("多边形：依次点顶点，双击/右键结束")
                      : QStringLiteral("Polygon: click vertices, double-click/right-click to finish");
            break;
        case ToolGhPick:
            hint = zh ? QStringLiteral("保障点路径规划：点击取点（最多 10 个），右键或“结束”完成")
                      : QStringLiteral("Support route: click points (max 10), right-click or End");
            break;
        default:
            break;
        }
        if (!hint.isEmpty()) {
            showTemporaryNote(hint);
        }
    }
    updateStatusText();
}

void AR3Map::finishTool(bool commit)
{
    const bool zh = LanguageManager::instance().isChinese();
    if (m_tool == ToolGhPick) {
        endGhPlanning();
        return;
    }

    QString note;
    switch (m_tool) {
    case ToolDis:
        if (commit && (m_pendingPoints.size() >= 2)) {
            m_disLines.append(m_pendingPoints);
            qreal total = 0.0;
            for (int i = 1; i < m_pendingPoints.size(); ++i) {
                total += distanceMeters(m_pendingPoints.at(i - 1), m_pendingPoints.at(i));
            }
            note = zh ? QStringLiteral("测距结果：%1 点，总长 %2")
                            .arg(m_pendingPoints.size()).arg(formatDistanceText(total))
                      : QStringLiteral("Distance: %1 pts, total %2")
                            .arg(m_pendingPoints.size()).arg(formatDistanceText(total));
        } else if (commit) {
            note = zh ? QStringLiteral("测距至少需要 2 个点") : QStringLiteral("Distance needs >=2 points");
        }
        break;
    case ToolArea:
        if (commit && (m_pendingPoints.size() >= 3)) {
            m_areaPolygons.append(m_pendingPoints);
            note = zh ? QStringLiteral("面积结果：%1 个顶点，面积 %2")
                            .arg(m_pendingPoints.size())
                            .arg(formatAreaText(polygonAreaM2(m_pendingPoints)))
                      : QStringLiteral("Area: %1 vertices, %2")
                            .arg(m_pendingPoints.size())
                            .arg(formatAreaText(polygonAreaM2(m_pendingPoints)));
        } else if (commit) {
            note = zh ? QStringLiteral("面积至少需要 3 个点") : QStringLiteral("Area needs >=3 points");
        }
        break;
    case ToolAz:
        // 方位角在第二点点击时已经提交，这里只处理“点了工具又没点完”的情况。
        break;
    case ToolPlotPolygon:
        if (commit && (m_pendingPoints.size() >= 3)) {
            PlotShape shape;
            shape.type = 2;
            shape.polygon = m_pendingPoints;
            m_shapes.append(shape);
            note = zh ? QStringLiteral("已标绘多边形：%1 个顶点，面积 %2")
                            .arg(m_pendingPoints.size())
                            .arg(formatAreaText(polygonAreaM2(m_pendingPoints)))
                      : QStringLiteral("Polygon plotted: %1 vertices, %2")
                            .arg(m_pendingPoints.size())
                            .arg(formatAreaText(polygonAreaM2(m_pendingPoints)));
        } else if (commit) {
            note = zh ? QStringLiteral("多边形至少需要 3 个顶点")
                      : QStringLiteral("Polygon needs >=3 vertices");
        }
        break;
    case ToolPlotRect:
    case ToolPlotCircle:
        // 图形在鼠标释放时已提交；再点工具只是退出，不保留半成品。
        break;
    default:
        break;
    }

    clearPending();
    setTool(ToolNone);
    rebuildPlots();
    if (!note.isEmpty()) {
        showTemporaryNote(note);
    }
    updateStatusText();
}

void AR3Map::addMeasurePoint(const QPointF &scenePos)
{
    m_pendingPoints.append(scenePos);
    rebuildPending();
    updateStatusText();
}

void AR3Map::addAreaPoint(const QPointF &scenePos)
{
    m_pendingPoints.append(scenePos);
    rebuildPending();
    updateStatusText();
}

void AR3Map::addAzPoint(const QPointF &scenePos)
{
    const bool zh = LanguageManager::instance().isChinese();
    if (m_pendingPoints.isEmpty()) {
        m_pendingPoints.append(scenePos);
        rebuildPending();
        updateStatusText();
        return;
    }
    AzLine line;
    line.a = m_pendingPoints.first();
    line.b = scenePos;
    m_azLines.append(line);
    const QString note = zh ? QStringLiteral("方位角：%1 mil，距离 %2")
                                  .arg(qRound(azimuthMil(line.a, line.b)))
                                  .arg(formatDistanceText(distanceMeters(line.a, line.b)))
                            : QStringLiteral("Azimuth: %1 mil, distance %2")
                                  .arg(qRound(azimuthMil(line.a, line.b)))
                                  .arg(formatDistanceText(distanceMeters(line.a, line.b)));
    clearPending();
    setTool(ToolNone);
    rebuildPlots();
    showTemporaryNote(note);
    updateStatusText();
}

void AR3Map::addCirclePoint(const QPointF &scenePos)
{
    const bool zh = LanguageManager::instance().isChinese();
    if (m_pendingPoints.isEmpty()) {
        m_pendingPoints.append(scenePos);
        rebuildPending();
        updateStatusText();
        return;
    }
    const qreal radius = planarMeters(m_pendingPoints.first(), scenePos);
    if (radius < 1.0) {
        showTemporaryNote(zh ? QStringLiteral("圆的半径太小，请重新点半径点")
                             : QStringLiteral("Radius too small, click again"));
        return;
    }
    PlotShape shape;
    shape.type = 1;
    shape.center = m_pendingPoints.first();
    shape.radius = radius;
    m_shapes.append(shape);
    clearPending();
    rebuildPending();
    rebuildPlots();
    showTemporaryNote(zh ? QStringLiteral("已标绘圆：半径 %1").arg(formatDistanceText(radius))
                         : QStringLiteral("Circle plotted, radius %1").arg(formatDistanceText(radius)));
    updateStatusText();
}

void AR3Map::addPolygonPoint(const QPointF &scenePos)
{
    m_pendingPoints.append(scenePos);
    rebuildPending();
    updateStatusText();
}

void AR3Map::addGhPoint(const QPointF &scenePos)
{
    const bool zh = LanguageManager::instance().isChinese();
    if (!m_ghActive) {
        return;
    }
    if (m_ghPoints.size() >= 10) {
        // 原 OnMousePress：GH_num>=10 → “超过10个点了，请重新规划”并 GH_num=0
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("超过10个点了，请重新规划")
                              : QStringLiteral("More than 10 points, please start again"));
        m_ghPoints.clear();
        rebuildPending();
        updateStatusText();
        return;
    }
    m_ghPoints.append(scenePos);
    rebuildPending();
    updateStatusText();
}

void AR3Map::handleMapPress(const QPointF &scenePos, Qt::MouseButton button)
{
    const bool zh = LanguageManager::instance().isChinese();
    m_lastScenePos = scenePos;

    if (button == Qt::RightButton) {
        if (m_tool != ToolNone) {
            finishTool(true);   // Dis/Area/多边形：右键结束；其它工具：放弃半成品
            return;
        }
        updateContextPoint(scenePos);
        if (m_view != nullptr) {
            QMenu menu(this);
            menu.addAction(m_actSaveCurrentPosition);
            menu.addAction(m_actSaveCurrentTarget);
            menu.addSeparator();
            menu.addAction(m_actSaveTargetData);
            menu.addAction(m_actViewData);
            menu.addSeparator();
            menu.addAction(m_actElevationNow);
            menu.addAction(m_actClearSelected);
            Q_UNUSED(zh);
            menu.exec(m_view->viewport()->mapToGlobal(m_lastViewPos));
        }
        return;
    }

    if (button != Qt::LeftButton) {
        return;
    }

    if (m_tool == ToolNone) {
        updateContextPoint(scenePos);
        return;
    }

    if (m_tool == ToolPlotRect) {
        if (m_pendingPoints.isEmpty()) {
            m_pendingPoints.append(scenePos);
            m_dragStart = scenePos;
            m_rectDragging = true;
            rebuildPending();
        }
    }
}

void AR3Map::handleMapRelease(const QPointF &scenePos, Qt::MouseButton button)
{
    if (button == Qt::RightButton) {
        return;
    }
    if (button != Qt::LeftButton) {
        return;
    }
    if (m_ignoreNextRelease) {
        m_ignoreNextRelease = false;
        return;
    }
    if (m_tool == ToolNone) {
        updateContextPoint(scenePos);
        return;
    }

    m_lastScenePos = scenePos;
    switch (m_tool) {
    case ToolPlotRect: {
        if (!m_rectDragging || m_pendingPoints.isEmpty()) {
            return;
        }
        m_rectDragging = false;
        const bool zh = LanguageManager::instance().isChinese();
        QRectF rect(m_pendingPoints.first(), scenePos);
        rect = rect.normalized();
        if ((rect.width() < 1.0) || (rect.height() < 1.0)) {
            showTemporaryNote(zh ? QStringLiteral("请按住左键拖出矩形的两个对角点")
                                 : QStringLiteral("Drag to define the rectangle"));
        } else {
            PlotShape shape;
            shape.type = 0;
            shape.rect = rect;
            m_shapes.append(shape);
            rebuildPlots();
            showTemporaryNote(zh ? QStringLiteral("已标绘矩形：%1 m × %2 m")
                                      .arg(qRound(rect.width())).arg(qRound(rect.height()))
                                : QStringLiteral("Rectangle plotted: %1 m x %2 m")
                                      .arg(qRound(rect.width())).arg(qRound(rect.height())));
        }
        clearPending();
        rebuildPending();
        updateStatusText();
        break;
    }
    case ToolDis:
        addMeasurePoint(scenePos);
        break;
    case ToolArea:
        addAreaPoint(scenePos);
        break;
    case ToolAz:
        addAzPoint(scenePos);
        break;
    case ToolPlotCircle:
        addCirclePoint(scenePos);
        break;
    case ToolPlotPolygon:
        addPolygonPoint(scenePos);
        break;
    case ToolGhPick:
        addGhPoint(scenePos);
        break;
    default:
        break;
    }
}

void AR3Map::handleMapDoubleClick(const QPointF &scenePos)
{
    Q_UNUSED(scenePos);
    if ((m_tool == ToolDis) || (m_tool == ToolArea) || (m_tool == ToolPlotPolygon)) {
        finishTool(true);
        m_ignoreNextRelease = true;
    } else if (m_tool == ToolGhPick) {
        endGhPlanning();
        m_ignoreNextRelease = true;
    }
}

void AR3Map::updateContextPoint(const QPointF &scenePos)
{
    m_contextScenePos = scenePos;
    m_hasContextPoint = true;
}

// ============================================================================
// 右键菜单命令
// ============================================================================
void AR3Map::saveCurrentPointAsPosition()
{
    const bool zh = LanguageManager::instance().isChinese();
    QPointF point = m_contextScenePos;
    if (!m_hasContextPoint) {
        point = m_view->mapToScene(m_view->viewport()->rect().center());
    }
    const double north = -point.y();
    const double east = point.x();
    const int x = static_cast<int>(qRound(north));
    const int y = static_cast<int>(qRound(east));
    double b = 0.0;
    double l = 0.0;
    QString error;
    PzCoord::XYtoBL(north, east, &b, &l, &error);

    m_selectedPosition.valid = true;
    m_selectedPosition.x = x;
    m_selectedPosition.y = y;
    m_selectedPosition.h = 0;
    m_selectedPosition.b = b;
    m_selectedPosition.l = l;

    drawSelectedPoints();
    rebuildShootRings(false);
    showTemporaryNote(zh ? QStringLiteral("已选点为阵地：X=%1 Y=%2 B=%3 L=%4")
                              .arg(x).arg(y).arg(b, 0, 'f', 6).arg(l, 0, 'f', 6)
                        : QStringLiteral("Position saved: X=%1 Y=%2 B=%3 L=%4")
                              .arg(x).arg(y).arg(b, 0, 'f', 6).arg(l, 0, 'f', 6));
}

void AR3Map::saveCurrentPointAsTarget()
{
    const bool zh = LanguageManager::instance().isChinese();
    if (m_selectedTargets.size() >= 8) {
        // 原 OnRightSaveMB：Map_num >= 8 → “已经8个目标了”/“MB=8”
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("已经8个目标了") : QStringLiteral("MB=8"));
        return;
    }

    QPointF point = m_contextScenePos;
    if (!m_hasContextPoint) {
        point = m_view->mapToScene(m_view->viewport()->rect().center());
    }
    const double north = -point.y();
    const double east = point.x();
    SelectedPoint selected;
    selected.valid = true;
    selected.x = static_cast<int>(qRound(north));
    selected.y = static_cast<int>(qRound(east));
    selected.h = 0;
    QString error;
    PzCoord::XYtoBL(north, east, &selected.b, &selected.l, &error);
    m_selectedTargets.append(selected);

    drawSelectedPoints();
    showTemporaryNote(zh ? QStringLiteral("已选点为目标 %1：X=%2 Y=%3 B=%4 L=%5")
                              .arg(m_selectedTargets.size())
                              .arg(selected.x).arg(selected.y)
                              .arg(selected.b, 0, 'f', 6).arg(selected.l, 0, 'f', 6)
                        : QStringLiteral("Target %1 saved: X=%2 Y=%3 B=%4 L=%5")
                              .arg(m_selectedTargets.size())
                              .arg(selected.x).arg(selected.y)
                              .arg(selected.b, 0, 'f', 6).arg(selected.l, 0, 'f', 6));
}

void AR3Map::clearSelectedPoints()
{
    const bool zh = LanguageManager::instance().isChinese();
    m_selectedPosition = SelectedPoint();
    m_selectedTargets.clear();
    m_hasContextPoint = false;
    drawSelectedPoints();
    rebuildShootRings(false);
    showTemporaryNote(zh ? QStringLiteral("已清除右键选的阵地/目标点")
                         : QStringLiteral("Selected points cleared"));
    updateStatusText();
}

void AR3Map::saveTargetData()
{
    const bool zh = LanguageManager::instance().isChinese();
    const QString pathMain = pzDataFile(QStringLiteral("multiobjective.txt"));
    const QString pathMap = pzDataFile(QStringLiteral("multiobjective_map.txt"));
    const int zdX = m_selectedPosition.valid ? m_selectedPosition.x : 0;
    const int zdY = m_selectedPosition.valid ? m_selectedPosition.y : 0;
    const int zdH = m_selectedPosition.valid ? m_selectedPosition.h : 0;
    const double zdL = m_selectedPosition.valid ? m_selectedPosition.l : 0.0;
    const double zdB = m_selectedPosition.valid ? m_selectedPosition.b : 0.0;

    // 原 OnDisplaySaveData：multiobjective.txt（整数，给其它界面读）
    QFile mainFile(pathMain);
    if (!mainFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("无法写入 multiobjective.txt：\n%1").arg(pathMain)
                              : QStringLiteral("Cannot write multiobjective.txt:\n%1").arg(pathMain));
        return;
    }
    {
        QTextStream out(&mainFile);
        out << QStringLiteral("%1  %2  %3\n").arg(zdX).arg(zdY).arg(zdH);
        out << QStringLiteral("%1\n").arg(m_selectedTargets.size());
        for (const SelectedPoint &target : m_selectedTargets) {
            out << QStringLiteral("%1  %2  %3  %4\n")
                       .arg(target.x).arg(target.y).arg(target.h).arg(1);
        }
    }
    mainFile.close();

    // 原 OnDisplaySaveData：multiobjective_map.txt（带经纬度，%4.6lf 的格式）
    QFile mapFile(pathMap);
    if (!mapFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("无法写入 multiobjective_map.txt：\n%1").arg(pathMap)
                              : QStringLiteral("Cannot write multiobjective_map.txt:\n%1").arg(pathMap));
        return;
    }
    {
        QTextStream out(&mapFile);
        out << QStringLiteral("%1  %2  %3  %4\t%5\n")
                   .arg(zdX).arg(zdY).arg(zdH)
                   .arg(zdL, 0, 'f', 6).arg(zdB, 0, 'f', 6);
        out << QStringLiteral("%1\n").arg(m_selectedTargets.size());
        for (const SelectedPoint &target : m_selectedTargets) {
            out << QStringLiteral("%1  %2  %3  %4 %5\t%6\n")
                       .arg(target.x).arg(target.y).arg(target.h).arg(1)
                       .arg(target.l, 0, 'f', 6).arg(target.b, 0, 'f', 6);
        }
    }
    mapFile.close();

    showTemporaryNote(zh ? QStringLiteral("已保存目标数据：%1；%2").arg(pathMain, pathMap)
                         : QStringLiteral("Saved target data: %1; %2").arg(pathMain, pathMap));
    updateStatusText();
}

void AR3Map::viewTargetData()
{
    const bool zh = LanguageManager::instance().isChinese();
    const QString path = pzDataFile(QStringLiteral("multiobjective_map.txt"));
    QString text;
    QFile file(path);
    if (!file.exists()) {
        text = zh ? QStringLiteral("文件不存在：\n%1").arg(path)
                  : QStringLiteral("File not found:\n%1").arg(path);
    } else if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        text = zh ? QStringLiteral("无法读取文件：\n%1").arg(path)
                  : QStringLiteral("Cannot read file:\n%1").arg(path);
    } else {
        QTextStream in(&file);
        text = in.readAll();
        if (text.isEmpty()) {
            text = zh ? QStringLiteral("(文件为空)") : QStringLiteral("(empty file)");
        }
    }

    PzReadOnlyDialog dialog(this,
                            (zh ? QStringLiteral("查看数据 - %1")
                                : QStringLiteral("View Data - %1")).arg(QFileInfo(path).fileName()),
                            text);
    dialog.exec();
}

void AR3Map::showPlotRegionData()
{
    const bool zh = LanguageManager::instance().isChinese();
    QStringList lines;
    lines << (zh ? QStringLiteral("图上标绘 / 量算数据")
                 : QStringLiteral("Plot / measure data"));
    lines << QStringLiteral("------------------------------------------------------------");

    int index = 0;
    for (const PlotShape &shape : m_shapes) {
        ++index;
        if (shape.type == 0) {
            lines << (zh ? QStringLiteral("矩形 #%1：%2 m × %3 m，面积 %4")
                                .arg(index)
                                .arg(qRound(shape.rect.width()))
                                .arg(qRound(shape.rect.height()))
                                .arg(formatAreaText(shape.rect.width() * shape.rect.height()))
                          : QStringLiteral("Rectangle #%1: %2 m x %3 m, area %4")
                                .arg(index)
                                .arg(qRound(shape.rect.width()))
                                .arg(qRound(shape.rect.height()))
                                .arg(formatAreaText(shape.rect.width() * shape.rect.height())));
        } else if (shape.type == 1) {
            lines << (zh ? QStringLiteral("圆 #%1：半径 %2，面积 %3")
                                .arg(index)
                                .arg(formatDistanceText(shape.radius))
                                .arg(formatAreaText(kPiValue * shape.radius * shape.radius))
                          : QStringLiteral("Circle #%1: radius %2, area %3")
                                .arg(index)
                                .arg(formatDistanceText(shape.radius))
                                .arg(formatAreaText(kPiValue * shape.radius * shape.radius)));
        } else {
            lines << (zh ? QStringLiteral("多边形 #%1：%2 个顶点，面积 %3")
                                .arg(index)
                                .arg(shape.polygon.size())
                                .arg(formatAreaText(polygonAreaM2(shape.polygon)))
                          : QStringLiteral("Polygon #%1: %2 vertices, area %3")
                                .arg(index)
                                .arg(shape.polygon.size())
                                .arg(formatAreaText(polygonAreaM2(shape.polygon))));
        }
    }
    if (m_shapes.isEmpty()) {
        lines << (zh ? QStringLiteral("(没有标绘图形)") : QStringLiteral("(no plot shapes)"));
    }

    lines << QStringLiteral("");
    if (!m_disLines.isEmpty()) {
        qreal total = 0.0;
        for (const QVector<QPointF> &points : m_disLines) {
            for (int i = 1; i < points.size(); ++i) {
                total += distanceMeters(points.at(i - 1), points.at(i));
            }
        }
        lines << (zh ? QStringLiteral("测距：%1 条，总长 %2")
                            .arg(m_disLines.size()).arg(formatDistanceText(total))
                      : QStringLiteral("Distance: %1 lines, total %2")
                            .arg(m_disLines.size()).arg(formatDistanceText(total)));
    }
    if (!m_areaPolygons.isEmpty()) {
        qreal total = 0.0;
        for (const QVector<QPointF> &points : m_areaPolygons) {
            total += polygonAreaM2(points);
        }
        lines << (zh ? QStringLiteral("面积：%1 个多边形，合计 %2")
                            .arg(m_areaPolygons.size()).arg(formatAreaText(total))
                      : QStringLiteral("Area: %1 polygons, total %2")
                            .arg(m_areaPolygons.size()).arg(formatAreaText(total)));
    }
    if (!m_azLines.isEmpty()) {
        lines << (zh ? QStringLiteral("方位角：%1 条").arg(m_azLines.size())
                      : QStringLiteral("Azimuth: %1 lines").arg(m_azLines.size()));
    }
    if (!m_ghPoints.isEmpty()) {
        lines << (zh ? QStringLiteral("保障点路径：%1 个点").arg(m_ghPoints.size())
                      : QStringLiteral("Support route: %1 points").arg(m_ghPoints.size()));
    }

    PzReadOnlyDialog dialog(this,
                            zh ? QStringLiteral("区域数据") : QStringLiteral("Region Data"),
                            lines.join(QLatin1Char('\n')));
    dialog.exec();
}

// ============================================================================
// 量算结果清除 / 标绘删除
// ============================================================================
void AR3Map::clearMeasureResults()
{
    const bool zh = LanguageManager::instance().isChinese();
    m_disLines.clear();
    m_areaPolygons.clear();
    m_azLines.clear();
    if ((m_tool == ToolDis) || (m_tool == ToolArea) || (m_tool == ToolAz)) {
        setTool(ToolNone);
    }
    rebuildPlots();
    showTemporaryNote(zh ? QStringLiteral("已清除距离/面积/方位角结果")
                         : QStringLiteral("Distance/area/azimuth results cleared"));
    updateStatusText();
}

void AR3Map::clearPlots()
{
    const bool zh = LanguageManager::instance().isChinese();
    setTool(ToolNone);
    clearPending();
    m_disLines.clear();
    m_areaPolygons.clear();
    m_azLines.clear();
    m_shapes.clear();
    rebuildPlots();
    showTemporaryNote(zh ? QStringLiteral("已清除全部测距/面积/方位角/标绘图形")
                         : QStringLiteral("All measure and plot results cleared"));
    updateStatusText();
}

void AR3Map::deleteLastPlot()
{
    const bool zh = LanguageManager::instance().isChinese();
    if (m_shapes.isEmpty()) {
        showTemporaryNote(zh ? QStringLiteral("没有可删除的标绘图形")
                             : QStringLiteral("No plot shape to delete"));
        return;
    }
    const PlotShape shape = m_shapes.takeLast();
    QString typeZh;
    QString typeEn;
    if (shape.type == 0) {
        typeZh = QStringLiteral("矩形");
        typeEn = QStringLiteral("rectangle");
    } else if (shape.type == 1) {
        typeZh = QStringLiteral("圆");
        typeEn = QStringLiteral("circle");
    } else {
        typeZh = QStringLiteral("多边形");
        typeEn = QStringLiteral("polygon");
    }
    rebuildPlots();
    showTemporaryNote(zh ? QStringLiteral("已删除最后一个标绘：%1").arg(typeZh)
                         : QStringLiteral("Last plot deleted: %1").arg(typeEn));
    updateStatusText();
}

// ============================================================================
// 显示所有目标 / 全部显示
// ============================================================================
void AR3Map::showAllTargets()
{
    const bool zh = LanguageManager::instance().isChinese();
    if (!m_hasTargetRect) {
        PzMsg::information(this,
                           zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                           zh ? QStringLiteral("没有目标数据。") : QStringLiteral("No target data."));
        return;
    }
    setLayerVisible(LayerTargets, true);

    QRectF box = m_targetRect.normalized();
    const qreal minSpan = 100.0;
    if (box.width() < minSpan) {
        const qreal centerX = box.center().x();
        box.setLeft(centerX - minSpan / 2.0);
        box.setRight(centerX + minSpan / 2.0);
    }
    if (box.height() < minSpan) {
        const qreal centerY = box.center().y();
        box.setTop(centerY - minSpan / 2.0);
        box.setBottom(centerY + minSpan / 2.0);
    }
    const qreal margin = qMax(box.width(), box.height()) * 0.1;
    box.adjust(-margin, -margin, margin, margin);
    m_view->fitInView(box, Qt::KeepAspectRatio);
    showTemporaryNote(zh ? QStringLiteral("已把所有目标 fit 进视野（其它图层未改动）")
                         : QStringLiteral("Fitted all targets into the view (other layers untouched)"));
    updateGeoGrid();
    updateStatusText();
}

void AR3Map::showAll()
{
    // 原 OnDisplayAll 依次调用 OnDisplaymbAll / OnDisplayZd / OnDisplaySafeArea /
    // OnDisplayBzd / OnDisplayJzd / OnDisplayYxzd：重新显示全部类别并全图。
    for (int i = 0; i < LayerCount; ++i) {
        setLayerVisible(static_cast<Layer>(i), true);
    }
    m_transferRouteVisible = true;
    if (!m_actTransferRoute->isChecked()) {
        QSignalBlocker blocker(m_actTransferRoute);
        m_actTransferRoute->setChecked(true);
    }
    reload();
    const bool zh = LanguageManager::instance().isChinese();
    showTemporaryNote(zh ? QStringLiteral("已重新显示战场态势图")
                         : QStringLiteral("Situation display restored"));
}

void AR3Map::zoomIn()
{
    applyZoom(1.25);
}

void AR3Map::zoomOut()
{
    applyZoom(1.0 / 1.25);
}

void AR3Map::applyZoom(qreal factor)
{
    if ((m_view == nullptr) || (factor <= 0.0) || !std::isfinite(factor)) {
        return;
    }
    // 防止缩放到 double 精度失效（1e-6 px/m ~ 1000km/px，1e6 px/m ~ 1μm/px）。
    const qreal current = qAbs(m_view->transform().m11());
    if (current > 0.0) {
        const qreal target = current * factor;
        if ((target < 1.0e-6) || (target > 1.0e6)) {
            return;
        }
    }
    m_view->scale(factor, factor);
    requestGeoGridUpdate();
    updateStatusText();
}

void AR3Map::centerSelf()
{
    const int count = qMin(static_cast<int>(pzSys()->id_num.MY_POSITION_ID), ZHAN_NUM);
    if (count > 0) {
        m_view->centerOn(scenePoint(pzSys()->position[0].xyh));
        requestGeoGridUpdate();
        updateStatusText();
        return;
    }

    // 没有本炮位置时退回 GPS 坐标（原 InitSetting 用 WM_MAPGPSINFO 把 GPS 标到地图上）。
    const GpsStruct &gps = pzSysConfig()->GpsInfo;
    if ((gps.xx != 0) || (gps.yy != 0)) {
        m_view->centerOn(QPointF(static_cast<qreal>(gps.yy), -static_cast<qreal>(gps.xx)));
        requestGeoGridUpdate();
        updateStatusText();
        return;
    }

    const bool zh = LanguageManager::instance().isChinese();
    PzMsg::information(this,
                       zh ? QStringLiteral("提示") : QStringLiteral("NOTICE"),
                       zh ? QStringLiteral("没有本炮/本车位置数据，无法居中。")
                          : QStringLiteral("No own position data to center."));
}

void AR3Map::clearAll()
{
    // 只清本页的战术要素显示，不动共享内存：原 ID_DISPLAY_DelAll 删除的是 DTIS 图元，
    // 这里如果清共享数据，可能把刚收到的报文数据删掉。
    // 底图、标绘、已选点、射击圈、经纬网按各自按钮/菜单控制，这里都不动。
    if (m_groupPositions != nullptr) m_groupPositions->setVisible(false);
    if (m_groupTargets != nullptr) m_groupTargets->setVisible(false);
    if (m_groupSafeArea != nullptr) m_groupSafeArea->setVisible(false);
    if (m_groupBzd != nullptr) m_groupBzd->setVisible(false);
    if (m_groupJzd != nullptr) m_groupJzd->setVisible(false);
    if (m_groupPrePositions != nullptr) m_groupPrePositions->setVisible(false);
    if (m_groupZbd != nullptr) m_groupZbd->setVisible(false);
    if (m_groupRoutes != nullptr) m_groupRoutes->setVisible(false);

    m_records.clear();
    m_drawnItems = 0;
    m_contentRect = QRectF();
    m_hasContentRect = false;
    rebuildTable();

    if (m_placeholder != nullptr) {
        m_placeholder->setVisible(false);
    }

    if (m_baseMapItem != nullptr) {
        const QRectF baseRect = baseMapSceneRect();
        if (baseRect.isValid() && !baseRect.isEmpty()) {
            const qreal margin = qMax(baseRect.width(), baseRect.height()) * 0.05;
            const QRectF fit = baseRect.adjusted(-margin, -margin, margin, margin);
            m_scene->setSceneRect(fit);
            m_view->fitInView(fit, Qt::KeepAspectRatio);
            updateGeoGrid();
            updateStatusText();
            return;
        }
    }

    m_scene->setSceneRect(QRectF(-500.0, -350.0, 1000.0, 700.0));
    m_view->resetTransform();
    showNoData();
    m_view->centerOn(0.0, 0.0);
    updateGeoGrid();
    updateStatusText();
}

// ============================================================================
// 场景提示文字
// ============================================================================
void AR3Map::showNoData()
{
    const QString text = LanguageManager::instance().isChinese()
                             ? QStringLiteral("暂无数据")
                             : QStringLiteral("No data");
    if (m_placeholder == nullptr) {
        // PzTextItem 以自身中心为局部原点，又忽略视图变换，所以锚在场景原点时
        // 只要视图中心在原点，文字就正好显示在视图中央。
        m_placeholder = new PzTextItem(text, kNoDataColor, font(), 20);
        m_scene->addItem(m_placeholder);
    } else {
        static_cast<PzTextItem *>(m_placeholder)->setText(text);
    }
    m_placeholder->setPos(0.0, 0.0);
}

void AR3Map::clearSceneItems()
{
    if (m_scene != nullptr) {
        m_scene->clear();   // 会 delete 场景里所有图元
    }
    m_placeholder = nullptr;
    m_baseMapItem = nullptr;
    m_groupPositions = nullptr;
    m_groupTargets = nullptr;
    m_groupSafeArea = nullptr;
    m_groupBzd = nullptr;
    m_groupJzd = nullptr;
    m_groupPrePositions = nullptr;
    m_groupZbd = nullptr;
    m_groupRoutes = nullptr;
    m_groupSelected = nullptr;
    m_groupPlots = nullptr;
    m_groupGh = nullptr;
    m_groupShoot = nullptr;
    m_groupGrid = nullptr;
    m_groupPending = nullptr;
    m_rubberLine = nullptr;
    m_rubberClose = nullptr;
    m_rubberRect = nullptr;
    m_rubberCircle = nullptr;
    m_rubberLabel = nullptr;
}

// ============================================================================
// 事件
// ============================================================================
void AR3Map::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);

    // 作为 PageHost 的页面使用时，页面本身不会随主窗口 resize；
    // 每次显示时铺满 PageHost（原地图窗口就是 1024×768 全屏铺开）。
    if (QWidget *host = parentWidget()) {
        if ((host->width() > 0) && (host->height() > 0) && (size() != host->size())) {
            resize(host->size());
        }
    }

    // 页面真正显示之后才允许加载底图（懒加载，只加载一次；构造函数里 reload() 会跳过）
    m_baseMapAllowed = true;
    ensureBaseMap();

    // 每次显示都重新读共享数据（MainWindow 收到报文也会调 reload()）。
    reload();

    // showEvent 里布局/尺寸可能还没最终生效，下一轮事件循环再全显一次。
    QTimer::singleShot(0, this, [this]() {
        if (m_drawnItems > 0) {
            fitContent();
        } else if (m_baseMapItem != nullptr) {
            fitToBaseMap();
        }
        requestGeoGridUpdate();
    });
}


namespace {
// 这些图层组不走 6 类战术要素的 Layer 枚举，单独建/清，避免污染 layerGroup() 的数组索引。
QGraphicsItemGroup *ensureAuxGroup(QGraphicsScene *scene, QGraphicsItemGroup *&group, qreal zValue)
{
    if (scene == nullptr) {
        return nullptr;
    }
    if (group == nullptr) {
        group = scene->createItemGroup(QList<QGraphicsItem *>());
        group->setZValue(zValue);
        group->setData(0, QStringLiteral("aux"));
    }
    return group;
}
} // namespace

bool AR3Map::eventFilter(QObject *watched, QEvent *event)
{
    if ((m_view == nullptr) || (watched != m_view->viewport())) {
        return QDialog::eventFilter(watched, event);
    }

    switch (event->type()) {
    case QEvent::Enter:
        m_mouseInView = true;
        updateStatusText();
        break;
    case QEvent::Leave:
        m_mouseInView = false;
        updateStatusText();
        break;
    case QEvent::Resize:
        requestGeoGridUpdate();
        break;
    case QEvent::MouseMove: {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        m_mouseInView = true;
        m_lastViewPos = mouseEvent->pos();
        m_lastScenePos = m_view->mapToScene(m_lastViewPos);
        if ((m_tool != ToolNone) && !m_pendingPoints.isEmpty()) {
            updateRubber(m_lastScenePos);
        }
        updateStatusText();
        break;
    }
    case QEvent::MouseButtonPress: {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        m_lastViewPos = mouseEvent->pos();
        m_lastScenePos = m_view->mapToScene(m_lastViewPos);
        if (mouseEvent->button() == Qt::RightButton) {
            handleMapPress(m_lastScenePos, Qt::RightButton);
            return true;
        }
        if (mouseEvent->button() == Qt::LeftButton) {
            handleMapPress(m_lastScenePos, Qt::LeftButton);
            if (m_tool != ToolNone) {
                return true;   // 绘图/量算工具激活时不交给 ScrollHandDrag
            }
        }
        break;
    }
    case QEvent::MouseButtonRelease: {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        m_lastViewPos = mouseEvent->pos();
        m_lastScenePos = m_view->mapToScene(m_lastViewPos);
        if (mouseEvent->button() == Qt::RightButton) {
            return true;
        }
        if (mouseEvent->button() == Qt::LeftButton) {
            if (m_ignoreNextRelease) {
                m_ignoreNextRelease = false;
                return true;
            }
            if (m_tool != ToolNone) {
                handleMapRelease(m_lastScenePos, Qt::LeftButton);
                return true;
            }
            updateContextPoint(m_lastScenePos);
        }
        break;
    }
    case QEvent::MouseButtonDblClick: {
        QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            m_lastViewPos = mouseEvent->pos();
            m_lastScenePos = m_view->mapToScene(m_lastViewPos);
            handleMapDoubleClick(m_lastScenePos);
            return true;
        }
        break;
    }
    case QEvent::Wheel: {
        QWheelEvent *wheelEvent = static_cast<QWheelEvent *>(event);
        const int delta = wheelEvent->angleDelta().y();
        if (delta != 0) {
            // 原 OnMouseWheelDtisxMapscenewidget1：按滚轮格数缩放
            const qreal factor = std::pow(1.2, static_cast<qreal>(delta) / 120.0);
            applyZoom(factor);
        }
        return true;   // 滚轮事件自己处理，不让 QGraphicsView 再处理一遍
    }
    default:
        break;
    }

    return QDialog::eventFilter(watched, event);
}

// ============================================================================
// 以下为底图 / 经纬网 / 射击圈 / 保障点路径 / 提示 等辅助实现。
//
// 原程序这些功能都交给 DTIS 控件（loadWks / setGeoGridVisible / createEllipse /
// plotDoc().createLineString 等）；Qt 版改成自己在场景里画，数据来源与几何参数
// 与原程序保持一致（见每个函数注释里的原函数名与参数）。
// ============================================================================


// 原程序用 FindWindow("StatusDlg")+SendMessage(WM_STATUS) 把提示送到主提示栏；
// Qt 版写本页状态栏，10 秒后自动恢复（m_noteTimer 在构造函数里接好）。
void AR3Map::showTemporaryNote(const QString &text)
{
    if (text.isEmpty()) {
        return;
    }
    m_tempNote = text;
    if (m_statusLabel != nullptr) {
        m_statusLabel->setToolTip(text);
    }
    if (m_noteTimer != nullptr) {
        m_noteTimer->start(10000);
    }
    updateStatusText();
}

// 原 AR3Map.cpp：m_pMapSceneWidget->...wksMgr().loadWks(my_map_set.map_path)
QString AR3Map::baseMapPath() const
{
    if (!m_baseMapPath.isEmpty()) {
        return m_baseMapPath;
    }
    // 原路径来自 Conf/Language.ini 的 Map_path=BFBQ\Rwanda\Rwanda_StdVec.wks，
    // Qt 版已把该工作空间与裁剪后的 SpatiaLite 库放到 data/map/ 下。
    return pzDataFile(QStringLiteral("map/Rwanda_StdVec.wks"));
}

void AR3Map::setBaseMap(const QString &path)
{
    m_baseMapPath = path;
    m_baseMapZoneTried = false;
    ensureBaseMap(true);
}

void AR3Map::setBaseMapVisible(bool visible)
{
    m_baseMapVisible = visible;
    if (m_baseMapItem != nullptr) {
        m_baseMapItem->setVisible(visible);
    }
    if (m_actBaseMap != nullptr && m_actBaseMap->isChecked() != visible) {
        const QSignalBlocker blocker(m_actBaseMap);
        m_actBaseMap->setChecked(visible);
    }
    if (visible) {
        ensureBaseMap();
    }
    updateStatusText();
}

void AR3Map::toggleBaseMap(bool visible)
{
    setBaseMapVisible(visible);
}

// 底图懒加载：只在页面第一次显示（showEvent）时加载一次，失败也不再重试。
void AR3Map::ensureBaseMap(bool force)
{
    if (m_baseMapFailed && !force) {
        return;
    }
    if ((m_baseMap != nullptr) && !force) {
        return;
    }

    if (m_baseMap == nullptr) {
        m_baseMap = new PzBaseMap(this);
        connect(m_baseMap, &PzBaseMap::statusMessage, this, [this](const QString &text) {
            if (m_statusLabel != nullptr) {
                m_statusLabel->setToolTip(text);
            }
        });
        // 用户在底图加载前就改过“标注”下拉框时，把当前倍率带上
        if (m_labelSizeCombo != nullptr) {
            m_baseMap->setLabelSizeFactor(m_labelSizeCombo->currentData().toDouble());
        }
    }

    const QString path = baseMapPath();
    QString error;
    if (!m_baseMap->load(path, &error)) {
        m_baseMapFailed = true;
        showTemporaryNote(LanguageManager::instance().isChinese()
                              ? QStringLiteral("底图加载失败：%1").arg(error)
                              : QStringLiteral("Base map failed: %1").arg(error));
        return;
    }
    m_baseMapFailed = false;

    syncBaseMapZone();
    attachBaseMapItem();

    const PzBaseMap::Stats stats = m_baseMap->stats();
    showTemporaryNote(LanguageManager::instance().isChinese()
                          ? QStringLiteral("底图 %1 层可用，加载 %2 ms，几何索引 %3 要素")
                                .arg(stats.layersUsable).arg(stats.loadMs).arg(stats.featuresIndexed)
                          : QStringLiteral("Base map: %1 layers, %2 ms, %3 features")
                                .arg(stats.layersUsable).arg(stats.loadMs).arg(stats.featuresIndexed));
}

void AR3Map::attachBaseMapItem()
{
    if ((m_baseMap == nullptr) || (m_scene == nullptr)) {
        return;
    }
    if (m_baseMapItem == nullptr) {
        m_baseMapItem = new PzBaseMapItem(m_baseMap);
        // 底图放在最底层：zValue 远小于战术要素（战术要素默认 0 以上）
        m_baseMapItem->setZValue(-1.0e6);
        m_baseMapItem->setAcceptedMouseButtons(Qt::NoButton);
        m_scene->addItem(m_baseMapItem);
    }
    m_baseMapItem->setExtent(m_baseMap->sceneExtent());
    m_baseMapItem->setVisible(m_baseMapVisible);
}

QRectF AR3Map::baseMapSceneRect() const
{
    if ((m_baseMap == nullptr) || m_baseMapFailed) {
        return QRectF();
    }
    return m_baseMap->sceneExtent();
}

void AR3Map::fitToBaseMap()
{
    const QRectF rect = (m_baseMap != nullptr) ? m_baseMap->homeSceneExtent() : QRectF();
    if (!rect.isEmpty()) {
        fitRect();
        m_view->fitInView(rect, Qt::KeepAspectRatio);
        requestGeoGridUpdate();
    }
}

// 参考带号：原程序把带号编在东向坐标 Y 里（Y = 带号*1e6 + 东向）。
// 战术要素只可能来自一个带，取第一个有效阵地的带号作为整幅底图的参考带。
int AR3Map::tacticalZone() const
{
    const int count = qBound(0, static_cast<int>(pzSys()->id_num.MY_POSITION_ID), ZHAN_NUM);
    for (int i = 0; i < count; ++i) {
        const double east = pzSys()->position[i].xyh.y;
        const int zone = static_cast<int>(east / 1000000.0);
        if (zone > 0 && zone < 60) {
            return zone;
        }
    }
    return 0;
}

void AR3Map::syncBaseMapZone()
{
    if ((m_baseMap == nullptr) || m_baseMapFailed) {
        return;
    }
    int zone = tacticalZone();
    if (zone == 0 && !m_baseMapZoneTried) {
        // 没有战术数据时，用底图自身范围推一个最合适的带号
        zone = m_baseMap->bestReferenceZone(m_baseMap->homeSceneExtent());
        m_baseMapZoneTried = true;
    }
    if (zone <= 0) {
        zone = 36;   // 卢旺达主体在东经 30° 附近，落在 36 带
    }
    if (zone != m_baseMapZone) {
        m_baseMapZone = zone;
        m_baseMap->setReferenceZone(zone);
        if (m_baseMapItem != nullptr) {
            m_baseMap->clearCaches();
        }
    }
}

// 原 OnDisplayGHData（第 2651 行）：把采到的点按 "%d\n" + "%.6lf  %.6lf\n"（经度、纬度）写文件
void AR3Map::writeGhDataFile()
{
    const QString path = pzDataFile(QStringLiteral("Map_GH_Data.txt"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        showTemporaryNote(LanguageManager::instance().isChinese()
                              ? QStringLiteral("Map_GH_Data.txt 写入失败")
                              : QStringLiteral("Cannot write Map_GH_Data.txt"));
        return;
    }
    QTextStream out(&file);
    out << m_ghPoints.size() << "\n";
    for (const QPointF &pt : m_ghPoints) {
        double b = 0.0;
        double l = 0.0;
        QString error;
        // 场景坐标 (x=东向, y=-北向) -> UTM(north, east) -> 经纬度
        if (!PzCoord::XYtoBL(-pt.y(), pt.x(), &b, &l, &error)) {
            b = 0.0;
            l = 0.0;
        }
        out << QString::asprintf("%.6lf  %.6lf\n", l, b);
    }
    out.flush();
    file.close();

    showTemporaryNote(LanguageManager::instance().isChinese()
                          ? QStringLiteral("已写 Map_GH_Data.txt（%1 点）").arg(m_ghPoints.size())
                          : QStringLiteral("Map_GH_Data.txt written (%1 pts)").arg(m_ghPoints.size()));
    if (!externalOpenDisabled()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
}

void AR3Map::startGhPlanning()
{
    clearGhPlanning();
    m_ghActive = true;
    m_ghRouteVisible = true;
    setTool(ToolGhPick);
}

void AR3Map::endGhPlanning()
{
    m_ghActive = false;
    rebuildGhRoute();
    showTemporaryNote(LanguageManager::instance().isChinese()
                          ? QStringLiteral("保障点路径规划结束：%1 点").arg(m_ghPoints.size())
                          : QStringLiteral("Route planning finished: %1 pts").arg(m_ghPoints.size()));
    setTool(ToolNone);
}

void AR3Map::clearGhPlanning()
{
    m_ghPoints.clear();
    m_ghActive = false;
    if (m_groupGh != nullptr) {
        clearGroup(m_groupGh);
    }
    rebuildGhRoute();
    updateStatusText();
}

// 原 OnDisplayGhE：真正的寻路代码在原件里是注释掉的，只把采到的点连成折线
void AR3Map::rebuildGhRoute()
{
    if (m_scene == nullptr) {
        return;
    }
    static const qreal kGhZ = 70.0;
    if (ensureAuxGroup(m_scene, m_groupGh, kGhZ) == nullptr) {
        return;
    }
    m_groupGh->setVisible(m_ghRouteVisible && !m_ghPoints.isEmpty());
    // 清掉旧折线（点标记由 addGhPointMarker 加）
    for (QGraphicsItem *item : m_groupGh->childItems()) {
        if (item->data(1).toInt() == 1) {   // data(1)==1 标记为折线
            m_scene->removeItem(item);
            delete item;
        }
    }
    if (m_ghPoints.size() >= 2) {
        QPolygonF poly;
        for (const QPointF &pt : m_ghPoints) {
            poly << pt;
        }
        QPen pen(QColor(255, 170, 0), 0.0);
        pen.setStyle(Qt::DashDotLine);
        pen.setCosmetic(true);
        QGraphicsPolygonItem *line = m_scene->addPolygon(poly, pen);
        line->setData(1, 1);
        line->setZValue(kGhZ - 1);
        m_groupGh->addToGroup(line);
    }
    for (int i = 0; i < m_ghPoints.size(); ++i) {
        addGhPointMarker(m_groupGh, m_ghPoints.at(i), i + 1);
    }
}

void AR3Map::addGhPointMarker(QGraphicsItemGroup *group, const QPointF &pos, int index)
{
    if ((group == nullptr) || (m_scene == nullptr)) {
        return;
    }
    QGraphicsEllipseItem *dot = m_scene->addEllipse(-6.0, -6.0, 12.0, 12.0,
                                                    QPen(QColor(255, 170, 0), 1.0),
                                                    QBrush(QColor(255, 170, 0, 120)));
    dot->setPos(pos);
    dot->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
    dot->setToolTip(QStringLiteral("GH%1").arg(index));
    group->addToGroup(dot);

    QGraphicsSimpleTextItem *text = m_scene->addSimpleText(QString::number(index));
    text->setBrush(QColor(255, 200, 60));
    text->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
    text->setPos(pos + QPointF(8.0, -8.0));
    group->addToGroup(text);
}

// 原 OnDisplayNetLine（第 2222 行）：setGeoGridVisible(Grid_flag) 的开关
void AR3Map::toggleNetLine(bool on)
{
    m_netLineVisible = on;
    if (on) {
        updateGeoGrid();
    } else if (m_groupGrid != nullptr) {
        clearGroup(m_groupGrid);
    }
    updateStatusText();
}

void AR3Map::requestGeoGridUpdate()
{
    if (m_gridTimer != nullptr) {
        m_gridTimer->start();
    } else {
        updateGeoGrid();
    }
}

qreal AR3Map::pickGridStepDeg(qreal spanDeg) const
{
    // 目标：视野内 4~8 条线，避免太密或太疏
    static const qreal steps[] = { 10.0, 5.0, 2.0, 1.0, 0.5, 0.25, 0.1, 0.05, 0.02, 0.01, 0.005 };
    for (qreal step : steps) {
        if (spanDeg / step >= 3.0) {
            return step;
        }
    }
    return 0.002;
}

QString AR3Map::gridLabel(double degrees, bool latitude, qreal step) const
{
    Q_UNUSED(step);
    const double absValue = qAbs(degrees);
    const int deg = static_cast<int>(absValue);
    const int minutes = static_cast<int>((absValue - deg) * 60.0 + 0.5);
    const QChar hemi = latitude ? (degrees >= 0 ? QLatin1Char('N') : QLatin1Char('S'))
                                : (degrees >= 0 ? QLatin1Char('E') : QLatin1Char('W'));
    return QStringLiteral("%1\u00b0%2\u2032%3").arg(deg).arg(minutes, 2, 10, QLatin1Char('0')).arg(hemi);
}

// 画经纬网：视野经纬度范围按步长取整，逐条画线并标注度数
void AR3Map::updateGeoGrid()
{
    if (m_scene == nullptr) {
        return;
    }
    if (ensureAuxGroup(m_scene, m_groupGrid, 40.0) == nullptr) {
        return;
    }
    clearGroup(m_groupGrid);
    if (!m_netLineVisible) {
        return;
    }

    const QRectF visible = visibleSceneRect();
    if (visible.isEmpty()) {
        return;
    }

    // 场景 -> 经纬度（左/右/上/下四个角）
    auto toBL = [](const QPointF &scene, double *b, double *l) {
        QString error;
        return PzCoord::XYtoBL(-scene.y(), scene.x(), b, l, &error);
    };
    double b1 = 0.0, l1 = 0.0, b2 = 0.0, l2 = 0.0;
    if (!toBL(visible.topLeft(), &b1, &l1) || !toBL(visible.bottomRight(), &b2, &l2)) {
        return;
    }
    if (qAbs(b1) > 90.0 || qAbs(b2) > 90.0 || qAbs(l1) > 360.0 || qAbs(l2) > 360.0) {
        return;   // 投影失败（带号不对）时不画，避免画出乱线
    }

    const double minLat = qMin(b1, b2);
    const double maxLat = qMax(b1, b2);
    const double minLon = qMin(l1, l2);
    const double maxLon = qMax(l1, l2);
    const qreal step = pickGridStepDeg(qMax(maxLat - minLat, maxLon - minLon));
    if (step <= 0.0) {
        return;
    }

    QPen pen(QColor(120, 170, 220, 110), 0.0);
    pen.setCosmetic(true);

    auto sceneOf = [this](double lon, double lat) -> QPointF {
        if (m_baseMap != nullptr) {
            return m_baseMap->scenePointFromLonLat(lon, lat);
        }
        return QPointF();
    };

    // 经线
    const double lonStart = std::ceil(minLon / step) * step;
    for (double lon = lonStart; lon <= maxLon; lon += step) {
        QPolygonF poly;
        const int samples = 12;
        for (int i = 0; i <= samples; ++i) {
            const double lat = minLat + (maxLat - minLat) * i / samples;
            const QPointF pt = sceneOf(lon, lat);
            if (!pt.isNull()) {
                poly << pt;
            }
        }
        if (poly.size() >= 2) {
            QGraphicsPolygonItem *line = m_scene->addPolygon(poly, pen);
            line->setZValue(40);
            m_groupGrid->addToGroup(line);

            QGraphicsSimpleTextItem *label = m_scene->addSimpleText(gridLabel(lon, false, step));
            label->setBrush(QColor(150, 190, 230));
            label->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
            label->setPos(poly.first());
            m_groupGrid->addToGroup(label);
        }
    }
    // 纬线
    const double latStart = std::ceil(minLat / step) * step;
    for (double lat = latStart; lat <= maxLat; lat += step) {
        QPolygonF poly;
        const int samples = 12;
        for (int i = 0; i <= samples; ++i) {
            const double lon = minLon + (maxLon - minLon) * i / samples;
            const QPointF pt = sceneOf(lon, lat);
            if (!pt.isNull()) {
                poly << pt;
            }
        }
        if (poly.size() >= 2) {
            QGraphicsPolygonItem *line = m_scene->addPolygon(poly, pen);
            line->setZValue(40);
            m_groupGrid->addToGroup(line);

            QGraphicsSimpleTextItem *label = m_scene->addSimpleText(gridLabel(lat, true, step));
            label->setBrush(QColor(150, 190, 230));
            label->setFlag(QGraphicsItem::ItemIgnoresTransformations, true);
            label->setPos(poly.first());
            m_groupGrid->addToGroup(label);
        }
    }
}

// 原 OnDisplayShoot（第 2243 行）：以发射阵地为中心画 310 km / 130 km 两个椭圆
void AR3Map::toggleShoot(bool on)
{
    m_shootVisible = on;
    rebuildShootRings(true);
    updateStatusText();
}

QPointF AR3Map::shootRingCenter(bool *fromOwnPosition) const
{
    // 原程序用的是 map_zd_L / map_zd_B（发射阵地经纬度）
    const int count = qBound(0, static_cast<int>(pzSys()->id_num.MY_POSITION_ID), ZHAN_NUM);
    if (count > 0) {
        const XYH_COOR &pos = pzSys()->position[0].xyh;
        if (fromOwnPosition != nullptr) {
            *fromOwnPosition = true;
        }
        return QPointF(pos.y, -static_cast<qreal>(pos.x));
    }
    if (fromOwnPosition != nullptr) {
        *fromOwnPosition = false;
    }
    return m_view != nullptr ? m_view->mapToScene(m_view->viewport()->rect().center()) : QPointF();
}

void AR3Map::rebuildShootRings(bool announce)
{
    if (m_scene == nullptr) {
        return;
    }
    if (ensureAuxGroup(m_scene, m_groupShoot, 30.0) == nullptr) {
        return;
    }
    clearGroup(m_groupShoot);
    if (!m_shootVisible) {
        return;
    }

    bool fromOwn = false;
    const QPointF center = shootRingCenter(&fromOwn);
    m_shootCenter = center;
    m_shootCenterFromOwn = fromOwn;

    // 半径与原程序完全一致：310000 / 130000 米
    struct Ring { qreal radius; QColor pen; QColor fill; };
    const Ring rings[] = {
        { 310000.0, QColor(255, 60, 60), QColor(255, 255, 0, 40) },
        { 130000.0, QColor(255, 255, 255), QColor(255, 255, 255, 30) },
    };
    for (const Ring &ring : rings) {
        QPen pen(ring.pen, 0.0);
        pen.setCosmetic(true);
        pen.setWidth(2);
        QGraphicsEllipseItem *ellipse = m_scene->addEllipse(
            center.x() - ring.radius, center.y() - ring.radius,
            ring.radius * 2.0, ring.radius * 2.0, pen, QBrush(ring.fill));
        ellipse->setZValue(30);
        m_groupShoot->addToGroup(ellipse);
    }

    if (announce) {
        showTemporaryNote(LanguageManager::instance().isChinese()
                              ? QStringLiteral("射击圈：%1（半径 310 km / 130 km）")
                                    .arg(fromOwn ? QStringLiteral("以发射阵地为中心")
                                                 : QStringLiteral("以视野中心为中心"))
                              : QStringLiteral("Range rings: 310 km / 130 km"));
    }
}

// 原 OnDisplayG（第 2051 行）：直接 WinExec("EGM2008.exe")
void AR3Map::openElevationCalculator()
{
    const QString exe = pzDataFile(QStringLiteral("EGM2008.exe"));
    if (!QFileInfo::exists(exe)) {
        showTemporaryNote(LanguageManager::instance().isChinese()
                              ? QStringLiteral("找不到 EGM2008.exe（外部高程计算程序）")
                              : QStringLiteral("EGM2008.exe not found"));
        return;
    }
    if (externalOpenDisabled()) {
        return;
    }
    if (!QProcess::startDetached(exe, QStringList())) {
        showTemporaryNote(QStringLiteral("EGM2008.exe 启动失败"));
    }
}

// 图层对话框：列出 wks 的 257 层，可逐层开关（原程序靠 DTIS 图层面板）
void AR3Map::showLayerDialog()
{
    if ((m_baseMap == nullptr) || m_baseMapFailed) {
        showTemporaryNote(LanguageManager::instance().isChinese()
                              ? QStringLiteral("底图未加载，无法显示图层")
                              : QStringLiteral("Base map not loaded"));
        return;
    }
    const bool zh = LanguageManager::instance().isChinese();
    QDialog dialog(this);
    dialog.setWindowTitle(zh ? QStringLiteral("图层") : QStringLiteral("Layers"));
    dialog.resize(460, 560);

    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QListWidget *list = new QListWidget(&dialog);
    const int count = m_baseMap->layerCount();
    for (int i = 0; i < count; ++i) {
        const PzMapLayer *layer = m_baseMap->layer(i);
        if (layer == nullptr) {
            continue;
        }
        QListWidgetItem *item = new QListWidgetItem(layer->name, list);
        item->setData(Qt::UserRole, i);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(m_baseMap->isLayerEnabled(i) ? Qt::Checked : Qt::Unchecked);
    }
    layout->addWidget(list, 1);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QPushButton *allButton = buttons->addButton(zh ? QStringLiteral("全选") : QStringLiteral("All"),
                                                QDialogButtonBox::ActionRole);
    QPushButton *noneButton = buttons->addButton(zh ? QStringLiteral("全不选") : QStringLiteral("None"),
                                                 QDialogButtonBox::ActionRole);
    const auto setAllChecked = [list](bool checked) {
        for (int i = 0; i < list->count(); ++i) {
            list->item(i)->setCheckState(checked ? Qt::Checked : Qt::Unchecked);
        }
    };
    connect(allButton, &QPushButton::clicked, this, [setAllChecked]() { setAllChecked(true); });
    connect(noneButton, &QPushButton::clicked, this, [setAllChecked]() { setAllChecked(false); });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);

    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem *item = list->item(i);
        m_baseMap->setLayerEnabled(item->data(Qt::UserRole).toInt(),
                                   item->checkState() == Qt::Checked);
    }
    m_baseMap->clearCaches();
    if (m_baseMapItem != nullptr) {
        m_baseMapItem->update();
    }
}
