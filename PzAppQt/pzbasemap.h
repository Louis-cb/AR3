#ifndef PZBASEMAP_H
#define PZBASEMAP_H

// ============================================================================
// pzbasemap.h —— 原生 Qt 版“矢量底图”加载/渲染
// ============================================================================
// 对应原程序里由 DTIS 7.1 控件负责的底图部分：读 dtIS/QGIS 风格的 .wks 工作空间，
// 打开它引用的 SpatiaLite 库，把工作空间里的图层按顺序画到 QGraphicsScene 上。
//
// 一、数据来源
// -----------
//   .wks（XML，根元素 <dtis version="8.0.6">）
//     <mapcanvas><extent>                       画布范围（经纬度）
//     <legend><legendlayer checked=...>         图层的勾选状态（真正决定“显不显示”）
//     <maplayer ...>                            每个图层一块，文档顺序 = 绘制顺序（后面压在上面）
//        <layername>        图层名
//        <datasource>       dbname='Rwanda.sqlite' table="B_location" (Geometry) sql="place" = 'city'
//        <provider>         spatialite
//        <displayfield>     标注字段（name / place ...）
//        <renderer-v2>      <symbol><layer class="SimpleFill|SimpleLine|SimpleMarker|SvgMarker">
//                              <prop k="color" v="164,220,255,255"/> 等
//   Rwanda.sqlite（SpatiaLite / 标准 SQLite）
//     几何列是 BLOB，头部字节布局见 pzbasemap.cpp 文件头（已用真实数据验证过）。
//
// 二、坐标关系（重要，和原程序一致）
// -------------------------------
//   wks 是 EPSG:4326（经纬度，度）。战术要素（pzSys()/pzUseData()）是 UTM 米：
//   XYH_COOR.x = 北向（南半球已 +10000000）、XYH_COOR.y = 东向（含带号，即 36xxxxxx）。
//
//   原 MFC 版是反过来的：它用 XYtoBL() 把战术要素换算成经纬度，再标到 DTIS 的
//   经纬度画布上。本实现沿用**现有 AR3Map 的场景坐标（米）**，所以底图要往米投：
//   每个经纬度顶点用 PzCoord::BLtoXY 的同一套公式换算成 (北向, 东向+带号)，
//   场景坐标取 (x, y) = (东向, -北向)，与 AR3Map::scenePoint() 完全一致。
//
//   唯一需要特殊处理的是 UTM **带号**：BLtoXY 按经度算带号（卢旺达横跨 35/36 带，
//   30°E 是分界），逐点取带号会让东向在 30°E 处跳变 1,000,000 米，底图会被撕成两半。
//   所以本实现**统一用一个参考带号**（PzBaseMap::setReferenceZone()）：
//     * 默认取画布范围中心所在的带号；
//     * AR3Map 会按战术要素实际使用的带号（Y/1000000 的众数）自动覆盖它。
//   已知偏差：若战术要素本身混用了两个带号，底图只能与其中一个带号对齐（差 1e6 米）；
//   这是原程序“带号写在 Y 里”这一坐标约定的固有问题，不是本实现引入的。
//
//   另外，BLtoXY 在南半球给北向加 10000000、北半球不加，所以赤道处北向有 1e7 米跳变，
//   底图投影器因此按“南/北半球”各建一张网格，纬度 0 两侧各自插值，不做跨赤道插值。
//
// 三、性能策略（实测数据见 .cpp 文件头）
// ------------------------------------
//   整库 199,945 个几何、1114 万顶点、180.9 MB；全量解析成 QPainterPath 要 270 MB+，
//   不可接受。因此：
//     1) load() 只解析 wks（257 层元数据），只读粗图层的 BLOB 头建范围索引（~160 ms）；
//     2) 每个图层第一次显示时扫一遍它的要素 MBR（只取 BLOB 前 48 字节），
//        存成 (rowid, lon/lat 外接框) 的小索引 —— 之后按视口做**要素级裁剪**；
//     3) 每个图层缓存一份 QPainterPath（场景坐标），缓存键 = 已构建的场景矩形；
//        视口还在缓存矩形内就直接复用，出界才重建（重建时矩形外扩 50%，减少重建次数）；
//     4) 点图层按“2 像素栅格”去重、线/面按 0.5 像素抽稀，缩小时顶点数掉一个数量级；
//     5) 投影用“经纬度网格 + 双线性插值”（格距 0.05°），比逐点调 BLtoXY 快 20 倍以上。
//
// 四、容错
// -------
//   库文件缺失 / 表不存在 / 几何列为 NULL / sql 过滤条件报错 / 几何 BLOB 解析失败
//   一律“跳过该要素或该层并记一条提示”，不抛异常、不崩溃；提示通过 warnings() 取，
//   同时以 statusMessage() 信号发给主界面状态栏。
//
// 五、标注（按比例尺分级，只标“有意义”的图层）
// ------------------------------------------
//   点、线、面要素都会生成标注（每个要素最多 1 条）。**先按图层分类，再按比例尺分级**，
//   同一比例尺下只出现一个层级（严格互斥，不会出现“国家名和街道名叠在一起”）：
//     * 国家 Country ：adm0 面 / 国界线（Frontiere）          scale >= 1:150 万（更缩）
//     * 省   Province：adm1 / R_Province                      1:30 万 ~ 1:150 万
//     * 区县 District：adm2/adm3/adm4 / R_Sector / R_Cells / 行政表（ADM2 列）
//                                                            1:8 万 ~ 1:30 万
//     * 地名 Place   ：城市/乡镇/机场/POI（B_location、T_places、R_Place_Names、
//                      U_location、B_Poi、Aeroport、B_AirPorts、DRC_Localite）<= 1:50 万
//     * 水系 Water   ：河/湖/湿地（Hydro、Rivers、Waterway、Lakes、R_Wetlands）<= 1:25 万
//     * 道路/铁路/等高线/土地利用/自然保护区等**其它图层一律不标注**。
//       `RDC_voirie_2013`、`U_highway`、`B_highway`、`T_Roads`、`R_Roads*`、`DRC_Route`、
//       `T_railways`、`National_*`、`province_*` 全是道路——以前“字段回退”会挑中
//       toponyme/name，于是冒出 `RN 20`、`RN 3`、`442` 这类无意义编号。
//   图层名后缀 `_a-b`（单位“万”，见 kLabelScaleSuffixUnit）再与上面的区间**取交集**。
//   文本过滤：纯数字、`RN 20`/`RP 3`/`A1`/`N2`/`PT 442` 这类道路编号、含 http/null/N/A、
//   长度 < 2 的文本一律丢弃（见 isMeaningfulLabelText()）；另外 PKUID/OBJECTID 这类
//   记录编号列不会被当成标注字段（wks 的 displayfield 常指向它们，标出来就是 973/442）。
//   B_adm0 等国家面在 wks 里 labeling 是关的，代码里特例打开（字号 +2、加粗），
//   字段仍按 name_engli → name_local → … 回退；其它类别只在 wks 字段为空时按
//   “语义明确的列”回退，道路等其它图层完全不回退。
//   字号取 wks 的 labeling/fontSize（磅）+ fontBold，并随缩放放大（1.0~1.55 倍）；
//   AR3Map 工具栏的“标注：小/中/大”再乘 0.8/1.0/1.3。全场仍限 700 条，先按
//   “国家 > 省 > 区县 > 地名 > 水系”排序，密集 POI 不会把国家/省名挤掉；
//   碰撞用实际文字包围盒判断。Stats 里按类别记录实际绘制条数
//   （labelsCountry/labelsProvince/labelsDistrict/labelsPlace/labelsWater）以及被
//   文本过滤丢掉的条数（labelsFiltered），便于在日志里确认分级是否生效。
// ============================================================================

