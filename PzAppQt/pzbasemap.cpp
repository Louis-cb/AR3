// pzbasemap.cpp —— 原生 Qt 版矢量底图（.wks 工作空间 + SpatiaLite 几何）
//
// ============================================================================
// 一、几何 BLOB 字节布局（用 Rwanda.sqlite 全部 199,945 个几何实测确认）
// ============================================================================
// 库里 83 个图层表、约 20 万要素，全部是 SpatiaLite 的 **BLOB-Geometry**（非 WKB、
// 非压缩格式）。头部 38 字节就是 SQLite 里的空间元数据，几何体从第 39 字节开始：
//
//   偏移  长度  内容
//   ----  ----  --------------------------------------------------------------
//   0     1     0x00 = 小端（0x01 = 大端；本库全部 0x00）
//   1     1     0x01 = 头部带 MBR（0x00 = 不带，此时几何体从偏移 6 开始）
//   2     4     SRID，uint32 小端（本库全部 4326）
//   6     32    MBR：4 个 double 小端 = minx, miny, maxx, maxy（经纬度）
//   38    1     0x7C（MBR 结束标记；本库 199,945/199,945 全部正确）
//   39    4     几何**集合**类型，uint32 小端：
//                4 = MultiPoint，5 = MultiLineString，6 = MultiPolygon
//                +1000 表示带 Z（如 1004 = MultiPointZ；本库只有 B_AirPorts 的 14 行）
//   43    4     子几何个数 n（本库绝大多数为 1，多部件要素 2~139）
//   47    1     每个子几何前的 class 字节（本库 199,945 个几何一律 0x69 = 105，
//                是 SpatiaLite 内部结构的类型/标志字节，按原值容错、不参与解析）
//   48    4     子几何类型，uint32 小端：1=Point，2=LineString，3=Polygon（+1000 = Z）
//   52    ...   子几何数据：
//                  Point     : dim 个 double（x=经度, y=纬度[, z]）
//                  LineString: uint32 点数 npts，然后 npts*dim 个 double
//                  Polygon   : uint32 环数 nrings，每环 uint32 点数 npts + npts*dim 个 double
//   末尾  1     0xFE 结束标记
//
// 以 B_location（一个点，SRID 4326，BLOB 共 69 字节）为例：
//   00 01 e6100000 | 79 3bc269c1eb3c40 0d6bcfd14f0d07c0 | 7c
//   | 04000000 | 01000000 | 69 | 01000000 | 793bc269c1eb3c40 0d6bcfd14f0d07c0 | fe
//   头部(39B)     类型=4    子数=1 cls  子类型=1  经度 28.9209   纬度 -2.8815   结束
//   校验：39 + 4 + 4 + 1 + 4 + 16 + 1 = 69 = 实际长度 ✓
//        坐标正好等于该行 MBR 的 (minx, miny) ✓
//
// Frontiere（1650 个点的边界线，26461 字节）：
//   06 000000 | 01 000000 | 69 | 03 000000 | 01000000(1 环) | 72060000(1650 点) ...
//   39 + 13 + 4 + 4 + 1650*16 + 1 = 26461 ✓
//
// 结论：**既不是标准 WKB，也不是压缩格式**。`69` 是每个子几何固定的 class 字节，
// 真正决定形状的是它后面的 u32 子类型。整库 199,945 个几何用上面的布局 100% 解析
// 成功（结束标记 0xFE 位置、BLOB 长度、坐标落在 MBR 内三项全部吻合）。
//
// 解析器仍保留三层容错（按顺序试探，任何一个成功就停，全部失败只跳过该要素）：
//   A. 上面这套 SpatiaLite BLOB 内部格式 —— 真实数据全部走这条；
//   B. SpatiaLite BLOB 头 + 偏移 39 起的**标准 WKB**（含字节序字节）；
//   C. 整块就是**裸 WKB**（偏移 0 或偏移 6 起）。
//   另外识别压缩格式的类型标志（0xE0 高位），识别到直接放弃并计数，绝不越界读；
//   真实库里 0 例（若将来遇到压缩库，只会“少画该要素”，不会崩）。
//
// ============================================================================
// 二、坐标关系
// ============================================================================
// 底图经纬度 → 场景坐标（x = 东向含带号，y = -北向）。投影公式逐字复制
// pzutil.cpp 的 PzCoord::BLtoXY()，只把“按经度自动取带号”改成“用指定带号”，
// 因为卢旺达横跨 35/36 带，逐点取带号会让东向在 30°E 处跳 1e6 米，底图会被撕开。
// 独立测试程序里逐点比对本实现与 PzCoord::BLtoXY：带号相同时最大差 0.0 m。
//
// 已知偏差（同时写在 pzbasemap.h 文件头）：
//   1) 战术要素若混用两个带号，底图只能与其中一个对齐（相差 1e6 米）；
//   2) BLtoXY 在南半球给北向 +10000000，赤道处有 1e7 米跳变，所以投影网格按南北
//      半球各建一张；几何投影后若相邻点跳变 > 500 km，会断开成新子路径，
//      避免跨赤道/跨带的数据被拉成一条横穿全图的直线。
//
// ============================================================================
// 三、性能（独立测试程序 %TEMP%\pzmap2_test 实测，见最终回复）
// ============================================================================
//   * 全库 199,945 个几何 / 1114 万顶点 / 180.9 MB：逐条解析 312 ms，0 失败；
//   * load()（3.2 MB wks + 257 层元数据 + 粗图层 MBR 扫描 + 投影网格）：约 160 ms；
//   * 首屏（卢旺达全境，1:654 万）：56 ms，解析 823 要素 / 17 万顶点，缓存 1.5 MB；
//     同一视野第二帧（缓存命中）33 ms；
//   * 放大到 1:10 万（基加利）：首帧 656 ms（视口内 2557 要素 / 23 万顶点，缓存 5.5 MB），
//     之后平移/缩放只用缓存；
//   * 进程峰值工作集 70 MB（含 Qt 本身）。
//   如果全量解析成 QPainterPath：1114 万顶点、每元素约 24 字节 ≈ 270 MB 以上，
//   而且首屏要几百毫秒，所以按视口裁剪 + 每层路径缓存是必需的。
//
// 数据质量的坑（已处理，都在下面对应位置有注释）：
//   * 6 张等高线表（Contours_* / DRC_Contours*）在裁剪数据库时被删掉了 → 图层跳过并提示；
//   * Frontiere 表把经纬度写反了（MBR 是 7.5~11.6 / 30.2~37.3），
//     所以默认视野用 2%~98% 分位数取主体范围，避免被个别脏数据拉飞；
//   * DRC_Bac / DRC_Gare 的坐标是米制却标成 EPSG:4326，按经纬度范围检查后跳过；
//   * 赤道两侧的数据在 BLtoXY 下相差 1e7 米，包围盒/网格都按半球分开处理。
// ============================================================================

#include "pzbasemap.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QScreen>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStyleOptionGraphicsItem>
#include <QTransform>
#include <QVariant>
#include <QWidget>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

// ---------------------------------------------------------------- 常量
const double kPi = 3.1415926;            // 与 pzutil.cpp 的 PzCoord::PI 一致（不能改成 M_PI）
const double kUtmK0 = 0.9996;
const double kUtmFalseEasting = 500000.0;
const double kWgsA = 6378137.0;
const double kWgsF = 1.0 / 298.257223563;

// 投影网格：每格 0.05°（约 5.5 km）。实测卢旺达范围内插值误差 < 0.05 m。
const double kGridCellDeg = 0.05;
const int kGridMax = 512;

const double kCacheMargin = 0.5;         // 缓存矩形比视图大 50%，平移少重建
const int kMaxLabels = 700;              // 全场标注上限
const int kMaxLabelsPerLayer = 220;      // 单层标注上限
// wks 的 layername 后缀 `_a-b` 是**万**单位：`1-150` = 1:1 万 ~ 1:150 万。
// 257 层里凡是有后缀的，其 <maplayer minimumScale/maximumScale> 都正好等于
// [a*10000, b*10000]（只有少数无比例尺可见性的层例外），所以不能按千解析，
// 否则 B_adm1_1-150 在 1:100 万（省级视野）会被判成“超出 1:15 万”而不标省名。
const double kLabelScaleSuffixUnit = 10000.0;

// ---------------------------------------------------------------- 标注分级
// “一定比例尺区间只显示国家名；放大到一定程度国家名消失、显示省份；继续放大省份
// 消失、显示地名。”——下面这些常量就是各层级的比例尺分母区间（scale 越大＝缩得越小
// ＝看得越远）。区间**严格互斥**（见 PzBaseMap::labelVisibleAt()），避免国家名和
// 街道名同时出现。放到文件顶部，以后调区间只改这里。
constexpr double kCountryMinScale = 1500000.0;    // 国家：>= 1:150 万（更缩）才显示
constexpr double kProvinceMinScale = 300000.0;    // 省：1:30 万 ~ 1:150 万
constexpr double kProvinceMaxScale = 1500000.0;
constexpr double kDistrictMinScale = 80000.0;     // 区县：1:8 万 ~ 1:30 万
constexpr double kDistrictMaxScale = 300000.0;
constexpr double kPlaceMaxScale = 500000.0;       // 地名/POI：<= 1:50 万（更近）才显示
constexpr double kWaterMaxScale = 250000.0;       // 水系：<= 1:25 万
constexpr double kLabelMinScaleGuard = 2000.0;    // 极端放大（如 1:1000）不再刷屏
const double kCoarseScale = 1.0e7;       // 用于确定底图范围的“粗图层”门槛

// 相邻顶点投影后跳变超过 500 km 就断开（跨赤道/跨带保护）
const double kBreakDistance = 500000.0;

// 96 dpi 下 1 mm = 3.7795 像素
const double kPxPerMm = 96.0 / 25.4;

// 单层点缓存上限（安全阀）
const int kMaxPointsPerLayer = 20000;

// ---------------------------------------------------------------- 字节读取
inline bool needBytes(int size, int offset, int count)
{
    return (offset >= 0) && (count > 0) && (offset <= size - count);
}

inline quint32 readU32(const uchar *data, int size, int offset, bool little, bool *ok)
{
    if (!needBytes(size, offset, 4)) {
        *ok = false;
        return 0;
    }
    const quint32 b0 = data[offset + 0];
    const quint32 b1 = data[offset + 1];
    const quint32 b2 = data[offset + 2];
    const quint32 b3 = data[offset + 3];
    if (little) {
        return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24);
    }
    return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3;
}

inline double readDouble(const uchar *data, int size, int offset, bool little, bool *ok)
{
    if (!needBytes(size, offset, 8)) {
        *ok = false;
        return 0.0;
    }
    uchar bytes[8];
    if (little) {
        std::memcpy(bytes, data + offset, 8);
    } else {
        for (int i = 0; i < 8; ++i) {
            bytes[i] = data[offset + 7 - i];
        }
    }
    double value = 0.0;
    std::memcpy(&value, bytes, 8);
    if (!std::isfinite(value)) {
        *ok = false;
        return 0.0;
    }
    return value;
}

// ---------------------------------------------------------------- 属性换算
QColor colorProp(const QString &text, const QColor &fallback = QColor())
{
    const QStringList parts = text.split(QLatin1Char(','), QString::SkipEmptyParts);
    if (parts.size() < 3) {
        return fallback;
    }
    const int r = qBound(0, parts.at(0).trimmed().toInt(), 255);
    const int g = qBound(0, parts.at(1).trimmed().toInt(), 255);
    const int b = qBound(0, parts.at(2).trimmed().toInt(), 255);
    int a = 255;
    if (parts.size() >= 4) {
        a = qBound(0, parts.at(3).trimmed().toInt(), 255);
    }
    return QColor(r, g, b, a);
}

Qt::PenStyle penStyleProp(const QString &text)
{
    const QString t = text.trimmed().toLower();
    if (t == QLatin1String("dash")) return Qt::DashLine;
    if (t == QLatin1String("dot")) return Qt::DotLine;
    if (t == QLatin1String("dashdot") || t == QLatin1String("dash dot")) return Qt::DashDotLine;
    if (t == QLatin1String("dashdotdot")) return Qt::DashDotDotLine;
    if (t == QLatin1String("nopen") || t == QLatin1String("no")) return Qt::NoPen;
    return Qt::SolidLine;
}

int markerShapeProp(const QString &text)
{
    static const struct { const char *name; int shape; } kShapes[] = {
        { "circle", 0 }, { "square", 1 }, { "rectangle", 1 }, { "triangle", 2 },
        { "diamond", 3 }, { "star", 4 }, { "regular_star", 4 }, { "cross", 5 },
        { "cross2", 5 }
    };
    const QString t = text.trimmed().toLower();
    for (const auto &entry : kShapes) {
        if (t == QLatin1String(entry.name)) {
            return entry.shape;
        }
    }
    return 0;
}

QColor withTransparency(QColor color, int transparency)
{
    if (transparency <= 0 || !color.isValid()) {
        return color;
    }
    const int alpha = color.alpha() * qBound(0, 100 - transparency, 100) / 100;
    color.setAlpha(qBound(0, alpha, 255));
    return color;
}

// ---------------------------------------------------------------- 标注元数据
// layername 的 `_a-b` 后缀 → 比例尺分母区间。数据里单位是“万”：
//   B_adm1_1-150   → [10000, 1500000]
//   National_1-20  → [10000, 200000]
//   `1-100` / `other 10-20` 这类没有下划线、只有末尾数字区间的也能解析。
// 解析失败（B_AirPorts、Frontiere_1000- 等）保持 0，表示“不限”。
void parseLabelScaleSuffix(const QString &layerName, double *minScale, double *maxScale)
{
    if ((minScale == nullptr) || (maxScale == nullptr)) {
        return;
    }
    *minScale = 0.0;
    *maxScale = 0.0;
    static const QRegularExpression suffix(
        QStringLiteral("(\\d+)\\s*-\\s*(\\d+)\\s*$"));
    const QRegularExpressionMatch match = suffix.match(layerName.trimmed());
    if (!match.hasMatch()) {
        return;
    }
    bool okMin = false;
    bool okMax = false;
    const double low = match.captured(1).toDouble(&okMin);
    const double high = match.captured(2).toDouble(&okMax);
    if (!okMin || !okMax || (low <= 0.0) || (high < low)) {
        return;
    }
    *minScale = low * kLabelScaleSuffixUnit;
    *maxScale = high * kLabelScaleSuffixUnit;
}

QString findColumnIgnoreCase(const QSet<QString> &columns, const QString &candidate)
{
    for (const QString &column : columns) {
        if (column.compare(candidate, Qt::CaseInsensitive) == 0) {
            return column;
        }
    }
    return QString();
}

// ---------------------------------------------------------------- 标注分类
// 图层类别：决定“该不该标”以及“在哪个比例尺区间标”。道路/铁路不属于任何一类，
// 直接归 None —— `RN 20` / `442` 这类编号正是道路图层的 name / toponyme 字段。
enum class PzLabelKind {
    None = 0,       // 明确不标注（道路、铁路）
    Country,        // 国家名
    Province,       // 省 / 州名
    District,       // 区县名（adm2/adm3/adm4、R_Sector / R_Cells）
    Place,          // 地名 / 城市 / 乡镇 / 机场 / POI
    Water,          // 水系（河 / 湖 / 湿地）
    Other           // 其它图层（等高线、土地利用、自然保护区…）同样不标注
};

