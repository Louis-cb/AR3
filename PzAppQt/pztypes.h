#ifndef PZTYPES_H
#define PZTYPES_H

// 原工程 AR3hh\public.h / mysys.h / comm.h 里的公共数据结构移植。
//
// 迁移原则：
//   1. 字段名、字段顺序、注释一律照原工程抄，方便和原代码逐行对照；
//   2. 只把 Windows/MFC 专有的东西换掉，其余不动：
//        BYTE  -> unsigned char
//        BOOL  -> int（Win32 的 BOOL 本来就是 int）
//        HWND  -> quintptr（原程序存窗口句柄，Qt 版不再需要，保留占位）
//        CArray/CString -> 不进入结构体（原结构体里只有 TARGET_LIST 用到，界面没用到，不迁）
//   3. **long 一律改成 PZLONG**。这是本次移植最容易踩的坑：
//        VC6/Windows 的 long 恒为 32 位，而 Linux x86-64 的 long 是 64 位。
//        这些结构体原来是共享内存的二进制布局，直接沿用 long 会让
//        XYH_COOR 从 12 字节变成 16 字节，坐标换算、报文解析的偏移全都会错。
//        用 int32_t 把"32 位"这件事固定下来，两个平台行为一致。
//   4. 宏常量（数组容量等）照抄，值不能改。

#include <QtGlobal>
#include <cstdint>

// ---------------------------------------------------------------- 基础类型
typedef unsigned char BYTE;
typedef int BOOL;

// 原工程里的 long（VC6/Windows 恒为 32 位）
typedef std::int32_t PZLONG;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif

// ---------------------------------------------------------------- 公共宏（public.h）
// 数组容量，值与原工程一致，不能改
#define ZHAN_NUM              30    // 战斗队形站数
#define PRE_POS24             24
#define TASK_NUM10            10
#define TARGET120             120   // 目标
#define FDZKNUM30             30
#define TASKSTATE30           30
#define ZBDNUM5               5
#define SAFENUM               24
#define JZDOTNUM              10
#define BZDOTNUM              4
#define GUN_NUM               12
#define OIL_NUM               50
#define BTYNUM                4
#define GUNNUM                6
#define AMMO_NUM              6

#define DOT_NUM               10    // comm.h：安全区最多顶点数

// 原 StdAfx.h 的屏幕尺寸常量
#define CXSCREEN              1024
#define CYSCREEN              768
#define MAX_ITEM              150
#define MAXBUF                2400

// ---------------------------------------------------------------- 2.1 基本数据结构
// 1）水平面直角坐标
typedef struct _XY_COOR
{
    PZLONG x;   // 北向
    PZLONG y;   // 东向含带号
} XY_COOR;

// 2）三维直角坐标
typedef struct _XYH_COOR
{
    PZLONG x;   // 北向
    PZLONG y;   // 东向含带号
    short  h;   // 海拔高
} XYH_COOR;

// 3）经纬度绝对坐标
typedef struct _LONLAT_COOR
{
    double lon;  // 经度，度为单位 0-30，精确到小数后 5 位
    double lat;  // 纬度，度为单位 -90-90
} LONLAT_COOR;

// 5）极坐标
typedef struct _BDE
{
    float b;  // 两点间的方位角(mil)
    float d;  // 两点间的距离 (m)
    float e;  // 两点间的高低角(mil)
} BDE;

// 6）矩形数据结构（大小由矩形表示，走向是长边和北向的夹角）
typedef struct _LWO
{
    short len;  // 长(m)
    short wid;  // 宽(m)
    short ori;  // 走向，长边和北向的夹角(mil)
} LWO;

// 2.1.2 日期时间结构
typedef struct _MY_DATE
{
    short int year;  // 年
    char month;      // 月：1-12
    char day;        // 日：1-31
} MY_DATE;

typedef struct _MY_TIME
{
    char hour;  // 时：0-24
    char min;   // 分：0-60
    char sec;   // 秒：0-60
} MY_TIME;

typedef struct _DATE_TIME
{
    MY_DATE date;
    MY_TIME time;
} DATE_TIME;

// 系统对时
typedef struct _SYS_TIME
{
    BYTE style;  // 对时方式 0:人工 1:GPS对时
    MY_DATE Date;
    MY_TIME Time;
    BYTE delay;
} SYS_TIME;

// ---------------------------------------------------------------- 2.2 目标等
// 1）目标
typedef struct _TARGET
{
    char TGT_Code[5];        // 编号：第 1 个字符是大写英文字母，其余为数字（M固定/Y运动/R试射点/Z阻击点）
    unsigned char type;      // 目标性质
    DATE_TIME date_time;     // 发现时间
    XYH_COOR xyh;            // 目标中心坐标
    short face;              // 正面 米 >=0
    short depth;             // 纵深 米 >=0
    short posture;           // 态势（正面走向与基准射向的夹角）
    unsigned char importance;// 1-3 重要 很重要 非常重要
    unsigned char xh;        // 0:未选中 1：选中
} TARGET;

// 指挥员规定
typedef struct _COMMANDER
{
    unsigned char ammotype;       // 战斗类型
    unsigned char dantype;        // 弹种 0：BRC4 1:BRC3
    short int dylimit;            // 弹药限额
    short int jzsx;               // 基准射向
    unsigned short int leftlimit; // 左射界
    unsigned short int rightlimit;// 右射界
    int maxdis;                   // 最大射距离
    int mindis;                   // 最小射距离
    unsigned char coor_type;      // 使用坐标系
} COMMANDER;

