#ifndef AR3MAP_H
#define AR3MAP_H

#include "pztypes.h"

#include <QDialog>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

class QAction;
class QColor;
class QComboBox;
class QGraphicsEllipseItem;
class QGraphicsItem;
class QGraphicsItemGroup;
class QGraphicsLineItem;
class QGraphicsRectItem;
class QGraphicsScene;
class QGraphicsSimpleTextItem;
class QGraphicsView;
class QLabel;
class QMenu;
class QMenuBar;
class QShowEvent;
class QTableWidget;
class QTimer;
class QToolBar;

class PzBaseMap;
class PzBaseMapItem;

namespace Ui {
class AR3Map;
}

// 对应原 MFC 类：CAR3Map（资源 IDD_DLG_Map，源文件 AR3Map.cpp/.h，共 2702 行）。
//
// 原实现完全建立在未随工程发布的 DTIS 7.1 ActiveX 地图控件上（dtiso_*.cpp /
// dtisx_*.cpp 只是 VC6 生成的 IDispatch 包装类）。本类**不使用任何 ActiveX/COM**，
// 改用 QGraphicsView + QGraphicsScene 把共享内存里的战术要素画出来。
//
// 本版按原 IDR_MENU_Map / IDR_MENU_Data 复现了可在 Qt 侧实现的菜单命令：
//   测距/面积/方位角、矩形/圆/多边形标绘、经纬网、射击圈、6 类战术要素的逐类显示、
//   显示所有目标、删除各类显示符号、保障点路径规划（直线）、右键菜单（选点/存数据/
//   查看数据/清除）、高差计算器（外部 EGM2008.exe）。
//   斜率、两点通视、工作区新建/保存/另存、开始/结束导航、读取当前高程按原程序限制
//   或数据条件做成灰置项，tooltip 写明原因。
//
// 界面全部由代码创建（AR3Map.ui 保持空对话框，不加控件）。
class AR3Map : public QDialog
{
    Q_OBJECT

public:
    explicit AR3Map(QWidget *parent = nullptr);
    ~AR3Map() override;

    // ---- 底图接口（原程序用 DTIS 打开 Conf/Language.ini 的 Map_path 指向的 .wks）
    void setBaseMap(const QString &path);
    QString baseMapPath() const;
    bool isBaseMapVisible() const { return m_baseMapVisible; }
    void setBaseMapVisible(bool visible);
    PzBaseMap *baseMap() const { return m_baseMap; }

public slots:
    // 重新从共享数据（pzSys() / pzUseData()）读取并重绘。只重画战术要素，
    // 标绘/测距/已选点/射击圈/经纬网按各自状态重建。
    void reload();

    // 对应原 LanguageChangeMap()：刷新菜单、工具栏、表头、状态栏、标绘标签。
    void retranslate();

protected:
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void showAll();                         // ID_DISPLAY_ALL
    void showAllTargets();                  // ID_DISPLAYMB_ALL
    void zoomIn();                          // ID_DISPLAY_Zoomin
    void zoomOut();                         // ID_DISPLAY_Zoomout
    void centerSelf();                      // 新增（Qt 版）
    void clearAll();                        // ID_DISPLAY_DelAll 的本页等价物
    void setDataTableVisible(bool visible); // 工具栏“显示数据”
    void toggleBaseMap(bool visible);
    void clearPlots();                      // 清除测距/面积/标绘/待完成点
    void showLayerDialog();
    // 右键菜单命令（原 IDR_MENU_Data）
    void saveCurrentPointAsPosition();      // ID_Right_SaveZD
    void saveCurrentPointAsTarget();        // ID_Right_SaveMB
    void saveTargetData();                  // ID_DISPLAY_SaveData
    void viewTargetData();                  // ID_DISPLAY_Data
    void clearSelectedPoints();             // ID_DISPLAY_MapClear
    // 量算（原 DTIS measure 工具）
    void clearMeasureResults();             // ID_DISPLAY_Clear
    void openElevationCalculator();         // ID_DISPLAY_G
    // 路径规划（原给定坐标规划）
    void startGhPlanning();                 // ID_DISPLAY_GH_B
    void endGhPlanning();                   // ID_DISPLAY_GH_E
    void writeGhDataFile();                 // ID_DISPLAY_GH_Data
    void clearGhPlanning();                 // ID_DISPLAY_GH_Clear
    void showPlotRegionData();              // ID_DISPLAY_RgnData
    void deleteLastPlot();                  // ID_DISPLAY_ToolClear
    void toggleNetLine(bool visible);       // ID_DISPLAY_NetLine
    void toggleShoot(bool visible);         // ID_DISPLAY_Shoot

private:
    // ---- 点状符号种类（PzSymbolItem 与之一一对应）
    enum PointSymbol {
        SymbolOwnPosition = 0,
        SymbolTarget,
        SymbolPrePosition,
        SymbolZBD,
        SymbolJZD,
        SymbolBZD,
        SymbolSelectedPosition,
        SymbolSelectedTarget
    };