// 道路/铁路类的关键字。**表名比图层名可靠**：`other_1-10`、`1-20`、`other 10-20`
// 这类图层名毫无线索，但表名一定是 RDC_voirie_2013 / B_highway / R_Roads…。
bool isRoadLikeLayer(const PzMapLayer &layer)
{
    static const char *const keys[] = {
        "highway", "roads", "road", "route", "voirie", "voie_ferree",
        "railway", "rail", "avenues", "avenue", "streets", "street", "roundabout"
    };
    const QString table = layer.table.toLower();
    const QString name = layer.name.toLower();
    for (const char *key : keys) {
        const QLatin1String needle(key);
        if (table.contains(needle) || name.contains(needle)) {
            return true;
        }
    }
    // `National_*` / `province_*` 是 RDC_voirie_2013 的道路图层（不是行政面），必须排除。
    // 用“前缀”而不是 contains，避免把 R_National_Parks（国家公园面）误判成道路。
    if (name.startsWith(QLatin1String("national_"))
        || name.startsWith(QLatin1String("province_"))) {
        return true;
    }
    return false;
}

// 图层分类：表名与图层名一起看，大小写不敏感。只认“语义明确”的关键字。
PzLabelKind classifyLabelKind(const PzMapLayer &layer)
{
    if (!layer.usable) {
        return PzLabelKind::None;
    }
    if (isRoadLikeLayer(layer)) {
        return PzLabelKind::None;
    }
    const QString table = layer.table.toLower();
    const QString name = layer.name.toLower();
    const QString key = table + QLatin1Char(' ') + name;

    // 国家：adm0 面 + 国界线（Frontiere 的 NOM 就是国家名）
    if (key.contains(QLatin1String("adm0")) || key.contains(QLatin1String("frontiere"))) {
        return PzLabelKind::Country;
    }
    // 省：adm1 + R_Province（province_* 是道路，已在上面被排除）
    if (key.contains(QLatin1String("adm1")) || table.contains(QLatin1String("province"))) {
        return PzLabelKind::Province;
    }
    // 区县：adm2/adm3/adm4 + R_Sector / R_Cells / DRC_Groupement / 行政表 R_admin_2014_WGS84
    if (key.contains(QLatin1String("adm2")) || key.contains(QLatin1String("adm3"))
        || key.contains(QLatin1String("adm4")) || table.contains(QLatin1String("sector"))
        || table.contains(QLatin1String("cells")) || table.contains(QLatin1String("groupement"))
        || table.contains(QLatin1String("admin"))) {
        return PzLabelKind::District;
    }
    // 地名：城市 / 乡镇 / 机场 / POI
    // 注意 “poi” 要按整词匹配：`DRC_Point_eau` / `T_points1` 里也含 “poi”（point），
    // 直接 contains 会把水源点当成 POI 标注。
    static const QRegularExpression poiWord(QStringLiteral("(^|[_\\s])poi([_\\s]|$)"));
    if (key.contains(QLatin1String("location")) || key.contains(QLatin1String("place"))
        || poiWord.match(key).hasMatch() || key.contains(QLatin1String("aeroport"))
        || key.contains(QLatin1String("airport")) || key.contains(QLatin1String("airstrip"))
        || key.contains(QLatin1String("localite"))) {
        return PzLabelKind::Place;
    }
    // 水系：河 / 湖 / 湿地
    if (key.contains(QLatin1String("hydro")) || key.contains(QLatin1String("river"))
        || key.contains(QLatin1String("water")) || key.contains(QLatin1String("lake"))
        || key.contains(QLatin1String("wetland"))) {
        return PzLabelKind::Water;
    }
    return PzLabelKind::Other;
}

// 只有这五类会标注；None / Other 一律不标
bool labelKindWanted(PzLabelKind kind)
{
    return (kind == PzLabelKind::Country) || (kind == PzLabelKind::Province)
           || (kind == PzLabelKind::District) || (kind == PzLabelKind::Place)
           || (kind == PzLabelKind::Water);
}

// 全场标注上限的排序键：国家 > 省 > 区县 > 地名 > 水系（小 POI 不能把国家/省名挤掉）
int labelPriority(PzLabelKind kind)
{
    switch (kind) {
    case PzLabelKind::Country:  return 0;
    case PzLabelKind::Province: return 1;
    case PzLabelKind::District: return 2;
    case PzLabelKind::Place:    return 3;
    case PzLabelKind::Water:    return 4;
    default:                    return 5;
    }
}

// PKUID / OBJECTID / id 这类列是记录编号，不是地名。wks 的 <displayfield> 经常指向它们
// （Frontiere、R_Wetlands、R_Cells 的 displayfield 就是 PKUID），照抄回来标注就是
// “973”“442” 这种纯数字——即使文本过滤会兜住，也不该把它当标注字段。
bool isIdLikeColumn(const QString &column)
{
    static const char *const ids[] = { "pkuid", "objectid", "oid", "fid", "gid", "id" };
    const QString key = column.trimmed().toLower();
    for (const char *id : ids) {
        if (key == QLatin1String(id)) {
            return true;
        }
    }
    return false;
}

// 标注文本过滤（在 renderTo() 收集标注时做）：
//   * 纯数字（可带小数 / 千分位）——`442`、`1,234.5`；
//   * 道路编号 `RN 20` / `RN20` / `RP 3` / `A1` / `N2` / `E14` / `PT 442` / `RN-3`；
//   * 长度 < 2（单个字符、空串）；
//   * 含 http / null / N/A。
bool isMeaningfulLabelText(const QString &raw)
{
    const QString text = raw.trimmed();
    if (text.size() < 2) {
        return false;
    }
    const QString lower = text.toLower();
    if (lower.contains(QLatin1String("http")) || lower.contains(QLatin1String("null"))
        || lower.contains(QLatin1String("n/a"))) {
        return false;
    }
    static const QRegularExpression pureNumber(
        QStringLiteral("^[-+]?\\d+(?:[.,']\\d+)*$"));
    static const QRegularExpression roadCode(
        QStringLiteral("^[A-Za-z]{1,2}[\\s\\-]?\\d+[A-Za-z]?$"));
    if (pureNumber.match(text).hasMatch()) {
        return false;
    }
    if (roadCode.match(text).hasMatch()) {
        return false;
    }
    return true;
}

// labeling/fieldName 为空（或写的是表里不存在的 displayfield）时的列回退。
// **只在 Country / Province / District / Place / Water 这五类里回退**，道路和其它图层
// 一律不回退；候选列只有语义明确的名称列（name / NOM / NAME_1 …），
// 道路号（ROAD_NO / roadno / toponyme）不再参与，于是 RN## / 442 从根上消失。
// 末尾的 ADM2 / ADM1 是为 R_admin_2014_WGS84 这类只有 ADM0~ADM4 列的行政表加的：
// 没有它，1:20 万这一档在基加利就只剩区县边界而没有区县名。
QString pickLabelField(const QSet<QString> &columns, PzLabelKind kind)
{
    QStringList candidates;
    switch (kind) {
    case PzLabelKind::Country:
        // 与 B_adm0 的 displayfield=name_engli 保持一致
        candidates << QStringLiteral("name_engli") << QStringLiteral("name_local")
                   << QStringLiteral("name") << QStringLiteral("NOM")
                   << QStringLiteral("NOM1") << QStringLiteral("NAME")
                   << QStringLiteral("NAME_1") << QStringLiteral("NAME_2");
        break;
    case PzLabelKind::Province:
        candidates << QStringLiteral("NAME_1") << QStringLiteral("PROVINCE")
                   << QStringLiteral("name") << QStringLiteral("NAME")
                   << QStringLiteral("NOM") << QStringLiteral("NOM1")
                   << QStringLiteral("name_local") << QStringLiteral("name_engli");
        break;
    case PzLabelKind::District:
        candidates << QStringLiteral("NAME_2") << QStringLiteral("ADM2")
                   << QStringLiteral("name") << QStringLiteral("NAME")
                   << QStringLiteral("NAME_1") << QStringLiteral("NOM")
                   << QStringLiteral("NOM1") << QStringLiteral("PROVINCE")
                   << QStringLiteral("name_local") << QStringLiteral("name_engli")
                   << QStringLiteral("ADM1") << QStringLiteral("ADM4")
                   << QStringLiteral("ADM3");
        break;
    case PzLabelKind::Place:
        candidates << QStringLiteral("name") << QStringLiteral("NAME")
                   << QStringLiteral("NOM") << QStringLiteral("NOM1")
                   << QStringLiteral("NAME_1") << QStringLiteral("NAME_2")
                   << QStringLiteral("name_local") << QStringLiteral("name_engli");
        break;
    case PzLabelKind::Water:
        candidates << QStringLiteral("name") << QStringLiteral("toponyme")
                   << QStringLiteral("NOM") << QStringLiteral("NOM1")
                   << QStringLiteral("NAME") << QStringLiteral("NAME_1")
                   << QStringLiteral("NAME_2") << QStringLiteral("name_local")
                   << QStringLiteral("name_engli");
        break;
    default:
        return QString();
    }
    for (const QString &candidate : candidates) {
        const QString actual = findColumnIgnoreCase(columns, candidate);
        if (!actual.isEmpty()) {
            return actual;
        }
    }
    return QString();
}

// ---------------------------------------------------------------- wks 里的符号
struct RawLayerSymbol
{
    QString cls;                        // SimpleFill / SimpleLine / SimpleMarker / SvgMarker
    QHash<QString, QString> props;
};

// 把一个 <symbol> 里的多条 <layer> 折算成一个 PzMapLayerStyle。
// QGIS 的符号经常是叠画的（宽描边 + 窄芯线），所以 pens 保留顺序。
void applyRawSymbol(const QVector<RawLayerSymbol> &rawLayers, int geometry, PzMapLayerStyle *style)
{
    if (style == nullptr) {
        return;
    }
    for (const RawLayerSymbol &raw : rawLayers) {
        if (raw.cls == QLatin1String("SimpleMarker")) {
            style->markerColor = colorProp(raw.props.value(QStringLiteral("color")),
                                           style->markerColor);
            style->markerBorder = colorProp(raw.props.value(QStringLiteral("color_border")),
                                            style->markerBorder);
            const double size = raw.props.value(QStringLiteral("size")).toDouble();
            if (size > 0.0) {
                style->markerSizeMm = size;
            }
            style->markerShape = markerShapeProp(raw.props.value(QStringLiteral("name")));
            style->hasMarker = true;
            const double outline = raw.props.value(QStringLiteral("outline_width")).toDouble();
            if (outline > 0.0) {
                PzMapPen pen;
                pen.color = style->markerBorder;
                pen.widthMm = outline;
                style->pens.append(pen);
            }
        } else if (raw.cls == QLatin1String("SvgMarker")) {
            style->markerColor = colorProp(raw.props.value(QStringLiteral("fill")),
                                           style->markerColor);
            style->markerBorder = colorProp(raw.props.value(QStringLiteral("outline")),
                                            style->markerBorder);
            const double size = raw.props.value(QStringLiteral("size")).toDouble();
            if (size > 0.0) {
                style->markerSizeMm = size;
            }
            style->hasMarker = true;
            const double outline = raw.props.value(QStringLiteral("outline-width")).toDouble();
            if (outline > 0.0) {
                PzMapPen pen;
                pen.color = style->markerBorder;
                pen.widthMm = outline;
                style->pens.append(pen);
            }
        } else if (raw.cls == QLatin1String("SimpleFill")) {
            const QColor fill = colorProp(raw.props.value(QStringLiteral("color")),
                                          style->fillColor);
            const QString fillStyle = raw.props.value(QStringLiteral("style"));
            if (fillStyle == QLatin1String("no")) {
                style->hasFill = false;
            } else if (fill.isValid()) {
                style->fillColor = fill;
                style->hasFill = true;
            }
            const QColor border = colorProp(raw.props.value(QStringLiteral("color_border")));
            if (border.isValid()) {
                PzMapPen pen;
                pen.color = border;
                pen.widthMm = raw.props.value(QStringLiteral("width_border")).toDouble();
                if (pen.widthMm <= 0.0) {
                    pen.widthMm = 0.26;
                }
                pen.style = penStyleProp(raw.props.value(QStringLiteral("style_border")));
                style->pens.append(pen);
            }
        } else if (raw.cls == QLatin1String("SimpleLine")) {
            const QColor color = colorProp(raw.props.value(QStringLiteral("color")));
            if (!color.isValid()) {
                continue;
            }
            PzMapPen pen;
            pen.color = color;
            pen.widthMm = raw.props.value(QStringLiteral("width")).toDouble();
            if (pen.widthMm <= 0.0) {
                pen.widthMm = 0.26;
            }
            pen.style = penStyleProp(raw.props.value(QStringLiteral("penstyle")));
            style->pens.append(pen);
        }
    }
    Q_UNUSED(geometry)
}

// ---------------------------------------------------------------- 几何解码中间结果
// 坐标全部是**经纬度**，投影在写场景路径时统一做。
struct PzRawGeometry
{
    int kind = PzMapGeometryUnknown;   // 0 未知 / 1 点 / 2 线 / 3 面
    QVector<QPointF> points;           // kind=Point：每个点一项
    QVector<QPolygonF> lines;          // kind=Line：每条折线一项
    QVector<QPolygonF> rings;          // kind=Polygon：每个环一项
    qint64 vertices = 0;
    QRectF bbox;

    void addVertex(const QPointF &p)
    {
        if (vertices == 0) {
            bbox = QRectF(p, QSizeF(0.0, 0.0));
        } else {
            bbox.setLeft(qMin(bbox.left(), p.x()));
            bbox.setRight(qMax(bbox.right(), p.x()));
            bbox.setTop(qMin(bbox.top(), p.y()));
            bbox.setBottom(qMax(bbox.bottom(), p.y()));
        }
        ++vertices;
    }

    void updateKind(int kindOfPart)
    {
        // 多部件里若混类型，按“面 > 线 > 点”取，保证面不会被当成点丢掉
        if (kindOfPart > kind) {
            kind = kindOfPart;
        }
    }
};

int baseType(quint32 type)
{
    if (type >= 3000) return static_cast<int>(type - 3000);
    if (type >= 2000) return static_cast<int>(type - 2000);
    if (type >= 1000) return static_cast<int>(type - 1000);
    return static_cast<int>(type);
}

bool isZType(quint32 type)
{
    if ((type >= 1000) && (type < 2000)) return true;
    if ((type >= 3000) && (type < 4000)) return true;
    if ((type & 0x80000000u) != 0) return true;
    return false;
}

