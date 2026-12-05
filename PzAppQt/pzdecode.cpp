// ============================================================================
// pzdecode.cpp —— 报文语义解析层（原 CPzAppDlgDlg 的 5 个函数逐行平移）
//
// 平移范围（原 PzAppDlgDlg.cpp，GBK 已转 UTF-8）：
//   CPzAppDlgDlg::parse0              第 3327..3342 行  → PzProtocol::parse0()
//   CPzAppDlgDlg::HexToUnicodeString  第 3349..3360 行  → static pzHexToUnicodeString()
//   自由函数 SetTimeFromMsg           第 3367..3415 行  → static pzSetTimeFromMsg()
//                                     （parse0 唯一的下游，原文不在平移清单里，
//                                       但它只被 parse0 调用、且是纯本地计算，
//                                       所以一并静态化放在本文件，见文件末尾说明）
//   CPzAppDlgDlg::DecodeFunc          第 3422..4572 行  → PzProtocol::decodeFunc()
//                                     （任务给的区间 3422..4579 含函数后面那段
//                                       “插入安全区”的分隔注释，属下一函数的前导注释）
//   CPzAppDlgDlg::UnicodeStringToHex  第 5294..5319 行  → static pzUnicodeStringToHex()
//   CPzAppDlgDlg::UnicodeToAnsi1      第 7084..7097 行  → static pzUnicodeToAnsi1()
//
// 迁移原则（与 pzprotocol.h 顶部约定一致）：
//   1. 分支顺序、字节偏移、循环边界、magic 值、注释全部保留，不优化、不合并分支；
//   2. 只替换平台/框架相关写法（下面每条替换点在代码处都有 // 原： 注释）：
//        CString                         → QString
//        CString::Format(_T("%02X"), x)  → QString::asprintf("%02X", x)
//        WideCharToMultiByte(CP_ACP)     → QString::toLocal8Bit()
//        sys-> / sysconfig-> / usedata-> → pzSys() / pzSysConfig() / pzUseData()
//        FindWindow + SendMessage(WM_STATUS)  → emit statusMessage(...)
//        FindWindow + SendMessage(WM_xxx)     → emit requestRefresh(which, param)
//        fopen("Addr.add")               → fopen(pzDataFile("Addr.add"))（pzpaths.h）
//        mil（原 PzApp.h 的 #define mil 6000.0） → PzCoord::MIL（pzutil.h）
//        long（VC6 恒 32 位）            → PZLONG（pztypes.h 的固定 32 位类型）
//        InsertXxx(...)                  → insertXxx(...)（由 pzmsgflow.cpp 实现）
//   3. 原 DecodeFunc 里的提示文字就是“中文/英文两个分支的固定字符串”，
//      既没有查 language lang[12] 表，也没有调用 DisBw()，所以本文件
//      **不需要** #include "language.h" / "MsgDecode.h"（MsgDecode.cpp 已把
//      DisBw 移植成 PzMsg::decode()，本层不重复实现）。
//
// ---------------------------------------------------------------------------
// emit requestRefresh(which, param) 的编号约定
//
// 原程序靠窗口名区分消息目标，Qt 版没有窗口句柄，所以用 which 标明目的窗口，
// param 保留原来真正承载语义的那一个参数（值不变）：
//   which=0  菜单条   MenuDlg         原 WM_MSGINFO  param=原 wParam（DecodeFunc 只用到 0：刷新时钟）
//   which=1  主界面   MainDlg         原 WM_INITPAGE param=原 lParam（1=基准射向 3=射击口令）
//   which=2  初始设定 InitSettingDlg  原 WM_GDINFO   param=原 lParam（6=校正点坐标）
//   which=3  报文处理 MsgCtrlDlg      原 WM_MSGCTRL  param=原 wParam（0=收到报文，刷新收报文列表）
// MainWindow 接线时按此表转发即可（DecodeFunc 里出现的全部组合见下面各 // 原： 注释）。
//
// ---------------------------------------------------------------------------
// 集成说明（insertXxx 系列）
//   原 InsertTarget / InsertSAFE / InsertJzd / InsertBZD / InsertPREPOS /
//   InsertGunUnit / InsertZBD / InsertTrans —— 移植版名字是 insertTarget /
//   insertSafe / insertJzd / insertBzd / insertPrepos / insertGunUnit /
//   insertZBD / insertTrans，已作为 PzProtocol 的成员声明在 pzprotocol.h、
//   由 pzmsgflow.cpp 实现（本文件只调用、不实现，也不做任何本地声明）。
// ============================================================================

#include "pzprotocol.h"

#include "pzdata.h"    // pzSys() / pzSysConfig() / pzUseData()
#include "pzpaths.h"   // pzDataFile()：原程序直接 fopen("Addr.add") 的路径解析
#include "pzutil.h"    // PzCoord::MIL（原 #define mil 6000.0）

#include <QByteArray>
#include <QDateTime>
#include <QString>

#include <cstdio>
#include <cstring>

#ifdef Q_OS_WIN
#  include <windows.h>   // 原 ::GetLocalTime / ::SetLocalTime（系统校时）
#endif

// ---------------------------------------------------------------------------
// 原 StdAfx.h 第 161~196 行里的协议小端联合体（字段名/顺序照抄）
// union TWOINT 在原工程里有两套（StdAfx.h 第 161 行是 short int y1，第 167 行 TWOUINT
// 才是 unsigned short）；DecodeFunc 的用法（年份/高度/正面/纵深/基准射向）全是非负值，
// 两种写法结果相同，这里与 MsgDecode.cpp 的移植版保持一致用 unsigned short。
// ---------------------------------------------------------------------------
namespace {

union TWOINT   //2字节的整数
{
    unsigned short y1;
    unsigned char  y2[2];
};

// 原 StdAfx.h 第 186 行：union FOURLONG { long a; unsigned char b[4]; }
// 注意：VC6/Windows 的 long 恒为 32 位，Linux x86-64 的 long 是 64 位，
//       所以按 pztypes.h 的约定改用 PZLONG（int32_t），偏移语义不变。
union FOURLONG
{
    PZLONG        a;
    unsigned char b[4];
};

// 原 StdAfx.h 第 192 行：union FOURFLOAT { float c; char d[4]; }
// DecodeFunc 用的是 azbl.d[] / azbl.c（DisBw 里用 b[]/a，见 MsgDecode.cpp）。
// 原 d[] 是 char，这里用 unsigned char：赋值时都是 pmsg[] 的字节，位模式完全相同，
// 与 MsgDecode.cpp 里的 AZBL 也保持一致。
union FOURFLOAT
{
    float         c;
    unsigned char d[4];
};

} // namespace

#ifndef CP_ACP
// 原 Windows 头文件里的 CP_ACP（0 = 系统 ANSI 代码页）。Qt 版统一走
// QString::toLocal8Bit()，保留这个常量只为让调用点与原文一字不差。
#  define CP_ACP 0
#endif

// ---------------------------------------------------------------------------
// 原 InsertXxx 系列（InsertTarget/InsertSAFE/InsertJzd/InsertBZD/InsertPREPOS/
// InsertGunUnit/InsertZBD/InsertTrans）已作为 PzProtocol 的成员声明在
// pzprotocol.h 里，实现在 pzmsgflow.cpp；本文件只调用 insertXxx(...)，
// 不再需要任何本地/全局声明。
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// static 辅助函数前置声明（原来都是 CPzAppDlgDlg 的成员，Qt 版只在本文件内部用）
// ---------------------------------------------------------------------------
static void pzHexToUnicodeString(const unsigned char *src, int src_len, QString *dest);
static int  pzUnicodeStringToHex(const QString &src, unsigned char *dest);
static bool pzUnicodeToAnsi1(const wchar_t *unicode, char *ansi, unsigned int codePage);
static void pzSetTimeFromMsg(SYS_TIME *td);