    // ---- 6 个按类拆分的战术要素图层
    enum Layer {
        LayerPositions = 0,
        LayerTargets,
        LayerSafeArea,
        LayerBzd,
        LayerJzd,
        LayerPrePositions,
        LayerCount
    };

    // ---- 当前交互工具
    enum Tool {
        ToolNone = 0,
        ToolDis,          // 连续测距
        ToolArea,         // 多边形面积
        ToolAz,           // 两点方位角
        ToolPlotRect,     // 矩形（拖两个对角点）
        ToolPlotCircle,   // 圆（圆心 + 半径点）
        ToolPlotPolygon,  // 多边形（多点）
        ToolGhPick        // 保障点路径规划取点
    };

    // 数据表里的一行
    struct MapRecord {
        QString typeZh;
        QString typeEn;
        QString code;
        int x = 0;
        int y = 0;
        int h = 0;
    };

    // 一条测距线（场景坐标）；保留原有 measureText() 接口
    struct MeasureLine {
        QPointF a;
        QPointF b;
    };

    struct AzLine {
        QPointF a;
        QPointF b;
    };

    // 图上标绘的一个图形（场景坐标）
    struct PlotShape {
        int type = 0;          // 0 矩形 1 圆 2 多边形
        QRectF rect;           // 矩形
        QPointF center;        // 圆心
        qreal radius = 0.0;    // 圆半径（米）
        QVector<QPointF> polygon;
    };

    // 右键菜单“选择当前点为阵地/目标”保存的点（原 map_zd_* / map_mb_*）
    struct SelectedPoint {
        bool valid = false;
        int x = 0;      // 北向（原 map_zd_X / map_mb_X）
        int y = 0;      // 东向（原 map_zd_Y / map_mb_Y）
        int h = 0;
        double b = 0.0;
        double l = 0.0;
    };

    // ---- 界面
    void buildUi();
    QAction *createAction(const QString &objectName, const QString &text,
                          bool checkable = false);
    void buildMenus();

    // ---- 视图/状态
    QRectF fitRect() const;
    void fitContent();

    // 按倍率缩放视图（原 OnDisplayZoomin/OnDisplayZoomout 的 setMapScale 语义，单位倍）
    void applyZoom(qreal factor);
    void includeContentRect(const QRectF &rect);
    void showNoData();
    void rebuildTable();
    void updateStatusText();
    void showTemporaryNote(const QString &text);
    QString toolLiveText() const;
    QRectF visibleSceneRect() const;

    // ---- 底图（原有逻辑）
    void ensureBaseMap(bool force = false);
    void attachBaseMapItem();
    QRectF baseMapSceneRect() const;
    void fitToBaseMap();
    int tacticalZone() const;
    void syncBaseMapZone();

    // ---- 图层
    QGraphicsItemGroup *layerGroup(Layer layer) const;
    QGraphicsItemGroup *ensureLayerGroup(Layer layer);
    void applyLayerVisibility();
    void setLayerVisible(Layer layer, bool visible);
    void clearGroup(QGraphicsItemGroup *&group);
    void addFixedMark(QGraphicsItemGroup *group, const QPointF &pos,
                      const QString &text, const QColor &color, int pixelSize = 14);

    // ---- 战术要素绘制（每类一个 QGraphicsItemGroup）
    void drawSafeAreas();
    void drawTransferRoutes();
    void drawSelfRoute();
    void drawOwnPositions();
    void drawPrePositions();
    void drawTargets();
    void drawZbd();
    void drawJzd();
    void drawBzd();
    void addPointSymbol(PointSymbol symbol, const XYH_COOR &xyh, const QString &label,
                        const QString &tooltip, const QColor &color,
                        QGraphicsItemGroup *group);
    void addRecord(const QString &zhType, const QString &enType,
                   const QString &code, const XYH_COOR &xyh);

    // ---- 右键已选点
    void drawSelectedPoints();
    void clearSceneItems();
    void updateContextPoint(const QPointF &scenePos);