// ---------------------------------------------------------------- A: SpatiaLite BLOB
bool decodeSpatiaLiteBlob(const QByteArray &blob, PzRawGeometry *out, bool *mbrLikeLonLat)
{
    if (blob.size() < 44) {
        return false;
    }
    const uchar *data = reinterpret_cast<const uchar *>(blob.constData());
    const int size = blob.size();

    bool ok = true;
    const bool little = (data[0] == 0x00);         // 0x00 = 小端，0x01 = 大端
    if (!little && (data[0] != 0x01)) {
        return false;
    }

    int offset = 6;
    QRectF mbr;
    bool haveMbr = false;
    if (data[1] == 0x01) {
        if (size < 39 || data[38] != 0x7C) {
            return false;
        }
        const double x0 = readDouble(data, size, 6, little, &ok);
        const double y0 = readDouble(data, size, 14, little, &ok);
        const double x1 = readDouble(data, size, 22, little, &ok);
        const double y1 = readDouble(data, size, 30, little, &ok);
        if (!ok) {
            return false;
        }
        mbr = QRectF(QPointF(x0, y0), QPointF(x1, y1)).normalized();
        haveMbr = true;
        offset = 39;
    }

    const quint32 topType = readU32(data, size, offset, little, &ok);
    const quint32 partCount = readU32(data, size, offset + 4, little, &ok);
    if (!ok) {
        return false;
    }
    offset += 8;

    const int topBase = baseType(topType);
    if ((topBase < 1) || (topBase > 7)) {
        return false;
    }
    if ((partCount == 0) || (partCount > 1000)) {
        return false;
    }
    // 说明：SpatiaLite 的压缩 BLOB 会把标志位塞进类型码的低字节（>=0x80），
    // 这种值过不了上面的 baseType() 范围检查，会自然落到下面的容错分支，不越界读。

    PzRawGeometry geom;
    for (quint32 part = 0; part < partCount; ++part) {
        if (offset + 5 > size) {
            return false;
        }
        ++offset;                              // class 字节（本库恒为 0x69，不参与解析）
        const quint32 subType = readU32(data, size, offset, little, &ok);
        offset += 4;
        if (!ok) {
            return false;
        }
        const int base = baseType(subType);
        const int dims = (isZType(subType) || isZType(topType)) ? 3 : 2;

        if ((base == 1) || (base == 4)) {
            if (!needBytes(size, offset, dims * 8)) {
                return false;
            }
            const double lon = readDouble(data, size, offset, little, &ok);
            const double lat = readDouble(data, size, offset + 8, little, &ok);
            offset += dims * 8;
            if (!ok) {
                return false;
            }
            const QPointF p(lon, lat);
            geom.points.append(p);
            geom.addVertex(p);
            geom.updateKind(PzMapGeometryPoint);
        } else if ((base == 2) || (base == 5)) {
            const quint32 count = readU32(data, size, offset, little, &ok);
            offset += 4;
            if (!ok || (count > 3000000u) || !needBytes(size, offset, int(count) * dims * 8)) {
                return false;
            }
            QPolygonF line;
            line.reserve(static_cast<int>(count));
            for (quint32 i = 0; i < count; ++i) {
                const double lon = readDouble(data, size, offset, little, &ok);
                const double lat = readDouble(data, size, offset + 8, little, &ok);
                offset += dims * 8;
                if (!ok) {
                    return false;
                }
                const QPointF p(lon, lat);
                line.append(p);
                geom.addVertex(p);
            }
            geom.lines.append(line);
            geom.updateKind(PzMapGeometryLine);
        } else if ((base == 3) || (base == 6)) {
            const quint32 ringCount = readU32(data, size, offset, little, &ok);
            offset += 4;
            if (!ok || (ringCount > 1000000u)) {
                return false;
            }
            for (quint32 r = 0; r < ringCount; ++r) {
                const quint32 count = readU32(data, size, offset, little, &ok);
                offset += 4;
                if (!ok || (count > 3000000u) || !needBytes(size, offset, int(count) * dims * 8)) {
                    return false;
                }
                QPolygonF ring;
                ring.reserve(static_cast<int>(count));
                for (quint32 i = 0; i < count; ++i) {
                    const double lon = readDouble(data, size, offset, little, &ok);
                    const double lat = readDouble(data, size, offset + 8, little, &ok);
                    offset += dims * 8;
                    if (!ok) {
                        return false;
                    }
                    const QPointF p(lon, lat);
                    ring.append(p);
                    geom.addVertex(p);
                }
                geom.rings.append(ring);
            }
            geom.updateKind(PzMapGeometryPolygon);
        } else {
            return false;
        }
    }

    // 结束标记 0xFE：本库严格在最后；容错允许后面还有 0~1 个填充字节
    if ((offset >= size) || (data[offset] != 0xFE)) {
        return false;
    }
    if (!geom.points.isEmpty() || !geom.lines.isEmpty() || !geom.rings.isEmpty()) {
        *out = geom;
        if (mbrLikeLonLat != nullptr) {
            *mbrLikeLonLat = haveMbr
                             && (mbr.left() >= -180.0) && (mbr.right() <= 180.0)
                             && (mbr.top() >= -90.0) && (mbr.bottom() <= 90.0);
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- B/C: 标准 WKB
bool decodeWkbGeometry(const uchar *data, int size, int *offset, PzRawGeometry *out, int depth)
{
    if (depth > 8 || (*offset + 5 > size)) {
        return false;
    }
    const uchar order = data[*offset];
    if ((order != 0x00) && (order != 0x01)) {
        return false;
    }
    const bool little = (order == 0x01);
    bool ok = true;
    quint32 type = readU32(data, size, *offset + 1, little, &ok);
    *offset += 5;
    if (!ok) {
        return false;
    }

    const bool hasZ = ((type & 0x80000000u) != 0) || isZType(type);
    const bool hasM = ((type & 0x40000000u) != 0) || ((type >= 2000) && (type < 4000));
    const bool hasSrid = ((type & 0x20000000u) != 0);
    quint32 base = type & 0x1FFFFFFFu;
    int dims = 2;
    if (hasZ) ++dims;
    if (hasM) ++dims;
    base = static_cast<quint32>(baseType(base));
    if (hasSrid) {
        if (!needBytes(size, *offset, 4)) {
            return false;
        }
        *offset += 4;
    }

    switch (base) {
    case 1: {
        if (!needBytes(size, *offset, dims * 8)) {
            return false;
        }
        const double lon = readDouble(data, size, *offset, little, &ok);
        const double lat = readDouble(data, size, *offset + 8, little, &ok);
        *offset += dims * 8;
        if (!ok) {
            return false;
        }
        const QPointF p(lon, lat);
        out->points.append(p);
        out->addVertex(p);
        out->updateKind(PzMapGeometryPoint);
        return true;
    }
    case 2: {
        const quint32 count = readU32(data, size, *offset, little, &ok);
        *offset += 4;
        if (!ok || (count > 3000000u) || !needBytes(size, *offset, int(count) * dims * 8)) {
            return false;
        }
        QPolygonF line;
        for (quint32 i = 0; i < count; ++i) {
            const double lon = readDouble(data, size, *offset, little, &ok);
            const double lat = readDouble(data, size, *offset + 8, little, &ok);
            *offset += dims * 8;
            if (!ok) {
                return false;
            }
            const QPointF p(lon, lat);
            line.append(p);
            out->addVertex(p);
        }
        out->lines.append(line);
        out->updateKind(PzMapGeometryLine);
        return true;
    }
    case 3: {
        const quint32 ringCount = readU32(data, size, *offset, little, &ok);
        *offset += 4;
        if (!ok || (ringCount > 1000000u)) {
            return false;
        }
        for (quint32 r = 0; r < ringCount; ++r) {
            const quint32 count = readU32(data, size, *offset, little, &ok);
            *offset += 4;
            if (!ok || (count > 3000000u) || !needBytes(size, *offset, int(count) * dims * 8)) {
                return false;
            }
            QPolygonF ring;
            for (quint32 i = 0; i < count; ++i) {
                const double lon = readDouble(data, size, *offset, little, &ok);
                const double lat = readDouble(data, size, *offset + 8, little, &ok);
                *offset += dims * 8;
                if (!ok) {
                    return false;
                }
                const QPointF p(lon, lat);
                ring.append(p);
                out->addVertex(p);
            }
            out->rings.append(ring);
        }
        out->updateKind(PzMapGeometryPolygon);
        return true;
    }
    case 4:
    case 5:
    case 6:
    case 7: {
        const quint32 count = readU32(data, size, *offset, little, &ok);
        *offset += 4;
        if (!ok || (count > 100000u)) {
            return false;
        }
        for (quint32 i = 0; i < count; ++i) {
            if (!decodeWkbGeometry(data, size, offset, out, depth + 1)) {
                return false;
            }
        }
        return true;
    }
    default:
        return false;
    }
}

// ---------------------------------------------------------------- 绘制小工具
QPainterPath markerTemplate(int shape)
{
    QPainterPath path;
    switch (shape) {
    case 1:
        path.addRect(QRectF(-1.0, -1.0, 2.0, 2.0));
        break;
    case 2:
        path.moveTo(0.0, -1.2);
        path.lineTo(1.05, 0.9);
        path.lineTo(-1.05, 0.9);
        path.closeSubpath();
        break;
    case 3:
        path.moveTo(0.0, -1.2);
        path.lineTo(1.0, 0.0);
        path.lineTo(0.0, 1.2);
        path.lineTo(-1.0, 0.0);
        path.closeSubpath();
        break;
    case 4:
        for (int i = 0; i < 10; ++i) {
            const double radius = (i % 2 == 0) ? 1.2 : 0.5;
            const double angle = -kPi / 2.0 + i * kPi / 5.0;
            const QPointF p(radius * std::cos(angle), radius * std::sin(angle));
            if (i == 0) {
                path.moveTo(p);
            } else {
                path.lineTo(p);
            }
        }
        path.closeSubpath();
        break;
    case 5:
        path.addRect(QRectF(-1.2, -0.35, 2.4, 0.7));
        path.addRect(QRectF(-0.35, -1.2, 0.7, 2.4));
        break;
    default:
        path.addEllipse(QPointF(0.0, 0.0), 1.0, 1.0);
        break;
    }
    return path;
}

// 白描边文字，压在地图上也看得清。haloPx 是描边半径（跟字号走，约 px/6）。
void drawHaloText(QPainter *painter, const QPointF &pos, const QString &text, qreal haloPx)
{
    const qreal w = qMax<qreal>(1.0, haloPx);
    const qreal d = w * 0.75;
    const QPointF kOffsets[8] = {
        QPointF(-w, 0.0), QPointF(w, 0.0), QPointF(0.0, -w), QPointF(0.0, w),
        QPointF(-d, -d), QPointF(d, -d), QPointF(-d, d), QPointF(d, d)
    };
    painter->setPen(QPen(QColor(255, 255, 255, 215)));
    for (const QPointF &off : kOffsets) {
        painter->drawText(pos + off, text);
    }
    painter->setPen(QPen(QColor(22, 28, 36, 245)));
    painter->drawText(pos, text);
}

// 相交判断。不能用 QRectF::intersects()：它对“零宽/零高”的矩形（点要素、水平/垂直直线）
// 一律返回 false，点要素会被整层裁掉。这里用闭区间版本，并且不要求 isValid()。
bool rectsIntersect(const QRectF &a, const QRectF &b)
{
    if (!std::isfinite(a.left()) || !std::isfinite(a.top())
        || !std::isfinite(b.left()) || !std::isfinite(b.top())) {
        return false;
    }
    const QRectF ra = a.normalized();
    const QRectF rb = b.normalized();
    return !((ra.right() < rb.left()) || (ra.left() > rb.right())
             || (ra.bottom() < rb.top()) || (ra.top() > rb.bottom()));
}

// ---------------------------------------------------------------- 深色主题适配
// .wks 里的符号颜色是给 DTIS 的**白色背景**配的（浅灰面 + 粉/蓝线条）。本页的场景背景
// 是深色（#131C24），战术符号又都是亮色，直接照搬会把战术要素淹掉，所以：
//   * 面填充：亮度压到 50%、alpha 压到 55% —— 只看得出“陆地/水面/要素范围”，
//     不会盖住底下的河流和上面的战术符号；
//   * 线条：只轻微压暗，保持走向清晰；
//   * 点符号：轻微压暗，保留原色相。
QColor dimFillColor(const QColor &color)
{
    if (!color.isValid()) {
        return color;
    }
    QColor out = color;
    out.setRed(qBound(0, qRound(color.red() * 0.50), 255));
    out.setGreen(qBound(0, qRound(color.green() * 0.54), 255));
    out.setBlue(qBound(0, qRound(color.blue() * 0.60), 255));
    out.setAlpha(qBound(0, qRound(color.alpha() * 0.55), 255));
    return out;
}

QColor dimPenColor(const QColor &color)
{
    if (!color.isValid()) {
        return color;
    }
    QColor out = color;
    out.setRed(qBound(0, qRound(color.red() * 0.88), 255));
    out.setGreen(qBound(0, qRound(color.green() * 0.90), 255));
    out.setBlue(qBound(0, qRound(color.blue() * 0.95), 255));
    return out;
}

} // namespace

// ============================================================================
// PzMapProjector
// ============================================================================
PzMapProjector::PzMapProjector()
{
    // 兜底范围：卢旺达（wks 里 <extent> 缺失时用）
    m_lonLatRange = QRectF(QPointF(28.5, -3.2), QPointF(31.2, -0.8));
    rebuildGrids();
}

void PzMapProjector::setZone(int zone)
{
    if (zone == m_zone) {
        return;
    }
    m_zone = zone;
    rebuildGrids();
}

void PzMapProjector::setLonLatRange(const QRectF &lonLatRect)
{
    const QRectF rect = lonLatRect.normalized();
    if (!rect.isValid() || rect.isEmpty() || (rect == m_lonLatRange)) {
        return;
    }
    m_lonLatRange = rect;
    rebuildGrids();
}

// 与 pzutil.cpp 的 PzCoord::BLtoXY() 同一套公式（常量、级数项逐项照抄），
// 只有带号由参数指定。返回场景坐标：x = 东向（含带号*1000000），y = -北向。
QPointF PzMapProjector::exact(double lon, double lat) const
{
    const double bRad = lat * kPi / 180.0;
    const double lRad = lon * kPi / 180.0;

    const double wgsB = kWgsA * (1.0 - kWgsF);
    const double wgsE2 = 2.0 * kWgsF - kWgsF * kWgsF;
    const double wgsEp2 = (kWgsA / wgsB) * (kWgsA / wgsB) - 1.0;
    const double sinB = std::sin(bRad);
    const double cosB = std::cos(bRad);
    const double tanB = std::tan(bRad);
    const double wgsN = kWgsA / std::sqrt(1.0 - wgsE2 * sinB * sinB);

    // pzutil.cpp：Brad < 0 时北偏移 +10000000（南半球）
    const double falseNorthing = (bRad < 0.0) ? 10000000.0 : 0.0;
    const double l0 = (m_zone * 6.0 - 3.0 - 180.0) * kPi / 180.0;

    const double t = tanB * tanB;
    const double c = wgsEp2 * cosB * cosB;
    const double a = (lRad - l0) * cosB;
    const double a2 = a * a;
    const double a3 = a2 * a;
    const double a4 = a2 * a2;
    const double a5 = a4 * a;
    const double a6 = a3 * a3;

    const double m = kWgsA
                     * ((1.0 - wgsE2 / 4.0 - 3.0 * wgsE2 * wgsE2 / 64.0
                         - 5.0 * wgsE2 * wgsE2 * wgsE2 / 256.0) * bRad
                        - (3.0 * wgsE2 / 8.0 + 3.0 * wgsE2 * wgsE2 / 32.0
                           + 45.0 * wgsE2 * wgsE2 * wgsE2 / 1024.0) * std::sin(2.0 * bRad)
                        + (15.0 * wgsE2 * wgsE2 / 256.0
                           + 45.0 * wgsE2 * wgsE2 * wgsE2 / 1024.0) * std::sin(4.0 * bRad)
                        - 35.0 * wgsE2 * wgsE2 * wgsE2 * std::sin(6.0 * bRad) / 3072.0);

    const double north = falseNorthing + kUtmK0
                         * (m + wgsN * tanB
                                * (a2 / 2.0 + (5.0 - t + 9.0 * c + 4.0 * c * c) * a4 / 24.0)
                            + (61.0 - 58.0 * t + t * t + 600.0 * c - 330.0 * wgsEp2) * a6 / 720.0);

    double east = kUtmFalseEasting + kUtmK0 * wgsN
                  * (a + (1.0 - t + c) * a3 / 6.0
                     + (5.0 - 18.0 * t + t * t + 72.0 * c - 58.0 * wgsEp2) * a5 / 120.0);
    east += 1000000.0 * static_cast<double>(m_zone);

    return QPointF(east, -north);
}

void PzMapProjector::buildGrid(Grid &grid, double lat0, double lat1) const
{
    grid = Grid();
    const double lon0 = m_lonLatRange.left();
    const double lon1 = m_lonLatRange.right();
    if (!(lon1 > lon0) || !(lat1 > lat0)) {
        return;
    }
    int nx = static_cast<int>(std::ceil((lon1 - lon0) / kGridCellDeg));
    int ny = static_cast<int>(std::ceil((lat1 - lat0) / kGridCellDeg));
    nx = qBound(2, nx, kGridMax);
    ny = qBound(2, ny, kGridMax);

    grid.nx = nx;
    grid.ny = ny;
    grid.lon0 = lon0;
    grid.lon1 = lon1;
    grid.lat0 = lat0;
    grid.lat1 = lat1;
    grid.pts.resize((nx + 1) * (ny + 1));
    for (int j = 0; j <= ny; ++j) {
        const double lat = lat0 + (lat1 - lat0) * j / ny;
        for (int i = 0; i <= nx; ++i) {
            const double lon = lon0 + (lon1 - lon0) * i / nx;
            grid.pts[j * (nx + 1) + i] = exact(lon, lat);
        }
    }
    // 防御：范围退化（lat0==lat1 或 lon0==lon1）会让后续插值除零、算出垃圾下标，
    // 这里直接标记无效，map() 会退回精确公式。
    if ((lat1 <= lat0) || (lon1 <= lon0) || (nx < 1) || (ny < 1)
        || (grid.pts.size() < (nx + 1) * (ny + 1))) {
        grid.valid = false;
        grid.pts.clear();
        return;
    }
    grid.valid = true;
}

void PzMapProjector::rebuildGrids()
{
    // 南北半球分开建网格：BLtoXY 在南半球给北向 +10000000，赤道处有 1e7 米跳变，
    // 跨赤道插值会得到完全错误的坐标。北半球留 0.01° 的缝，缝里的点走精确公式。
    const double latMin = m_lonLatRange.top();
    const double latMax = m_lonLatRange.bottom();
    m_gridError = 0.0;
    m_gridPoints = 0;
    m_south = Grid();
    m_north = Grid();

    if (latMin < 0.0) {
        buildGrid(m_south, latMin, qMin(latMax, -0.01));
    }
    if (latMax >= 0.0) {
        buildGrid(m_north, qMax(latMin, 0.0), latMax);
    }
    m_gridPoints = m_south.pts.size() + m_north.pts.size();
    measureGridError();
}

void PzMapProjector::measureGridError()
{
    // 抽样比对网格插值与精确公式，只用于统计信息
    double worst = 0.0;
    const Grid *grids[2] = { &m_south, &m_north };
    for (const Grid *grid : grids) {
        if ((grid == nullptr) || !grid->valid) {
            continue;
        }
        for (int j = 0; j < grid->ny; ++j) {
            for (int i = 0; i < grid->nx; ++i) {
                const double lat = grid->lat0 + (grid->lat1 - grid->lat0) * (j + 0.37) / grid->ny;
                const double lon = grid->lon0 + (grid->lon1 - grid->lon0) * (i + 0.61) / grid->nx;
                const QPointF g = map(lon, lat);
                const QPointF e = exact(lon, lat);
                const double d = std::hypot(g.x() - e.x(), g.y() - e.y());
                if (d > worst) {
                    worst = d;
                }
            }
        }
    }
    m_gridError = worst;
}

QPointF PzMapProjector::map(double lon, double lat) const
{
    // 非有限坐标（NaN/Inf，脏数据或未初始化包围盒）直接返回原点，绝不进插值
    if (!std::isfinite(lon) || !std::isfinite(lat)) {
        return QPointF(0.0, 0.0);
    }
    const Grid *grid = nullptr;
    if (lat >= 0.0) {
        if (m_north.valid) {
            grid = &m_north;
        }
    } else if (m_south.valid) {
        grid = &m_south;
    }
    if (grid == nullptr) {
        return exact(lon, lat);
    }
    if ((lon < grid->lon0) || (lon > grid->lon1) || (lat < grid->lat0) || (lat > grid->lat1)) {
        return exact(lon, lat);     // 网格外（例如 DRC 最西边）退回精确公式
    }
    // 网格自检：任何一项不满足都退回精确公式（防止退化网格/脏数据越界）
    if ((grid->nx < 1) || (grid->ny < 1)
        || (grid->lon1 <= grid->lon0) || (grid->lat1 <= grid->lat0)
        || (grid->pts.size() < (grid->nx + 1) * (grid->ny + 1))) {
        return exact(lon, lat);
    }
    const double fx = (lon - grid->lon0) / (grid->lon1 - grid->lon0) * grid->nx;
    const double fy = (lat - grid->lat0) / (grid->lat1 - grid->lat0) * grid->ny;
    if (!std::isfinite(fx) || !std::isfinite(fy)) {
        return exact(lon, lat);
    }
    const int i = qBound(0, static_cast<int>(std::floor(fx)), grid->nx - 1);
    const int j = qBound(0, static_cast<int>(std::floor(fy)), grid->ny - 1);
    const double tx = qBound(0.0, fx - i, 1.0);
    const double ty = qBound(0.0, fy - j, 1.0);
    const int stride = grid->nx + 1;
    if (((j + 1) * stride + i + 1) >= grid->pts.size()) {
        return exact(lon, lat);      // 兜底：绝不越界读
    }
    const QPointF &p00 = grid->pts[j * stride + i];
    const QPointF &p10 = grid->pts[j * stride + i + 1];
    const QPointF &p01 = grid->pts[(j + 1) * stride + i];
    const QPointF &p11 = grid->pts[(j + 1) * stride + i + 1];
    const double bx = (p00.x() * (1.0 - tx) + p10.x() * tx) * (1.0 - ty)
                      + (p01.x() * (1.0 - tx) + p11.x() * tx) * ty;
    const double by = (p00.y() * (1.0 - tx) + p10.y() * tx) * (1.0 - ty)
                      + (p01.y() * (1.0 - tx) + p11.y() * tx) * ty;
    return QPointF(bx, by);
}

QRectF PzMapProjector::mapRect(const QRectF &lonLatRect) const
{
    if (!lonLatRect.isValid()
        || !std::isfinite(lonLatRect.left()) || !std::isfinite(lonLatRect.top())
        || !std::isfinite(lonLatRect.right()) || !std::isfinite(lonLatRect.bottom())) {
        return QRectF();
    }
    const QRectF r = lonLatRect.normalized();
    QPolygonF poly;
    poly << map(r.left(), r.top()) << map(r.right(), r.top())
         << map(r.right(), r.bottom()) << map(r.left(), r.bottom())
         << map(r.center().x(), r.top()) << map(r.center().x(), r.bottom())
         << map(r.left(), r.center().y()) << map(r.right(), r.center().y());
    return poly.boundingRect();
}

// ============================================================================
// PzBaseMap —— 构造/析构/统计
// ============================================================================
PzBaseMap::PzBaseMap(QObject *parent)
    : QObject(parent)
{
    m_connectionName = QStringLiteral("pzbasemap_%1")
                           .arg(reinterpret_cast<quintptr>(this), 0, 16);
}

PzBaseMap::~PzBaseMap()
{
    closeDatabase();
}

void PzBaseMap::unload()
{
    closeDatabase();
    m_layers.clear();
    m_caches.clear();
    m_warnings.clear();
    m_loaded = false;
    m_wksPath.clear();
    m_dbPath.clear();
    m_extent = QRectF();
    m_dataLonLat = QRectF();
    m_stats = Stats();
    m_lastSceneRect = QRectF();
    m_lastScale = 0.0;
    m_pointKeys.clear();
}

const PzMapLayer *PzBaseMap::layer(int index) const
{
    if ((index < 0) || (index >= m_layers.size())) {
        return nullptr;
    }
    return &m_layers.at(index);
}

bool PzBaseMap::isLayerEnabled(int index) const
{
    const PzMapLayer *item = layer(index);
    return (item != nullptr) && item->enabled;
}

void PzBaseMap::setLayerEnabled(int index, bool enabled)
{
    if ((index < 0) || (index >= m_layers.size())) {
        return;
    }
    m_layers[index].enabled = enabled;
    if (!enabled && (index < m_caches.size())) {
        LayerCache &cache = m_caches[index];
        cache.built = false;
        cache.path = QPainterPath();
        cache.points.clear();
        cache.labels.clear();
        cache.builtRect = QRectF();
    }
}

void PzBaseMap::setAllLayersEnabled(bool enabled)
{
    for (int i = 0; i < m_layers.size(); ++i) {
        setLayerEnabled(i, enabled);
    }
}

void PzBaseMap::resetLayerEnabledFromLegend()
{
    for (int i = 0; i < m_layers.size(); ++i) {
        setLayerEnabled(i, m_layers.at(i).legendVisible);
    }
}

void PzBaseMap::setLabelSizeFactor(double factor)
{
    const double clamped = qBound(0.5, factor, 3.0);
    if (qFuzzyCompare(m_labelSizeFactor, clamped)) {
        return;
    }
    // 字号只在绘制时用，几何/标注位置缓存与它无关，所以不必 clearCaches()
    // （城市级场景重建缓存要几百毫秒），下一帧重绘立即生效。
    m_labelSizeFactor = clamped;
}

void PzBaseMap::clearCaches()
{
    for (LayerCache &cache : m_caches) {
        cache.built = false;
        cache.path = QPainterPath();
        cache.points.clear();
        cache.labels.clear();
        cache.builtRect = QRectF();
        cache.features = 0;
        cache.vertices = 0;
    }
    m_stats.cachedPathBytes = 0;
}

PzBaseMap::Stats PzBaseMap::stats() const
{
    return m_stats;
}

void PzBaseMap::resetRenderStats()
{
    m_stats.featuresParsed = 0;
    m_stats.verticesParsed = 0;
    m_stats.geometryFailures = 0;
    m_stats.cachedPathBytes = 0;
    m_stats.layersDrawn = 0;
    m_stats.pathElements = 0;
    m_stats.pointSymbols = 0;
    m_stats.labelsDrawn = 0;
    m_stats.labelsCountry = 0;
    m_stats.labelsProvince = 0;
    m_stats.labelsDistrict = 0;
    m_stats.labelsPlace = 0;
    m_stats.labelsWater = 0;
    m_stats.labelsFiltered = 0;
    m_lastLabelTexts.clear();
}

void PzBaseMap::warn(const QString &text)
{
    if (text.isEmpty() || m_warnings.contains(text)) {
        return;
    }
    m_warnings.append(text);
    emit statusMessage(text);
}

QStringList PzBaseMap::takeWarnings()
{
    const QStringList result = m_warnings;
    m_warnings.clear();
    return result;
}

// ============================================================================
// 数据库
// ============================================================================
bool PzBaseMap::openDatabase(const QString &dbPath, QString *errorMessage)
{
    if (m_db != nullptr) {
        return true;
    }
    if (!QFileInfo::exists(dbPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("底图数据库不存在 / base map database not found: %1")
                                .arg(dbPath);
        }
        return false;
    }
    QSqlDatabase *db = new QSqlDatabase(
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName));
    db->setDatabaseName(dbPath);
    db->setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    if (!db->open()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("打开底图库失败 / cannot open %1: %2")
                                .arg(dbPath, db->lastError().text());
        }
        delete db;
        QSqlDatabase::removeDatabase(m_connectionName);
        return false;
    }
    m_db = db;
    m_dbPath = dbPath;
    return true;
}