#include <QColor>
#include <QGraphicsItem>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

class QPainter;
class QSqlDatabase;
class QSqlQuery;

// 图层几何类型（wks 里 <maplayer geometry="Point|Line|Polygon">）
enum PzMapGeometry {
    PzMapGeometryUnknown = 0,   // 未知：按读到的几何自己判断
    PzMapGeometryPoint,
    PzMapGeometryLine,
    PzMapGeometryPolygon
};

// 一条“画笔”。QGIS 的符号常常是多层叠画（宽的描边 + 窄的芯线），所以要支持多条。
struct PzMapPen {
    QColor color;
    qreal widthMm = 0.26;
    Qt::PenStyle style = Qt::SolidLine;
};

// 一个图层的绘制样式（从 <renderer-v2> 里读；读不到就用几何类型的默认值）
struct PzMapLayerStyle {
    QColor fillColor;                 // 面填充色；无效(Qt::transparent)表示不填充
    QVector<PzMapPen> pens;           // 线/面边框/点边框，按符号里的顺序画（先宽后窄）
    QColor markerColor;               // 点符号填充色
    QColor markerBorder;              // 点符号边框色
    qreal markerSizeMm = 2.0;         // 点符号大小（毫米，QGIS 的 MM 单位）
    int markerShape = 0;              // 0 圆、1 方、2 三角、3 菱形、4 星、5 十字
    bool hasMarker = false;
    bool hasFill = false;
};