    // ---- 量算/标绘
    QString measureText(const MeasureLine &line) const;
    qreal distanceMeters(const QPointF &a, const QPointF &b) const;
    qreal polygonAreaM2(const QVector<QPointF> &points) const;
    static QString formatDistanceText(qreal meters);
    static QString formatAreaText(qreal squareMeters);
    QString segmentText(const QPointF &a, const QPointF &b) const;
    void rebuildPlots();
    void rebuildPending();
    void updateRubber(const QPointF &cursor);
    void clearPending();
    void finishTool(bool commit);
    void setTool(Tool tool);
    void handleMapPress(const QPointF &scenePos, Qt::MouseButton button);
    void handleMapRelease(const QPointF &scenePos, Qt::MouseButton button);
    void handleMapDoubleClick(const QPointF &scenePos);
    void addMeasurePoint(const QPointF &scenePos);
    void addAreaPoint(const QPointF &scenePos);
    void addAzPoint(const QPointF &scenePos);
    void addCirclePoint(const QPointF &scenePos);
    void addPolygonPoint(const QPointF &scenePos);
    void addGhPoint(const QPointF &scenePos);
    void updateToolCursor();
    Tool toolForAction(const QAction *action) const;

    // ---- 保障点路径规划（原 GH_B[10] / GH_L[10] / GH_num）
    void rebuildGhRoute();
    void addGhPointMarker(QGraphicsItemGroup *group, const QPointF &pos, int index);

    // ---- 经纬网（原 setGeoGridVisible(Grid_flag)）
    void updateGeoGrid();
    void requestGeoGridUpdate();
    qreal pickGridStepDeg(qreal spanDeg) const;
    QString gridLabel(double degrees, bool latitude, qreal step) const;

    // ---- 射击圈（原 createEllipse 310000 / 130000）
    void rebuildShootRings(bool announce);
    QPointF shootRingCenter(bool *fromOwnPosition) const;

    Ui::AR3Map *ui;

    // ---- 菜单/工具栏
    QMenuBar *m_menuBar = nullptr;
    QMenu *m_menuFile = nullptr;
    QMenu *m_menuMap = nullptr;
    QMenu *m_menuPlot = nullptr;
    QMenu *m_menuAnalyze = nullptr;
    QMenu *m_menuRoute = nullptr;
    QMenu *m_menuGh = nullptr;
    QMenu *m_menuDisplay = nullptr;

    QToolBar *m_toolBar = nullptr;
    QGraphicsScene *m_scene = nullptr;
    QGraphicsView *m_view = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_statusLabel = nullptr;

    // 文件菜单（全部灰置：wks 8.0.6 私有格式只能读不能写）
    QAction *m_actFileNew = nullptr;
    QAction *m_actFileOpen = nullptr;
    QAction *m_actFileSave = nullptr;
    QAction *m_actFileSaveAs = nullptr;
    QAction *m_actFileExit = nullptr;

    // 地图操作
    QAction *m_actNetLine = nullptr;
    QAction *m_actShoot = nullptr;
    QAction *m_actPlotRect = nullptr;
    QAction *m_actPlotCircle = nullptr;
    QAction *m_actPlotPolygon = nullptr;
    QAction *m_actPlotRegionData = nullptr;
    QAction *m_actPlotDelete = nullptr;
    QAction *m_actShowAll = nullptr;
    QAction *m_actShowAllTargets = nullptr;
    QAction *m_actDeleteTargets = nullptr;
    QAction *m_actDeletePositions = nullptr;
    QAction *m_actDeleteSafeArea = nullptr;
    QAction *m_actDeleteBzd = nullptr;
    QAction *m_actDeleteJzd = nullptr;
    QAction *m_actDeletePrePositions = nullptr;

    // 量算
    QAction *m_actDis = nullptr;
    QAction *m_actArea = nullptr;
    QAction *m_actSlope = nullptr;
    QAction *m_actAz = nullptr;
    QAction *m_actTwoPtsVis = nullptr;
    QAction *m_actClearMeasure = nullptr;
    QAction *m_actElevationG = nullptr;

    // 路径规划
    QAction *m_actGhStart = nullptr;
    QAction *m_actGhEnd = nullptr;
    QAction *m_actGhData = nullptr;
    QAction *m_actGhClear = nullptr;
    QAction *m_actTransferRoute = nullptr;

    // 显示
    QAction *m_actShowPositions = nullptr;
    QAction *m_actShowTargets = nullptr;
    QAction *m_actShowSafeArea = nullptr;
    QAction *m_actShowBzd = nullptr;
    QAction *m_actShowJzd = nullptr;
    QAction *m_actShowPrePositions = nullptr;
    QAction *m_actNavStart = nullptr;
    QAction *m_actNavEnd = nullptr;
    QAction *m_actZoomIn = nullptr;
    QAction *m_actZoomOut = nullptr;
    QAction *m_actClear = nullptr;