void PzBaseMap::closeDatabase()
{
    if (m_db != nullptr) {
        m_db->close();
        delete m_db;
        m_db = nullptr;
    }
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

// ============================================================================
// load
// ============================================================================
bool PzBaseMap::load(const QString &wksPath, QString *errorMessage)
{
    unload();
    QElapsedTimer timer;
    timer.start();

    if (wksPath.isEmpty() || !QFileInfo::exists(wksPath)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("底图工作空间不存在 / workspace not found: %1").arg(wksPath);
        }
        return false;
    }
    m_wksPath = QFileInfo(wksPath).absoluteFilePath();

    QString error;
    parseWorkspace(m_wksPath, &error);
    if (!error.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = error;
        }
        return false;
    }
    if (m_layers.isEmpty()) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("工作空间里没有图层 / no <maplayer> in workspace");
        }
        return false;
    }

    // 数据源里的 dbname 相对 wks 所在目录
    QString dbName;
    for (const PzMapLayer &item : m_layers) {
        if (!item.dbName.isEmpty()) {
            dbName = item.dbName;
            break;
        }
    }
    if (dbName.isEmpty()) {
        dbName = QStringLiteral("Rwanda.sqlite");
    }
    QString dbPath = dbName;
    if (QFileInfo(dbPath).isRelative()) {
        dbPath = QFileInfo(m_wksPath).absolutePath() + QLatin1Char('/') + dbName;
    }
    dbPath = QFileInfo(dbPath).absoluteFilePath();
    if (!openDatabase(dbPath, &error)) {
        if (errorMessage != nullptr) {
            *errorMessage = error;
        }
        return false;
    }

    resolveLayers();
    m_caches.clear();
    m_caches.resize(m_layers.size());

    // 1) 先用经纬度算数据范围（不需要投影器），用来定参考带号和默认视野。
    //    注意两个坑：
    //      a) BLtoXY 在赤道处给北向 +10000000，任何包含“纬度 0”的范围会把
    //         sceneRect 拉成 1000 万米高，所以范围统计一律裁到南半球（纬度 <= -0.001）；
    //      b) 库里少数图层坐标轴写反（例如 Frontiere 存的是“纬度, 经度”），
    //         用 2%~98% 分位数取“主体范围”，个别脏数据不会把默认视野拉飞。
    m_dataLonLat = QRectF();
    m_dataLonLatSouth = QRectF();
    QVector<float> xs0, ys0, xs1, ys1;
    for (int i = 0; i < m_layers.size(); ++i) {
        const PzMapLayer &item = m_layers.at(i);
        if (!item.usable) {
            continue;
        }
        const bool coarse = !item.scaleBasedVisibility || (item.maxScale >= kCoarseScale);
        if (!coarse) {
            continue;
        }
        buildFeatureIndex(i);
        const QVector<FeatureIndex> &features = m_caches.at(i).index;
        for (const FeatureIndex &feature : features) {
            if ((feature.minx <= -1.0e8f) || (feature.miny <= -1.0e8f)) {
                continue;   // 头部不认识，没有 MBR
            }
            if ((feature.minx < -180.0f) || (feature.maxx > 180.0f)
                || (feature.miny < -90.0f) || (feature.maxy > 90.0f)) {
                continue;   // 米制坐标
            }
            if (feature.miny >= 0.0f) {
                continue;   // 整块都在赤道以北
            }
            xs0.append(feature.minx);
            ys0.append(qMin(feature.miny, -0.001f));
            xs1.append(feature.maxx);
            ys1.append(qMin(feature.maxy, -0.001f));
        }
    }
    if (!xs0.isEmpty()) {
        std::sort(xs0.begin(), xs0.end());
        std::sort(ys0.begin(), ys0.end());
        std::sort(xs1.begin(), xs1.end());
        std::sort(ys1.begin(), ys1.end());
        const auto percentile = [](const QVector<float> &values, double ratio) -> double {
            const int index = qBound(0, static_cast<int>(values.size() * ratio),
                                     values.size() - 1);
            return static_cast<double>(values.at(index));
        };
        m_dataLonLat = QRectF(QPointF(percentile(xs0, 0.02), percentile(ys0, 0.02)),
                             QPointF(percentile(xs1, 0.98), percentile(ys1, 0.98)));
        // 稍作外扩，避免主体范围的边界正好压在画面边上
        const double padX = qMax(m_dataLonLat.width() * 0.08, 0.02);
        const double padY = qMax(m_dataLonLat.height() * 0.08, 0.02);
        m_dataLonLat.adjust(-padX, -padY, padX, padY);
        // “南半球数据范围”在统计时已经相当于同一个框
        m_dataLonLatSouth = m_dataLonLat;
    }

    // 2) 参考带号 = 数据范围中心的带号（卢旺达 → 36）。AR3Map 之后按战术要素覆盖。
    int zone = 36;
    if (m_dataLonLat.isValid() && !m_dataLonLat.isEmpty()) {
        zone = static_cast<int>(std::floor((m_dataLonLat.center().x() + 180.0) / 6.0)) + 1;
    } else if (m_extent.isValid() && !m_extent.isEmpty()) {
        zone = static_cast<int>(std::floor((m_extent.center().x() + 180.0) / 6.0)) + 1;
    }

    // 3) 投影网格覆盖“画布范围 ∪ 数据范围”，留 5% 余量
    QRectF gridRange = m_dataLonLat;
    if (m_extent.isValid() && !m_extent.isEmpty()) {
        gridRange = gridRange.isNull() ? m_extent : gridRange.united(m_extent);
    }
    if (!gridRange.isValid() || gridRange.isEmpty()) {
        gridRange = QRectF(QPointF(28.5, -3.2), QPointF(31.2, -0.8));
    }
    const double marginX = qMax(gridRange.width() * 0.05, 0.05);
    const double marginY = qMax(gridRange.height() * 0.05, 0.05);
    gridRange.adjust(-marginX, -marginY, marginX, marginY);
    m_projector.setLonLatRange(gridRange);
    m_projector.setZone(zone);

    m_stats = Stats();
    m_stats.layersTotal = m_layers.size();
    for (const PzMapLayer &item : m_layers) {
        if (item.usable) {
            ++m_stats.layersUsable;
        }
    }
    for (const LayerCache &cache : m_caches) {
        m_stats.featuresIndexed += cache.index.size();
    }
    m_stats.gridError = m_projector.gridErrorMeters();
    m_stats.gridPoints = m_projector.gridSize();
    m_stats.loadMs = static_cast<int>(timer.elapsed());
    m_loaded = true;
    return true;
}