// 一个图层（wks 里的一个 <maplayer>）
struct PzMapLayer {
    int index = -1;
    QString name;                     // <layername>
    QString layerId;                  // <id>（用来和图例里的 legendlayerfile 对应）
    QString dbName;                   // datasource 里的 dbname='Rwanda.sqlite'
    QString table;                    // table="..."
    QString geometryColumn;           // (Geometry) / (Geometry1)
    QString sqlFilter;                // sql=... 的属性过滤条件（可能为空）
    QString provider;                 // spatialite
    QString labelField;               // 标注字段（displayfield / labeling/fieldName / 回退列）
    bool labelEnabled = false;        // <property key="labeling/enabled">
    int labelFontPt = 10;             // labeling/fontSize（磅，7~14）
    bool labelBold = false;           // labeling/fontBold
    double labelBufferPt = 0.5;       // labeling/bufferSize（磅）
    bool labelBufferOn = false;       // labeling/bufferDraw
    double labelMinScale = 0.0;       // 由 layername 后缀 `_a-b` 解析出的比例尺分母下限
    double labelMaxScale = 0.0;       // 上限；0 表示不限（再与图层类别的分级区间取交集）
    int geometry = PzMapGeometryUnknown;
    bool legendVisible = true;        // <legend><legendlayer checked="Qt::Checked">
    bool scaleBasedVisibility = false;
    double minScale = 0.0;            // 比例尺分母区间 [minScale, maxScale] 内可见
    double maxScale = 0.0;
    int transparency = 0;             // 0~100
    PzMapLayerStyle style;
    bool enabled = true;              // “图层”对话框里的复选框
    bool usable = true;               // 表/几何列可用（否则跳过）
    QString problem;                  // 不可用原因（表不存在等）
};

// ============================================================================
// PzMapProjector —— 经纬度 → 场景坐标（x = 东向含带号，y = -北向）
//
// 直接逐顶点调用 PzCoord::BLtoXY() 每次要做 3 个三角函数 + 一个级数，1114 万顶点
// 会慢到几秒。这里把同一个公式在经纬度矩形上**采样成网格**，顶点用双线性插值，
// 每个顶点只剩几次乘加；网格外的点（极少）退回精确公式。
// 插值误差由 buildGrid() 采样评估后放在 m_gridError 里（卢旺达范围内 < 0.05 m）。
// ============================================================================
class PzMapProjector
{
public:
    PzMapProjector();

    void setZone(int zone);                    // 参考带号；改变会清掉网格缓存
    int zone() const { return m_zone; }

    void setLonLatRange(const QRectF &lonLatRect);   // 网格覆盖范围，改变会重建网格
    QRectF lonLatRange() const { return m_lonLatRange; }
    bool isValid() const { return m_lonLatRange.isValid() && !m_lonLatRange.isEmpty(); }

    QPointF map(double lon, double lat) const;            // 单点 → 场景坐标
    QRectF mapRect(const QRectF &lonLatRect) const;       // 经纬度矩形 → 场景矩形（宽松）

    double gridErrorMeters() const { return m_gridError; }
    int gridSize() const { return m_gridPoints; }

private:
    struct Grid {
        QVector<QPointF> pts;     // (nx+1)*(ny+1) 个场景坐标
        int nx = 0;
        int ny = 0;
        double lon0 = 0.0;
        double lat0 = 0.0;
        double lon1 = 0.0;
        double lat1 = 0.0;
        bool valid = false;
    };

    // PzCoord::BLtoXY 的同一套公式，但带号由参数指定（原函数按经度自动取带号）。
    QPointF exact(double lon, double lat) const;
    void buildGrid(Grid &grid, double lat0, double lat1) const;
    void rebuildGrids();
    void measureGridError();

    int m_zone = 36;
    QRectF m_lonLatRange;
    Grid m_south;
    Grid m_north;
    double m_gridError = 0.0;
    int m_gridPoints = 0;
};

// ============================================================================
// PzBaseMap —— 工作空间 + SpatiaLite 库的读取与绘制
// ============================================================================
class PzBaseMap : public QObject
{
    Q_OBJECT

public:
    explicit PzBaseMap(QObject *parent = nullptr);
    ~PzBaseMap() override;

    // 解析 .wks 并打开库。只读元数据，不读几何，所以很快。
    // 失败时返回 false，*errorMessage 里是中文原因（语言由调用方处理）。
    bool load(const QString &wksPath, QString *errorMessage = nullptr);
    bool isLoaded() const { return m_loaded; }
    void unload();

    QString workspacePath() const { return m_wksPath; }
    QString databasePath() const { return m_dbPath; }