// ---------------------------------------------------------------- 2.5 战斗队形
typedef struct _MY_POSITION
{
    char POS_type;             // 0 发射阵地 1 技术阵地
    char POS_ON;               // 阵地号
    XYH_COOR xyh;
    unsigned char station_code;// 站码
} MY_POSITION;

typedef struct _PRE_POSITION
{
    char POS_type;  // 0 发射阵地 1 技术阵地
    char POS_ON;    // 阵地号
    XYH_COOR xyh;
} PRE_POSITION;

// ---------------------------------------------------------------- 气象
typedef struct _LOW_WEATHER
{
    unsigned char Low_ce;  // 低空分层
    int wind_ORI;          // 低空风向 0-6400
    short wind_speed;      // 低空风速 单位:0.1m/s
    short low_height;      // 低空高度 单位:0.1米
} LOW_WEATHER;

typedef struct _WEATHER_HEAD
{
    char met_code[11];            // 气象编码
    char hour;                    // 探测结束时间 0-24
    char minute;                  // 分 00-60
    short station_height;         // 气象站高程
    int station_air_pressure;     // 气象站气压 0.1pha
    LOW_WEATHER low_air[3];
    char validLayer;
} WEATHER_HEAD;

typedef struct _WEATHER_BOBY
{
    short height;             // 海拔高度
    short wind_speed;         // 风速 单位:0.1m/s
    int wind_ORI;             // 风向 0.1
    short air_temperature;    // 高空虚温 0.1K
    int air_press;            // 高空气压 0.1pha
} WEATHER_BOBY;

typedef struct _WEATHER
{
    MY_TIME time;
    short station_height;
    LOW_WEATHER low_air[3];
    char ce_num;
    WEATHER_BOBY weather_boby[100];
} WEATHER;

typedef struct _LSWEATHER
{
    WEATHER_HEAD weather_head;
    WEATHER_BOBY weather_boby[100];
    char ce_num;  // 气象层数
} LSWEATHER;

// ---------------------------------------------------------------- 系统配置
typedef struct _BATTALION_SYSTEM_CON
{
    char YL_ID;            // 营/连指挥模式标志：营0，连1
    char BTRY_NUM;         // 营配置的连数 1-4
    char BTRY_Gun_Num[6];  // 连配置炮数 1-6
    char metro;            // 0:不配气象 1：配气象
} BATTALION_SYSTEM_CON;

typedef struct _SYSTEM_PUBLIC_CON
{
    char dyztc;  // 弹药装填车 0~12
    char dyysc;  // 弹药运输车 0~6
    char jdwxc;  // 连配置炮数 0-6
    char dzwxc;  // 电子维修车 0~2
} SYSTEM_PUBLIC_CON;

// GPS 信息
typedef struct _GpsStruct
{
    unsigned char GpsHour;
    unsigned char Gpsminute;
    unsigned char GpsSecond;
    double GpsLongitude;
    double GpsLatitude;
    unsigned short GpsHeight;
    unsigned short GpsYear;
    unsigned char GpsMonth;
    unsigned char GpsDay;
    BYTE star_num;
    PZLONG xx;  // 北向
    PZLONG yy;  // 东向
} GpsStruct;

// ---------------------------------------------------------------- 弹药/油料/人员
typedef struct _AMMO_TYPE_NUM
{
    unsigned char unit;
    char ammo_type;        // 弹种：0 BRC4、1 BRC3
    int bomb_weight;       // 0.01kg 弹重
    int yao_weight;        // 0.01kg 装药量
    int yao_temp;          // 0.1 药温
    short dan_num;         // 计划弹数
    short int Now_dannum;  // 现存弹数
} AMMO_TYPE_NUM;

typedef struct _JHOIL_TYPE_NUM
{
    unsigned char unit;
    char Oil_type;     // 油料种类：0其它、1汽油、2柴油、3机油
    short Oil_num;     // 油料升
    short int Now_Oilnum;  // 现存油料
} JHOIL_TYPE_NUM;

typedef struct _JHPEOP_NUM
{
    unsigned char unit;
    short int Peop;        // 总人数
    short int Now_Peopnum; // 现存人数
} JHPEOP_NUM;

// ---------------------------------------------------------------- 射击口令
typedef struct _TAR_BOMB_NUM
{
    char target_code[5];   // 打击目标编号
    unsigned char bomb_num;// 使用弹数
} TAR_BOMB_NUM;

typedef struct _TAR_BOMB_NUM1
{
    char target_code[4];   // 打击目标编号
    unsigned char bomb_num;// 使用弹数
} TAR_BOMB_NUM1;

typedef struct _SHOOT_EL_AZ
{
    float EL;         // 标尺
    float AZ;         // 方向
    float K1;         // 泛函系数 K1
    float K2;         // 泛函系数 K2
    float count_valu; // 泛函计算值
    float Open_time;  // 开仓时间
} SHOOT_EL_AZ;

typedef struct _BRE_ZHUYUAN
{
    float FangXiang;     // 方向
    float BiaoChi;       // 表尺
    float HangXiangJiao; // 航向角
} BRE_ZHUYUAN;