// ============================================================================
// 解析 .wks
// ============================================================================
void PzBaseMap::parseWorkspace(const QString &wksPath, QString *errorMessage)
{
    QFile file(wksPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage != nullptr) {
            *errorMessage = QStringLiteral("无法读取工作空间 / cannot read %1").arg(wksPath);
        }
        return;
    }

    QXmlStreamReader xml(&file);
    m_extent = QRectF();
    bool haveExtent = false;
    double xmin = 0.0, ymin = 0.0, xmax = 0.0, ymax = 0.0;

    QHash<QString, bool> legendVisible;     // layerid -> visible

    bool inLayer = false;
    bool inExtent = false;
    bool inRenderer = false;
    bool symbolTaken = false;
    bool inSymbol = false;
    bool inSymbolLayer = false;
    bool inCustom = false;
    QString currentClass;
    QHash<QString, QString> propHash;
    PzMapLayer *current = nullptr;
    QString dataSource;
    QString labelingField;      // customproperties 里的 labeling/fieldName（最权威）
    QVector<RawLayerSymbol> rawLayers;

    // 一个 <maplayer> 结束时收尾：数据源、图例可见性、样式
    const auto finalizeLayer = [this](PzMapLayer *layer, const QString &ds,
                                      const QVector<RawLayerSymbol> &raws,
                                      const QHash<QString, bool> &legend) {
        if (layer == nullptr) {
            return;
        }
        if (layer->provider.isEmpty()) {
            layer->provider = QStringLiteral("spatialite");
        }
        readDataSource(layer, ds);
        // 图层名后缀 `_a-b` 决定该层标注的比例尺区间（单位见 kLabelScaleSuffixUnit）
        parseLabelScaleSuffix(layer->name, &layer->labelMinScale, &layer->labelMaxScale);
        const QHash<QString, bool>::const_iterator it = legend.constFind(layer->layerId);
        if (it != legend.constEnd()) {
            layer->legendVisible = it.value();
        }

        // 默认样式（wks 里没写符号时按几何类型给）
        layer->style = PzMapLayerStyle();
        if (layer->geometry == PzMapGeometryPolygon) {
            layer->style.fillColor = QColor(214, 224, 232, 235);
            layer->style.hasFill = true;
            PzMapPen pen;
            pen.color = QColor(94, 106, 116, 255);
            pen.widthMm = 0.26;
            layer->style.pens.append(pen);
        } else if (layer->geometry == PzMapGeometryLine) {
            PzMapPen pen;
            pen.color = QColor(150, 160, 170, 255);
            pen.widthMm = 0.4;
            layer->style.pens.append(pen);
        } else {
            layer->style.hasMarker = true;
            layer->style.markerColor = QColor(230, 90, 90, 255);
            layer->style.markerBorder = QColor(90, 30, 30, 255);
            layer->style.markerSizeMm = 2.0;
        }
        applyRawSymbol(raws, layer->geometry, &layer->style);

        if (layer->style.pens.isEmpty() && !layer->style.hasFill && !layer->style.hasMarker) {
            PzMapPen pen;
            pen.color = QColor(160, 170, 180, 200);
            pen.widthMm = 0.3;
            layer->style.pens.append(pen);
        }
        if (layer->transparency > 0) {
            layer->style.fillColor = withTransparency(layer->style.fillColor, layer->transparency);
            for (PzMapPen &pen : layer->style.pens) {
                pen.color = withTransparency(pen.color, layer->transparency);
            }
            layer->style.markerColor =
                withTransparency(layer->style.markerColor, layer->transparency);
            layer->style.markerBorder =
                withTransparency(layer->style.markerBorder, layer->transparency);
        }
        // 国家面图层（*_adm0）每张只有 1 行整国多边形，wks 图例里默认是关闭的；
    // 如果不放出来，全境视野就只剩 Frontiere 边境线的零星名字（用户反馈"只有 3 个国家名"）。
    if (layer->table.contains(QLatin1String("adm0"), Qt::CaseInsensitive)) {
        layer->legendVisible = true;
    }
    layer->enabled = layer->legendVisible;
    };

    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::StartElement) {
            const QStringRef elementName = xml.name();
            const QXmlStreamAttributes attrs = xml.attributes();

            if (!inLayer) {
                if (elementName == QLatin1String("extent")) {
                    inExtent = true;
                } else if (inExtent && (elementName == QLatin1String("xmin"))) {
                    xmin = xml.readElementText().toDouble();
                    haveExtent = true;
                } else if (inExtent && (elementName == QLatin1String("ymin"))) {
                    ymin = xml.readElementText().toDouble();
                    haveExtent = true;
                } else if (inExtent && (elementName == QLatin1String("xmax"))) {
                    xmax = xml.readElementText().toDouble();
                    haveExtent = true;
                } else if (inExtent && (elementName == QLatin1String("ymax"))) {
                    ymax = xml.readElementText().toDouble();
                    haveExtent = true;
                } else if (elementName == QLatin1String("legendlayerfile")) {
                    const QString id = attrs.value(QLatin1String("layerid")).toString();
                    const bool visible =
                        (attrs.value(QLatin1String("visible")).toString() != QLatin1String("0"));
                    if (!id.isEmpty()) {
                        legendVisible.insert(id, visible);
                    }
                } else if (elementName == QLatin1String("maplayer")) {
                    inLayer = true;
                    m_layers.append(PzMapLayer());
                    current = &m_layers.last();
                    current->index = m_layers.size() - 1;
                    const QString geomAttr = attrs.value(QLatin1String("geometry")).toString();
                    if (geomAttr.compare(QLatin1String("Point"), Qt::CaseInsensitive) == 0) {
                        current->geometry = PzMapGeometryPoint;
                    } else if (geomAttr.compare(QLatin1String("Line"), Qt::CaseInsensitive) == 0) {
                        current->geometry = PzMapGeometryLine;
                    } else if (geomAttr.compare(QLatin1String("Polygon"), Qt::CaseInsensitive) == 0) {
                        current->geometry = PzMapGeometryPolygon;
                    }
                    current->minScale = attrs.value(QLatin1String("minimumScale")).toDouble();
                    current->maxScale = attrs.value(QLatin1String("maximumScale")).toDouble();
                    current->scaleBasedVisibility =
                        (attrs.value(QLatin1String("hasScaleBasedVisibilityFlag")).toString()
                         == QLatin1String("1"));
                    dataSource.clear();
                    propHash.clear();
                    rawLayers.clear();
                    labelingField.clear();
                    symbolTaken = false;
                    inRenderer = false;
                    inSymbol = false;
                    inSymbolLayer = false;
                    inCustom = false;
                }
                continue;
            }

            // ---------------- 图层内部
            if (elementName == QLatin1String("id")) {
                current->layerId = xml.readElementText().trimmed();
            } else if (elementName == QLatin1String("layername")) {
                current->name = xml.readElementText().trimmed();
            } else if (elementName == QLatin1String("datasource")) {
                dataSource = xml.readElementText();
            } else if (elementName == QLatin1String("provider")) {
                current->provider = xml.readElementText().trimmed();
            } else if (elementName == QLatin1String("displayfield")) {
                current->labelField = xml.readElementText().trimmed();
            } else if (elementName == QLatin1String("layerTransparency")) {
                current->transparency = qBound(0, xml.readElementText().trimmed().toInt(), 100);
            } else if (elementName == QLatin1String("renderer-v2")) {
                inRenderer = true;
            } else if (elementName == QLatin1String("symbol") && inRenderer && !symbolTaken) {
                // 只取第一个 symbol（singleSymbol 就一个；RuleRenderer 取第一条规则）
                symbolTaken = true;
                inSymbol = true;
            } else if (elementName == QLatin1String("layer") && inSymbol) {
                inSymbolLayer = true;
                currentClass = attrs.value(QLatin1String("class")).toString();
                propHash.clear();
            } else if (elementName == QLatin1String("prop") && inSymbolLayer) {
                propHash.insert(attrs.value(QLatin1String("k")).toString(),
                                attrs.value(QLatin1String("v")).toString());
            } else if (elementName == QLatin1String("customproperties")) {
                inCustom = true;
            } else if (elementName == QLatin1String("property") && inCustom) {
                const QString key = attrs.value(QLatin1String("key")).toString();
                const QString value = attrs.value(QLatin1String("value")).toString();
                const bool on = (value.compare(QLatin1String("true"), Qt::CaseInsensitive) == 0)
                                || (value == QLatin1String("1"));
                if (key == QLatin1String("labeling/fieldName")) {
                    if (!value.trimmed().isEmpty()) {
                        labelingField = value.trimmed();
                    }
                } else if (key == QLatin1String("labeling/enabled")) {
                    current->labelEnabled = on;
                } else if (key == QLatin1String("labeling/fontSize")) {
                    const int pt = value.toInt();
                    if (pt > 0) {
                        current->labelFontPt = qBound(6, pt, 30);
                    }
                } else if (key == QLatin1String("labeling/fontBold")) {
                    current->labelBold = on;
                } else if (key == QLatin1String("labeling/bufferSize")) {
                    const double pt = value.toDouble();
                    if (pt >= 0.0) {
                        current->labelBufferPt = qBound(0.0, pt, 10.0);
                    }
                } else if (key == QLatin1String("labeling/bufferDraw")) {
                    current->labelBufferOn = on;
                }
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QStringRef elementName = xml.name();
            if (elementName == QLatin1String("extent")) {
                inExtent = false;
            } else if (elementName == QLatin1String("renderer-v2")) {
                inRenderer = false;
            } else if ((elementName == QLatin1String("layer")) && inSymbolLayer) {
                RawLayerSymbol raw;
                raw.cls = currentClass;
                raw.props = propHash;
                rawLayers.append(raw);
                inSymbolLayer = false;
            } else if ((elementName == QLatin1String("symbol")) && inSymbol) {
                inSymbol = false;
            } else if (elementName == QLatin1String("customproperties")) {
                inCustom = false;
            } else if ((elementName == QLatin1String("maplayer")) && inLayer) {
                inLayer = false;
                // QGIS 的 labeling/fieldName 比 <displayfield> 权威；wks 里 customproperties
                // 出现在 displayfield 之前，不单独保存就会被后者覆盖（B_adm1 的 NAME_1 会被
                // 覆盖成不存在的 name_0）。
                if (!labelingField.isEmpty()) {
                    current->labelField = labelingField;
                }
                finalizeLayer(current, dataSource, rawLayers, legendVisible);
                current = nullptr;
                dataSource.clear();
                rawLayers.clear();
                labelingField.clear();
            }
        }
    }

    if (xml.hasError() && (errorMessage != nullptr)) {
        *errorMessage = QStringLiteral("工作空间 XML 解析失败 / malformed workspace (%1:%2): %3")
                            .arg(xml.lineNumber())
                            .arg(xml.columnNumber())
                            .arg(xml.errorString());
    }

    if (haveExtent && (xmax > xmin) && (ymax > ymin)) {
        m_extent = QRectF(QPointF(xmin, ymin), QPointF(xmax, ymax)).normalized();
    }
}

void PzBaseMap::readDataSource(PzMapLayer *layer, const QString &dataSource)
{
    if (layer == nullptr) {
        return;
    }
    // dbname='Rwanda.sqlite' table="B_location" (Geometry) sql="place" = 'city'
    QString dbName;
    QRegularExpressionMatch match =
        QRegularExpression(QStringLiteral("dbname\\s*=\\s*'([^']*)'")).match(dataSource);
    if (!match.hasMatch()) {
        match = QRegularExpression(QStringLiteral("dbname\\s*=\\s*\"([^\"]*)\""))
                    .match(dataSource);
    }
    if (match.hasMatch()) {
        dbName = match.captured(1).trimmed();
    }

    const QRegularExpressionMatch tableMatch =
        QRegularExpression(QStringLiteral("table\\s*=\\s*\"([^\"]*)\"\\s*\\(([^)]*)\\)"))
            .match(dataSource);
    if (tableMatch.hasMatch()) {
        layer->table = tableMatch.captured(1).trimmed();
        layer->geometryColumn = tableMatch.captured(2).trimmed();
    }

    // sql= 之后全是属性过滤条件（XML 实体已解码，例如 "Eating&amp;Drinking" → "Eating&Drinking"）
    const int sqlPos = dataSource.indexOf(QLatin1String("sql="));
    if (sqlPos >= 0) {
        layer->sqlFilter = dataSource.mid(sqlPos + 4).trimmed();
    }

    layer->dbName = dbName;
}