    int layerCount() const { return m_layers.size(); }
    QList<PzMapLayer> layers() const { return m_layers; }
    const PzMapLayer *layer(int index) const;
    bool isLayerEnabled(int index) const;
    void setLayerEnabled(int index, bool enabled);
    void setAllLayersEnabled(bool enabled);
    void resetLayerEnabledFromLegend();     // 恢复成 wks 图例里的勾选状态

    // 地物标注字号倍率（AR3Map 工具栏“标注：小/中/大”），默认 1.0。
    // 只影响绘制时的像素字号，不改变几何缓存，下一帧立即生效。
    void setLabelSizeFactor(double factor);
    double labelSizeFactor() const { return m_labelSizeFactor; }

    // 参考带号（见文件头说明）
    int referenceZone() const { return m_projector.zone(); }
    void setReferenceZone(int zone);
    // 在 +-1 带范围内挑一个与 targetRect 重叠最好的带号（targetRect 为空时返回当前带号）
    int bestReferenceZone(const QRectF &targetRect) const;
    // 经纬度范围（wks 的 <mapcanvas><extent>，没有就用数据本身）
    QRectF lonLatExtent() const { return m_extent; }
    // 底图数据在场景坐标里的外接矩形（用于图元包围盒，可能很大）
    QRectF sceneExtent() const;
    // “默认视野”：南半球数据范围 ∩ wks 画布范围。
    // 因为 BLtoXY 在赤道处有 1e7 米跳变，整库范围横跨 1000 万米，
    // 直接 fit 到 sceneExtent() 会缩到 1:5000 万、什么都看不见，所以另给一个。
    QRectF homeSceneExtent() const;
    // 经纬度 → 场景坐标（x=东向含参考带号，y=-北向）。外部要往底图上标点时用。
    QPointF scenePointFromLonLat(double lon, double lat) const
    {
        return m_projector.map(lon, lat);
    }
    QRectF sceneRectFromLonLat(const QRectF &lonLatRect) const
    {
        return m_projector.mapRect(lonLatRect);
    }

    // 把可见图层画到 painter 上。painter 的 worldTransform 负责“场景坐标 → 设备”，
    // sceneRect 用来做视口裁剪，scale 是比例尺分母（1:scale），和 AR3Map 状态栏一致。
    void renderTo(QPainter *painter, const QRectF &sceneRect, double scale);

    // 一次性提示（表不存在、sql 报错等）。取走后清空。
    QStringList takeWarnings();
    bool hasWarnings() const { return !m_warnings.isEmpty(); }

    // 统计（最终回复里要报的解析层数/要素数/耗时）
    struct Stats {
        int layersTotal = 0;
        int layersUsable = 0;
        qint64 featuresIndexed = 0;
        qint64 featuresParsed = 0;
        qint64 verticesParsed = 0;
        qint64 geometryBytes = 0;
        int geometryFailures = 0;
        int loadMs = 0;
        double gridError = 0.0;
        int gridPoints = 0;
        qint64 cachedPathBytes = 0;
        int layersDrawn = 0;          // 上一帧真正画出的图层数
        int pathElements = 0;         // 上一帧画出的路径元素总数
        int pointSymbols = 0;         // 上一帧画出的点符号个数
        int labelsDrawn = 0;          // 上一帧真正画出的标注条数（诊断用）
        // 上一帧按类别实际画出的标注条数（分级是否生效，看这几个数就知道）
        int labelsCountry = 0;
        int labelsProvince = 0;
        int labelsDistrict = 0;
        int labelsPlace = 0;
        int labelsWater = 0;
        // 上一帧被文本过滤丢掉的候选标注条数（纯数字 / RN 20 这类道路编号等）
        int labelsFiltered = 0;
    };
    Stats stats() const;
    void resetRenderStats();
    void clearCaches();                       // 丢掉所有图层的几何缓存

    // 诊断：上一帧实际画出的标注文本（按绘制顺序）。独立测试程序用它逐条确认
    // “RN##/纯数字已消失”；界面代码不需要。
    QStringList lastLabelTexts() const { return m_lastLabelTexts; }