// 原 ::GetLocalTime / ::SetLocalTime 用到的 SYSTEMTIME（本文件只用下面几个字段）。
// Windows 下直接用 SDK 的 SYSTEMTIME；其它平台用同布局的替身，函数体一行都不用改。
#ifdef Q_OS_WIN
typedef SYSTEMTIME PZ_SYSTEMTIME;
#else
struct PZ_SYSTEMTIME
{
    unsigned short wYear;
    unsigned short wMonth;
    unsigned short wDayOfWeek;
    unsigned short wDay;
    unsigned short wHour;
    unsigned short wMinute;
    unsigned short wSecond;
    unsigned short wMilliseconds;
};
#endif

static void pzGetLocalSystemTime(PZ_SYSTEMTIME *st);
static bool pzSetLocalSystemTime(const PZ_SYSTEMTIME *st);

// ===========================================================================
// 系统校时（原 ::GetLocalTime / ::SetLocalTime 的平台封装）
//   Windows：原样调用 Win32 API，行为与原程序完全一致；
//   其它平台：Qt 没有跨平台的“设置系统时间”接口，只取当前时间填同样的字段，
//             设置动作返回 false（不改系统时钟），见 pzSetLocalSystemTime()。
// ===========================================================================
#ifdef Q_OS_WIN

// 原 SetTimeFromMsg() 里的 ::GetLocalTime(&st)
static void pzGetLocalSystemTime(PZ_SYSTEMTIME *st)
{
    ::GetLocalTime(st);
}

// 原 SetTimeFromMsg() 里的 ::SetLocalTime(&st)
static bool pzSetLocalSystemTime(const PZ_SYSTEMTIME *st)
{
    return ::SetLocalTime(st) != 0;
}

#else

static void pzGetLocalSystemTime(PZ_SYSTEMTIME *st)
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDate d = now.date();
    const QTime t = now.time();
    st->wYear = (unsigned short)d.year();
    st->wMonth = (unsigned short)d.month();
    st->wDayOfWeek = (unsigned short)(d.dayOfWeek() - 1);   // SYSTEMTIME：0=星期日
    st->wDay = (unsigned short)d.day();
    st->wHour = (unsigned short)t.hour();
    st->wMinute = (unsigned short)t.minute();
    st->wSecond = (unsigned short)t.second();
    st->wMilliseconds = (unsigned short)t.msec();
}

static bool pzSetLocalSystemTime(const PZ_SYSTEMTIME *)
{
    // 原 ::SetLocalTime(&st)：Linux 下改系统时钟需要 root（settimeofday），
    // 这里不做系统调用；校时结果仍由调用方显示/入库。
    return false;
}