// ============================================================================
// 图层可用性检查
// ============================================================================
void PzBaseMap::resolveLayers()
{
    if (m_db == nullptr) {
        for (PzMapLayer &item : m_layers) {
            item.usable = false;
            item.problem = QStringLiteral("database unavailable");
        }
        return;
    }

    QHash<QString, QSet<QString> > columns;
    int missingTables = 0;
    int badColumns = 0;
    for (PzMapLayer &item : m_layers) {
        item.usable = true;
        item.problem.clear();
        if (item.table.isEmpty() || item.geometryColumn.isEmpty()) {
            item.usable = false;
            item.problem = QStringLiteral("cannot parse datasource");
            ++badColumns;
            continue;
        }
        if (!columns.contains(item.table)) {
            QSet<QString> cols;
            QSqlQuery query(*m_db);
            if (query.exec(QStringLiteral("PRAGMA table_info(\"%1\")").arg(item.table))) {
                while (query.next()) {
                    cols.insert(query.value(1).toString());
                }
            }
            if (cols.isEmpty()) {
                // PRAGMA 在表名是关键字等情况下可能返回空，再用 sqlite_master 确认
                cols.clear();
                cols.insert(QStringLiteral("\x01__missing__"));
                QSqlQuery check(*m_db);
                check.prepare(QStringLiteral(
                    "SELECT count(*) FROM sqlite_master WHERE type IN ('table','view') AND name = ?"));
                check.addBindValue(item.table);
                if (check.exec() && check.next() && (check.value(0).toInt() > 0)) {
                    cols.clear();
                    QSqlQuery info(*m_db);
                    if (info.exec(QStringLiteral("PRAGMA table_info(\"%1\")").arg(item.table))) {
                        while (info.next()) {
                            cols.insert(info.value(1).toString());
                        }
                    }
                }
            }
            columns.insert(item.table, cols);
        }
        const QSet<QString> &cols = columns.value(item.table);
        if (cols.contains(QStringLiteral("\x01__missing__"))) {
            item.usable = false;
            item.problem = QStringLiteral("table \"%1\" not found").arg(item.table);
            // 等高线表在裁剪数据库时被删掉了（wks 里还留着引用），按“静默跳过”处理，
            // 不在状态栏报警；其它表缺失才算异常。
            const bool knownRemoved = item.table.startsWith(QLatin1String("Contours"))
                                      || item.table.contains(QLatin1String("Contours"));
            if (!knownRemoved) {
                ++missingTables;
            }
            continue;
        }
        if (!cols.contains(item.geometryColumn)) {
            item.usable = false;
            item.problem = QStringLiteral("geometry column \"%1\" not found in \"%2\"")
                               .arg(item.geometryColumn, item.table);
            ++badColumns;
            continue;
        }
        if (!item.sqlFilter.isEmpty()) {
            QSqlQuery probe(*m_db);
            const QString sql = QStringLiteral("SELECT 1 FROM \"%1\" WHERE %2 LIMIT 1")
                                    .arg(item.table, item.sqlFilter);
            if (!probe.exec(sql)) {
                item.usable = false;
                item.problem = QStringLiteral("sql filter rejected: %1")
                                   .arg(probe.lastError().text());
                ++badColumns;
                continue;
            }
        }

        // ---- 标注字段解析 / 回退 -------------------------------------------------
        // 先给图层分类：只有 Country/Province/District/Place/Water 这五类才可能标注，
        // 道路/铁路（None）及其它图层（Other）直接清掉标注字段，连 SELECT 都不做。
        const PzLabelKind kind = classifyLabelKind(item);
        // 国家名（*_adm0）在 wks 里 labeling 全部是关闭的，这里特例强制打开，
        // 字号 +2、加粗，字段仍按 name_engli → name_local → name 回退。
        if (kind == PzLabelKind::Country) {
            item.labelEnabled = true;
            item.labelFontPt = qBound(6, item.labelFontPt + 2, 30);
            item.labelBold = true;
        }
        if (!labelKindWanted(kind)) {
            item.labelField.clear();
        } else {
            if (!item.labelField.isEmpty()) {
                const QString actual = findColumnIgnoreCase(cols, item.labelField);
                if (actual.isEmpty() || isIdLikeColumn(actual)) {
                    item.labelField.clear();   // 列不存在，或只是 PKUID/OBJECTID 这类记录编号
                } else {
                    item.labelField = actual;
                }
            }
            if (item.labelEnabled && item.labelField.isEmpty()) {
                item.labelField = pickLabelField(cols, kind);
            }
        }
    }

    if (missingTables > 0) {
        warn(QStringLiteral("底图：%1 个图层的数据表不存在，已跳过（等高线层在裁剪时已删除）"
                            " / %1 layer table(s) missing, skipped")
                 .arg(missingTables));
    }
    if (badColumns > 0) {
        warn(QStringLiteral("底图：%1 个图层的几何列/过滤条件不可用，已跳过"
                            " / %1 layer(s) skipped (geometry column or sql filter)")
                 .arg(badColumns));
    }
}

// ============================================================================
// 要素索引：只读 BLOB 前 38 字节里的 MBR
// ============================================================================
void PzBaseMap::buildFeatureIndex(int index)
{
    if ((index < 0) || (index >= m_layers.size()) || (index >= m_caches.size())) {
        return;
    }
    LayerCache &cache = m_caches[index];
    if (cache.indexBuilt) {
        return;
    }
    cache.indexBuilt = true;
    const PzMapLayer &item = m_layers.at(index);
    if (!item.usable || (m_db == nullptr)) {
        return;
    }

    QString sql = QStringLiteral("SELECT rowid, substr(\"%1\", 1, 48) FROM \"%2\"")
                      .arg(item.geometryColumn, item.table);
    if (!item.sqlFilter.isEmpty()) {
        sql += QStringLiteral(" WHERE ") + item.sqlFilter;
    }

    QSqlQuery query(*m_db);
    query.setForwardOnly(true);
    if (!query.exec(sql)) {
        cache.indexFailed = true;
        warn(QStringLiteral("底图：图层 %1 建索引失败（%2），改为逐帧全表扫描"
                            " / %1: index failed (%2), falling back to full scan")
                 .arg(item.name, query.lastError().text()));
        return;
    }
    cache.index.reserve(256);
    QRectF box;
    QRectF boxSouth;
    while (query.next()) {
        const qlonglong rowId = query.value(0).toLongLong();
        const QByteArray header = query.value(1).toByteArray();
        FeatureIndex feature;
        feature.rowId = rowId;
        QRectF mbr;
        if (!peekMbr(header, &mbr)) {
            // 没有 MBR（头部不可识别）：放进一个“到处都算相交”的框，绝不漏画
            feature.minx = -1.0e9f;
            feature.miny = -1.0e9f;
            feature.maxx = 1.0e9f;
            feature.maxy = 1.0e9f;
            cache.index.append(feature);
            continue;
        }
        feature.minx = static_cast<float>(mbr.left());
        feature.miny = static_cast<float>(mbr.top());
        feature.maxx = static_cast<float>(mbr.right());
        feature.maxy = static_cast<float>(mbr.bottom());
        cache.index.append(feature);

        // 数据范围只统计“看起来是经纬度”的要素，避免把误用米制坐标的表算进来
        if ((mbr.left() >= -180.0) && (mbr.right() <= 180.0)
            && (mbr.top() >= -90.0) && (mbr.bottom() <= 90.0)
            && (mbr.width() > 0.0) && (mbr.height() > 0.0)) {
            if (box.isNull()) {
                box = mbr;
            } else {
                box.setLeft(qMin(box.left(), mbr.left()));
                box.setRight(qMax(box.right(), mbr.right()));
                box.setTop(qMin(box.top(), mbr.top()));
                box.setBottom(qMax(box.bottom(), mbr.bottom()));
            }
            // 南半球部分单独记一份：BLtoXY 在赤道处有 1e7 米跳变，默认视野只能用
            // 一个半球算，否则 sceneRect 会横跨 1000 万米、什么都不显示。
            if (mbr.bottom() <= 0.0) {
                if (boxSouth.isNull()) {
                    boxSouth = mbr;
                } else {
                    boxSouth.setLeft(qMin(boxSouth.left(), mbr.left()));
                    boxSouth.setRight(qMax(boxSouth.right(), mbr.right()));
                    boxSouth.setTop(qMin(boxSouth.top(), mbr.top()));
                    boxSouth.setBottom(qMax(boxSouth.bottom(), mbr.bottom()));
                }
            }
        }
    }
    cache.dataLonLat = box;
    cache.dataLonLatSouth = boxSouth;
}

// ============================================================================
// 视口裁剪 + 每层路径缓存
// ============================================================================
bool PzBaseMap::isVisibleAt(const PzMapLayer &layer, double scale) const
{
    if (!layer.enabled || !layer.usable) {
        return false;
    }
    if (layer.scaleBasedVisibility && (scale > 0.0)) {
        if ((scale < layer.minScale) || (scale > layer.maxScale)) {
            return false;
        }
    }
    return true;
}

// ============================================================================
// 标注可见性：按“图层类别 × 比例尺”分级（取代原来“行政面任何比例尺、点 1:20 万”的规则）
//   1) 图层必须可用、labeling 开着、且能取到标注字段；
//   2) 类别必须是 Country/Province/District/Place/Water（道路/铁路/其它一律不标）；
//   3) 比例尺分母 scale 落在该类别的区间内（区间严格互斥，见文件顶部的常量）：
//        Country  : scale >= 1:150 万            （放大越过 1:150 万后自动消失）
//        Province : 1:30 万  ~ 1:150 万
//        District : 1:8 万   ~ 1:30 万
//        Place    : <= 1:50 万（且 >= 1:2000，防极端放大刷屏）
//        Water    : <= 1:25 万（且 >= 1:2000）
//   4) 图层名后缀 `_a-b` 解析出的 [labelMinScale, labelMaxScale] 与上面取**交集**。
bool PzBaseMap::labelVisibleAt(const PzMapLayer &layer, double scale) const
{
    if (!layer.usable || !layer.labelEnabled || layer.labelField.isEmpty()) {
        return false;
    }
    const PzLabelKind kind = classifyLabelKind(layer);
    if (!labelKindWanted(kind)) {
        return false;
    }
    bool inBand = false;
    switch (kind) {
    case PzLabelKind::Country:
        inBand = (scale >= kCountryMinScale);
        break;
    case PzLabelKind::Province:
        inBand = (scale >= kProvinceMinScale) && (scale <= kProvinceMaxScale);
        break;
    case PzLabelKind::District:
        inBand = (scale >= kDistrictMinScale) && (scale <= kDistrictMaxScale);
        break;
    case PzLabelKind::Place:
        inBand = (scale <= kPlaceMaxScale) && (scale >= kLabelMinScaleGuard);
        break;
    case PzLabelKind::Water:
        inBand = (scale <= kWaterMaxScale) && (scale >= kLabelMinScaleGuard);
        break;
    default:
        return false;
    }
    if (!inBand) {
        return false;
    }
    // 图层名后缀区间（万为单位）与类别区间取交集
    if (layer.labelMaxScale > 0.0) {
        if ((scale < layer.labelMinScale) || (scale > layer.labelMaxScale)) {
            return false;
        }
    }
    return true;
}

bool PzBaseMap::fetchGeometries(int index, const QVector<int> &positions,
                                QVector<QByteArray> *blobs, QVector<QString> *labels)
{
    blobs->clear();
    labels->clear();
    if (m_db == nullptr) {
        return false;
    }
    const PzMapLayer &item = m_layers.at(index);
    LayerCache &cache = m_caches[index];
    const int total = positions.size();
    const bool wantLabels = !item.labelField.isEmpty();
    const int batch = 300;
    for (int start = 0; start < total; start += batch) {
        const int count = qMin(batch, total - start);
        QString sql = QStringLiteral("SELECT rowid, \"%1\"").arg(item.geometryColumn);
        if (wantLabels) {
            sql += QStringLiteral(", \"%1\"").arg(item.labelField);
        }
        sql += QStringLiteral(" FROM \"%1\" WHERE rowid IN (").arg(item.table);
        for (int i = 0; i < count; ++i) {
            sql += (i == 0) ? QStringLiteral("?") : QStringLiteral(",?");
        }
        sql += QLatin1Char(')');
        QSqlQuery query(*m_db);
        query.setForwardOnly(true);
        if (!query.prepare(sql)) {
            return false;
        }
        for (int i = 0; i < count; ++i) {
            query.addBindValue(cache.index.at(positions.at(start + i)).rowId);
        }
        if (!query.exec()) {
            return false;
        }
        QHash<qlonglong, int> slotIndex;
        for (int i = 0; i < count; ++i) {
            slotIndex.insert(cache.index.at(positions.at(start + i)).rowId, start + i);
        }
        while (query.next()) {
            const qlonglong rowId = query.value(0).toLongLong();
            const QHash<qlonglong, int>::const_iterator it = slotIndex.constFind(rowId);
            if (it == slotIndex.constEnd()) {
                continue;
            }
            if (blobs->size() <= it.value()) {
                blobs->resize(it.value() + 1);
                if (wantLabels) {
                    labels->resize(it.value() + 1);
                }
            }
            (*blobs)[it.value()] = query.value(1).toByteArray();
            if (wantLabels) {
                (*labels)[it.value()] = query.value(2).toString();
            }
        }
    }
    return true;
}

void PzBaseMap::ensureCache(int index, const QRectF &sceneRect, double scale)
{
    if ((index < 0) || (index >= m_layers.size()) || (index >= m_caches.size())) {
        return;
    }
    LayerCache &cache = m_caches[index];
    const PzMapLayer &item = m_layers.at(index);
    if (!cache.indexBuilt) {
        buildFeatureIndex(index);
    }

    // scale = 比例尺分母（和 AR3Map 状态栏同一个约定）
    const double metersPerPixel = 0.0254 * qMax(scale, 1.0) / 96.0;
    const double pixelScene = metersPerPixel;
    // 点/线/面统一由 labelVisibleAt() 决定（图层类别 × 比例尺分级 + 后缀区间取交集）
    const bool wantLabels = labelVisibleAt(item, scale)
                           && !qEnvironmentVariableIsSet("PZ_MAP_NO_LABELS");

    if (cache.built && cache.builtRect.contains(sceneRect)
        && (cache.builtWithLabels == wantLabels)) {
        return;
    }

    const double margin = qMax(sceneRect.width(), sceneRect.height()) * kCacheMargin * 0.5;
    const QRectF buildRect = sceneRect.adjusted(-margin, -margin, margin, margin);

    cache.path = QPainterPath();
    cache.path.setFillRule(Qt::OddEvenFill);
    cache.points.clear();
    cache.labels.clear();
    cache.features = 0;
    cache.vertices = 0;
    cache.built = true;
    cache.builtRect = buildRect;
    cache.builtWithLabels = wantLabels;
    m_pointKeys.clear();

    if (cache.index.isEmpty()) {
        return;
    }

    // 要素级裁剪：要素 MBR 投到场景坐标，和 buildRect 比一次
    QVector<int> hits;
    hits.reserve(qMin(cache.index.size(), 8192));
    const bool pointLayer = (item.geometry == PzMapGeometryPoint);
    for (int i = 0; i < cache.index.size(); ++i) {
        const FeatureIndex &feature = cache.index.at(i);
        if (feature.minx <= -1.0e8f) {
            hits.append(i);     // 头部不认识、没有 MBR：不敢裁，一律画
            continue;
        }
        if (std::fabs(static_cast<double>(feature.minx)) > 1.0e6) {
            continue;   // 米制坐标的表（DRC_Bac / DRC_Gare 等），不是经纬度
        }
        QRectF mapped;
        if (pointLayer) {
            mapped = QRectF(m_projector.map(feature.minx, feature.miny), QSizeF(0.0, 0.0));
        } else {
            const QRectF lonlat(feature.minx, feature.miny,
                                static_cast<double>(feature.maxx) - feature.minx,
                                static_cast<double>(feature.maxy) - feature.miny);
            if (!std::isfinite(lonlat.left()) || !std::isfinite(lonlat.top())) {
                continue;
            }
            mapped = m_projector.mapRect(lonlat);
        }
        if (rectsIntersect(mapped, buildRect)) {
            hits.append(i);
        }
    }
    if (hits.isEmpty()) {
        return;
    }

    // 兜底：无法按 rowid 取行时全表扫一遍
    if (cache.indexFailed) {
        QSqlQuery query(*m_db);
        QString sql = QStringLiteral("SELECT \"%1\"").arg(item.geometryColumn);
        sql += QStringLiteral(" FROM \"%1\"").arg(item.table);
        if (!item.sqlFilter.isEmpty()) {
            sql += QStringLiteral(" WHERE ") + item.sqlFilter;
        }
        if (query.exec(sql)) {
            while (query.next()) {
                addGeometry(index, query.value(0).toByteArray(), &cache, buildRect,
                            QString(), pixelScene);
            }
        }
        return;
    }

    QVector<QByteArray> blobs;
    QVector<QString> labels;
    if (!fetchGeometries(index, hits, &blobs, &labels)) {
        warn(QStringLiteral("底图：图层 %1 读取几何失败 / %1: cannot read geometry").arg(item.name));
        return;
    }
    for (int i = 0; i < blobs.size(); ++i) {
        const QString text = (wantLabels && (i < labels.size())) ? labels.at(i) : QString();
        addGeometry(index, blobs.at(i), &cache, buildRect, text, pixelScene);
    }
    if (cache.features > 0) {
        m_lastSceneRect = sceneRect;
        m_lastScale = scale;
    }
}