typedef struct _TASK_TARGET
{
    char TGT_Code[5];      // 目标编号
    unsigned char type;    // 目标类别
    XYH_COOR xyh;          // 目标中心坐标
    short face;            // 正面 米 >=0
    short depth;           // 纵深 米 >=0
} TASK_TARGET;

typedef struct _PLAN_TASK_KL
{
    unsigned char fire_unit;    // 火力单位
    unsigned char firepos_type; // 发射阵地类型
    char firepos_num;           // 发射阵地编号
    char task_target[5];        // 打击目标编号
    unsigned char bomb;         // 使用弹种
    unsigned char bomb_num;     // 每炮弹数
    unsigned char shootstyle;   // 发射方式
    unsigned char fire_id;      // 射击时机 0按指挥信号放 1按规定时间放
    MY_TIME fire_time;          // 射击开始时间
    unsigned char command_sign; // 指挥信号 1红2白3绿4黄5青6蓝7紫
} PLAN_TASK_KL;

typedef struct _LS_TASK_KL
{
    unsigned char fire_unit;
    unsigned char firepos_type;
    char firepos_num;
    TASK_TARGET task_target;
    unsigned char bomb;
    unsigned char bomb_num;
    unsigned char shootstyle;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
} LS_TASK_KL;

typedef struct _PLAN_SHOOT_KL
{
    unsigned char flag;   // 高4位为任务号；低4位表示决定诸元方式 0炮决定诸元 1连决定诸元
    PLAN_TASK_KL taskkl;
    SHOOT_EL_AZ EL_AZ;
} PLAN_SHOOT_KL;

typedef struct _LS_SHOOT
{
    LS_TASK_KL taskkl;
    SHOOT_EL_AZ EL_AZ;
} LS_SHOOT;

typedef struct _POS_ZY_KL
{
    unsigned char zy_unit;      // 转移单位
    unsigned char zypos_type;   // 转移阵地类型
    BYTE zypos_num;             // 转移阵地编号
    DATE_TIME zy_time;          // 到达目的地时间
    XYH_COOR dot[5];            // 经过点坐标（原 public.h:857 是 XYH_COOR，带高程）
    unsigned dot_num;           // 经过点个数
} POS_ZY_KL;

typedef struct _LS_SHOOT_KL
{
    unsigned char flag;   // 0 炮决定诸元 1 连决定诸元
    BYTE lskl_num;
    LS_SHOOT kl[30];
    POS_ZY_KL pos_zy[5];
    char move_num;
} LS_SHOOT_KL;

typedef struct _REPORT_ELAZ
{
    unsigned char fire_unit;    // 火力单位
    char task_target[4];        // 打击目标编号
    unsigned char bomb;
    unsigned char bomb_num;
    unsigned char shoot_style;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
    SHOOT_EL_AZ EL_AZ;
} REPORT_ELAZ;

typedef struct _REPORT_BRE_ELAZ
{
    unsigned char fire_unit;     // 火力单位
    char mbgs;                   // 目标个数
    TAR_BOMB_NUM1 usebomb[10];   // 打击目标编号 / 打击此目标弹数
    unsigned char bomb;
    unsigned char all_num;       // 总弹数
    unsigned char shoot_style;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
    BRE_ZHUYUAN zhuyuan;
    char zdfs;                   // 制导方式
} REPORT_BRE_ELAZ;

// ---------------------------------------------------------------- 130 制导火箭
typedef struct _WEATHER_BOBY130
{
    int height;                 // 海拔高度
    int air_press;              // 高空气压 0.1pha
    short air_temperature;      // 高空虚温 0.01K
    short North_wind_speed;     // 北向风速 0.01m/s
    short East_wind_speed;      // 东向风速 0.01m/s
} WEATHER_BOBY130;

typedef struct _WEATHER130
{
    BYTE unit;                  // 作战单位
    char ce_num;                // 气象层数
    WEATHER_BOBY130 boby[300];
} WEATHER130;

typedef struct _PLAN_LS_TASK_KL130
{
    unsigned char fire_unit;
    unsigned char firepos_type;
    char firepos_num;
    unsigned char tar_num;
    char task_target[12][5];
    TAR_BOMB_NUM usebomb[12];
    unsigned char bomb;
    unsigned char bomb_num;
    unsigned char shootstyle;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
} PLAN_LS_TASK_KL130;

typedef struct _PLAN_LS_TASK_KL370
{
    unsigned char decidemode;   // 决定诸元方式
    unsigned char guidemode;    // 制导方式
    unsigned char fire_unit;
    unsigned char firepos_type;
    char firepos_num;
    unsigned char tar_num;      // 打击目标个数
    TAR_BOMB_NUM usebomb[10];
    unsigned char bomb;
    unsigned char bomb_num;
    unsigned char shootstyle;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
} PLAN_LS_TASK_KL370;

typedef struct _SHOOT_EL_AZ130
{
    BYTE unit;    // 作战单位
    float EL;     // 精度 0.01mil
    float AZ;     // 精度 0.1mil
    float K1;     // 精度 0.001 角度
} SHOOT_EL_AZ130;

typedef struct _SPEED_TABLE
{
    short time;       // 时间 精确到 0.001 秒
    int North_Speed;  // 北向速度 0.01m/s
    int Z_Speed;      // 天向速度 0.01m/s
    int East_Speed;   // 东向速度 0.01m/s
} SPEED_TABLE;