    // 几何 BLOB 解析（公开成静态函数，独立测试程序可以直接验证字节布局）
    enum GeomFormat {
        GeomFormatSpatiaLite = 0,   // SpatiaLite BLOB（本项目实测的格式）
        GeomFormatWkb,              // 标准 WKB（含字节序字节），兜底
        GeomFormatUnknown
    };
    // 把一个几何 BLOB 追加到 path；成功返回 true。
    // lonLatOut 返回该要素的经纬度外接框，format 返回识别出的格式。
    static bool parseGeometry(const QByteArray &blob, QPainterPath *path, const PzMapProjector &proj,
                              QRectF *lonLatOut = nullptr, GeomFormat *format = nullptr,
                              qint64 *vertexCount = nullptr);
    // 只读 BLOB 头里的经纬度外接框（不解析几何体），失败返回 false
    static bool peekMbr(const QByteArray &blob, QRectF *lonLatOut, int *geometryKind = nullptr);

signals:
    // 供 AR3Map 接到主界面提示栏（MainWindow 会按名字自动连 statusMessage(QString)）
    void statusMessage(const QString &text);

private:
    struct FeatureIndex {
        qlonglong rowId = 0;
        float minx = 0.0f;
        float miny = 0.0f;
        float maxx = 0.0f;
        float maxy = 0.0f;
    };

    struct LayerCache {
        bool indexBuilt = false;
        bool indexFailed = false;
        QVector<FeatureIndex> index;
        QRectF dataLonLat;                 // 索引建立后得到的数据经纬度范围
        QRectF dataLonLatSouth;            // 其中南半球（纬度 <= 0）的部分

        bool built = false;
        QRectF builtRect;                  // 已构建的路径覆盖的场景矩形
        bool builtWithLabels = false;
        QPainterPath path;                 // 面/线图层的路径（场景坐标）
        QVector<QPointF> points;           // 点图层的点位（场景坐标）
        QVector<QPair<QPointF, QString> > labels;
        int features = 0;
        qint64 vertices = 0;
    };

    bool openDatabase(const QString &dbPath, QString *errorMessage);
    void closeDatabase();
    void parseWorkspace(const QString &wksPath, QString *errorMessage);
    void resolveLayers();                    // 补全 table/几何列/可用性
    void computeExtent();                    // 经纬度范围：wks extent 与数据范围并集
    void readDataSource(PzMapLayer *layer, const QString &dataSource);

    void ensureCache(int index, const QRectF &sceneRect, double scale);
    void buildFeatureIndex(int index);
    bool fetchGeometries(int index, const QVector<int> &indexPositions,
                         QVector<QByteArray> *blobs, QVector<QString> *labels);
    bool isVisibleAt(const PzMapLayer &layer, double scale) const;
    // 该图层在当前比例尺下是否生成/绘制标注（取代原来的全局 1:20 万闸门）
    bool labelVisibleAt(const PzMapLayer &layer, double scale) const;
    void drawLayer(QPainter *painter, const PzMapLayer &layer, const LayerCache &cache);
    void addGeometry(int layerIndex, const QByteArray &blob, LayerCache *cache,
                     const QRectF &buildRect, const QString &label, double pixelScene);
    void warn(const QString &text);

    QSqlDatabase *m_db = nullptr;
    QString m_connectionName;
    QString m_wksPath;
    QString m_dbPath;
    bool m_loaded = false;

    QList<PzMapLayer> m_layers;
    QVector<LayerCache> m_caches;
    PzMapProjector m_projector;
    QRectF m_extent;                     // 经纬度（wks 画布范围）
    QRectF m_dataLonLat;                 // 粗图层数据范围（经纬度）
    QRectF m_dataLonLatSouth;            // 其中南半球部分
    QStringList m_warnings;
    Stats m_stats;
    QRectF m_lastSceneRect;              // 上一帧视口，缩放判定用
    double m_lastScale = 0.0;
    qreal m_pixelScene = 1.0;            // 当前比例尺下 1 像素对应多少米（场景单位）
    double m_labelSizeFactor = 1.0;      // 标注字号用户倍率（小 0.8 / 中 1.0 / 大 1.3）
    QStringList m_lastLabelTexts;        // 上一帧画出的标注文本（诊断用，见 lastLabelTexts()）
    QSet<quint64> m_pointKeys;           // 点图层栅格去重用（每次重建清空）
};

// ============================================================================
// PzBaseMapItem —— 把 PzBaseMap 作为一个 QGraphicsItem 放进场景
// 放在所有战术要素下面（zValue 很小），不接收鼠标事件，不影响原有交互。
// ============================================================================
class PzBaseMapItem : public QGraphicsItem
{
public:
    explicit PzBaseMapItem(PzBaseMap *map, QGraphicsItem *parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;
    int type() const override { return QGraphicsItem::UserType + 11; }

    void setExtent(const QRectF &sceneRect);   // 场景范围变化（换带号）后调用
    QRectF extent() const { return m_extent; }

private:
    PzBaseMap *m_map = nullptr;
    QRectF m_extent;
};

#endif // PZBASEMAP_H