void PzBaseMap::addGeometry(int layerIndex, const QByteArray &blob, LayerCache *cache,
                            const QRectF &buildRect, const QString &label, double pixelScene)
{
    Q_UNUSED(buildRect)
    if ((cache == nullptr) || blob.isEmpty()) {
        return;
    }
    const PzMapLayer &item = m_layers.at(layerIndex);

    // ---- 解码（三级容错）
    PzRawGeometry raw;
    bool mbrLikeLonLat = false;
    bool decoded = decodeSpatiaLiteBlob(blob, &raw, &mbrLikeLonLat);
    if (!decoded) {
        raw = PzRawGeometry();
        const uchar *data = reinterpret_cast<const uchar *>(blob.constData());
        const int size = blob.size();
        if ((size > 45) && (blob.at(0) == char(0x00)) && (blob.at(1) == char(0x01))
            && (blob.at(38) == char(0x7C))) {
            int offset = 39;
            decoded = decodeWkbGeometry(data, size, &offset, &raw, 0);
        }
        if (!decoded) {
            for (int start = 0; (start < size) && !decoded; start += 6) {
                int offset = start;
                PzRawGeometry attempt;
                if (decodeWkbGeometry(data, size, &offset, &attempt, 0)) {
                    raw = attempt;
                    decoded = true;
                }
            }
        }
        if (!decoded) {
            ++m_stats.geometryFailures;
            return;
        }
    } else if (mbrLikeLonLat) {
        // 坐标合理性：必须在经纬度范围内（米制坐标的表在这里被挡掉）
        const QRectF box = raw.bbox;
        if ((box.left() < -180.5) || (box.right() > 180.5)
            || (box.top() < -90.5) || (box.bottom() > 90.5)) {
            ++m_stats.geometryFailures;
            return;
        }
    }

    ++cache->features;
    cache->vertices += raw.vertices;
    ++m_stats.featuresParsed;
    m_stats.verticesParsed += raw.vertices;

    // ---- 投影 + 写路径
    if (raw.kind == PzMapGeometryPoint) {
        const double cell = qMax(pixelScene * 2.0, 1.0e-9);
        bool labelAdded = false;        // 一个要素最多 1 条标注（MultiPoint 也只标一次）
        for (const QPointF &lonlat : raw.points) {
            const QPointF scene = m_projector.map(lonlat.x(), lonlat.y());
            const quint64 key = (static_cast<quint64>(
                                     static_cast<quint32>(static_cast<qint32>(qRound64(scene.x() / cell))))
                                 << 32)
                                | static_cast<quint32>(static_cast<qint32>(qRound64(scene.y() / cell)));
            if (m_pointKeys.contains(key)) {
                continue;   // 同 2 像素栅格里已经有点了
            }
            m_pointKeys.insert(key);
            cache->points.append(scene);
            if (!labelAdded && !label.isEmpty() && (cache->labels.size() < kMaxLabelsPerLayer)) {
                cache->labels.append(qMakePair(scene, label));
                labelAdded = true;
            }
            if (cache->points.size() >= kMaxPointsPerLayer) {
                return;
            }
        }
        return;
    }

    const double minStep = pixelScene * 0.5;
    const double minStep2 = minStep * minStep;

    if (raw.kind == PzMapGeometryLine) {
        // 标注位置用包围盒中心；同时统计最长子路径长度，碎小线段不标（避免刷屏）。
        double longest = 0.0;
        QRectF projectedBox;
        for (const QPolygonF &line : raw.lines) {
            if (line.isEmpty()) {
                continue;
            }
            QPointF last = m_projector.map(line.first().x(), line.first().y());
            if (std::isfinite(last.x()) && std::isfinite(last.y())) {
                projectedBox |= QRectF(last, QSizeF(0.0, 0.0));
            }
            cache->path.moveTo(last);
            double length = 0.0;
            for (int i = 1; i < line.size(); ++i) {
                const QPointF scene = m_projector.map(line.at(i).x(), line.at(i).y());
                const double dx = scene.x() - last.x();
                const double dy = scene.y() - last.y();
                const double d2 = dx * dx + dy * dy;
                if (d2 > kBreakDistance * kBreakDistance) {
                    cache->path.moveTo(scene);     // 跳变：断开重起
                    last = scene;
                    continue;
                }
                if (d2 < minStep2) {
                    continue;                      // 抽稀
                }
                cache->path.lineTo(scene);
                if (std::isfinite(scene.x()) && std::isfinite(scene.y())) {
                    projectedBox |= QRectF(scene, QSizeF(0.0, 0.0));
                }
                length += std::sqrt(d2);
                last = scene;
            }
            if (length > longest) {
                longest = length;
            }
        }
        const bool pzNoAppendLine = (qEnvironmentVariable("PZ_MAP_NO_LABELS") == QLatin1String("3"));
        if (!pzNoAppendLine && !label.isEmpty() && (longest >= pixelScene * 15.0)
            && (cache->labels.size() < kMaxLabelsPerLayer)) {
            const QPointF pos = projectedBox.center();
            if (std::isfinite(pos.x()) && std::isfinite(pos.y())) {
                cache->labels.append(qMakePair(pos, label));
            }
        }
        return;
    }

    if (raw.kind == PzMapGeometryPolygon) {
        QRectF featureBox;
        bool haveBox = false;
        QPolygonF labelRing;            // 面积最大的环，用于判断“标注点是否落在面内”
        double labelRingArea = -1.0;
        QPointF labelRingFirst;
        for (const QPolygonF &ring : raw.rings) {
            if (ring.size() < 3) {
                continue;
            }
            // 先投影+抽稀到临时数组；如果环里出现“跳变”（跨赤道/跨带），整环丢弃。
            // 半个环闭合后会填出一条贯穿全图的假色带，比不画更糟。
            QPolygonF projected;
            projected.reserve(ring.size());
            bool broken = false;
            QPointF last = m_projector.map(ring.first().x(), ring.first().y());
            projected.append(last);
            for (int i = 1; i < ring.size(); ++i) {
                const QPointF scene = m_projector.map(ring.at(i).x(), ring.at(i).y());
                const double dx = scene.x() - last.x();
                const double dy = scene.y() - last.y();
                const double d2 = dx * dx + dy * dy;
                if (d2 > kBreakDistance * kBreakDistance) {
                    broken = true;
                    break;
                }
                if (d2 < minStep2) {
                    continue;
                }
                projected.append(scene);
                last = scene;
            }
            if (broken || (projected.size() < 3)) {
                continue;
            }
            cache->path.moveTo(projected.first());
            for (int i = 1; i < projected.size(); ++i) {
                cache->path.lineTo(projected.at(i));
            }
            const double dx = last.x() - projected.first().x();
            const double dy = last.y() - projected.first().y();
            if ((dx * dx + dy * dy) < 1.0) {
                cache->path.closeSubpath();
            }

            const QRectF ringBox = projected.boundingRect();
            if (!haveBox) {
                featureBox = ringBox;
                haveBox = true;
            } else {
                featureBox |= ringBox;
            }
            const double area = ringBox.width() * ringBox.height();
            if (area > labelRingArea) {
                labelRingArea = area;
                labelRingFirst = projected.first();
            }
        }

        // 面标注：包围盒中心；落在面外时在中心附近试 4 个点，仍不行就用
        // 最大环的第一个顶点。包围盒对角线太小的碎面不标。
        const bool pzNoAppendPoly = (qEnvironmentVariable("PZ_MAP_NO_LABELS") == QLatin1String("3"));
        if (!pzNoAppendPoly && !label.isEmpty() && haveBox && (labelRingArea >= 0.0)
            && (cache->labels.size() < kMaxLabelsPerLayer)) {
            const double diag = std::sqrt(featureBox.width() * featureBox.width()
                                          + featureBox.height() * featureBox.height());
            if (diag >= pixelScene * 20.0) {
                // 不再用 QPainterPath::contains 做面内判断：对上千顶点的国家/省面每帧调用
                // 非常慢，而且脏几何会让它读越界内存（实测崩溃点之一）。直接用最大环包围盒中心，
                // 凹形面可能稍微偏一点，但稳定、快。
                const QPointF pos = m_projector.mapRect(raw.bbox).center();
                if (std::isfinite(pos.x()) && std::isfinite(pos.y())) {
                    cache->labels.append(qMakePair(pos, label));
                }
            }
        }
    }
    Q_UNUSED(item)
}

// ============================================================================
// 绘制
// ============================================================================
void PzBaseMap::drawLayer(QPainter *painter, const PzMapLayer &layer, const LayerCache &cache)
{
    const PzMapLayerStyle &style = layer.style;
    const bool hasPath = !cache.path.isEmpty();
    const bool hasPoints = !cache.points.isEmpty();

    // 点优先按缓存内容判断（wks 的 geometry 属性偶尔和实际数据不一致）
    if (hasPoints) {
        const qreal radius = qMax(style.markerSizeMm, 0.8) * kPxPerMm * 0.5 * m_pixelScene;
        QColor markerFill = style.markerColor;
        if (!markerFill.isValid()) {
            markerFill = QColor(230, 90, 90, 255);
        }
        markerFill = dimPenColor(markerFill);
        if (radius <= 1.2) {
            // 太小了就画点，省得构造上千个小路径
            QPen pen(QColor(markerFill.rgb()));
            pen.setCapStyle(Qt::RoundCap);
            pen.setWidthF(qMax(1.8, radius * 2.0));
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            painter->drawPoints(cache.points.constData(), cache.points.size());
            return;
        }
        QColor border = style.markerBorder;
        if (!border.isValid()) {
            border = markerFill.darker(160);
        }
        border = dimPenColor(border);
        QPen pen(border);
        pen.setCosmetic(true);
        pen.setWidthF(0.9);
        const QPainterPath templ = markerTemplate(style.markerShape);
        const QPainterPath scaled = QTransform::fromScale(radius, radius).map(templ);
        QPainterPath markers;
        for (const QPointF &p : cache.points) {
            markers.addPath(scaled.translated(p));
        }
        painter->setBrush(QBrush(markerFill));
        painter->setPen(pen);
        painter->drawPath(markers);
        return;
    }

    if (!hasPath) {
        return;
    }

    if (layer.geometry == PzMapGeometryPolygon) {
        if (style.hasFill && style.fillColor.isValid() && (style.fillColor.alpha() > 0)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QBrush(dimFillColor(style.fillColor)));
            painter->drawPath(cache.path);
        }
    }
    painter->setBrush(Qt::NoBrush);
    if (style.pens.isEmpty()) {
        QPen pen(QColor(150, 160, 170, 210));
        pen.setCosmetic(true);
        pen.setWidthF(0.8);
        painter->setPen(pen);
        painter->drawPath(cache.path);
        return;
    }
    for (const PzMapPen &penSpec : style.pens) {
        if (penSpec.style == Qt::NoPen || !penSpec.color.isValid()) {
            continue;
        }
        QPen pen(dimPenColor(penSpec.color));
        pen.setCosmetic(true);
        pen.setWidthF(qMax(0.6, penSpec.widthMm * kPxPerMm));
        pen.setStyle(penSpec.style);
        painter->setPen(pen);
        painter->drawPath(cache.path);
    }
}