typedef struct _SPEED_TABLE130
{
    BYTE unit;
    SPEED_TABLE SpeedTable[100];
} SPEED_TABLE130;

typedef struct _FIRE_PLAN_LIST130
{
    unsigned char fire_unit;
    unsigned char firepos_type;
    BYTE firepos_num;
    BYTE tarnn;              // 目标个数
    TAR_BOMB_NUM usebomb[12];
    unsigned char bomb;
    unsigned char bomb_num;
} FIRE_PLAN_LIST130;

typedef struct _YING_SEASON_FIRE130
{
    char taskno;                       // 任务号
    char taskname[40];                 // 作战任务描述（原 FILE_NAME_LENGTH 40）
    unsigned char shootstyle;          // 发射方式 0车内 1车外
    unsigned char fire_id;             // 射击时机
    MY_TIME fire_time;                 // 射击开始时间
    unsigned char command_sign;        // 指挥信号
    unsigned char list_num;
    FIRE_PLAN_LIST130 plan_list[24];
    POS_ZY_KL MovPos[5];               // 转移阵地
    char zy_num;
    char flag;                         // 0 未执行 1 执行过 2 正在执行
} YING_SEASON_FIRE130;

typedef struct _PLAN_LS_SHOOT_KL130
{
    unsigned char kl_flag;    // 计划内=1；计划外=2
    unsigned char flag;       // 高4位任务号；低4位决定诸元方式
    BYTE lskl_num;            // 口令个数
    PLAN_LS_TASK_KL130 kl[30];
} PLAN_LS_SHOOT_KL130;

typedef struct _REPORT_ELAZ130
{
    unsigned char fire_unit;
    BYTE tarnn;                 // 目标个数
    TAR_BOMB_NUM usebomb[12];
    unsigned char bomb;
    unsigned char bomb_num;
    unsigned char shoot_style;
    unsigned char fire_id;
    MY_TIME fire_time;
    SHOOT_EL_AZ130 EL_AZ;
} REPORT_ELAZ130;

// ---------------------------------------------------------------- 火力计划
typedef struct _FIRE_PLAN_LIST
{
    unsigned char fire_unit;
    unsigned char firepos_type;
    BYTE firepos_num;
    char target_code[5];   // 打击目标编号
    unsigned char bomb;
    unsigned char bomb_num;
} FIRE_PLAN_LIST;

typedef struct _YING_SEASON_FIRE
{
    char taskno;
    char taskname[40];             // 原 FILE_NAME_LENGTH 40
    unsigned char shootstyle;
    unsigned char fire_id;
    MY_TIME fire_time;
    unsigned char command_sign;
    unsigned char list_num;
    FIRE_PLAN_LIST plan_list[24];
    POS_ZY_KL MovPos[5];
    char zy_num;
    char flag;
} YING_SEASON_FIRE;

// 本车导航数据
typedef struct _SELF_ZY_DATA
{
    unsigned char dot_num;  // 经过点个数
    XYH_COOR Begin_Dot;     // 起始点
    XYH_COOR dot[5];        // 经过点坐标
    XYH_COOR End_Dot;       // 结束点
} SELF_ZY_DATA;

// ---------------------------------------------------------------- 通信设置
typedef struct _COMM_SET
{
    short int zhanma;  // 站码
    BYTE xindao;       // 使用信道
} COMM_SET;

typedef struct _BZHAN_SET
{
    BYTE bzzhan;   // 本站站码
    BYTE seatflag; // 0:指挥控制席 1:操作员席
} BZHAN_SET;

typedef struct _CHOOSE_SEND
{
    BYTE zhan;  // 本站站码
    BYTE flag;  // 选中标志
} CHOOSE_SEND;

typedef struct _UNIT_FLAG
{
    BYTE unit;
    BYTE flag;
} UNIT_FLAG;

typedef struct _YJ_COMMAND
{
    BYTE bty;
    UNIT_FLAG gun[6];
} YJ_COMMAND;

typedef struct _QX_COMMAND
{
    BYTE format;       // 气象格式
    int height;        // 探测高度
    MY_TIME begintime;
    MY_TIME firsttime;
    BYTE interval_hour;
    BYTE interval_minut;
} QX_COMMAND;

typedef struct _COMM_ADMIN
{
    BYTE zhanma;
    char zk_seat[20];
    char map_seat[20];
} COMM_ADMIN;

typedef struct _NETMAPINFO
{
    BYTE zhanma;    // 组网站码（给出应答方）
    BYTE comm_num;  // 组网次数
    MY_TIME time;   // 最近一次收到组网应答的时间
} NETMAPINFO;

typedef struct _PROMPT_INFO
{
    char buf[50];             // 发报内容、收报内容
    MY_TIME Send_time;        // 发报时间
    BYTE Send_Unit;           // 发报单位
    BYTE Receiv_Unit[30];     // 收报单位
    BYTE Receiv_num;          // 收报单位个数
} PROMPT_INFO;

typedef struct _WXTASK_INFO
{
    char buf[41];             // 维修任务描述
    BYTE bad_unit[20];        // 故障装备代码
    BYTE task_Unit[20];       // 执行任务单位
    BYTE task_state[10];      // 任务完成情况 0已完成 1未完成 2进行中
    BYTE record_name[20];     // 记录人名称
} WXTASK_INFO;