    // 工具栏
    QAction *m_actCenterSelf = nullptr;
    QAction *m_actDataTable = nullptr;
    QAction *m_actBaseMap = nullptr;
    QAction *m_actClearPlots = nullptr;
    QAction *m_actLayers = nullptr;
    QComboBox *m_labelSizeCombo = nullptr;   // “标注：小/中/大”字号倍率

    // 右键菜单
    QAction *m_actSaveCurrentPosition = nullptr;
    QAction *m_actSaveCurrentTarget = nullptr;
    QAction *m_actSaveTargetData = nullptr;
    QAction *m_actViewData = nullptr;
    QAction *m_actElevationNow = nullptr;
    QAction *m_actClearSelected = nullptr;

    // ---- 图元组
    QGraphicsItemGroup *m_groupPositions = nullptr;
    QGraphicsItemGroup *m_groupTargets = nullptr;
    QGraphicsItemGroup *m_groupSafeArea = nullptr;
    QGraphicsItemGroup *m_groupBzd = nullptr;
    QGraphicsItemGroup *m_groupJzd = nullptr;
    QGraphicsItemGroup *m_groupPrePositions = nullptr;
    QGraphicsItemGroup *m_groupZbd = nullptr;
    QGraphicsItemGroup *m_groupRoutes = nullptr;
    QGraphicsItemGroup *m_groupSelected = nullptr;
    QGraphicsItemGroup *m_groupPlots = nullptr;
    QGraphicsItemGroup *m_groupGh = nullptr;
    QGraphicsItemGroup *m_groupShoot = nullptr;
    QGraphicsItemGroup *m_groupGrid = nullptr;
    QGraphicsItemGroup *m_groupPending = nullptr;

    QGraphicsItem *m_placeholder = nullptr;
    QRectF m_contentRect;
    QRectF m_targetRect;
    QVector<MapRecord> m_records;
    QPoint m_lastViewPos;
    QPointF m_lastScenePos;
    int m_drawnItems = 0;
    bool m_hasContentRect = false;
    bool m_hasTargetRect = false;
    bool m_mouseInView = false;

    // 6 类图层的显隐（“删除”= 只移除显示，不改共享内存，见 .cpp 说明）
    bool m_layerVisible[LayerCount];

    // ---- 底图
    PzBaseMap *m_baseMap = nullptr;
    PzBaseMapItem *m_baseMapItem = nullptr;
    QString m_baseMapPath;
    bool m_baseMapAllowed = false;
    bool m_baseMapVisible = true;
    bool m_baseMapFailed = false;
    int m_baseMapZone = 0;
    bool m_baseMapZoneTried = false;

    // ---- 经纬网
    bool m_netLineVisible = false;
    QTimer *m_gridTimer = nullptr;

    // ---- 射击圈
    bool m_shootVisible = false;
    QPointF m_shootCenter;
    bool m_shootCenterFromOwn = false;

    // ---- 工具状态
    Tool m_tool = ToolNone;
    QVector<QPointF> m_pendingPoints;
    bool m_rectDragging = false;
    QPointF m_dragStart;
    bool m_ignoreNextRelease = false;
    QGraphicsLineItem *m_rubberLine = nullptr;
    QGraphicsLineItem *m_rubberClose = nullptr;
    QGraphicsRectItem *m_rubberRect = nullptr;
    QGraphicsEllipseItem *m_rubberCircle = nullptr;
    QGraphicsSimpleTextItem *m_rubberLabel = nullptr;

    // ---- 标绘/量算结果
    QVector<QVector<QPointF>> m_disLines;        // 连续测距
    QVector<QVector<QPointF>> m_areaPolygons;    // 面积
    QVector<AzLine> m_azLines;                   // 方位角
    QVector<PlotShape> m_shapes;                 // 矩形/圆/多边形

    // ---- 保障点路径规划
    QVector<QPointF> m_ghPoints;
    bool m_ghActive = false;
    bool m_ghRouteVisible = true;
    bool m_transferRouteVisible = true;

    // ---- 右键已选点
    SelectedPoint m_selectedPosition;
    QVector<SelectedPoint> m_selectedTargets;
    QPointF m_contextScenePos;
    bool m_hasContextPoint = false;

    // ---- 状态栏一次性提示
    QString m_tempNote;
    QTimer *m_noteTimer = nullptr;
};

#endif // AR3MAP_H