void PzBaseMap::renderTo(QPainter *painter, const QRectF &sceneRect, double scale)
{
    if (!m_loaded || (painter == nullptr)) {
        return;
    }
    const QRectF rect = sceneRect.normalized();
    if (rect.isEmpty()) {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    m_pixelScene = 0.0254 * qMax(scale, 1.0) / 96.0;
    m_stats.layersDrawn = 0;
    m_stats.pathElements = 0;
    m_stats.pointSymbols = 0;
    m_stats.labelsDrawn = 0;
    m_stats.labelsCountry = 0;
    m_stats.labelsProvince = 0;
    m_stats.labelsDistrict = 0;
    m_stats.labelsPlace = 0;
    m_stats.labelsWater = 0;
    m_stats.labelsFiltered = 0;
    m_lastLabelTexts.clear();

    // 先收集所有图层的标注，再按“国家 > 省 > 区县 > 地名 > 水系”排序后统一裁到
    // kMaxLabels，避免密集 POI 把国家、省名挤掉（原来按图层顺序先到先得）。
    struct PendingLabel {
        QPointF pos;
        QString text;
        const PzMapLayer *layer;
        PzLabelKind kind;
        int priority;
    };
    QVector<PendingLabel> pendingLabels;
    // 临时二分开关：1=完全不启用标注（缓存也不带）；2=缓存带标注但不收集不绘制；其它=正常
    const QString pzLabelMode = qEnvironmentVariable("PZ_MAP_NO_LABELS");
    const bool labelsEnabled = (pzLabelMode != QLatin1String("1"));
    const bool labelsCollect = labelsEnabled && (pzLabelMode != QLatin1String("2"));

    for (int i = 0; i < m_layers.size(); ++i) {
        const PzMapLayer &layer = m_layers.at(i);
        if (!isVisibleAt(layer, scale)) {
            continue;
        }
        ensureCache(i, rect, scale);
        const LayerCache &cache = m_caches.at(i);
        if (cache.path.isEmpty() && cache.points.isEmpty()) {
            continue;
        }
        // *_adm0 图层只用来出国家名（见 finalizeLayer 里的强制启用）：
        // 它们的填充样式彼此不一致（T_adm0 是蓝色实心，其余是透明），
        // 直接画会出现"只有坦桑尼亚是蓝底"的怪现象，所以只取标注、不画几何。
        const bool labelOnlyLayer = layer.table.contains(QLatin1String("adm0"), Qt::CaseInsensitive);
        if (!labelOnlyLayer) {
            drawLayer(painter, layer, cache);
        }
        ++m_stats.layersDrawn;
        m_stats.pathElements += cache.path.elementCount();
        m_stats.pointSymbols += cache.points.size();

        if (labelsCollect && !cache.labels.isEmpty()) {
            const PzLabelKind kind = classifyLabelKind(layer);
            int taken = 0;
            for (const auto &entry : cache.labels) {
                if (taken >= kMaxLabelsPerLayer) {
                    break;
                }
                if (!rect.contains(entry.first)) {
                    // 国家/省面可能很大，包围盒中心落在视野外（例如刚果金）；
                    // 这类标注把位置夹到视野边缘，避免"看得见国土却看不到国名"。
                    const PzLabelKind edgeKind = classifyLabelKind(layer);
                    if ((edgeKind != PzLabelKind::Country) && (edgeKind != PzLabelKind::Province)) {
                        continue;
                    }
                    const QPointF clamped(qBound(rect.left() + 1.0, entry.first.x(), rect.right() - 1.0),
                                          qBound(rect.top() + 1.0, entry.first.y(), rect.bottom() - 1.0));
                    PendingLabel pending;
                    pending.pos = clamped;
                    pending.text = entry.second.trimmed();
                    pending.layer = &layer;
                    pending.kind = edgeKind;
                    pending.priority = labelPriority(edgeKind);
                    if (isMeaningfulLabelText(pending.text)) {
                        pendingLabels.append(pending);
                        ++taken;
                    }
                    continue;
                }
                // 文本过滤：纯数字 / RN 20 这类道路编号 / http、null、N/A / 单字符
                if (!isMeaningfulLabelText(entry.second)) {
                    ++m_stats.labelsFiltered;
                    continue;
                }
                PendingLabel pending;
                pending.pos = entry.first;
                pending.text = entry.second.trimmed();
                pending.layer = &layer;
                pending.kind = kind;
                pending.priority = labelPriority(kind);
                pendingLabels.append(pending);
                ++taken;
            }
        }
    }

    std::stable_sort(pendingLabels.begin(), pendingLabels.end(),
                     [](const PendingLabel &a, const PendingLabel &b) {
                         return a.priority < b.priority;
                     });
    if (pendingLabels.size() > kMaxLabels) {
        pendingLabels.resize(kMaxLabels);
    }

    // 标注：屏幕字号（磅→像素 + 随缩放增强），临时清零世界变换，按设备坐标画
    if (labelsCollect && !pendingLabels.isEmpty()) {
        const QTransform toDevice = painter->worldTransform();
        painter->save();
        painter->resetTransform();
        painter->setBrush(Qt::NoBrush);
        // 视野越近（scale 越小）字号越大，1.0~1.55 倍。
        const double boost = qBound(1.0,
                                    1.0 + 0.35 * std::log10(500000.0 / qMax(scale, 1.0)),
                                    1.55);
        // 标注避让：用实际文字包围盒（随字号变化）两两判交。最多 700 条，
        // O(n^2) 只有几十万次矩形比较；比原来的 80x16 固定栅格可靠。
        QVector<QRectF> placed;
        placed.reserve(pendingLabels.size());
        for (const PendingLabel &label : pendingLabels) {
            if (label.text.isEmpty() || (label.layer == nullptr)) {
                continue;
            }
            const int px = qRound(qBound(10.0,
                                         label.layer->labelFontPt * 4.0 / 3.0 * boost
                                             * m_labelSizeFactor,
                                         28.0));
            QFont font = painter->font();
            font.setPixelSize(px);
            font.setBold(label.layer->labelBold);
            painter->setFont(font);
            const QFontMetricsF metrics(font);
            const QRectF textBounds = metrics.boundingRect(label.text);

            const QPointF device = toDevice.map(label.pos);
            QPointF anchor;
            if (label.layer->geometry == PzMapGeometryPoint) {
                anchor = device + QPointF(5.0, -4.0);   // 点：文字放符号右上方
            } else {
                // 线/面：以标注点为中心（水平居中、垂直基线校正）
                anchor = QPointF(device.x() - textBounds.width() / 2.0 - textBounds.left(),
                                 device.y()
                                     + (metrics.ascent() - metrics.descent()) / 2.0);
            }
            const QRectF occupied(anchor.x() + textBounds.left() - 2.0,
                                  anchor.y() + textBounds.top() - 2.0,
                                  textBounds.width() + 4.0,
                                  textBounds.height() + 4.0);
            bool clash = false;
            for (const QRectF &other : placed) {
                if (occupied.intersects(other)) {
                    clash = true;
                    break;
                }
            }
            if (clash) {
                continue;
            }
            placed.append(occupied);
            drawHaloText(painter, anchor, label.text, qMax(1, px / 6));
            ++m_stats.labelsDrawn;
            switch (label.kind) {
            case PzLabelKind::Country:  ++m_stats.labelsCountry;  break;
            case PzLabelKind::Province: ++m_stats.labelsProvince; break;
            case PzLabelKind::District: ++m_stats.labelsDistrict; break;
            case PzLabelKind::Place:    ++m_stats.labelsPlace;    break;
            case PzLabelKind::Water:    ++m_stats.labelsWater;    break;
            default: break;
            }
            m_lastLabelTexts.append(label.text);
        }
        painter->restore();
    }

    painter->restore();
    m_lastSceneRect = rect;
    m_lastScale = scale;

    qint64 approx = 0;
    for (const LayerCache &cache : m_caches) {
        approx += static_cast<qint64>(cache.path.elementCount()) * 24;
        approx += static_cast<qint64>(cache.points.size()) * 16;
    }
    m_stats.cachedPathBytes = approx;
}

QRectF PzBaseMap::sceneExtent() const
{
    // 画布范围 ∪ 主体数据范围。都裁到南半球：赤道处的 1e7 米跳变会把包围盒拉飞。
    QRectF lonLat;
    const auto unite = [](QRectF *target, const QRectF &part) {
        if (!part.isValid() || part.isEmpty()) {
            return;
        }
        if (target->isNull()) {
            *target = part;
        } else {
            target->setLeft(qMin(target->left(), part.left()));
            target->setRight(qMax(target->right(), part.right()));
            target->setTop(qMin(target->top(), part.top()));
            target->setBottom(qMax(target->bottom(), part.bottom()));
        }
    };
    unite(&lonLat, m_dataLonLat);
    if (m_extent.isValid() && !m_extent.isEmpty()) {
        QRectF canvas = m_extent;
        canvas.setBottom(qMin(canvas.bottom(), -0.001));
        if (canvas.isValid() && !canvas.isEmpty()) {
            unite(&lonLat, canvas);
        }
    }
    if (!lonLat.isValid() || lonLat.isEmpty()) {
        return QRectF();
    }
    // 再和主体范围取个并集后限制一下，别让个别脏数据把包围盒放到地球另一边
    const QRectF mapped = m_projector.mapRect(lonLat);
    QRectF result = mapped;
    if (m_dataLonLat.isValid() && !m_dataLonLat.isEmpty()) {
        const QRectF home = m_projector.mapRect(m_dataLonLat);
        if (home.isValid() && !home.isEmpty()) {
            const double padX = qMax(home.width(), 50000.0) * 2.0;
            const double padY = qMax(home.height(), 50000.0) * 2.0;
            result = result.intersected(home.adjusted(-padX, -padY, padX, padY));
            if (!result.isValid() || result.isEmpty()) {
                result = home;
            }
        }
    }
    return result;
}

QRectF PzBaseMap::homeSceneExtent() const
{
    QRectF lonLat = m_dataLonLat;
    if (!lonLat.isValid() || lonLat.isEmpty()) {
        lonLat = m_extent;
        if (lonLat.isValid() && !lonLat.isEmpty()) {
            lonLat.setBottom(qMin(lonLat.bottom(), -0.001));
        }
    }
    if (!lonLat.isValid() || lonLat.isEmpty()) {
        return QRectF();
    }
    return m_projector.mapRect(lonLat);
}

void PzBaseMap::setReferenceZone(int zone)
{
    if ((zone < 1) || (zone > 60) || (zone == m_projector.zone())) {
        return;
    }
    m_projector.setZone(zone);
    clearCaches();
    m_stats.gridError = m_projector.gridErrorMeters();
    m_stats.gridPoints = m_projector.gridSize();
}

int PzBaseMap::bestReferenceZone(const QRectF &targetRect) const
{
    const int base = m_projector.zone();
    if (!targetRect.isValid() || targetRect.isEmpty()) {
        return base;
    }
    const QRectF lonLat = (m_dataLonLat.isValid() && !m_dataLonLat.isEmpty())
                              ? m_dataLonLat : m_extent;
    if (!lonLat.isValid() || lonLat.isEmpty()) {
        return base;
    }
    int bestZone = base;
    double bestArea = -1.0;
    for (int delta = -2; delta <= 2; ++delta) {
        const int zone = base + delta;
        if ((zone < 1) || (zone > 60)) {
            continue;
        }
        // 只换带号时整个底图在 x 方向平移 delta*1e6 米，不必重算几何
        PzMapProjector shifted;
        shifted.setLonLatRange(m_projector.lonLatRange());
        shifted.setZone(zone);
        const QRectF extent = shifted.mapRect(lonLat);
        const QRectF overlap = extent.intersected(targetRect);
        const double area = (overlap.isNull() || overlap.isEmpty())
                                ? 0.0 : overlap.width() * overlap.height();
        if (area > bestArea) {
            bestArea = area;
            bestZone = zone;
        }
    }
    return bestZone;
}

// ============================================================================
// 静态几何解析（独立测试程序可以直接调它验证字节布局）
// ============================================================================
bool PzBaseMap::parseGeometry(const QByteArray &blob, QPainterPath *path,
                              const PzMapProjector &proj, QRectF *lonLatOut,
                              GeomFormat *format, qint64 *vertexCount)
{
    PzRawGeometry raw;
    bool mbrLike = false;
    GeomFormat detected = GeomFormatUnknown;
    bool ok = decodeSpatiaLiteBlob(blob, &raw, &mbrLike);
    if (ok) {
        detected = GeomFormatSpatiaLite;
    } else {
        const uchar *data = reinterpret_cast<const uchar *>(blob.constData());
        const int size = blob.size();
        raw = PzRawGeometry();
        if ((size > 45) && (blob.at(0) == char(0x00)) && (blob.at(1) == char(0x01))
            && (blob.at(38) == char(0x7C))) {
            int offset = 39;
            ok = decodeWkbGeometry(data, size, &offset, &raw, 0);
        }
        if (!ok) {
            for (int start = 0; (start < size) && !ok; start += 6) {
                int offset = start;
                PzRawGeometry attempt;
                if (decodeWkbGeometry(data, size, &offset, &attempt, 0)) {
                    raw = attempt;
                    ok = true;
                }
            }
        }
        if (ok) {
            detected = GeomFormatWkb;
        }
    }
    if (!ok) {
        if (format != nullptr) {
            *format = GeomFormatUnknown;
        }
        return false;
    }
    if (lonLatOut != nullptr) {
        *lonLatOut = raw.bbox;
    }
    if (format != nullptr) {
        *format = detected;
    }
    if (vertexCount != nullptr) {
        *vertexCount = raw.vertices;
    }
    if (path != nullptr) {
        for (const QPointF &p : raw.points) {
            path->addEllipse(proj.map(p.x(), p.y()), 1.0, 1.0);
        }
        for (const QPolygonF &line : raw.lines) {
            for (int i = 0; i < line.size(); ++i) {
                const QPointF scene = proj.map(line.at(i).x(), line.at(i).y());
                if (i == 0) {
                    path->moveTo(scene);
                } else {
                    path->lineTo(scene);
                }
            }
        }
        for (const QPolygonF &ring : raw.rings) {
            for (int i = 0; i < ring.size(); ++i) {
                const QPointF scene = proj.map(ring.at(i).x(), ring.at(i).y());
                if (i == 0) {
                    path->moveTo(scene);
                } else {
                    path->lineTo(scene);
                }
            }
            path->closeSubpath();
        }
    }
    return true;
}

bool PzBaseMap::peekMbr(const QByteArray &blob, QRectF *lonLatOut, int *geometryKind)
{
    // 注意：调用方一般只取 BLOB 的前 48 字节（substr），所以这里只要求 39 字节，
    // 要读类型码时才要求 44 字节。
    if (blob.size() < 39) {
        return false;
    }
    const uchar *data = reinterpret_cast<const uchar *>(blob.constData());
    const int size = blob.size();
    if ((data[0] != 0x00) && (data[0] != 0x01)) {
        return false;
    }
    const bool little = (data[0] == 0x00);
    if (data[1] != 0x01) {
        return false;                      // 不带 MBR，由调用方按“可能相交”处理
    }
    if (data[38] != 0x7C) {
        return false;
    }
    bool ok = true;
    const double x0 = readDouble(data, size, 6, little, &ok);
    const double y0 = readDouble(data, size, 14, little, &ok);
    const double x1 = readDouble(data, size, 22, little, &ok);
    const double y1 = readDouble(data, size, 30, little, &ok);
    if (!ok) {
        return false;
    }
    if (lonLatOut != nullptr) {
        *lonLatOut = QRectF(QPointF(x0, y0), QPointF(x1, y1)).normalized();
    }
    if (geometryKind != nullptr) {
        if (size < 44) {
            return true;
        }
        bool ok2 = true;
        const quint32 topType = readU32(data, size, 39, little, &ok2);
        if (ok2) {
            const int base = baseType(topType);
            *geometryKind = (base == 4) ? PzMapGeometryPoint
                           : (base == 5) ? PzMapGeometryLine
                           : (base == 6) ? PzMapGeometryPolygon
                                         : PzMapGeometryUnknown;
        }
    }
    return true;
}

// ============================================================================
// PzBaseMapItem
// ============================================================================
PzBaseMapItem::PzBaseMapItem(PzBaseMap *map, QGraphicsItem *parent)
    : QGraphicsItem(parent)
    , m_map(map)
{
    setFlag(QGraphicsItem::ItemUsesExtendedStyleOption, true);
    setAcceptedMouseButtons(Qt::NoButton);
    setZValue(-1000000.0);
    setExtent((map != nullptr) ? map->sceneExtent() : QRectF());
}

void PzBaseMapItem::setExtent(const QRectF &sceneRect)
{
    if (m_extent == sceneRect) {
        return;
    }
    prepareGeometryChange();
    m_extent = sceneRect;
}

QRectF PzBaseMapItem::boundingRect() const
{
    if (m_extent.isValid() && !m_extent.isEmpty()) {
        return m_extent.adjusted(-1000.0, -1000.0, 1000.0, 1000.0);
    }
    return QRectF(-1.0e7, -1.0e7, 2.0e7, 2.0e7);
}

void PzBaseMapItem::paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget)
{
    if ((m_map == nullptr) || !m_map->isLoaded()) {
        return;
    }
    qreal transformScale = painter->worldTransform().m11();
    if ((transformScale <= 0.0) || !std::isfinite(transformScale)) {
        transformScale = 1.0;
    }
    // QPaintDevice::metric() 是 protected，拿不到 dpi；画在窗口上时用 QWidget 的公开接口，
    // 画在 QImage 上（独立测试程序）时用主屏 dpi，兜底 96。
    int dpi = 96;
    if (widget != nullptr) {
        const int widgetDpi = widget->logicalDpiX();
        if (widgetDpi > 0) {
            dpi = widgetDpi;
        }
    } else if (QGuiApplication::primaryScreen() != nullptr) {
        const int screenDpi = qRound(QGuiApplication::primaryScreen()->logicalDotsPerInch());
        if (screenDpi > 0) {
            dpi = screenDpi;
        }
    }
    const double metersPerPixel = 1.0 / static_cast<double>(transformScale);
    const double scaleDenominator = metersPerPixel * dpi / 0.0254;

    QRectF exposed = boundingRect();
    if (option != nullptr) {
        exposed = option->exposedRect;
    }
    if (!exposed.isValid() || exposed.isEmpty()) {
        exposed = boundingRect();
    }
    m_map->renderTo(painter, exposed, scaleDenominator);
}