// ---------------------------------------------------------------- 地图
typedef struct _MAPDATA_INFO
{
    int mapscale;       // 地图比例尺分母
    int maptype;        // 地图类型 0 map 图，5 自定义矢量图
    XYH_COOR stationCoor; // 中心站点坐标
} MAPDATA_INFO;

// ---------------------------------------------------------------- 各类计数（原 STRID / NUM_FLAG）
typedef struct _STRID
{
    unsigned char TARGET_ID;          // 射击区里的目标
    unsigned char MY_POSITION_ID;
    unsigned char PRE_POSITION_NUM;   // 计划阵地库
    unsigned char YING_SEASON_FIRE_ID;// 上级任务口令
    unsigned char SEASON_YING_PLAN_ID;// 当前营计划（不用）
    unsigned char LIAN_PLAN_ID;       // 当前连计划
    unsigned char new_weather_num;    // 新气象个数
    unsigned char plan_shoot_kl_num;  // 一次计划内射击口令个数
    unsigned char plan_task_kl_num;
    unsigned char ls_shoot_kl_num;    // 一次计划外射击口令个数（不用）
    unsigned char ls_task_kl_num;
    unsigned char Report_kl_num;      // 接收下级射击口令个数
    unsigned char move_kl_num;        // 转移口令个数（不用）
    unsigned char bty1_dan_yao_num;
    unsigned char bty2_dan_yao_num;
    unsigned char bty3_dan_yao_num;
    unsigned char bty4_dan_yao_num;
    unsigned char bty1_oil_num;
    unsigned char bty2_oil_num;
    unsigned char bty3_oil_num;
    unsigned char bty4_oil_num;
    unsigned char bty1_peop_num;
    unsigned char bty2_peop_num;
    unsigned char bty3_peop_num;
    unsigned char bty4_peop_num;
    unsigned char dq_bty1_dan_yao_num;
    unsigned char dq_bty2_dan_yao_num;
    unsigned char dq_bty3_dan_yao_num;
    unsigned char dq_bty4_dan_yao_num;
    unsigned char SMessage_num;       // 发报个数
    unsigned char RMessage_num;       // 收报个数
    unsigned char Wx_task_num;        // 维修任务个数
    BYTE bAmmoNum;
} STRID;

// ---------------------------------------------------------------- SYSTEM_DATA（原 mysys.h）
typedef struct _SYSTEM_DATA   // dynamic
{
    TARGET target[TARGET120];                       // 射击区里的目标
    MY_POSITION position[ZHAN_NUM];                 // 当前战斗队形
    PRE_POSITION pre_position[PRE_POS24];           // 预选阵地库
    YING_SEASON_FIRE leveltask[TASK_NUM10];         // 一次计划最大 10 个任务
    WEATHER use_weather;                            // 当前使用的气象
    LSWEATHER ls_use_weather;
    LSWEATHER new_weather[5];                       // 最新收到的气象
    AMMO_TYPE_NUM bty1_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM bty2_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM bty3_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM bty4_dan_yao[GUN_NUM];

    JHOIL_TYPE_NUM btn_Oil;
    JHOIL_TYPE_NUM Metro_Oil;
    JHOIL_TYPE_NUM bty1_Oil[OIL_NUM];
    JHOIL_TYPE_NUM bty2_Oil[OIL_NUM];
    JHOIL_TYPE_NUM bty3_Oil[OIL_NUM];
    JHOIL_TYPE_NUM bty4_Oil[OIL_NUM];

    JHPEOP_NUM btn_peop;
    JHPEOP_NUM Metro_peop;
    JHPEOP_NUM bty1_peop[OIL_NUM];
    JHPEOP_NUM bty2_peop[OIL_NUM];
    JHPEOP_NUM bty3_peop[OIL_NUM];
    JHPEOP_NUM bty4_peop[OIL_NUM];

    AMMO_TYPE_NUM dan_yao[AMMO_NUM];
    AMMO_TYPE_NUM dq_bty1_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM dq_bty2_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM dq_bty3_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM dq_bty4_dan_yao[GUN_NUM];
    AMMO_TYPE_NUM yaowen;

    COMMANDER define;                               // 指挥员规定
    PLAN_SHOOT_KL plan_shoot_kl[30];                // 计划内射击口令
    PLAN_SHOOT_KL plan_task_kl[30];                 // 计划内射击任务口令
    LS_SHOOT_KL ls_shoot_kl;                        // 计划外射击口令
    LS_SHOOT_KL ls_task_kl;                         // 计划外任务口令

    // --------------------- 制导火箭 ---------------------
    PLAN_LS_SHOOT_KL130 plan_shoot_kl130;           // 计划内射击口令
    PLAN_LS_TASK_KL370 kl370[TARGET120];
    REPORT_ELAZ130 Report_kl130[30];                // 接收下级上报诸元
    WEATHER130 Ballistic_wheather[30];              // 弹道气象
    SPEED_TABLE130 Speed_table[30];                 // 速度表
    SHOOT_EL_AZ130 Shoot_param[30];                 // 射击诸元
    YING_SEASON_FIRE130 hl_jh[3];                   // 火力计划
    // ----------------------------------------------------

    REPORT_ELAZ Report_kl[30];                      // 接收下级上报 brc 诸元
    REPORT_BRE_ELAZ Report_brekl[30];               // 接收下级上报 bre 诸元
    POS_ZY_KL pos_zy[5];                            // 转移数据
    SELF_ZY_DATA self_zy;                           // 本车导航数据
    STRID id_num;
    CHOOSE_SEND sendflag[ZHAN_NUM];                 // BTN METRO
    CHOOSE_SEND recflag[ZHAN_NUM];
    WXTASK_INFO Wxtask_info[50];
    XY_COOR mainw;                                  // 窗口位置
    // 原程序这里还有三个 HWND（Status_hWnd / Map_hWnd / MapView_hWnd）用来存窗口句柄。
    // Qt 版界面之间用信号槽通信，不再需要句柄，但为了和原结构体对齐保留占位字段。
    quintptr Status_hWnd;
    quintptr Map_hWnd;
    quintptr MapView_hWnd;

    // ----------------------------- map -----------------------------
    MAPDATA_INFO Map_Info;                          // 地图和中心点信息
} SYSTEM_DATA;