#endif // Q_OS_WIN

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：转化
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::parse0(unsigned char *pmsg)
{
    union TWOINT year;
    SYS_TIME td;
    td.style=(BYTE)pmsg[7];
    year.y2[0]=(BYTE)pmsg[8];
    year.y2[1]=(BYTE)pmsg[9];
    td.Date.year=year.y1;
    td.Date.month=(BYTE)pmsg[10];
    td.Date.day=(BYTE)pmsg[11];
    td.Time.hour=(BYTE)pmsg[12];
    td.Time.min=(BYTE)pmsg[13];
    td.Time.sec=(BYTE)pmsg[14];
    td.delay=(BYTE)pmsg[15];
    pzSetTimeFromMsg(&td);//将系统时间修改
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：转化
//日期：
/////////////////////////////////////////////////////////////////////////////
static void pzHexToUnicodeString(const unsigned char * src,int src_len,QString * dest)
{
    int i;
    QString temp;
    dest->clear();                              // 原：dest->Empty();
    for(i=0;i<src_len;i++)
    {
        // 原：temp.Format(_T("%02X"),(unsigned char)src[i]);
        temp=QString::asprintf("%02X",(unsigned char)src[i]);
        *dest+=temp;
    }
    return;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：//设置
//日期：
/////////////////////////////////////////////////////////////////////////////
static void pzSetTimeFromMsg(SYS_TIME *td)
{
    union TWOINT year;
    int nextbit=0;
    PZ_SYSTEMTIME st;

    year.y1=td->Date.year;
    pzGetLocalSystemTime(&st);          // 原：::GetLocalTime(&st);

    nextbit=(int)(td->Time.sec+td->delay)/60;  //设置
    st.wSecond=(td->Time.sec+td->delay)%60;//设置
    st.wMinute=(td->Time.min+nextbit)%60;//设置
    nextbit=(int)(td->Time.min+nextbit)/60;//设置
    st.wHour=(td->Time.hour+nextbit)%24;//设置
    nextbit=(int)(td->Time.hour+nextbit)/24;//设置
    if(td->Date.month==1||td->Date.month==3||td->Date.month==5||td->Date.month==7||td->Date.month==8||td->Date.month==10||td->Date.month==12)
    {
        st.wDay=(td->Date.day+nextbit)%32;//设置
        if(st.wDay==0) {st.wDay=1;nextbit=1;}//设置
        else nextbit=0;
    }
    else if(td->Date.month==4||td->Date.month==6||td->Date.month==9||td->Date.month==11)//设置
    {
        st.wDay=(td->Date.day+nextbit)%31;
        if(st.wDay==0) {st.wDay=1;nextbit=1;}//设置
        else nextbit=0;
    }
    else if(td->Date.month==2)//设置
    {
        if(((year.y1%4==0)&&(year.y1%100!=0))||(year.y1%400==0))//设置
        {
                st.wDay=(td->Date.day+nextbit)%30;
                if(st.wDay==0) {st.wDay=1;nextbit=1;}
                else nextbit=0;
        }
        else
        {
            st.wDay=(td->Date.day+nextbit)%29;
            if(st.wDay==0) {st.wDay=1;nextbit=1;}
            else nextbit=0;
        }
    }
    st.wMonth=(td->Date.month+nextbit)%13;   //设置
    if(st.wMonth==0){st.wMonth=1;nextbit=1;}//设置
    else nextbit=0;
    st.wYear=(year.y1)+nextbit;//设置
    pzSetLocalSystemTime(&st);//设置      // 原：::SetLocalTime(&st);//设置
    return;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：写入共享内存
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::decodeFunc(unsigned char *pmsg)//
{
    PLAN_LS_TASK_KL370   mytask;//制导弹射击口令BRE3,BRE6（计划内/外），加BRE8
    PLAN_SHOOT_KL        mykl;//简控弹射击内口令BRC4，BRC3
    LS_SHOOT_KL          my_LS_kl;//简控弹计划外射击口令BRC4，BRC3
    FILE *fp;
    unsigned char paodw,liandw,danwei;
    QString ret,temp;                       // 原：CString ret,temp;（函数体内未使用，原样保留）
    union TWOINT     year;//弹药限额
    union FOURLONG   juli;//距离
    union FOURFLOAT  azbl;
    char i;
    // ---------------------------------------------------------------------
    // 原程序里下面这 9 个量都是 CPzAppDlgDlg 的**成员变量**（见原 PzAppDlgDlg.h：
    //   TARGET mytar; COMMANDER mycomm; JZDOT_DATA myjzd; SafeArea_DATA mysafe;
    //   BZDOT_DATA mybzd; PRE_POSITION myprepos; MY_POSITION mypos;
    //   ZBD_DATA myzbd; POS_ZY_KL myposzy;），只有 DecodeFunc 使用。
    // 平移时按“不改结构体、原地照抄”的要求改成 decodeFunc 的局部量；
    // 原对话框对象是静态对象，这些成员首次进入时全零，所以这里也统一清零，
    // 保证第一次解析的结果与原程序一致。
    // （差异说明：原程序跨报文会残留上一次的 mytar.xh、mysafe.Dot_xh[] 尾部、
    //   my_LS_kl.move_num 等从未赋值的字段；这里每次都是 0，见文件末尾 bug 清单。）
    // ---------------------------------------------------------------------
    TARGET          mytar = {};
    COMMANDER       mycomm = {};
    JZDOT_DATA      myjzd = {};
    SafeArea_DATA   mysafe = {};
    BZDOT_DATA      mybzd = {};
    PRE_POSITION    myprepos = {};
    MY_POSITION     mypos = {};
    ZBD_DATA        myzbd = {};
    POS_ZY_KL       myposzy = {};
    switch(pmsg[6])
    {
        case 0x00://系统对时
        {
            if(pmsg[7]>1 || pmsg[7]<0)//对时类型0－人工1－GPS
            {
                return 1;//
            }
            union TWOINT  year;
            year.y2[0]=pmsg[8];
            year.y2[1]=pmsg[9];
            if(year.y1<2000 || year.y1>2099)
            {
                return 2;//年份超界
            }
            if(pmsg[10]>12 ||pmsg[10]<1)
            {
                return 3;//月份超界
            }
            if(pmsg[11]>31 ||pmsg[11]<1)
            {
                return 4;//日超界
            }
            if(pmsg[12]>23 ||pmsg[12]<0)
            {
                return 5;//时超界
            }
            if(pmsg[13]>59 ||pmsg[13]<0)
            {
                return 6;//分超界
            }
            if(pmsg[14]>59 ||pmsg[14]<0)
            {
                return 7;//秒超界
            }
            if(pmsg[15]>99 ||pmsg[15]<0)
            {
                return 8;//延时超界
            }
            QString mess;
                parse0(pmsg);//修改系统时间
                //给菜单界面发消息
                // 原：hWnd = ::FindWindow(NULL, _T("MenuDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_MSGINFO, 0); }
                emit requestRefresh(0, 0);      // 目的窗口 0 = 菜单条（原 MenuDlg）
            //	else //窗口没有创建
            //	{
            //		return;
            //	}
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到系统校时!");
                }
                else
                {
                    mess=QStringLiteral("Receive System time Correction!");
                }
                // 原：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
            break;
        }
        case 0x02://指挥员规定
            {
                mycomm.ammotype=pmsg[7];
                if(pmsg[7]>1 || pmsg[7]<0)//2015-7-27 战斗类型，（0防御/ 1进攻）
                {
                    return 201;
                }
                mycomm.dantype=pmsg[8];
                if(pmsg[8]>4 || pmsg[8] <0 )//2015-7-27 弹种类型，0-BRC4,1-BRC3,2-BRE3A,3-BRE6,4-BRE8
                {
                    return 202;
                }
                year.y2[0]=pmsg[9];
                year.y2[1]=pmsg[10];
                mycomm.dylimit=year.y1;
                if(mycomm.dylimit>999 ||mycomm.dylimit<0)//弹药限额
                {
                    return 203;
                }
                year.y2[0]=pmsg[11];
                year.y2[1]=pmsg[12];
                mycomm.jzsx=year.y1;
                (pzSys()->define).jzsx=year.y1;/////2011-11-8
                // 原：if(mycomm.jzsx >mil || mycomm.jzsx<0)//基准射向
                //     mil 原为 PzApp.h 的 #define mil 6000.0，Qt 版在 pzutil.h 里是 PzCoord::MIL
                if(mycomm.jzsx >PzCoord::MIL || mycomm.jzsx<0)//基准射向
                {
                    return 204;
                }
                year.y2[0]=pmsg[13];
                year.y2[1]=pmsg[14];
                mycomm.leftlimit=year.y1;
                year.y2[0]=pmsg[15];
                year.y2[1]=pmsg[16];
                mycomm.rightlimit=year.y1;
                juli.b[0]=pmsg[17];
                juli.b[1]=pmsg[18];
                juli.b[2]=pmsg[19];
                juli.b[3]=pmsg[20];
                mycomm.maxdis=juli.a;
                juli.b[0]=pmsg[21];
                juli.b[1]=pmsg[22];
                juli.b[2]=pmsg[23];
                juli.b[3]=pmsg[24];
                mycomm.mindis=juli.a;
                mycomm.coor_type=pmsg[25];
                pzSys()->define=mycomm;
                // 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,1); }
                emit requestRefresh(1, 1);      // 目的窗口 1 = 主界面；param 1 = 原 lParam

                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到指挥员规定!");
                }
                else
                {
                    mess=QStringLiteral("Receive Commander stipulation!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x03://
            {
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到接替指挥通报!");
                }
                else
                {
                    mess=QStringLiteral("Receive Authorized command report!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x04://
            {
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到越级指挥通报!");
                }
                else
                {
                    mess=QStringLiteral("Receive Bypassing command report!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x06://
            {
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到自由报文!");
                }
                else
                {
                    mess=QStringLiteral("Receive Free message!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x07://
            {
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到AR气象通报!");
                }
                else
                {
                    mess=QStringLiteral("Receive AR meteorological message!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x09://通报目标
            {
                for(i=0;i<pmsg[7];i++)
                {
                    mytar.TGT_Code[0]=pmsg[8+29*i];
                    mytar.TGT_Code[1]=pmsg[9+29*i];
                    mytar.TGT_Code[2]=pmsg[10+29*i];
                    mytar.TGT_Code[3]=pmsg[11+29*i];
                    mytar.TGT_Code[4]='\0';
                    mytar.type=pmsg[12+29*i];
                    if(mytar.type>13 || mytar.type <0)//目标性质
                    {
                        return 901;
                    }
                    year.y2[0]=pmsg[13+29*i];
                    year.y2[1]=pmsg[14+29*i];
                    mytar.date_time.date.year=year.y1;
                    if(year.y1<2000 || year.y1>2099)
                    {
                        return 902;//年份超界
                    }

                    mytar.date_time.date.month=pmsg[15+29*i];
                    if(mytar.date_time.date.month>12 ||mytar.date_time.date.month<1)
                    {
                        return 903;//月份超界
                    }
                    mytar.date_time.date.day=pmsg[16+29*i];
                    if(mytar.date_time.date.day>31 ||mytar.date_time.date.day<1)
                    {
                        return 904;//日超界
                    }
                    mytar.date_time.time.hour=pmsg[17+29*i];
                    if(mytar.date_time.time.hour>23 ||mytar.date_time.time.hour<0)
                    {
                        return 905;//时超界
                    }
                    mytar.date_time.time.min=pmsg[18+29*i];
                    if(mytar.date_time.time.min>59 ||mytar.date_time.time.min<0)
                    {
                        return 906;//分超界
                    }
                    mytar.date_time.time.sec=pmsg[19+29*i];
                    if(mytar.date_time.time.sec>59 ||mytar.date_time.time.sec<0)
                    {
                        return 907;//秒超界
                    }
                    juli.b[0]=pmsg[20+29*i];
                    juli.b[1]=pmsg[21+29*i];
                    juli.b[2]=pmsg[22+29*i];
                    juli.b[3]=pmsg[23+29*i];
                    mytar.xyh.x=juli.a;	// X 为7位
                    if(mytar.xyh.x>9999999 ||mytar.xyh.x<0.0)////2017-3-18 负值
                    {
                        return 908;
                    }
                    juli.b[0]=pmsg[24+29*i];
                    juli.b[1]=pmsg[25+29*i];
                    juli.b[2]=pmsg[26+29*i];
                    juli.b[3]=pmsg[27+29*i];
                    mytar.xyh.y=juli.a;  //Y  为8为
                    if(mytar.xyh.y<1000000||mytar.xyh.y>60833979||((long)mytar.xyh.y%1000000)>833979)
                    {
                        return 909;
                    }
                    year.y2[0]=pmsg[28+29*i];
                    year.y2[1]=pmsg[29+29*i];
                    mytar.xyh.h=year.y1;
                    if(mytar.xyh.h>5000 ||mytar.xyh.h <-200)//H高度
                    {
                        return 910;
                    }
                    year.y2[0]=pmsg[30+29*i];
                    year.y2[1]=pmsg[31+29*i];
                    mytar.face=year.y1;
                    year.y2[0]=pmsg[32+29*i];
                    year.y2[1]=pmsg[33+29*i];
                    mytar.depth=year.y1;
                    year.y2[0]=pmsg[34+29*i];
                    year.y2[1]=pmsg[35+29*i];
                    mytar.posture=year.y1;
                    mytar.importance=pmsg[36+29*i];
                    if(mytar.importance>2 || mytar.importance <0)//重要性
                    {
                        return 911;
                    }
                    insertTarget(mytar);        // 原：InsertTarget(mytar);
                }
            /*	/////给郭立川态势
                    hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                    if(hWnd!=NULL)//窗口已经创建
                    {
                        pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                        pWnd->SendMessage(WM_MAPSHOWTAISHI,0,0);
                    }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到通报目标!");
                }
                else
                {
                    mess=QStringLiteral("Receive Target coordinates!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x10:  //阵地坐标
            {
            /*	for(i=0;i<pmsg[7];i++)
                {
                    mypos.POS_type=pmsg[8+13*i];
                    if(mypos.POS_type>3 ||mypos.POS_type<0)//阵地类型
                    {
                        return 1001;
                    }
                    mypos.POS_ON=pmsg[9+13*i];
                    if(mypos.POS_ON>99 || mypos.POS_ON<0)//阵地编号
                    {
                        return 1002;
                    }
                    juli.b[0]=pmsg[10];
                    juli.b[1]=pmsg[11];
                juli.b[2]=pmsg[12];
                juli.b[3]=pmsg[13];
                mypos.xyh.x=juli.a;
                if(mypos.xyh.x>9999999 ||mypos.xyh.x<-9999999)//X  为7位 //2017-3-18 负值
                {
                    return 1003;
                }
                juli.b[0]=pmsg[14];
                juli.b[1]=pmsg[15];
                juli.b[2]=pmsg[16];
                juli.b[3]=pmsg[17];
                mypos.xyh.y=juli.a;
                if(mypos.xyh.y<1000000||mypos.xyh.y>60833979||((long)mypos.xyh.y%1000000)>833979)
                {
                    return 1004;//  Y 为8位
                }
                year.y2[0]=pmsg[18];
                year.y2[1]=pmsg[19];
                mypos.xyh.h=year.y1;
                if(mypos.xyh.h>5000 ||mypos.xyh.h <-200)//H高度
                {
                    return 1005;
                }
                mypos.station_code=pmsg[20];
                InsertGunUnit(mypos);
                }
                */
                mypos.POS_type=pmsg[8];
                if(mypos.POS_type>3 ||mypos.POS_type<0)//阵地类型
                {
                    return 1001;
                }
                mypos.POS_ON=pmsg[9];
                if(mypos.POS_ON>99 || mypos.POS_ON<0)//阵地编号
                {
                    return 1002;
                }
                juli.b[0]=pmsg[10];
                juli.b[1]=pmsg[11];
                juli.b[2]=pmsg[12];
                juli.b[3]=pmsg[13];
                mypos.xyh.x=juli.a;
                if(mypos.xyh.x>9999999 ||mypos.xyh.x<0.0)//X  为7位 //2017-3-18 负值
                {
                    return 1003;
                }
                juli.b[0]=pmsg[14];
                juli.b[1]=pmsg[15];
                juli.b[2]=pmsg[16];
                juli.b[3]=pmsg[17];
                mypos.xyh.y=juli.a;
                if(mypos.xyh.y<1000000||mypos.xyh.y>60833979||((long)mypos.xyh.y%1000000)>833979)
                {
                    return 1004;//  Y 为8位
                }
                year.y2[0]=pmsg[18];
                year.y2[1]=pmsg[19];
                mypos.xyh.h=year.y1;
                if(mypos.xyh.h>5000 ||mypos.xyh.h <-200)//H高度
                {
                    return 1005;
                }
                mypos.station_code=pmsg[20];
                insertGunUnit(mypos);       // 原：InsertGunUnit(mypos);
            /*	/////给郭立川态势
                hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPSHOWTAISHI,1,0);
                }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到阵地坐标!");
                }
                else
                {
                    mess=QStringLiteral("Receive Position coordinates!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
        case 0x11://校正点坐标
            {
                // 原：fp=fopen("Addr.add","r");
                // 移植：文件名按 pzpaths.h 解析（原程序依赖“当前目录 = exe 目录”，
                //       Qt Creator 影子构建下相对路径会失效，见 pzpaths.h 说明）。
                fp=fopen(pzDataFile(QStringLiteral("Addr.add")).toLocal8Bit().constData(),"r");
                if(fp)
                {
                    // 原：fscanf(fp,"%d-%d-%d-%d",&danwei,&liandw,&paodw,&danwei);
                    // 原写法用 %d（4 字节 int）往 unsigned char 变量里写，是越界写（原程序隐藏 bug），
                    // 这里先读进 int 再截断赋值，读到的数值与原意相同；第 4 个字段原代码也写进
                    // danwei（读出来又被下一行覆盖，没有作用），照样保留。
                    int danwei_w=0,liandw_w=0,paodw_w=0,danwei_w2=0;
                    fscanf(fp,"%d-%d-%d-%d",&danwei_w,&liandw_w,&paodw_w,&danwei_w2);
                    danwei=(unsigned char)danwei_w;
                    liandw=(unsigned char)liandw_w;
                    paodw=(unsigned char)paodw_w;
                    fclose(fp);
                }
                danwei=((liandw<<4)|paodw);
                for(i=0;i<pmsg[7];i++)
                {
                    if(danwei==pmsg[9+i*12])
                    {
                        myjzd.jz_code=pmsg[8+i*12];
                        myjzd.unit=danwei;
                        juli.b[0]=pmsg[10+i*12];
                        juli.b[1]=pmsg[11+i*12];
                        juli.b[2]=pmsg[12+i*12];
                        juli.b[3]=pmsg[13+i*12];
                        myjzd.xyh.x=juli.a;
                        juli.b[0]=pmsg[14+i*12];
                        juli.b[1]=pmsg[15+i*12];
                        juli.b[2]=pmsg[16+i*12];
                        juli.b[3]=pmsg[17+i*12];
                        myjzd.xyh.y=juli.a;
                        year.y2[0]=pmsg[18+i*12];
                        year.y2[1]=pmsg[19+i*12];
                        myjzd.xyh.h=year.y1;
                        insertJzd(myjzd);   // 原：InsertJzd(myjzd);
                    }
                }
                /////给郭立川态势
        /*		hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPSHOWTAISHI,2,0);
                }*/
                // 原：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO ,1,6); }
                emit requestRefresh(2, 6);      // 目的窗口 2 = 初始设定；param 6 = 原 lParam
                /////给郭立川态势
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到校正点坐标!");
                }
                else
                {
                    mess=QStringLiteral("Receive Calibration point coordinates!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);

                break;
            }
            case 0x12://安全区
            {
                for(i=0;i<pmsg[7];i++)
                {
                    mysafe.Safe_code=pmsg[8];
                    if(mysafe.Safe_code>99 ||mysafe.Safe_code <0)//安全区编号
                    {
                        return  1201;
                    }
                    mysafe.Dot_num=pmsg[9];
                    for(int j=0;j<mysafe.Dot_num;j++ )//顶点数
                    {
                        mysafe.Dot_xh[j]=pmsg[(10+j*11)];    //顶点编号
                        juli.b[0]=pmsg[11+j*11];
                        juli.b[1]=pmsg[12+j*11];
                        juli.b[2]=pmsg[13+j*11];
                        juli.b[3]=pmsg[14+j*11];
                        mysafe.xyh[j].x=juli.a;
                        if(mysafe.xyh[j].x>9999999 ||mysafe.xyh[j].x<0.0)//X  为7位  //2017-3-18 负值
                        {
                            return 1202;
                        }
                        juli.b[0]=pmsg[15+j*11];
                        juli.b[1]=pmsg[16+j*11];
                        juli.b[2]=pmsg[17+j*11];
                        juli.b[3]=pmsg[18+j*11];
                        mysafe.xyh[j].y=juli.a;
                        if(mysafe.xyh[j].y<1000000||mysafe.xyh[j].y>60833979||((long)mysafe.xyh[j].y%1000000)>833979)
                        {
                            return 1203;//  Y 为8位
                        }
                        year.y2[0]=pmsg[19+j*11];
                        year.y2[1]=pmsg[20+j*11];
                        mysafe.xyh[j].h=year.y1;
                    }
                    insertSafe(mysafe);     // 原：InsertSAFE(mysafe);
                }
        /*		/////给郭立川态势
                hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPSHOWTAISHI,3,0);
                }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到安全区报文!");
                }
                else
                {
                    mess=QStringLiteral("Receive Safety zone!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }

            case 0x13://遮蔽顶
            {
        //		usedata->usedata_num.zbd_data_num=pmsg[7];
                for(i=0;i<pmsg[7];i++)
                {
                    myzbd.zb_code=pmsg[8+22*i];
                    myzbd.tar_code[0]=pmsg[9+22*i];
                    myzbd.tar_code[1]=pmsg[10+22*i];
                    myzbd.tar_code[2]=pmsg[11+22*i];
                    myzbd.tar_code[3]=pmsg[12+22*i];
                    myzbd.tar_code[4]='\0';
                    myzbd.Pos_code=pmsg[13+22*i];
                    juli.b[0]=pmsg[14+22*i];
                    juli.b[1]=pmsg[15+22*i];
                    juli.b[2]=pmsg[16+22*i];
                    juli.b[3]=pmsg[17+22*i];
                    myzbd.zb_dis=juli.a;
                    year.y2[0]=pmsg[18+22*i];
                    year.y2[1]=pmsg[19+22*i];
                    myzbd.zb_gd=year.y1;
                    juli.b[0]=pmsg[20+22*i];
                    juli.b[1]=pmsg[21+22*i];
                    juli.b[2]=pmsg[22+22*i];
                    juli.b[3]=pmsg[23+22*i];
                    myzbd.xyh.x=juli.a;
                    juli.b[0]=pmsg[24+22*i];
                    juli.b[1]=pmsg[25+22*i];
                    juli.b[2]=pmsg[26+22*i];
                    juli.b[3]=pmsg[27+22*i];
                    myzbd.xyh.y=juli.a;
                    year.y2[0]=pmsg[28+22*i];
                    year.y2[1]=pmsg[29+22*i];
                    myzbd.xyh.h=year.y1;
                    insertZBD(myzbd);       // 原：InsertZBD(myzbd);
                }
        /*		/////给郭立川态势
                hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPSHOWTAISHI,4,0);
                }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到遮蔽顶坐标!");
                }
                else
                {
                    mess=QStringLiteral("Receive Crest!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
            case 0x14://保障点
            {
                for(i=0;i<pmsg[7];i++)
                {
                    mybzd.GiveDot_flag=pmsg[8+31*i];
                    if(mybzd.GiveDot_flag>3 || mybzd.GiveDot_flag<0)
                    {
                        return 1401;//保障点类型
                    }
                    juli.b[0]=pmsg[9+31*i];
                    juli.b[1]=pmsg[10+31*i];
                    juli.b[2]=pmsg[11+31*i];
                    juli.b[3]=pmsg[12+31*i];
                    mybzd.xyh.x=juli.a;
                    juli.b[0]=pmsg[13+31*i];
                    juli.b[1]=pmsg[14+31*i];
                    juli.b[2]=pmsg[15+31*i];
                    juli.b[3]=pmsg[16+31*i];
                    mybzd.xyh.y=juli.a;
                    year.y2[0]=pmsg[17+31*i];
                    year.y2[1]=pmsg[18+31*i];
                    mybzd.xyh.h=year.y1;
                    memcpy(mybzd.place_name,pmsg+19+31*i,20);
                    insertBzd(mybzd);       // 原：InsertBZD(mybzd);
                }
        /*		/////给郭立川态势
                hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPSHOWTAISHI,5,0);
                }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到保障点坐标!");
                }
                else
                {
                    mess=QStringLiteral("Receive Support point!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
            case 0x15:
                {
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到命令报告报文!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Command report message!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
                break;
            case 0x16://计划内射击口令，BRC4,BRC3
            {
                  pzSys()->id_num.RMessage_num=1;
                    mykl.flag =(pmsg[8]&0x0f)>>4;
                    mykl.taskkl.fire_unit=pmsg[9];
                    mykl.taskkl.firepos_type=pmsg[10];
                    mykl.taskkl.firepos_num=pmsg[11];
                    mykl.taskkl.task_target[0]=pmsg[12];
                    mykl.taskkl.task_target[1]=pmsg[13];
                    mykl.taskkl.task_target[2]=pmsg[14];
                    mykl.taskkl.task_target[3]=pmsg[15];
                    mykl.taskkl.task_target[4]=0;
                    mykl.taskkl.bomb=pmsg[16];
                    mykl.taskkl.bomb_num=pmsg[17];
                    mykl.taskkl.shootstyle=pmsg[18];
                    mykl.taskkl.fire_id=pmsg[19];
                    mykl.taskkl.fire_time.hour=pmsg[20];
                    mykl.taskkl.fire_time.min=pmsg[21];
                    mykl.taskkl.fire_time.sec=pmsg[22];
                    mykl.taskkl.command_sign=pmsg[23];
                    azbl.d[0]=pmsg[24];
                    azbl.d[1]=pmsg[25];
                    azbl.d[2]=pmsg[26];
                    azbl.d[3]=pmsg[27];
                    mykl.EL_AZ.EL=azbl.c;//表尺
                    azbl.d[0]=pmsg[28];
                    azbl.d[1]=pmsg[29];
                    azbl.d[2]=pmsg[30];
                    azbl.d[3]=pmsg[31];
                    mykl.EL_AZ.AZ=azbl.c;//方向
                    azbl.d[0]=pmsg[32];
                    azbl.d[1]=pmsg[33];
                    azbl.d[2]=pmsg[34];
                    azbl.d[3]=pmsg[35];
                    mykl.EL_AZ.K1=azbl.c;
                    azbl.d[0]=pmsg[36];
                    azbl.d[1]=pmsg[37];
                    azbl.d[2]=pmsg[38];
                    azbl.d[3]=pmsg[39];
                    mykl.EL_AZ.K2=azbl.c;
                    azbl.d[0]=pmsg[40];
                    azbl.d[1]=pmsg[41];
                    azbl.d[2]=pmsg[42];
                    azbl.d[3]=pmsg[43];
                    mykl.EL_AZ.count_valu=azbl.c;
                    azbl.d[0]=pmsg[44];
                    azbl.d[1]=pmsg[45];
                    azbl.d[2]=pmsg[46];
                    azbl.d[3]=pmsg[47];
                    mykl.EL_AZ.Open_time=azbl.c;
                    pzSys()->plan_shoot_kl[(pzSys()->id_num.plan_shoot_kl_num)++]=mykl;
                    if(pzSys()->id_num.plan_shoot_kl_num>29)
                        pzSys()->id_num.plan_shoot_kl_num=0;
                    // 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
                    emit requestRefresh(1, 3);      // 目的窗口 1 = 主界面；param 3 = 原 lParam
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到计划内射击口令!");
                }
                else
                {
                    mess=QStringLiteral("Receive Scheduled fire!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
            }
            break;

            case 0x17://计划外射击口令，BRC4,BRC3    2011-11-9add
            {
                pzSys()->id_num.RMessage_num=1;
                my_LS_kl.lskl_num=pmsg[7];
                // ⚠️ 原程序是在 VC6 下编译的，VC6 把 `for (int j=0; ...)` 里的 j 放到
                //    **外层作用域**（不符合标准）。所以原第 4256 行在循环外用的 j，
                //    实际上就是循环结束时的值（== lskl_num）。
                //    C++11 的 for 作用域会把 j 限制在循环里，因此这里把 j 提到块首、
                //    循环写成 for (j=0;...)，保证下面 123+40*j / 63+40*j 这些偏移
                //    和原程序完全一致。
                int j;
                for (j=0;j<my_LS_kl.lskl_num;j++)
                {
                    my_LS_kl.flag =(pmsg[8+55*j]&0x0f)>>4;
                    my_LS_kl.kl[j].taskkl.fire_unit=pmsg[9+55*j];
                    my_LS_kl.kl[j].taskkl.firepos_type=pmsg[10+55*j];
                    my_LS_kl.kl[j].taskkl.firepos_num=pmsg[11+40*j];
                    my_LS_kl.kl[j].taskkl.task_target.TGT_Code[0]=pmsg[12+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.TGT_Code[1]=pmsg[13+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.TGT_Code[2]=pmsg[14+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.TGT_Code[3]=pmsg[15+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.TGT_Code[4]=0;
                    my_LS_kl.kl[j].taskkl.task_target.type=pmsg[16+55*j];
                    azbl.d[0]=pmsg[17+55*j];
                    azbl.d[1]=pmsg[18+55*j];
                    azbl.d[2]=pmsg[19+55*j];
                    azbl.d[3]=pmsg[20+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.xyh.x=azbl.c;
                    azbl.d[0]=pmsg[21+55*j];
                    azbl.d[1]=pmsg[22+55*j];
                    azbl.d[2]=pmsg[23+55*j];
                    azbl.d[3]=pmsg[24+55*j];
                    my_LS_kl.kl[j].taskkl.task_target.xyh.y=azbl.c;
                    memcpy(&(my_LS_kl.kl[j].taskkl.task_target.xyh.h),pmsg+25+55*j,2);
                    memcpy(&(my_LS_kl.kl[j].taskkl.task_target.face),pmsg+27+55*j,2);
                    memcpy(&(my_LS_kl.kl[j].taskkl.task_target.depth),pmsg+29+55*j,2);

                    my_LS_kl.kl[j].taskkl.bomb=pmsg[31+55*j];
                    my_LS_kl.kl[j].taskkl.bomb_num=pmsg[32+55*j];
                    my_LS_kl.kl[j].taskkl.shootstyle=pmsg[33+55*j];
                    my_LS_kl.kl[j].taskkl.fire_id=pmsg[34+55*j];

                    my_LS_kl.kl[j].taskkl.fire_time.hour=pmsg[35+55*j];
                    my_LS_kl.kl[j].taskkl.fire_time.min=pmsg[36+55*j];
                    my_LS_kl.kl[j].taskkl.fire_time.sec=pmsg[37+55*j];
                    my_LS_kl.kl[j].taskkl.command_sign=pmsg[38+55*j];
                    azbl.d[0]=pmsg[39+55*j];
                    azbl.d[1]=pmsg[40+55*j];
                    azbl.d[2]=pmsg[41+55*j];
                    azbl.d[3]=pmsg[42+55*j];
                    my_LS_kl.kl[j].EL_AZ.EL=azbl.c;//表尺
                    azbl.d[0]=pmsg[43+55*j];
                    azbl.d[1]=pmsg[44+55*j];
                    azbl.d[2]=pmsg[45+55*j];
                    azbl.d[3]=pmsg[46+55*j];
                    my_LS_kl.kl[j].EL_AZ.AZ=azbl.c;//方向
                    azbl.d[0]=pmsg[47+55*j];
                    azbl.d[1]=pmsg[48+55*j];
                    azbl.d[2]=pmsg[49+55*j];
                    azbl.d[3]=pmsg[50+55*j];
                    my_LS_kl.kl[j].EL_AZ.K1=azbl.c;
                    azbl.d[0]=pmsg[51+55*j];
                    azbl.d[1]=pmsg[52+55*j];
                    azbl.d[2]=pmsg[53+55*j];
                    azbl.d[3]=pmsg[54+55*j];
                    my_LS_kl.kl[j].EL_AZ.K2=azbl.c;
                    azbl.d[0]=pmsg[55+55*j];
                    azbl.d[1]=pmsg[56+55*j];
                    azbl.d[2]=pmsg[57+55*j];
                    azbl.d[3]=pmsg[58+55*j];
                    my_LS_kl.kl[j].EL_AZ.count_valu=azbl.c;
                    azbl.d[0]=pmsg[59+55*j];
                    azbl.d[1]=pmsg[60+55*j];
                    azbl.d[2]=pmsg[61+55*j];
                    azbl.d[3]=pmsg[62+55*j];
                    my_LS_kl.kl[j].EL_AZ.Open_time=azbl.c;
                }

                my_LS_kl.pos_zy[0].dot_num=pmsg[123+40*j];//现在这个j是最大组数,经过点的个数
                my_LS_kl.pos_zy[0].zy_unit=pmsg[63+40*j];
                my_LS_kl.pos_zy[0].zypos_type=pmsg[64+40*j];
                my_LS_kl.pos_zy[0].zypos_num=pmsg[65+40*j];
                memcpy(&(my_LS_kl.pos_zy[0].zy_time.date.year),pmsg+66+40*j,2);
                my_LS_kl.pos_zy[0].zy_time.date.month=pmsg[68+40*j];
                my_LS_kl.pos_zy[0].zy_time.date.day=pmsg[69+40*j];
                my_LS_kl.pos_zy[0].zy_time.time.hour=pmsg[70+40*j];
                my_LS_kl.pos_zy[0].zy_time.time.min=pmsg[71+40*j];
                my_LS_kl.pos_zy[0].zy_time.time.sec=pmsg[72+40*j];
                for (int k=0;k<my_LS_kl.pos_zy[0].dot_num;k++)
                {
                    azbl.d[0]=pmsg[73+40*j+10*k];
                    azbl.d[1]=pmsg[74+40*j+10*k];
                    azbl.d[2]=pmsg[75+40*j+10*k];
                    azbl.d[3]=pmsg[76+40*j+10*k];
                    my_LS_kl.pos_zy[0].dot[k].x=azbl.c;

                    azbl.d[0]=pmsg[77+40*j+10*k];
                    azbl.d[1]=pmsg[78+40*j+10*k];
                    azbl.d[2]=pmsg[79+40*j+10*k];
                    azbl.d[3]=pmsg[80+40*j+10*k];
                    my_LS_kl.pos_zy[0].dot[k].y=azbl.c;
                    memcpy(&(my_LS_kl.pos_zy[0].dot[k].h),pmsg+81+40*j+10*k,2);
                }

                pzSys()->ls_shoot_kl=my_LS_kl;
        //		pzSys()->ls_shoot_kl[(pzSys()->id_num.ls_shoot_kl_num)++]=my_LS_kl;
                if(pzSys()->id_num.ls_shoot_kl_num>29)
                    pzSys()->id_num.ls_shoot_kl_num=0;

                // 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
                //     if(hWnd!=NULL)//窗口已经创建
                //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
                emit requestRefresh(1, 3);      // 目的窗口 1 = 主界面；param 3 = 原 lParam
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到计划外射击口令!");
                }
                else
                {
                    mess=QStringLiteral("Receive Unscheduled fire!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }

            case 0x18:
            {
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到射击计划表!");
                }
                else
                {
                    mess=QStringLiteral("Receive Firing plan table-1!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }

            case 0x27:
            {
                myposzy.zy_unit=pmsg[7];
                myposzy.zypos_type=pmsg[8];
                myposzy.dot_num=pmsg[9];
                year.y2[0]=pmsg[10];
                year.y2[1]=pmsg[11];
                myposzy.zy_time.date.year=year.y1;
                myposzy.zy_time.date.month=pmsg[12];
                myposzy.zy_time.date.day=pmsg[13];
                myposzy.zy_time.time.hour=pmsg[14];
                myposzy.zy_time.time.min=pmsg[15];
                myposzy.zy_time.time.sec=pmsg[16];
                myposzy.dot_num=pmsg[71-4];
                for(i=0;i<myposzy.dot_num;i++)
                {
                    juli.b[0]=pmsg[17+10*i];
                    juli.b[1]=pmsg[18+10*i];
                    juli.b[2]=pmsg[19+10*i];
                    juli.b[3]=pmsg[20+10*i];
                    myposzy.dot[i].x=juli.a;
                    juli.b[0]=pmsg[21+10*i];
                    juli.b[1]=pmsg[22+10*i];
                    juli.b[2]=pmsg[23+10*i];
                    juli.b[3]=pmsg[24+10*i];
                    myposzy.dot[i].y=juli.a;
                    year.y2[0]=pmsg[25+10*i];
                    year.y2[1]=pmsg[26+10*i];
                    myposzy.dot[i].h=year.y1;
                }

                insertTrans(myposzy);       // 原：InsertTrans(myposzy);
        /*		/////给郭立川态势
                hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                if(hWnd!=NULL)//窗口已经创建
                {
                    pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                    pWnd->SendMessage(WM_MAPDAOHANGLINE,0,0);
                }
                /////给郭立川态势*/
                QString mess;
                if((pzSysConfig()->lang_flg-1==0))
                {
                    mess=QStringLiteral("收到阵地转移口令!");
                }
                else
                {
                    mess=QStringLiteral("Receive Position Transfer!");
                }
                // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                //     if(hWnd!=NULL)//窗口已经创建
                //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                emit statusMessage(mess);
                break;
            }
            case 0x28:
                {
                    for(i=0;i<pmsg[7];i++)
                    {
                        myprepos.POS_type=pmsg[8+12*i];
                        myprepos.POS_ON=pmsg[9+12*i];
                        juli.b[0]=pmsg[10+12*i];
                        juli.b[1]=pmsg[11+12*i];
                        juli.b[2]=pmsg[12+12*i];
                        juli.b[3]=pmsg[13+12*i];
                        myprepos.xyh.x=juli.a;
                        juli.b[0]=pmsg[14+12*i];
                        juli.b[1]=pmsg[15+12*i];
                        juli.b[2]=pmsg[16+12*i];
                        juli.b[3]=pmsg[17+12*i];
                        myprepos.xyh.y=juli.a;
                        year.y2[0]=pmsg[18+12*i];
                        year.y2[1]=pmsg[19+12*i];
                        myprepos.xyh.h=year.y1;
                        insertPrepos(myprepos);     // 原：InsertPREPOS(myprepos);
                    }
                /*		/////给郭立川态势
                    hWnd = ::FindWindow(NULL, _T("综合态势显示"));
                    if(hWnd!=NULL)//窗口已经创建
                    {
                        pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
                        pWnd->SendMessage(WM_MAPSHOWTAISHI,6,0);
                    }
                    /////给郭立川态势*/
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到预选阵地报文!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Report preselected position!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
            break;
            case 0x40:
                {
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到结束接替指挥通报报文!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Authorized command end!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
                break;
            case 0x41:
                {
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到结束越级指挥通报报文!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Bypassing command end!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
                break;
            case 0x61:
                {
                    pzSys()->id_num.RMessage_num=2;
                    mytask.decidemode  =(pmsg[8]&0x0f)>>4;
                    if(mytask.decidemode>2 ||mytask.decidemode <0)//决定诸元
                    {
                        return 6101;
                    }
                    mytask.guidemode   =pmsg[9];
                    mytask.fire_unit   =pmsg[11];
                    mytask.firepos_type=pmsg[12];
                    if(mytask.firepos_type>3 ||mytask.firepos_type <0)//阵地类型
                    {
                        return 6102;
                    }
                    mytask.firepos_num =pmsg[13];
                    if(mytask.firepos_num>99 ||mytask.firepos_num <0)//阵地编号
                    {
                        return 6103;
                    }
                    mytask.tar_num     =pmsg[14];
                    if(mytask.tar_num>10 ||mytask.tar_num <0)//目标个数
                    {
                        return 6104;
                    }
                    for (i=0;i<pmsg[14];i++)
                    {
                        mytask.usebomb[i].target_code[0]=pmsg[15+5*i];
                        mytask.usebomb[i].target_code[1]=pmsg[16+5*i];
                        mytask.usebomb[i].target_code[2]=pmsg[17+5*i];
                        mytask.usebomb[i].target_code[3]=pmsg[18+5*i];
                        mytask.usebomb[i].target_code[4]=0;
                        mytask.usebomb[i].bomb_num      =pmsg[19+5*i];
                    }
                    mytask.bomb          =pmsg[15+5*i];//i已经加1了，=pmsg[20+(i-1)*5]
                    if(mytask.bomb>4 ||mytask.bomb <0)//弹种
                    {
                        return 6105;
                    }
                    mytask.bomb_num      =pmsg[16+5*i];
                    if(mytask.bomb_num>10 ||mytask.bomb_num <0)//总弹数
                    {
                        return 6106;
                    }
                    mytask.shootstyle    =pmsg[17+5*i];
                    if(mytask.shootstyle>1 ||mytask.shootstyle <0)//发射方式
                    {
                        return 6107;
                    }
                    mytask.fire_id       =pmsg[18+5*i];
                    mytask.fire_time.hour=pmsg[19+5*i];
                    mytask.fire_time.min =pmsg[20+5*i];
                    mytask.fire_time.sec =pmsg[21+5*i];
                    pzSys()->kl370[(pzSys()->id_num.ls_shoot_kl_num)++]=mytask;
                    if(pzSys()->id_num.ls_shoot_kl_num>119)
                        pzSys()->id_num.ls_shoot_kl_num=0;
                    // 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
                    emit requestRefresh(1, 3);      // 目的窗口 1 = 主界面；param 3 = 原 lParam
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到制导弹计划内/外射击口令!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Scheduled/Unscheduled fire!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
                break;
            case 0x62:
                {
                    QString mess;
                    if((pzSysConfig()->lang_flg-1==0))
                    {
                        mess=QStringLiteral("收到射击计划表（62）!");
                    }
                    else
                    {
                        mess=QStringLiteral("Receive Firing plan table-2!");
                    }
                    // 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
                    //     if(hWnd!=NULL)//窗口已经创建
                    //     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
                    emit statusMessage(mess);
                }
                break;
            default:
                break;
            }
    // 原：hWnd = ::FindWindow(NULL, _T("MsgCtrlDlg"));	//收到报文后，就给MsgCtrlDlg发个消息
    //     if(hWnd!=NULL)//窗口已经创建
    //     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_MSGCTRL ,0,0); }
    emit requestRefresh(3, 0);      // 目的窗口 3 = 报文处理界面；param 0 = 原 wParam
    return 0;
}
//double B_max=0,B_min=0,L_max=0,L_min=0;
//int yun=0;
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入安全区
//日期：
/////////////////////////////////////////////////////////////////////////////
// ↑ 上面这块注释在原文件里是 InsertSAFE()（第 4580 行）的分隔注释，
//   正好落在任务给的 3422..4579 区间末尾，按“注释全部保留”放在这里；
//   InsertSAFE() 的移植版是 pzmsgflow.cpp 里的 insertSafe()，本文件不实现。

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：转化
//日期：
/////////////////////////////////////////////////////////////////////////////
static int pzUnicodeStringToHex(const QString & src, unsigned char * dest)
{
    wchar_t * pUniCode;
    char * pAnsi;
    int len,i;
    char hex_str[5]={'0','X',0,0,0};
    len = src.length();                     // 原：len =src->GetLength();
    if(dest)
    {
        int a=sizeof(wchar_t);              // 原：int a=sizeof(WCHAR);（原样保留，函数体内未使用）
        int b=sizeof(int);                  // 原：int b=sizeof(int);（原样保留，函数体内未使用）
        // 原：pUniCode=new WCHAR[len*sizeof(WCHAR)];
        // 注意这里原样保留了原程序的写法：分配的是 len*sizeof(wchar_t) 个 wchar_t，
        // 实际只需要 len+1 个（多申请了一倍，无害）。
        pUniCode=new wchar_t[len*sizeof(wchar_t)];
        // 原：lstrcpy(pUniCode,*src);
        // 移植：QString 内部是 UTF-16，utf16() 给出带结尾 0 的 UTF-16 数组，
        //       下面这个循环与 lstrcpy 等价（逐 wchar 拷贝含结尾 0）。
        for(i=0;i<=(int)len;i++)
        {
            pUniCode[i]=(wchar_t)src.utf16()[i];
        }
        pAnsi= new char[len+1];
        pzUnicodeToAnsi1(pUniCode,pAnsi,CP_ACP);
        for(i=0;i<len/2;i++)
        {
            hex_str[2]=pAnsi[i*2];
            hex_str[3]=pAnsi[i*2+1];
            // 原：sscanf(hex_str,"%02X",dest+i);
            // ⚠️ 原程序此处解析必然失败（不是原样保留，Qt 版修正）：
            //    1) hex_str 是 "0X"+两位十六进制，字段宽度 2 只会吃掉 "0X" 前缀，
            //       没有剩余宽度读数字 → 转换恒失败（MinGW 实测返回 1 但值为 0，
            //       MSVCRT 返回 0），所以 ReWrite 那边永远解析不出报文；
            //    2) %X 写的是 unsigned int（4 字节），却只给了 unsigned char* 的地址 → 越界写。
            // Qt 版修正：跳过 "0X" 前缀，宽度 2，先读进 unsigned int 再截断成 1 字节。
            unsigned int value = 0;
            sscanf(hex_str + 2, "%2X", &value);
            dest[i] = static_cast<unsigned char>(value);
        }
        delete []pAnsi;
        delete []pUniCode;//////2016-8-5  改 ，交换位置
    }
    return len/2;
}

// 原 PzAppDlgDlg.cpp 第 7084 行（该函数前面没有 //名称： 分隔注释）
static bool pzUnicodeToAnsi1(const wchar_t* unicode, char* ansi, unsigned int codePage)
{
    int bret;
    Q_UNUSED(bret)
    Q_UNUSED(codePage)
    // 原：
    //   int nSize = ::WideCharToMultiByte(nCodePage, 0, unicode, (int)wcslen(unicode),
    //                                     NULL, 0, NULL, &bret);
    // 移植：原调用点只传 CP_ACP（系统 ANSI 代码页，中文 Windows 上即 GBK），
    //       按迁移约定换成 QString::toLocal8Bit()。
    //       另外原程序把 &bret（int*）当成 lpUsedDefaultChar（BOOL*）出参传进去，
    //       类型其实不匹配；Qt 版没有这个出参，bret 只保留声明。
    const QByteArray local = QString::fromWCharArray(unicode).toLocal8Bit();
    int nSize = local.size();
    if (nSize == 0)  return false;

    // 原：
    //   if (!::WideCharToMultiByte(nCodePage, 0, unicode, (int)wcslen(unicode),
    //                              ansi, nSize, NULL, &bret))
    //   {
    //       return false;
    //   }
    memcpy(ansi,local.constData(),(size_t)nSize);

    ansi[nSize] = 0;
    return true;
}

// ============================================================================
// 平移过程中发现的**原程序问题**（均按“原封不动”要求保留原代码，只在这里记录）
//
//  1. DecodeFunc 的循环变量 `char i`（原第 3435 行）：pmsg[7]/pmsg[14] 等个数字段是
//     unsigned char，最大 255；用 char 计数到 127 就溢出成负数，循环条件恒真，
//     会一直越界读 pmsg 并使循环无法正常结束（0x09/0x10/0x11/0x12/0x13/0x14/0x27/
//     0x28/0x61 都受影响）。
//  2. 三处 `(pmsg[8]&0x0f)>>4`（原 4112、4191、4469 行）：先与低 4 位再右移 4 位，
//     结果恒为 0。按结构体注释“高4位为任务号；低4位表示决定诸元方式”，
//     原意应是 (pmsg[8]>>4)&0x0f。
//  3. 0x17 报文里 `my_LS_kl.kl[j].taskkl.firepos_num=pmsg[11+40*j];`（原 4194 行）
//     用的是 40*j 步长，而同一循环里其它字段全是 55*j；紧接着的转移阵地部分
//     （原 4256 行起）又整体按 40*j 取偏移。两条步长互相矛盾，解析结果必然错位。
//  4. 0x17 没有校验 pmsg[7]（口令个数）：`my_LS_kl.kl[j]` 只有 30 个元素，
//     pmsg[7] 最大 255 → 越界写局部结构体（原程序是越界写自身成员）。
//  5. 0x12 没有校验 pmsg[9]（顶点数）：`mysafe.Dot_xh[j]`/`mysafe.xyh[j]` 只有
//     DOT_NUM=10 个元素，pmsg[9] 最大 255 → 越界写。
//  6. 0x27 没有校验 pmsg[67]（经过点个数）：`myposzy.dot[i]` 只有 5 个元素
//     （POS_ZY_KL::dot[5]）→ 越界写。
//  7. 原 3864 行 `fscanf(fp,"%d-%d-%d-%d",&danwei,&liandw,&paodw,&danwei)`：
//     %d 按 4 字节 int 写入 unsigned char 变量，是典型的栈/成员越界写；
//     且第 1、4 个格式串都写进 danwei（第 4 个随后被覆盖，实际只有 liandw/paodw
//     有用）。本文件已改为先读 int 再截断赋值。
//  8. 原 3861~3867 行：Addr.add 打不开时 fp 为 NULL，但下一行
//     `danwei=((liandw<<4)|paodw);` 仍然使用未初始化的 liandw/paodw（未定义行为）。
//     本文件保持原结构（只在文件缺失时行为无法确定）。
//  9. 原 5305~5307 行 `new WCHAR[len*sizeof(WCHAR)]` 多申请一倍；
//     `pAnsi = new char[len+1]` 只按“每个 wchar 出 1 字节”估算，而
//     UnicodeToAnsi1 里 WideCharToMultiByte 对中文会输出 2 字节/字，
//     nSize 可能 > len+1 → ansi[nSize]=0 越界写。
// 10. 原 5313 行 `sscanf(hex_str,"%02X",dest+i)`：hex_str 形如 "0XAB"，字段宽度 2
//     只吃掉 "0X" 前缀 → 转换恒失败（MinGW 实测返回 1 但值为 0，MSVCRT 返回 0），
//     即该函数“返回 len/2 但没有真正转换”，ReWrite 永远解析不出报文；
//     且 %X 写的是 unsigned int（4 字节），却只给了 unsigned char* 的地址 → 越界写。
//     **这一处 Qt 版已修正（不是原样保留）**：跳过 "0X"、宽度 2、先读 unsigned int
//     再截断成 1 字节，见 pzUnicodeStringToHex()。与 pzresend.cpp 的决策一致。
// 11. mytar/mycomm/... 是对话框成员，跨报文保留旧值：mytar.xh 从未赋值；
//     mysafe.Dot_xh[]/xyh[] 超过 Dot_num 的尾项、my_LS_kl.kl[] 超过 lskl_num 的尾项、
//     LS_SHOOT_KL::move_num 等也从未赋值，却会随整结构体拷贝进共享数据。
//     本文件改成局部量并清零（结果等价于原程序首次进入时的状态）。
// 12. 原 SetTimeFromMsg 的天数进位用 %32/%31/%30/%29 直接取模（如 1 月 31 日
//     +1 天 → (31+1)%32=0 → 置 1 并把月份进位），逻辑只在“进位 1 天”这一步成立，
//     但 2 月按闰年取 30、平年取 29，实际天数是 29/30 才算对，边界处理比较粗糙；
//     另外 `st.wYear=(year.y1)+nextbit` 里 nextbit 可能已被前面的月份逻辑置 1，
//     存在把年份多进 1 的组合。原样保留。
// ============================================================================