// ---------------------------------------------------------------- SYSTEM_PUBLIC_DATA
typedef struct _SYSTEM_PUBLIC_DATA
{
    char reportflg;              // 调取命令字参数 reportflg=100 时为射击任务正在进行
    char GetDotFlg;              // 取点标志 1：为取点
    char ydflg;                  // 应答标志
    BYTE ypflag[3];
    char shootklflg;             // 当前发送射击口令标志 1：计划内 2：计划外
    char klflag;                 // 任务口令/射击口令标志
    XYH_COOR GetDotArray[8];     // 图上取点数组

    BYTE qx_flag;                // 0:标准气象 1：AR气象
    BYTE mnxl_flag;              // 0:模拟训练器 1：实装作战
    BYTE command_flag;           // 0:逐级指挥 1:越级指挥
    BYTE replace_flag;           // 接替指挥 0:不接替 1：接替
    BYTE replace_BTY;            // 接替的连号
    int SelfCheck[10];           // 自检信息（原 BOOL[10]）
    char free_buffer[610];       // 自由报文

    BATTALION_SYSTEM_CON system_config;   // 系统配置
    SYSTEM_PUBLIC_CON pub_config;         // 话传配置
    SYS_TIME systime;                     // 系统对时
    COMM_ADMIN comm_admin[10];            // 通信管理
    GpsStruct GpsInfo;                    // gps 信息
    BZHAN_SET selfinfo;                   // 本级信息
    YJ_COMMAND yjcommand;                 // 越级指挥
    QX_COMMAND qxcommand;                 // 气象探测命令
    COMM_SET ycommset[5];                 // 不用
    COMM_SET lcommset[3][6];              // 不用
    char buffer[50];                      // 收到报文后显示字符串缓冲区
    PROMPT_INFO Send_Info[100];           // 发报信息
    PROMPT_INFO Receive_Info[100];        // 收报信息
    NETMAPINFO NetMapInfo[30];            // 组网图使用
    char lang_flg;                        // 语言标志 1:中文 2:英文
} SYSTEM_PUBLIC_DATA;

// ---------------------------------------------------------------- SYSTEM_USE_DATA（原 comm.h）
typedef struct _FDZK_DATA   // 分队状况
{
    BYTE Fdzk_unit;        // 作战单位编码
    BYTE unit_state;       // 装备状况
    BYTE POS_type;
    BYTE POS_ON;           // 阵地编号
    XYH_COOR xyh;          // 位置
    BYTE Now_Dtype;        // 现存弹种
    BYTE Now_DTotal;       // 现存弹数
    BYTE Peop_num;         // 现存人数
    BYTE Oil_type;         // 现存油料种类 0其它 1汽油 2柴油 3机油
    short int Oil_Weight;  // 现存油料（升）
} FDZK_DATA;

typedef struct _ZBD_DATA     // 遮蔽顶
{
    char zb_code;           // 遮蔽顶编号
    char tar_code[4];       // 目标编号
    BYTE Pos_code;          // 发射阵地编号
    int zb_dis;             // 遮蔽距离（距发射阵地，米）
    short zb_gd;            // 遮蔽顶高度
    XYH_COOR xyh;           // 遮蔽顶中心坐标
} ZBD_DATA;

typedef struct _SafeArea_DATA   // 安全区
{
    BYTE Safe_code;         // 安全区编号 00~99
    BYTE Dot_num;           // 安全区顶点数
    BYTE Dot_xh[DOT_NUM];   // 0~9 顶点序号
    XYH_COOR xyh[DOT_NUM];  // 顶点坐标
} SafeArea_DATA;

typedef struct _JZDOT_DATA   // 校正点
{
    BYTE jz_code;    // 校正点编号
    BYTE unit;       // 火炮单位
    XYH_COOR xyh;    // 校正点坐标
} JZDOT_DATA;

typedef struct _BZDOT_DATA   // 保障点
{
    BYTE GiveDot_flag;      // 0弹药补给点 1油料补给点 2维修分队 3气象保障分队
    XYH_COOR xyh;           // 保障点坐标
    char place_name[20];    // 地名
} BZDOT_DATA;

typedef struct _Task_state   // 任务完成情况
{
    BYTE unit;              // 作战单位
    char tar_code[4];       // 目标编号
    BYTE finish_flg;        // 完成情况
    DATE_TIME date_time;    // 完成时间
    BYTE used_danyao;       // 消耗弹药
} Task_state;

typedef struct _MZD_DATA
{
    BYTE unit;
    short int fh;
} MZD_DATA;

typedef struct _USE_DATA_NUM
{
    BYTE fdzk_data_num;   // 分队组数
    BYTE zbd_data_num;    // 遮蔽顶数据
    BYTE safe_data_num;   // 安全区组数
    BYTE jzdot_data_num;  // 校正点组数
    BYTE bzdot_data_num;  // 保障点组数
    BYTE Task_state_num;  // 连向营上报时，任务完成情况组数
    BYTE mzd_num;         // 瞄准点数
    BYTE wxtask_num;      // 维修任务数
} USE_DATA_NUM;

typedef struct _SYSTEM_USE_DATA
{
    FDZK_DATA fdzk_data[FDZKNUM30];
    Task_state task_data[TASKSTATE30];
    ZBD_DATA zbd_data[ZBDNUM5];
    SafeArea_DATA safe_data[SAFENUM];
    JZDOT_DATA jzdot_data[JZDOTNUM];
    BZDOT_DATA bzdot_data[BZDOTNUM];
    MZD_DATA mzd_data[25];

    COMM_SET BTNComm;
    COMM_SET BTYComm[4];
    COMM_SET GunComm[6];
    COMM_SET MetroComm;

    USE_DATA_NUM usedata_num;
} SYSTEM_USE_DATA;

// ---------------------------------------------------------------- 设备状态结构
// 下面这一组原来在 StdAfx.h（第 198~396 行），不在 AR3hh 里，但同样被多个界面共用，
// 所以一并放进公共类型头。字段名/顺序/注释照原文件。
typedef struct _GUN_PRE_STATE
{
    float hengqing;        // 横倾
    float zongqing;        // 纵倾
    short int fangwei;     // 定向管方位
    short int biaochi;     // 定向管表尺
    short int beixiangjiao;// 车体北向角
    PZLONG X;              // 炮车坐标 X
    PZLONG Y;              // 炮车坐标 Y
    short int H;           // 炮车坐标 H
} GUN_PRE_STATE;

typedef struct _SELF_CHECK
{
    char FCSC;
    char FCC;
    char SS;
    char NAV;
    char TS;
    char GNSS;
    char GCU;
} SELF_CHECK;

typedef struct _GD_SELFCKECK   // 惯导自检
{
    char GDZhuangTai;  // 惯导状态
    char GDGZZT;       // 惯导工作状态
} GD_SELFCHECK;

typedef struct _GD_START       // 惯导启动结果
{
    char GDQingDongJieGuo;  // 惯导启动结果
    char GDZhuangTai;       // 惯导状态
} GD_START;

typedef struct _GD_FINDNORTH   // 惯导寻北结果
{
    char GDXunbeiJieGuo;  // 惯导寻北结果
    char GDZhuangTai;     // 惯导状态
} GD_FINDNORTH;

typedef struct _GD_ANSWER      // 里程系数和安装误差的应答
{
    char GDXunbeiJieGuo;  // 惯导寻北结果
    char GDZhuangTai;     // 惯导状态
    char GDJiaoZD;        // 校正点坐标应答
} GD_ANSWER;

typedef struct _NAVIG_RESULT   // 惯导导航信息
{
    PZLONG GDNAVIGX;          // 坐标 X（单位 0.000001 度，经度）
    PZLONG GDNAVIGY;          // 坐标 Y（单位 0.000001 度，纬度）
    short GDNAVIGH;           // 坐标 H
    unsigned int hangxiangjiao;// 航向角
    unsigned int dingxiangjiao;// 定向角
    int hengqing;             // 横倾
    int zongqing;             // 纵倾
    unsigned int lc;          // 里程
    char GDZhuangTai;         // 惯导状态
} NAVIG_RESULT;

typedef struct _GD_WC          // 惯导安装误差
{
    short lcxs;   // 里程系数
    short awwca;  // 安装误差 A
    short awwcb;  // 安装误差 B
    short awwcc;  // 安装误差 C
    short awwcd;  // 安装误差 D
    short awwce;  // 安装误差 E
    char GDZhuangTai;  // 惯导状态
} GD_WC;

typedef struct _DM_DATA
{
    BYTE danzhong;      // 弹种
    BYTE danshu;        // 弹数
    BYTE fashefangshi;  // 发射方式
    float K1;
    float K2;
    float fi;
    float T;
} DM_DATA;

typedef struct _DM_STATE
{
    BYTE danzhong;
    BYTE danshu;
    BYTE fashefangshi;
    int jishi;     // 计时
    float K1;
    float K2;
    float fi;
    float T;
    float deT;
} DM_STATE;

typedef struct _DM_SELFCHECK
{
    BYTE zhuban;        // 主板
    BYTE canshu1;       // 参数装定板1
    BYTE canshu2;       // 参数装定板2
    BYTE dankong1;      // 弹上控制板1
    BYTE dankong2;
    BYTE dankong3;
    BYTE dankong4;
    BYTE dankong5;
    BYTE fasheban;      // 发射控制板
    BYTE gongdianban;   // 弹上供电板
} DM_SELFCHECK;

typedef struct _DM_BRC_STATE
{
    char danhao[10];     // 弹号
    char duijie[10];     // 对接
    char battery1[10];   // 热电池1
    char battery2[10];   // 热电池2
    float dianzu[10];    // 发火阻值
    float T[10];
    float deT[10];
    char result[10];     // 发射结果
} DM_BRC_STATE;

typedef struct _DM_ROCKET_SELECT   // 弹数以及每管的选弹情况
{
    BYTE danshu;               // 弹数
    BYTE RocketNum[10];        // 1-10 管的选弹情况
} DM_ROCKET_SELECT;

typedef struct _DM_BRE_STATE
{
    char danhao[10];
    char duijie[10];
    char battery1[10];
    char battery2[10];
    float dianzu[10];
    char step1[10];
    char step2[10];
    char step3[10];
    char step4[10];
    char step5[10];
    char step6[10];
    char step7[10];
    char step8[10];
    char step9[10];
    char step10[10];
    char step11[10];
    char step12[10];
    char step13[10];
    char step14[10];
    char step15[10];
    char step16[10];
    char step17[10];
    char result[10];     // 发射结果
} DM_BRE_STATE;

typedef struct _FEED_BACK   // 反馈
{
    float AZ;      // 方位
    float BL;      // 表尺
    char dwflag;   // 到位指示标志
} FEED_BACK;

typedef struct _CAL_AZBL     // 解算
{
    float AZ;
    float BL;
} CAL_AZBL;

typedef struct _INSTALL_AZBL // 装定
{
    float AZ;
    float BL;
} INSTALL_AZBL;

typedef struct _POSE_CORNER  // 姿态角
{
    float hengqing;
    float zongqing;
} POSE_CORNER;

typedef struct _YAO_WEN      // 药温
{
    float hjwendu;   // 环境温度
    float ywwendu;   // 药温装置温度
} YAO_WEN;

typedef struct _D_HANG      // 导航模式
{
    BYTE Mode;    // 0=GNSS，1=惯导
    BYTE kuangz;
} D_HANG;

// ---------------------------------------------------------------- 弹道解算库接口
// 原来在 DDbeginDll.h。原程序通过 DDbeginDll.dll 导出 DDbegin/DDend 计算弹道，
// 现在没有 Linux 版库，所以这里只保留数据结构（供界面填参/显示结果），
// 计算入口等有库了再接（见报告"尚未移植"一节）。
// 原文件有 #pragma pack(1)：这些结构体是跨 DLL 边界的二进制布局，必须保持紧凑。
#pragma pack(push, 1)

typedef struct _DDIN
{
    int flag;            // 1--用 XYH 计算；0--用 BLH 计算
    int mubiaoNum;       // 打击目标个数
    PZLONG zhendiX;      // 阵地 X 坐标
    PZLONG zhendiY;      // 阵地 Y 坐标
    int zhendiH;         // 阵地 H 坐标
    PZLONG mubiaoX[10];  // 10 组目标 X 坐标
    PZLONG mubiaoY[10];  // 10 组目标 Y 坐标
    int mubiaoH[10];     // 10 组目标 H 坐标
    int danNum[10];      // 每组目标使用的弹数

    double zhendiB;      // 阵地纬度
    double zhendiL;      // 阵地经度
    int zhendiGao;       // 阵地高度
    double mubiaoB[10];  // 10 组目标纬度
    double mubiaoL[10];  // 10 组目标经度
    int mubiaoHGao[10];  // 10 组目标高度
} DDIN;

typedef struct _DDiniIn      // 用于 DDbeginDll 动态库的入口结构体
{
    double ini_weidu;      // 阵地纬度
    double ini_jingdu;     // 阵地经度
    int ini_gaodu;         // 阵地高度
    double mubiao_weidu;   // 目标纬度
    double mubiao_jingdu;  // 目标经度
    int mubiao_gaodu;      // 目标高度
    PZLONG ini_X;          // 阵地 X
    PZLONG ini_Y;          // 阵地 Y
    int ini_H;             // 阵地 H
    PZLONG mubiao_X;       // 目标 X
    PZLONG mubiao_Y;       // 目标 Y
    int mubiao_H;           // 目标 H
} DDiniIn;

typedef struct _DDiniOut     // DDbeginDll 计算出的结果，计算弹道要用
{
    double shexiang;      // 基准射向
    double x;             // 发射坐标系目标 x
    double y;             // 发射坐标系目标 y
    double z;             // 发射坐标系目标 z
    double weidu;         // 阵地的纬度，放到 SG 文件
    int gaodu;            // 阵地的高度，放到 SG 文件

    double multi_sx[8];   // 多目标中坐标参数文件要用的数据
    double multi_x[8];
    double multi_y[8];
    double multi_z[8];

    PZLONG multiX;        // 多目标中的平均目标
    PZLONG multiY;
    int multiH;
} DDiniOut;

typedef struct _DDOut       // 弹道计算完后的结果
{
    double Outshejiao;   // 射角
    double Outshexiang;  // 射向
    double Outhangxiang; // 弹道计算出的航向角
    double Outfuyang;    // 弹道计算出的俯仰角
    double Outgunzhuan;  // 弹道计算出的滚转角
    double OutX;         // 弹道计算出的落点 X（发射坐标系）
    double OutY;         // 弹道计算出的落点 Y
    double OutZ;         // 弹道计算出的落点 Z
} DDOut;

#pragma pack(pop)

#endif // PZTYPES_H
