// ============================================================================
// pzddxz.cpp —— 原 Ddxz.cpp（1828 行）的逐行平移：CDdxz → PzDdxz。
//
// 本文件是原工程最后一个未移植模块「CDdxz 弹道射角修正」：
//   * 取数：GetSharedData() 从共享内存（Qt 版 = pzdata.h 的 pzSys()）里按报文口令
//     汇总出阵地坐标、各目标坐标、各目标弹数（DDIN）；
//   * 坐标换算：LLtoUTM / by84 / slj / sljjs（UTM 换带、收敛角）；
//   * 修正表：xz() 弹性变形修正、gf_sjbw() 射击变位修正（读 xz.dat/zcxz.dat/sjbw.dat）；
//   * 组帧发送：SendDpData / SendDzDs / SendFkFile / SendGdFile / SendBRC3Cs / SendBRC4Cs
//     （原 YCHJ_SendString(4,0,pSend)，Qt 版 PzCan::instance().send(pSend)）；
//   * 生成惯导文件：MakeGdFile（gd%d%d.txt）。
//
// 替换规则（与工程里其它已移植分块一致）：
//   CString                        → QString
//   WideCharToMultiByte(CP_ACP) /
//   UnicodeToChar(str,...)         → QString::toLocal8Bit() → QByteArray
//   GetBuffer / ReleaseBuffer      → QByteArray
//   sys / sysconfig / usedata      → pzSys() / pzSysConfig() / pzUseData()
//   AfxMessageBox(...)             → emit statusMessage(...)
//   FindWindow + SendMessage       → 信号（gunInfoMessage）
//   YCHJ_SendString(4,0,pSend)     → PzCan::instance().send(pSend)   // 4=USBcan2, 0=第0台
//   fopen/fscanf/fprintf/fclose    → QFile + pzDataFile()（**文件格式不变**）
//   CFile::modeCreate|modeWrite    → QFile::WriteOnly|Truncate
//   Sleep(100)                     → QThread::msleep(100)
//   long                           → PZLONG（=int32_t，见 pztypes.h）
//   mil（原 PzAppDlg.h 的 #define mil 6000.0）→ PzCoord::MIL（pzutil.h，同值）
//
// 数据文件（都经 pzDataFile() 到 data 目录，文件名与原程序逐字一致）：
//   读：xz.dat / zcxz.dat / sjbw.dat / weather.txt / v.txt
//   写：BRE3_Data.dat / BRE3_GDData.dat / gd%d%d.txt
//   注意：原工程根目录里这几个文件实际是大写（XZ.DAT / ZCXZ.DAT / SJBW.DAT），
//         Windows 文件系统不区分大小写，所以按原代码的小写名打开等价（Gdazwc 的
//         gdwc.dat ↔ gdwc.DAT 也是一样的处理）。
//
// 原程序 bug 清单（平移时**逐条保留原逻辑**，只在注释里标出；详见交付说明）：
//   1. Ddxz() 在 Ddxz.h 里声明、Ddxz.cpp 里没有定义（本文件末尾给出空实现）。
//   2. 多处直接拿口令个数当数组下标：kl370[kl_num-1]、plan_shoot_kl[zmdklnum-1]，
//      个数为 0 时下标 = -1（越界读）。
//   3. GetSharedData 里“没找到目标”时清空坐标用的是 i（循环结束后 = kltarnum）而不是 j，
//      越界写 mubiaoX[10]/mubiaoY[10]/mubiaoH[10]；两处（RMessage_num==2、==3）都有。
//   4. chr[5]/klchr[5]/danshu[3] 配 UnicodeToChar(..., 8/4/3) 会写超缓冲区。
//   5. MakeGdFile 的 cFilename[9] 装 "gd%d%d.txt"，i/j 超过一位就溢出。
//   6. SendFkFile 读 v.txt 那段 fscanf(fp,...) 用的是已经 fclose 掉的 fp（而且 fp 是
//      weather.txt），属未定义行为；本文件按上下文改为从 v.txt(fp1) 读，见该处注释。
//   7. SendFkFile / SendGdFile 的 sbuf[]、xz()/gf_sjbw() 的 ss[][] 都没初始化，
//      文件读不满时会把栈上的垃圾当数据；Qt 版一律先清零（不影响正常数据下的输出）。
//   8. SendGdFile 的多目标循环里，BRE3_GDData.dat 只保存了**最后一发**的 110 字节。
//   9. xz() 的 ss[10][6] 里 n 只按 1..10 校验（`n==0||n>10`），但 f>=65 时用的是
//      ss[n-1][5]；gf_sjbw() 校验 n<2，弹数 1 时不修正，与原注释一致。
//  10. SendFkFile 第二段 if(fp1!=NULL){...}else{fclose(fp1);...} 里 fclose(NULL)。
//  11. GetSharedData 的“手工输入数据”分支把 target_code[0]（ASCII 'P'，见 PageBre3InitData
//      的组帧代码）当序号传给 TargetCodeBackContent()，而那张表只有 10 项、原实现是
//      `return ss[ActiveState];` **完全没有边界检查** → 原程序这里是越界读（'P'=80）；
//      pzutil 版越界返回空串，于是这一分支永远匹配不到目标（与原程序“坏掉”的现状一致）。
// ============================================================================

#include "pzddxz.h"

#include "pzcan.h"     // YCHJ_APP_OBJ、PzCan::instance().send()（原 YCHJ_SendString(4,0,pSend)）
#include "pzdata.h"    // pzSys()/pzSysConfig()、navig_result(_gnss)、dm_state、zhdh、install
#include "pzpaths.h"   // pzDataFile()（原 fopen("xxx") 的相对文件名）
#include "pzutil.h"    // PzCoord::BLtoXY/XYtoBL、PzText::、PzMsg::

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QThread>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

// 原 StdAfx.h 第 44 行：#define deg2rad (atan(1)/45.0)
// （数值与原宏一致；本文件里只有 deg2rad 被用到，rad2deg 只出现在下面 UTMtoLL 的注释里。）
const double deg2rad = std::atan(1.0) / 45.0;

// ---------------------------------------------------------------------------
// 原 StdAfx.h 第 167 行的 TWOUINT：2 字节整数 ↔ 2 字节数组的联合体。
// 调炮/弹道 帧里“参数低字节在前”就是靠它拆的，字段顺序、字节数不能改。
// （与 pzcanparse.cpp 里同名联合体的写法一致，放在匿名 namespace 里避免重定义。）
// ---------------------------------------------------------------------------
union TWOUINT   //2字节的整数
{
    unsigned short     y1;
    unsigned char      y2[2];
};

// ---------------------------------------------------------------------------
// 原 Ddxz.cpp 第 11~17 行的**文件级全局量**（不是 CDdxz 的成员）。
// 保持文件级静态量，new/delete 多次也不丢——这一点对 bre3slj 是必须的：
// BRE3DdInit() 里算出收敛角存进 bre3slj，后面的 SendGdFile()/MakeGdFile() 还要用它，
// 而 Ddjs 每次调用都是 new 一个 CDdxz、用完就 delete。
// 原文件第 12 行的 `DDIN bre3in,brc3in,brc4in` 三个全局量在**所有函数里都被同名形参
// 遮蔽**，从来没有被读过/写过（死变量），这里不再重复声明。
// ---------------------------------------------------------------------------
DDiniOut bre3iniout,brc3iniout,brc4iniout;   // 弹道输出
DDIN ddcs;                                   // 弹道输入（GetSharedData 的返回载体）
double gv_be[4];
double bre3slj;

// ---------------------------------------------------------------------------
// 原程序读数据文件全用 fscanf。Qt 版先把整个文件读进 QByteArray，再用下面这个
// 小游标按同样的格式串解析：sscanf 与 fscanf 的数值解析规则完全一致
// （跳过前导空白、遇到非法字符停止、返回转换成功的个数），所以读到的数值、
// 停在哪一个数上，都与原程序相同。
// ---------------------------------------------------------------------------
class PzScanCursor
{
public:
    explicit PzScanCursor(const QByteArray &data)
        : m_pos(data.constData()) {}

    // 对应原 fscanf(fp,"%lf",&v)              —— 空白分隔
    int readDouble(double *value)
    {
        int consumed = 0;
        const int n = std::sscanf(m_pos, "%lf%n", value, &consumed);
        if (consumed > 0) {
            m_pos += consumed;
        }
        return n;
    }

    // 对应原 fscanf(fp,"%lf,",&v)             —— 数值后面还跟一个逗号
    int readDoubleComma(double *value)
    {
        const int n = readDouble(value);
        skipSpace();
        if (*m_pos == ',') {
            ++m_pos;
        }
        return n;
    }

    // 对应原 fscanf(fp,"%f",&v)               —— float（weather.txt / v.txt 用）
    int readFloat(float *value)
    {
        int consumed = 0;
        const int n = std::sscanf(m_pos, "%f%n", value, &consumed);
        if (consumed > 0) {
            m_pos += consumed;
        }
        return n;
    }

private:
    void skipSpace()
    {
        while ((*m_pos == ' ') || (*m_pos == '\t') || (*m_pos == '\r') || (*m_pos == '\n')) {
            ++m_pos;
        }
    }

    const char *m_pos;
};

// 原 fopen(name,"r") + 读满整个文件。返回 false 等价于原程序 `fp==NULL`。
bool readWholeFile(const char *name, QByteArray *data)
{
    QFile file(pzDataFile(QString::fromLatin1(name)));
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    *data = file.readAll();
    file.close();
    return true;
}

} // namespace

// ============================================================================
// 弹道库（原 DDbeginDll.dll）的**唯一**隔离入口，说明见 pzddxz.h 里的 pzddlib。
//
// 原程序的调用写法（在 Ddjs::DDbegin / Ddjs::DDend 里，不在本文件）：
//     DDiniOut out = DDbegin(ddin);       // DDbeginDll.dll，尚未提供 Linux/64 位版本
//     DDend(ddin, ddiniOut);
//
// 库到位后**只改下面这两个函数体**：可以把 QLibrary 的加载/导出名解析写在这里
// （导出名是 C 约定、无修饰：DDbegin / DDend），也可以直接换成对 .so/.dll 的调用；
// 上层调用点一行都不用动。
// ============================================================================
namespace pzddlib {

bool callDDbegin(const DDIN &in, DDiniOut *out)
{
    Q_UNUSED(in)
    Q_UNUSED(out)
    // 原：DDiniOut out = DDbegin(ddin);   // DDbeginDll.dll，尚未提供 Linux/64 位版本
    return false;   // 库未接入
}

void callDDend(const DDIN &in, const DDiniOut &iniout)
{
    Q_UNUSED(in)
    Q_UNUSED(iniout)
    // 原：DDend(ddin, ddiniOut);          // DDbeginDll.dll，尚未提供 Linux/64 位版本
}

} // namespace pzddlib

//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::CDdxz()（原 Ddxz.cpp 第 31 行）
// 原文件：CDdxz::CDdxz() { }
//////////////////////////////////////////////////////////////////////////////
PzDdxz::PzDdxz(QObject *parent)
    : QObject(parent)
{
}

//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::~CDdxz()（原 Ddxz.cpp 第 34 行）
// 原文件：CDdxz::~CDdxz() { }
//////////////////////////////////////////////////////////////////////////////
PzDdxz::~PzDdxz()
{
}

//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::xz(int l,int n,double f)（原 Ddxz.cpp 第 42 行，第 42~100 行）
// 功能：火箭炮弹性变形修正。l==0 读 xz.dat，否则读 zcxz.dat。
// 文件格式：60 个 "%lf," —— 10 个弹数 × 6 个射角档（15/25/35/45/55/65）。
//////////////////////////////////////////////////////////////////////////////
double PzDdxz::xz(int l,int n,double f)
{
	int i,j,k;
	double f1;
	double ss[10][6];
	QByteArray raw;
	if((n==0)||(n>10))//火箭炮弹性变形修正
	{
	//		AfxMessageBox(_T("火箭炮弹性变形不修正!"));
			return 0;
	}
	if(l==0)
		readWholeFile("xz.dat",&raw);//火箭炮弹性变形修正（原 fp=fopen("xz.dat","r")）
	else  
		readWholeFile("zcxz.dat",&raw);//火箭炮弹性变形修正（原 fp=fopen("zcxz.dat","r")）
	if(raw.isEmpty())//原：if(fp==NULL) return 0;
		return 0;
	for(i=0;i<10;i++)
	for(j=0;j<6;j++)
		ss[i][j]=0.0;
	//原 for(i=0;i<10;i++) for(j=0;j<6;j++) fscanf(fp,"%lf,",&ss[i][j]);
	//（原程序没初始化 ss[][]，文件短就读到栈上的垃圾值；这里先清零，见文件头 bug 第 7 条）
	PzScanCursor fp(raw);
	for(i=0;i<10;i++)
	for(j=0;j<6;j++)
		fp.readDoubleComma(&ss[i][j]);
	//原 fclose(fp);
	f=f/(PzCoord::MIL/360);		///按6000计算,20090317hyp
	if(f>=65)//火箭炮弹性变形修正
	{
		f1=ss[n-1][5];
		f1=f1/10.0;
		return f1;
	}
	else if(f>=55)//火箭炮弹性变形修正
	{
		j=4;
		k=55;
	}
	else if(f>=45)//火箭炮弹性变形修正
	{
		j=3;
		k=45;
	}
	else if(f>=35)//火箭炮弹性变形修正
	{
		j=2;
		k=35;
	}
	else if(f>=25)//火箭炮弹性变形修正
	{
		j=1;
		k=25;
	}
	else if(f>=15)//火箭炮弹性变形修正
	{
		j=0;
		k=15;
	}
	else 
	return 0;
	f1=(ss[n-1][j+1]-ss[n-1][j])*f+(k+10)*ss[n-1][j]-k*ss[n-1][j+1];//火箭炮弹性变形修正
	f1=f1/10.0;
	return f1;
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：射击变位修正
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::gf_sjbw(int n,double f)（原 Ddxz.cpp 第 107 行，第 107~134 行）
// 文件格式：55 个 "%lf"（空白分隔）—— 11 组 × 5 个射角档（15/25/35/45/55）。
//////////////////////////////////////////////////////////////////////////////
double PzDdxz::gf_sjbw(int n,double f)      //射击变位修正
{
	QByteArray raw;
	int i,j,k;
	double f1;
	double ss[11][5];
	if((n<2)||(n>12))
	{
//			AfxMessageBox(_T("不修正!"));
			return 0;
	}
	readWholeFile("sjbw.dat",&raw);//射击变位修正（原 fp=fopen("sjbw.dat","r")）
	if(raw.isEmpty())return 0;//原：if(fp==NULL)return 0;
	for(i=0;i<11;i++)
	for(j=0;j<5;j++)
		ss[i][j]=0.0;
	//原 for(i=0;i<11;i++) for(j=0;j<5;j++) fscanf(fp,"%lf",&ss[i][j]);
	{
		PzScanCursor fp(raw);
		for(i=0;i<11;i++)
		for(j=0;j<5;j++)
			fp.readDouble(&ss[i][j]);
	}
	//原 fclose(fp);
	f=f/(PzCoord::MIL/360);///按6000计算17.777777(6400)
	if(f>=55){f1=ss[n-2][4];f1=f1/10.0;return f1;}//射击变位修正
	else if(f>=45){j=3;k=45;}//射击变位修正
	else if(f>=35){j=2;k=35;}//射击变位修正
	else if(f>=25){j=1;k=25;}//射击变位修正
	else if(f>=15){j=0;k=15;}//射击变位修正
	else return 0;
	f1=(ss[n-2][j+1]-ss[n-2][j])*f+(k+10)*ss[n-2][j]-k*ss[n-2][j+1];//射击变位修正
	f1=f1/10.0;
	return f1;
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：发送调炮数据
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendDpData(float bc,float fw)（原 Ddxz.cpp 第 140 行，第 140~176 行）
// 帧：Data[0]=0x16，Data[1..2]=表尺×10（低字节在前），Data[3..4]=方位×10。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::SendDpData(float bc,float fw)
{
	TWOUINT    canshu;
	YCHJ_APP_OBJ pSend;
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台
	pSend.DataLen=5;
	canshu.y1=(unsigned short)(bc*10.0+0.5);//表尺
	pSend.Data[0]=0x16;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];
	canshu.y1=(unsigned short)(fw*10.0+0.5);//方位
	pSend.Data[3]=canshu.y2[0];
	pSend.Data[4]=canshu.y2[1];
	//原 if(YCHJ_SendString(4,0,pSend)!=1)
	//   //设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0
	//   { AfxMessageBox(_T("send data error!")); }
    if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send data error!"));
	}
	
	//原：
	//	HWND hWnd;  CWnd * pWnd;
	//	install.AZ=fw;  install.BL=bc;
	//	hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));//得到窗口的句柄
	//	if(hWnd!=NULL)//窗口已经创建
	//	{
	//		pWnd = CWnd::FromHandle(hWnd); 
	//		pWnd->SendMessage(WM_GUNINFO, 16, 1);
	//	}
	//	else //窗口没有创建
	//	{
	//		return;
	//	}
	install.AZ=fw;
	install.BL=bc;
	// Qt 版按“FindWindow+SendMessage → 信号”的规则改成发信号（wParam=16=调炮数据，
	// lParam=1=装定的表尺方位，见 GunInfo::onGunInfoMsg）。原程序在窗口没创建时
	// 直接 return；Qt 版没有“窗口是否存在”这回事，发出去没人接等价于原程序 hWnd==NULL。
	emit gunInfoMessage(16, 1);
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：发送弹种弹数
// 日期：2015-7-9改
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendDzDs(int danzhong, int danshu)（原 Ddxz.cpp 第 183 行，第 183~202 行）
// 帧：Data[0]=0x17，Data[1]=弹种，Data[2]=弹数。
//////////////////////////////////////////////////////////////////////////////
void PzDdxz::SendDzDs(int danzhong, int danshu)
{
	YCHJ_APP_OBJ pSend;
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台
	pSend.DataLen=3;

	pSend.Data[0]=0x17;
	pSend.Data[1]=danzhong;//发送弹种弹数
	pSend.Data[2]=danshu;//发送弹种弹数

	//原 if(YCHJ_SendString(4,0,pSend)!=1)
	//   //设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0
	//   { AfxMessageBox(_T("send data error!")); }
    if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send data error!"));
	}
	
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRE3弹道数据赋值
// 日期：XY为7,8位，2017-10-10，处理了南半球的数据，跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值,计算后的结果是6000mil的
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::BRE3DdInit(DDIN bre3in)（原 Ddxz.cpp 第 208 行，第 208~357 行）
// 不依赖弹道库：只用 XYtoBL / LLtoUTM / slj（全部在本类里或 pzutil.h 里）。
//////////////////////////////////////////////////////////////////////////////
DDiniOut  PzDdxz::BRE3DdInit(DDIN bre3in)
{
	double L1[10]={0},L01=0;//
	double B1[10]={0};//
	double XZ1=0,YZ1=0;//（原样保留：原程序里这两个量在本函数内没有被用到）
	double pmfx;//,slj1
	int i=0,j=0;//
	PZLONG DH1=0; //（原：long int DH1;）
	double x,y;//
	double distance[10];//
	bre3in.flag=1;
	DH1=(PZLONG)(bre3in.zhendiY/1000000.0);//带号，Y有代号
	if(DH1>60||DH1<1)
	{
	//	AfxMessageBox(_T("阵地坐标数据范围不正确!"));
		bre3iniout.x=0;
		return(bre3iniout) ;	
	}			
	L01=DH1*6-3-180;				///阵地的中央经线

    double B_zhendi=0,L_zhendi=0;
	PzCoord::XYtoBL(bre3in.zhendiX,bre3in.zhendiY,&B_zhendi,&L_zhendi);
	bre3iniout.weidu=B_zhendi;


	for(i=0;i<bre3in.mubiaoNum;i++)
	{
		if(bre3in.mubiaoY[i]!=0&&bre3in.mubiaoX[i]!=0)//
		{
		//	UTMtoLL(bre3in.mubiaoY[i],bre3in.mubiaoX[i],&B1,&L1);////2017-9-25 delete 
			PzCoord::XYtoBL(bre3in.mubiaoX[i],bre3in.mubiaoY[i],&B1[i],&L1[i]);
			LLtoUTM(B1[i],L1[i],L01,&bre3in.mubiaoX[i],&bre3in.mubiaoY[i]); 	///把目标进行强制坐标转换到阵地所在带20100510
		}		
	}
	for(i=0;i<bre3in.mubiaoNum;i++)	///求单个距离
	{
		if(B1[i]>=0.0 && B_zhendi<0.0)/////////////2017-10-08  阵地纬度为负，目标纬度为正的时候
		{
			x=bre3in.mubiaoX[i]-(bre3in.zhendiX-10000000);///求单个距离
		}
		else if(B1[i]<0.0 && B_zhendi>=0.0)///////2017-10-08  阵地纬度为正，目标纬度为负的时候
		{
			x=bre3in.mubiaoX[i]-10000000-bre3in.zhendiX;///求单个距离
		}
		else 
		{
			x=bre3in.mubiaoX[i]-bre3in.zhendiX;///求单个距离
		}
		y=bre3in.mubiaoY[i]-bre3in.zhendiY;///求单个距离
		distance[i]=x*x+y*y;//
		distance[i]=std::sqrt(distance[i]);///求单个距离
	}
	if(bre3in.mubiaoNum==1)
	{
		bre3iniout.x=distance[0];
	}
	else if(bre3in.mubiaoNum==2)
	{
		if(distance[0]>distance[1])///求单个距离
		{
			bre3iniout.x=distance[0];///求单个距离
		}
		else
		{
			bre3iniout.x=distance[1];///求单个距离
		}	
	}
	else 
	{
		 for(j=0;j<bre3in.mubiaoNum-2;j++)	///找最大距离   ///2018-4-13 <= change to <
		 {
		 	for(i=0;i<bre3in.mubiaoNum-1-j;i++) ///2018-4-13 <= change to <
		 	{
		 		if(distance[i]>distance[i+1])
		 		{
		 			bre3iniout.x=distance[i];
		 			distance[i]=distance[i+1];
		 			distance[i+1]=bre3iniout.x;//找最大距离
		 		}	 			
		 	}
		 }
		 bre3iniout.x=distance[bre3in.mubiaoNum-1];
	}	
	bre3iniout.multiX=0;
	bre3iniout.multiY=0;
	bre3iniout.multiH=0;
	for(i=0;i<bre3in.mubiaoNum;i++)		///找平均坐标
	{
		if(B1[i]>=0.0 && B_zhendi<0.0)/////////////2017-10-08  阵地纬度为负，目标纬度为正的时候
		{
			bre3iniout.multiX=bre3iniout.multiX+bre3in.mubiaoX[i]+10000000;
		}
		else if(B1[i]<0.0 && B_zhendi>=0.0)
		{
			bre3iniout.multiX=bre3iniout.multiX+bre3in.mubiaoX[i]-10000000;
		}
		else
		{
			bre3iniout.multiX=bre3iniout.multiX+bre3in.mubiaoX[i];
		}	
		bre3iniout.multiY=bre3iniout.multiY+bre3in.mubiaoY[i];
		bre3iniout.multiH=bre3iniout.multiH+bre3in.mubiaoH[i];
	}
	if(bre3in.mubiaoNum>1)
	{
	bre3iniout.multiX=(PZLONG)(bre3iniout.multiX/bre3in.mubiaoNum+0.5);
	bre3iniout.multiY=(PZLONG)(bre3iniout.multiY/bre3in.mubiaoNum+0.5);
	bre3iniout.multiH=(int)(bre3iniout.multiH/bre3in.mubiaoNum+0.5);
	}


    y=bre3iniout.multiY-bre3in.zhendiY;				///目标的东向减去阵地的东向
	x=bre3iniout.multiX-bre3in.zhendiX;				///目标的北向减去阵地的北向

	if(bre3iniout.multiX>=10000000)
	{
		bre3iniout.multiX=bre3iniout.multiX-10000000;////////用于显示
	}
	else if(bre3iniout.multiX<0)
	{
		bre3iniout.multiX=bre3iniout.multiX+10000000;////////用于显示
	}
	else
	{
		bre3iniout.multiX=bre3iniout.multiX;		
	}


    if((y==0)&&(x>0))pmfx=PzCoord::MIL/4;		///目标在正前方1600//2016-9-8 修改 1600
    else if((y==0)&&(x<0))pmfx=PzCoord::MIL*3/4;//4800//2016-9-8 修改 
	else if((x==0)&&(y>0))pmfx=0;
	else if((x==0)&&(y<0))pmfx=PzCoord::MIL/2;//3200//2016-9-8 修改 
	else if((y==0)&&(x==0))pmfx=0;
	else 
	{
		pmfx=std::atan2(y,x);
		pmfx=pmfx*PzCoord::MIL/(2*3.1415926);	///弧度到密位//2016-9-8 修改 
		if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	}
//	sljjs(bre3in.zhendiX,bre3in.zhendiY,&bre3iniout.weidu,&slj1);	///计算收敛角
//	bre3slj=slj1;
//	pmfx=pmfx+slj1;		///换算到真北
    bre3slj=slj(B_zhendi,L_zhendi);
    pmfx=pmfx+bre3slj;//////跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值
	if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	if(pmfx>=PzCoord::MIL)pmfx=pmfx-PzCoord::MIL;//
	bre3iniout.shexiang=pmfx;
	bre3iniout.gaodu=bre3in.zhendiH;
	return (bre3iniout);
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：坐标转化
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::by84(long X1,long Y1,long X2,long Y2)（原 Ddxz.cpp 第 364 行，第 364~419 行）
// 换带计算：把目标和阵地换到同一个 6° 带里，结果放文件级 gv_be[4]
// （gv_be[0..1]=目标 X/Y，gv_be[2..3]=阵地 X/Y）。
//////////////////////////////////////////////////////////////////////////////
int PzDdxz::by84(PZLONG X1,PZLONG Y1,PZLONG X2,PZLONG Y2)
{
	double L00=0;
	double L1=0,L2=0,L01=0,L02=0;
	double B1=0,B2=0;
	double G1=0,G2=0,G=0;
	PZLONG XZ1=0,YZ1=0,XZ2=0,YZ2=0;
	PZLONG DH1=0,DH2=0,DHC=0;//（原：long int DH1,DH2,DHC;）
//	UTMtoLL(X1,Y1,&B1,&L1);
//	UTMtoLL(X2,Y2,&B2,&L2);//2017-9-25 delete 
	PzCoord::XYtoBL(X1,Y1,&B1,&L1);
	PzCoord::XYtoBL(X2,Y2,&B2,&L2);
	if((B1>90||B1<-90)||(L1>180||L1<-180))
	{return 1;}
	if((B2>90||B2<-90)||(L2>180||L2<-180))
	{return 2;}
	
	DH1=(PZLONG)(Y1/1000000.0);
	DH2=(PZLONG)(Y2/1000000.0);
	L01=DH1*6-3-180;				///带1的中央经线
	L02=DH2*6-3-180;				///带2的中央经线
	DHC=std::abs(DH1-DH2);
	if((DHC>1)||(DHC==0))		///带号差2或者不差，不跨带 200904151940
	{
		gv_be[0]=X1;
		gv_be[2]=X2;
		gv_be[1]=Y1;
		gv_be[3]=Y2;
	}
	else
	{
		L00=(L01+L02)/2;		///两个经线的平均值
		G1=std::fabs(L1-L00);		///
		G2=std::fabs(L2-L00);		///
		G=G1-G2;				///向左跨还是向右跨20090415
		if (G<=0)
		{
			L01=L02;			///通过赋值，把小的带换到大的带
			LLtoUTM(B1,L1,L01,&XZ1,&YZ1);
			gv_be[0]=XZ1;
			gv_be[2]=X2;
			gv_be[1]=YZ1;
			gv_be[3]=Y2;
		}
		else
		{
			L02=L01;			///通过赋值，把大的带换到小的带
			LLtoUTM(B2,L2,L02,&XZ2,&YZ2);
			gv_be[0]=X1;
			gv_be[2]=XZ2;
			gv_be[1]=Y1;
			gv_be[3]=YZ2;
		}
	}
	return 0;
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRC3弹道数据赋值
// 日期：XY为7,8位，2017-10-10，处理了南半球的数据，跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::BRC3DdInit(DDIN brc3in,long *zdx,long *zdy)（原 Ddxz.cpp 第 426 行，第 426~502 行）
// 不依赖弹道库。注意 *zdx/*zdy 返回的是**换带之后**的阵地坐标。
//////////////////////////////////////////////////////////////////////////////
DDiniOut  PzDdxz::BRC3DdInit(DDIN brc3in,PZLONG *zdx,PZLONG *zdy)
{
	double L1=0,L01=0;//（原样保留：原程序里在本函数内没有被用到）
	double B1=0;//（同上）
	double XZ1=0,YZ1=0;//（同上）
	double pmfx,slj1;
	int i=0,j=0;//（j 原样保留：原程序里本函数内没有被用到）
	double x,y;
	double distance[10];
	brc3in.flag=1;
	for(i=0;i<4;i++)
	{
		gv_be[i]=0;
	}
	by84(brc3in.mubiaoX[0],brc3in.mubiaoY[0],brc3in.zhendiX,brc3in.zhendiY);	///换带计算
//	sljjs(brc3in.zhendiY,brc3in.zhendiX,&brc3iniout.weidu,&slj1);			///计算收敛角
	double B_zhendi=0,L_zhendi=0;
	PzCoord::XYtoBL(brc3in.zhendiX,brc3in.zhendiY,&B_zhendi,&L_zhendi);
	brc3iniout.weidu=B_zhendi;
	slj1=slj(B_zhendi,L_zhendi);

	brc3in.mubiaoX[0]=(PZLONG)(gv_be[0]+0.5);
	brc3in.mubiaoY[0]=(PZLONG)(gv_be[1]+0.5);
	brc3in.zhendiX=(PZLONG)(gv_be[2]+0.5);
	brc3in.zhendiY=(PZLONG)(gv_be[3]+0.5);


	double B_mubiao=0.0,L_mubiao=0.0;
	PzCoord::XYtoBL(brc3in.mubiaoX[0],brc3in.mubiaoY[0],&B_mubiao,&L_mubiao);

	if(B_mubiao>=0.0 &&  B_zhendi<0.0)////2017-10-08  阵地纬度为负，目标纬度为正的时候
	{
		x=brc3in.mubiaoX[0]-(brc3in.zhendiX-10000000);	///目标的北向减去阵地的北向
	}
	else if(B_mubiao<0.0 && B_zhendi>=0.0)///////2017-10-08  阵地纬度为正，目标纬度为负的时候
	{
		x=brc3in.mubiaoX[0]-10000000-brc3in.zhendiX;///	///目标的北向减去阵地的北向
	}
	else
	{
		x=brc3in.mubiaoX[0]-brc3in.zhendiX;
	}
	y=brc3in.mubiaoY[0]-brc3in.zhendiY;///目标的东向减去阵地的东向

	distance[0]=x*x+y*y;
	distance[0]=std::sqrt(distance[0]);
	brc3iniout.x=distance[0];
	
	brc3iniout.multiX=0;
	brc3iniout.multiY=0;
	brc3iniout.multiH=0;
	
	*zdy=(PZLONG)brc3in.zhendiY;
	*zdx=(PZLONG)brc3in.zhendiX;
		
	brc3iniout.multiX=brc3in.mubiaoX[0];
	brc3iniout.multiY=brc3in.mubiaoY[0];
	brc3iniout.multiH=brc3in.mubiaoH[0];

    if((y==0)&&(x>0))pmfx=PzCoord::MIL/4;		///目标在正前方    //2016-9-8 修改 1600
    else if((y==0)&&(x<0))pmfx=PzCoord::MIL*3/4;//2016-9-8 修改4800
	else if((x==0)&&(y>0))pmfx=0;
	else if((x==0)&&(y<0))pmfx=PzCoord::MIL/2;//2016-9-8 修改 3200
	else if((y==0)&&(x==0))pmfx=0;
	else 
	{
		pmfx=std::atan2(y,x);
		pmfx=pmfx*PzCoord::MIL/(2*3.1415926);	///弧度到密位  //2016-9-8 修改 
		if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	}
	pmfx=pmfx+slj1;		///换算到真北，跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值
	if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	if(pmfx>=PzCoord::MIL)pmfx=pmfx-PzCoord::MIL;
	brc3iniout.shexiang=pmfx;
	brc3iniout.gaodu=brc3in.zhendiH;
	return(brc3iniout);		
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRC4弹道数据赋值
// 日期：XY为7,8位，2017-10-10，处理了南半球的数据，跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::BRC4DdInit(DDIN brc4in,long *zdx,long *zdy)（原 Ddxz.cpp 第 509 行，第 509~606 行）
// 不依赖弹道库。与 BRC3DdInit 的差别只有注释和被注释掉的那段，原样保留。
//////////////////////////////////////////////////////////////////////////////
DDiniOut  PzDdxz::BRC4DdInit(DDIN brc4in,PZLONG *zdx,PZLONG *zdy)
{
	double L1=0,L01=0;//（原样保留：原程序里在本函数内没有被用到）
	double B1=0;//（同上）
	double XZ1=0,YZ1=0;//（同上）
	double pmfx,slj1;
	int i=0,j=0;//（j 原样保留：原程序里本函数内没有被用到）
	double x,y;
	double distance[10];
	brc4in.flag=1;
	for(i=0;i<4;i++)
	{
		gv_be[i]=0;
	}
	by84(brc4in.mubiaoX[0],brc4in.mubiaoY[0],brc4in.zhendiX,brc4in.zhendiY);	///换带计算
//	sljjs(brc4in.zhendiY,brc4in.zhendiX,&brc4iniout.weidu,&slj1);				///计算收敛角
	
    double B_zhendi=0,L_zhendi=0;
	PzCoord::XYtoBL(brc4in.zhendiX,brc4in.zhendiY,&B_zhendi,&L_zhendi);
	brc4iniout.weidu=B_zhendi;
	slj1=slj(B_zhendi,L_zhendi);

	brc4in.mubiaoX[0]=(PZLONG)(gv_be[0]+0.5);
	brc4in.mubiaoY[0]=(PZLONG)(gv_be[1]+0.5);
	brc4in.zhendiX=(PZLONG)(gv_be[2]+0.5);
	brc4in.zhendiY=(PZLONG)(gv_be[3]+0.5);


	double B_mubiao=0.0,L_mubiao=0.0;
	PzCoord::XYtoBL(brc4in.mubiaoX[0],brc4in.mubiaoY[0],&B_mubiao,&L_mubiao);

	if(B_mubiao>=0.0 &&  B_zhendi<0.0)
	{
		x=brc4in.mubiaoX[0]-(brc4in.zhendiX-10000000);
	}
	else if(B_mubiao<0.0 && B_zhendi>=0.0)///////2017-10-08  阵地纬度为正，目标纬度为负的时候
	{
		x=brc4in.mubiaoX[0]-10000000-brc4in.zhendiX;///求单个距离
	}
	else
	{
		x=brc4in.mubiaoX[0]-brc4in.zhendiX;
	}


	y=brc4in.mubiaoY[0]-brc4in.zhendiY;
	distance[0]=x*x+y*y;
	distance[0]=std::sqrt(distance[0]);
	brc4iniout.x=distance[0];
	
	brc4iniout.multiX=0;
	brc4iniout.multiY=0;
	brc4iniout.multiH=0;
		
	*zdy=(PZLONG)brc4in.zhendiY;
	*zdx=(PZLONG)brc4in.zhendiX;


	brc4iniout.multiX=brc4in.mubiaoX[0];
	brc4iniout.multiY=brc4in.mubiaoY[0];
	brc4iniout.multiH=brc4in.mubiaoH[0];
	

/*	y=brc4iniout.multiY-brc4in.zhendiY;				///目标的东向减去阵地的东向

	if(B_mubiao>=0.0 &&  B_zhendi<0.0)
	{
		x=brc4iniout.multiX-(brc4in.zhendiX-10000000);			///目标的北向减去阵地的北向
	}
    else if(B_mubiao<0.0 && B_zhendi>=0.0)///////2017-10-08  阵地纬度为正，目标纬度为负的时候
	{
		x=brc4iniout.multiX-10000000-brc4in.zhendiX;
	}
	else
	{
		x=brc4iniout.multiX-brc4in.zhendiX;			///目标的北向减去阵地的北向
	}*/



    if((y==0)&&(x>0))pmfx=PzCoord::MIL/4;		///目标在正前方//2016-9-8 修改 1600
    else if((y==0)&&(x<0))pmfx=PzCoord::MIL*3/4;//2016-9-8 修改 4800
	else if((x==0)&&(y>0))pmfx=0;
	else if((x==0)&&(y<0))pmfx=PzCoord::MIL/2;//2016-9-8 修改 3200
	else if((y==0)&&(x==0))pmfx=0;
	else 
	{
		pmfx=std::atan2(y,x);
		pmfx=pmfx*PzCoord::MIL/(2*3.1415926);	///弧度到密位//2016-9-8 修改 
		if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	}
	pmfx=pmfx+slj1;		///换算到真北，跨带计算处理出来的炮目方向是坐标北的值，加上收敛角转为真北值
	if(pmfx<0)pmfx=PzCoord::MIL+pmfx;
	if(pmfx>=PzCoord::MIL)pmfx=pmfx-PzCoord::MIL;
	brc4iniout.shexiang=pmfx;
	brc4iniout.gaodu=brc4in.zhendiH;
	return(brc4iniout);		
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：转化
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 原 CDdxz::UTMtoLL(...)（原 Ddxz.cpp 第 613~672 行）：整段被原程序注释掉，
// 2017-9-25 delete（改用 StdAfx.cpp 的 XYtoBL）。这里原样保留成注释，
// 便于以后核对换算公式；不参与编译。
//////////////////////////////////////////////////////////////////////////////
/*void CDdxz::UTMtoLL(double UTMNorthing, double UTMEasting,double* Lat,double* Long )
{
        double k0 = 0.9996;
        double a = 6378137;		///椭球长半径
        double b=6356752.3;
        double eccSquared = (a*a-b*b)/(a*a); ///e2
        double eccPrimeSquared;
        double e1 = (1-sqrt(1-eccSquared))/(1+sqrt(1-eccSquared));
        double N1, T1, C1, R1, D, M;
        double LongOrigin;
        double mu,phi1Rad;
        double x, y;
        double ZoneNumber;
        ///char* ZoneLetter;
       /// int NorthernHemisphere; //1 for northern hemispher, 0 for southern

		
	///////处理卢旺达问题，打击目标点南北半球同时出现    2017-9-25 change
	if(X>6000000.0 && X<9999999.0)/////南半球，大约-36度到0度
	{
		m_u_FN = 10000000.0;
	}
	else if(X>0.0 && X<6000000.0) ////////北半球，大约0度到54度
	{ 
		m_u_FN =0.0;
	}
	else
	{
		m_u_FN =0.0;
	}
	///////处理卢旺达问题，

        ZoneNumber = (long int)(UTMEasting/1000000.0);
        y = UTMNorthing;        
				x = UTMEasting - 500000.0-1000000.0*ZoneNumber; //remove 500,000 meter offset for longitude
        LongOrigin = (ZoneNumber - 1)*6 - 180 + 3;  //+3 puts origin in middle of zone

        eccPrimeSquared = (eccSquared)/(1-eccSquared);

        M = y / k0;
        mu = M/(a*(1-eccSquared/4-3*eccSquared*eccSquared/64-5*eccSquared*eccSquared*eccSquared/256));

        phi1Rad = mu    + (3*e1/2-27*e1*e1*e1/32)*sin(2*mu)
                                + (21*e1*e1/16-55*e1*e1*e1*e1/32)*sin(4*mu)
                                +(151*e1*e1*e1/96)*sin(6*mu);
        N1 = a/sqrt(1-eccSquared*sin(phi1Rad)*sin(phi1Rad));
        T1 = tan(phi1Rad)*tan(phi1Rad);
        C1 = eccPrimeSquared*cos(phi1Rad)*cos(phi1Rad);
        R1 = a*(1-eccSquared)/pow(1-eccSquared*sin(phi1Rad)*sin(phi1Rad), 1.5);
        D = x/(N1*k0);

        *Lat = phi1Rad - (N1*tan(phi1Rad)/R1)*(D*D/2-(5+3*T1+10*C1-4*C1*C1-9*eccPrimeSquared)*D*D*D*D/24
                                        +(61+90*T1+298*C1+45*T1*T1-252*eccPrimeSquared-3*C1*C1)*D*D*D*D*D*D/720);
        *Lat = (*Lat) * rad2deg;

        *Long = (D-(1+2*T1+C1)*D*D*D/6+(5-2*C1+28*T1-3*C1*C1+8*eccPrimeSquared+24*T1*T1)
                                        *D*D*D*D*D/120)/cos(phi1Rad);
		*Long = LongOrigin + (*Long) * rad2deg;

}*/

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：转化，经纬度转XY
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::LLtoUTM(double Lat,double Long,double LL0,long *UTMNorthing, long *UTMEasting)
//     （原 Ddxz.cpp 第 679 行，第 679~721 行）
// LL0 是阵地所在的中央经线（度）；只算 XY，不改 Lat/Long。不依赖弹道库。
//////////////////////////////////////////////////////////////////////////////
void PzDdxz::LLtoUTM(double Lat,double Long,double LL0,PZLONG *UTMNorthing, PZLONG *UTMEasting)
{
//converts lat/long to UTM coords.  Equations from USGS Bulletin 1532
//East Longitudes are positive, West longitudes are negative.			///东经为正，西经为负
//North latitudes are positive, South latitudes are negative			///北纬为正，南纬为负
//Lat and Long are in decimal degrees								    ///经纬度用十进制表示
        //Written by Chuck Gantz- chuck.gantz@globalstar.com
        double a = 6378137;		///椭球长半径
        double b=6356752.3;
        double eccSquared = (a*a-b*b)/(a*a); ///e2
        double k0 = 0.9996;
		double DH=0;
        double LongOrigin;
        double eccPrimeSquared;												///e12
        double N, T, C, A, M;        
//Make sure the longitude is between -180.00 .. 179.9			///确保经度是-180.0到179.9
		double LongTemp=(Long+180)-(int)((Long+180)/360)*360-180; ///由原始的经度数据得到经度的中间数据
        double LatRad = Lat*deg2rad;		///纬度的角度到弧度						///latitude 纬度
        double LongRad = LongTemp*deg2rad;	///经度的角度到弧度
        double LongOriginRad;				///经度中间数据1
        int    ZoneNumber;					///带号
		DH=(LL0+180)-(int)((LL0+180)/360)*360-180; ///由原始的经度数据得到经度的中间数据
		ZoneNumber=(int)((DH +180)/6) + 1;		///带号
        LongOrigin = (ZoneNumber - 1)*6 - 180 + 3;  //+3 puts origin in middle of zone	///中央经线
        LongOriginRad = LongOrigin * deg2rad;		///换到弧度
        eccPrimeSquared = (eccSquared)/(1-eccSquared);	///e12
        N = a/std::sqrt(1-eccSquared*std::sin(LatRad)*std::sin(LatRad));		///return(a/sqrt(1.00-e2*sin(B)*sin(B)));
        T = std::tan(LatRad)*std::tan(LatRad);
        C = eccPrimeSquared*std::cos(LatRad)*std::cos(LatRad);
        A = std::cos(LatRad)*(LongRad-LongOriginRad);
        M = a*((1       - eccSquared/4          - 3*eccSquared*eccSquared/64    - 5*eccSquared*eccSquared*eccSquared/256)*LatRad
                                - (3*eccSquared/8       + 3*eccSquared*eccSquared/32    + 45*eccSquared*eccSquared*eccSquared/1024)*std::sin(2*LatRad)
                                                                        + (15*eccSquared*eccSquared/256 + 45*eccSquared*eccSquared*eccSquared/1024)*std::sin(4*LatRad)
                                                                        - (35*eccSquared*eccSquared*eccSquared/3072)*std::sin(6*LatRad));
		*UTMEasting =(PZLONG)(k0*N*(A+(1-T+C)*A*A*A/6
                                        + (5-18*T+T*T+72*C-58*eccPrimeSquared)*A*A*A*A*A/120)
										+ 500000.0+ZoneNumber*1000000+0.5);    ///2017-01-06 加0.5 消除截断误差

		*UTMNorthing = (PZLONG)(k0*(M+N*std::tan(LatRad)*(A*A/2+(5-T+9*C+4*C*C)*A*A*A*A/24
                                 + (61-58*T+T*T+600*C-330*eccPrimeSquared)*A*A*A*A*A*A/720))+0.5);///2017-01-06 加0.5 消除截断误差
        if(Lat < 0)
				*UTMNorthing += 10000000; //10000000 meter offset for southern hemisphere
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：收敛角
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::sljjs(double x, double y,double *weidu,double *slj2)
//     （原 Ddxz.cpp 第 728 行，第 728~771 行）
// 入参 x=北向(7 位)、y=东向(含带号 8 位)；出参 weidu=纬度(度)、slj2=收敛角(mil)。
// 原程序里**只有被注释掉的调用**（BRE3DdInit/BRC3DdInit 都改用 slj()），
// 但方法本身保留，且逻辑与原文件逐行一致。不依赖弹道库。
//////////////////////////////////////////////////////////////////////////////
void PzDdxz::sljjs(double x, double y,double *weidu,double *slj2)
{
	double g,r,rh,x1,y1;
	double  b,bf,l,e,h,q,n,m,w,kk1,kk2,kk3,kk4,u,v;
	r=6367558.49686;
	rh=180.0/3.1415926;
	x1=x;
	y1=(PZLONG)y%1000000;
	y1=y1-5e5;			///经度的原始数据
	bf=x1/r;			///弧度
	bf=bf*rh;			///角度
	v=std::sin(bf/rh)*std::sin(bf/rh);
	bf=bf+std::sin(bf/rh)*std::cos(bf/rh)*(5.051773759e-3-v*(2.9837032e-5-v*2.38189e-7))*rh;
	e=0.0067395*std::cos(bf/rh)*std::cos(bf/rh);
	h=std::tan(bf/rh)*std::tan(bf/rh);
	q=1+e;
	n=6378137/std::sqrt(q);
	y1=y1/0.9996;
	n=y1/n;
	m=n*n;
	b=bf-((((45*h+90)*h+61)*m/30-(3-9*e)*h-5-e)*m/12+1)*m*std::tan(bf/rh)*q/2*rh;
	l=((((24*h+28)*h+(8*h+6)*e+5)*m/20-2*h-q)*m/6+1)*n/(std::cos(bf/rh));
	*weidu=b;
	
	l=l*rh;
	w=(l/rh); 
	e=0.0067395*std::cos(bf/rh)*std::cos(bf/rh);
	h=std::tan(bf/rh)*std::tan(bf/rh); 
	q=1+e; 
	n=6378137/std::sqrt(q);
	kk1=(double)32005.78006; 
	kk2=(double)133.92133; 
	kk3=(double)0.70310;
	w=w*std::cos(bf/rh);
	m=w*w;
	u=std::tan(bf/rh)*std::cos(bf/rh);
	v=u*u;
	kk4=(kk1+v*(kk2+v*kk3));
	x1=r*b/rh-u*std::cos(bf/rh)*kk4+((((h-58)*h+61)*m/30+(4*e+5)*q-h)*m/12+1)*n*std::tan(bf/rh)*m/2;
	y1=((((h-18)*h-(58*h-14)*e+5)*m/20+q-h)*m/6+1)*n*w;
	g=(std::tan(bf/rh)*w*(1+m*((q+e)*q/3+m*(2-h)/15)))*rh;
	g=g*PzCoord::MIL/360;//17.7777778=6400mil/360°
	*slj2=g;
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRE3发送飞控文件
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendFkFile()（原 Ddxz.cpp 第 778 行，第 778~932 行）
// 组 8105 字节的飞控数据帧：weather.txt 1500 个 float（54~6053）+ v.txt 400 个
// float（6057~7656）+ 一批固定字节 + 8104 处的 BCC（Data[4]~Data[8103] 累加）。
// 帧尾用整个 sbuf 写 BRE3_Data.dat（8105 字节，格式与原程序一致）。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::SendFkFile()
{
	union Data
	{
		float f;
		char c[4];
	}data;
	QByteArray raw;
	int i=0,j=0;
	unsigned char sbuf[8105];
	unsigned char bcc=0;
	//原 unsigned char sbuf[8105],bcc=0;（未初始化，若数据文件不足会发出栈上的垃圾；
	//这里先清零，见文件头 bug 第 7 条。正常数据下 8105 个字节全部会被重新赋值。）
	std::memset(sbuf,0,sizeof(sbuf));
	data.f=0.0f;
	
	raw.clear();
	if(readWholeFile("weather.txt",&raw))//原 fp=fopen("weather.txt","r");
	{
		sbuf[0]=0x28;
		sbuf[1]=0x55;
		sbuf[2]=0xAA;
		sbuf[3]=0x55;
		sbuf[4]=0x21;		
		sbuf[5]=0x1F;
		sbuf[6]=0xA2;
		for(i=7;i<43;i++)
		{
			sbuf[i]=i-7;
		}
		sbuf[43]=0xBD;
		for(i=44;i<47;i++)
		{
			sbuf[i]=0xff;
		}
		sbuf[47]=zhdh;
		sbuf[48]=0x1;
		sbuf[49]=0x2d;
		sbuf[50]=0xfa;
		for(i=51;i<54;i++)
		{
			sbuf[i]=0xFF;
		}	
		//原 for(j=0;j<1500;j++) { fscanf(fp,"%f",&(data.f)); ... }
		PzScanCursor fp(raw);
		for(j=0;j<1500;j++)
		{
			fp.readFloat(&(data.f));
			sbuf[4*j+54]=data.c[0];
			sbuf[4*j+55]=data.c[1];
			sbuf[4*j+56]=data.c[2];
			sbuf[4*j+57]=data.c[3];
		}
		//原 fclose(fp);
		for(i=6054;i<6057;i++)
		{
			sbuf[i]=0xFF;
		}
	}
	else
	{
		//原 fclose(fp);（fp 为 NULL，fclose(NULL) 会崩，见文件头 bug 第 10 条）
	//	AfxMessageBox(_T("无数据文件!"));
		return; 

	}
	raw.clear();
	if(readWholeFile("v.txt",&raw))//原 fp1=fopen("v.txt","r");
	{
		PzScanCursor fp1(raw);
		for(j=0;j<400;j++)
		{
			//原第 842 行写的是 fscanf(fp,&(data.f))，用的却是第 824 行已经 fclose 掉的
			//fp（而且 fp 对应 weather.txt），属未定义行为（文件头 bug 第 6 条）。
			//按上下文只能是从刚打开的 v.txt(fp1) 读：格式串、字节偏移、循环次数全不变。
			fp1.readFloat(&(data.f));
			sbuf[4*j+6057]=data.c[0];
			sbuf[4*j+6058]=data.c[1];
			sbuf[4*j+6059]=data.c[2];
			sbuf[4*j+6060]=data.c[3];
		}	
		//原 fclose(fp1);
	}
	else
	{
		//原 fclose(fp1);（fp1 为 NULL，同样会崩）
	//	AfxMessageBox(_T("无数据文件!"));
		return; 

	}
		for(i=7657;i<7660;i++)
		{
			sbuf[i]=0xFF;
		}
		for(i=7660;i<8076;i++)
		{
			sbuf[i]=0;
		}
		for(i=8076;i<8079;i++)
		{
			sbuf[i]=0xFF;
		}
		sbuf[8079]=0x33;
		sbuf[8080]=0x33;
		sbuf[8081]=0xB3;
		sbuf[8082]=0x3E;
		for(i=8083;i<8086;i++)
		{
			sbuf[i]=0xFF;
		}
		sbuf[8086]=0x33;
		sbuf[8087]=0x33;
		sbuf[8088]=0xB3;
		sbuf[8089]=0x3E;
		for(i=8090;i<8093;i++)
		{
			sbuf[i]=0xFF;
		}
		sbuf[8093]=0xCD;
		sbuf[8094]=0xCE;
		sbuf[8095]=0x4C;
		sbuf[8096]=0x3E;
		for(i=8097;i<8100;i++)
		{
			sbuf[i]=0xFF;
		}
		sbuf[8100]=0xCD;
		sbuf[8101]=0xCE;
		sbuf[8102]=0x4C;
		sbuf[8103]=0x3E;
		for(i=4;i<8104;i++)
		{
			bcc=bcc+sbuf[i];
		}
		sbuf[8104]=bcc;
	
	  //  CanMessage.CanSendMessage(0,0,0x0a,sbuf,8105);	//发送
		YCHJ_APP_OBJ pSend;
	    memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
		pSend.CANInd=0;
		pSend.Level=0;
		pSend.Source=0;
		pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
		pSend.Aim[3]=1;
		pSend.DataLen=8105;
		memcpy(pSend.Data,sbuf,8105);
	   //原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send v.txt error!")); }
       if(PzCan::instance().send(pSend)!=true)
	   {
			emit statusMessage(QStringLiteral("send v.txt error!"));
	   }


/*	fp2=fopen("bre3cs.txt","wb");
	if(fp2!=NULL)
	{
		for(i=0;i<8105;i++)
		{
			fprintf(fp2,"%x ",sbuf[i]);
		}		
	}
	fclose(fp2);*/
	//原 CFile f; f.Open(_T("BRE3_Data.dat"),CFile::modeCreate|CFile::modeWrite);
	//          f.Write(sbuf,8105);  f.Close();
	QFile f(pzDataFile(QStringLiteral("BRE3_Data.dat")));//
	if(f.open(QIODevice::WriteOnly|QIODevice::Truncate))
	{
		f.write(reinterpret_cast<const char *>(sbuf),8105);
		f.close();
	}
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRE3惯导文件
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendGdFile(DDIN bre3in,double ddshexiang,double gddxj)
//     （原 Ddxz.cpp 第 939 行，第 939~1096 行）
// 按“每个目标的每一发”发一帧 110 字节的惯导文件；帧尾把**最后一帧**写 BRE3_GDData.dat。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::SendGdFile(DDIN bre3in,double ddshexiang,double gddxj)			///发送BRE3惯导文件
{
	union Data
	{
		float f;
		char c[4];
	}data;
	int i=0,j=0,k=0,danshu=0;
	int jishu=0,jishu1=0;//（jishu 原样保留：原程序里没有被用到）
	double b,l,hxj;
	QString str1;
	unsigned char sbuf[110];
	unsigned char bcc=0;
	//原 unsigned char sbuf[110],bcc=0;（未初始化；这里清零，见文件头 bug 第 7 条）
	std::memset(sbuf,0,sizeof(sbuf));
	data.f=0.0f;
	gddxj=gddxj+bre3slj;//惯导定向角///////2018-4-10 改*15.0/16.0 bre3slj已经是mil了

	if((pzSysConfig()->lang_flg-1==0))
	{
		str1=QString::asprintf("惯导定向角%8.1lf",gddxj);//Orientating angle	
	}
	else
	{
		str1=QString::asprintf("Orientating angle %8.1lf",gddxj);//惯导定向角
	}
//	str1.Format(_T("惯导定向角%8.1lf"),gddxj);//Orientating angle
	emit statusMessage(str1);//原 AfxMessageBox(str1);
	
	if(((ddshexiang-gddxj)>=3.0)||((ddshexiang-gddxj)<=-3.0))
	{
		if((pzSysConfig()->lang_flg-1==0))
		{
			str1=QStringLiteral("弹道解算结果与惯导定向角之差大于3密位,确定要替换弹道解算结果吗?");//Orientating angle	
		}
		else
		{
			str1=QStringLiteral("Difference of firing solution and orientating angle is greater than 3 mil,if replace the data of firing solution?");//
		}
		//原 if(IDOK == ::AfxMessageBox(str1, MB_OKCANCEL))
		if(PzMsg::confirm(nullptr, QStringLiteral("提示"), str1))
		{
			///替换
			hxj=6000.0-gddxj;
		}
		else
		{
			hxj=6000.0-ddshexiang;//hangxiangjiao 
		}
	}
	else
	{
		hxj=6000.0-gddxj;
	}
	
	for(i=0;i<bre3in.mubiaoNum ;i++)
	{
		danshu+=bre3in.danNum[i];
	}
//	fp=fopen("bre3gd.txt","wb+");
	for(i=0;i<bre3in.mubiaoNum;i++)
	{
		for(j=0;j<bre3in.danNum[i];j++)
		{
			sbuf[0]=0x29;
			sbuf[1]=danshu;
			sbuf[2]=++jishu1;
			sbuf[3]=0x55;
			sbuf[4]=0xAA;
			sbuf[5]=0x55;
			sbuf[6]=0x11;
			sbuf[7]=0x00;
			sbuf[8]=0x65;
			for(k=9;k<12;k++)
			{
				sbuf[k]=0xFF;
			}
	//		UTMtoLL(bre3in.zhendiY,bre3in.zhendiX,&b,&l);/////2017-9-25 delete
			PzCoord::XYtoBL(bre3in.zhendiX,bre3in.zhendiY,&b,&l);
			data.f=(float)(b*deg2rad);

			for(k=12;k<16;k++)
			{
				sbuf[k]=data.c[k-12];
			}
			data.f=(float)(l*deg2rad);
			for(k=16;k<20;k++)
			{
				sbuf[k]=data.c[k-16];
			}
			data.f=(float)(bre3in.zhendiH);
			for(k=20;k<24;k++)
			{
				sbuf[k]=data.c[k-20];
			}
			for(k=24;k<27;k++)
			{
				sbuf[k]=0xFF;
			}
	//		UTMtoLL(bre3in.mubiaoY[i],bre3in.mubiaoX[i],&b,&l);///////2017-9-25 delete
			PzCoord::XYtoBL(bre3in.mubiaoX[i],bre3in.mubiaoY[i],&b,&l);
			data.f=(float)(b*deg2rad);

			for(k=27;k<31;k++)
			{
				sbuf[k]=data.c[k-27];
			}
			data.f=(float)(l*deg2rad);
			for(k=31;k<35;k++)
			{
				sbuf[k]=data.c[k-31];
			}
			data.f=(float)(bre3in.mubiaoH[i]);
			for(k=35;k<39;k++)
			{
				sbuf[k]=data.c[k-35];
			}
			for(k=39;k<42;k++)
			{
				sbuf[k]=0xFF;
			}
			data.f=(float)(hxj);
			if(data.f>3000.0)
			{
				data.f=(float)(data.f-6000.0);
			}	
			data.f=(float)(data.f/6000.0*360.0*deg2rad);
			for(k=42;k<46;k++)
			{
				sbuf[k]=data.c[k-42];
			}
			for(k=46;k<109;k++)
			{
				sbuf[k]=0;	
			}
			bcc=0;
			for(k=6;k<109;k++)
			{
				bcc=bcc+sbuf[k];
			}
			sbuf[109]=bcc;
	//		CanMessage.CanSendMessage(0,0,0x0a,sbuf,110);
			YCHJ_APP_OBJ pSend;
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
			pSend.Aim[3]=1;
			pSend.DataLen=110;
			memcpy(pSend.Data,sbuf,110);
			//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send bre3_gd data error!")); }
			if(PzCan::instance().send(pSend)!=true)
			{
				emit statusMessage(QStringLiteral("send bre3_gd data error!"));
			}
			QThread::msleep(100);//原 Sleep(100);/////2016-8-6 add
		}
	}
	//原 CFile f; f.Open(_T("BRE3_GDData.dat"),CFile::modeCreate|CFile::modeWrite);
	//          f.Write(sbuf,110);  f.Close();
	//（只写了最后一发的 110 字节，原程序就是这样，见文件头 bug 第 8 条）
	QFile f(pzDataFile(QStringLiteral("BRE3_GDData.dat")));//
	if(f.open(QIODevice::WriteOnly|QIODevice::Truncate))
	{
		f.write(reinterpret_cast<const char *>(sbuf),110);
		f.close();
	}
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRE3生成惯导文件
// 日期：
//////////////////////////////////////////////////////////////////////////////
//注：获取的惯导定向角是坐标北的值，加收敛角转为真北值
// 对应原 CDdxz::MakeGdFile(DDIN bre3in,double ddshexiang,double gddxj)
//     （原 Ddxz.cpp 第 1103 行，第 1103~1172 行）
// 每个目标的每一发生成一个 gd<目标号><弹号>.txt，内容是 3 行：
//     阵地纬度(rad) 阵地经度(rad) 阵地高
//     目标纬度(rad) 目标经度(rad) 目标高
//     航向角(rad)
// 格式串 "%2.7lf %2.7lf %d\n" 与 "%2.7lf" 与原程序逐字一致（文件格式不能变）。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::MakeGdFile(DDIN bre3in,double ddshexiang,double gddxj)
{
	QString str1;
	int i=0,j=0,k=0;//（k 原样保留：原程序里本函数内没有被用到）
	int jishu=0;//（同上）
	double b,l,hxj;
	gddxj=gddxj+bre3slj;//惯导定向角///////2018-4-10 改*15.0/16.0 bre3slj已经是mil了
	if((pzSysConfig()->lang_flg-1==0))
	{
		str1=QString::asprintf("惯导定向角（真北）%4.1lf，与弹道射向的差值%4.1lf",gddxj,ddshexiang-gddxj);
	}
	else
	{
		str1=QString::asprintf("Orientating angle %4.1lf,difference of firing solution and orientating angle %4.1lf",gddxj,ddshexiang-gddxj);
	}
	emit statusMessage(str1);//原 AfxMessageBox(str1);
	if(((ddshexiang-gddxj)>=3.0)||((ddshexiang-gddxj)<=-3.0))
	{
		if((pzSysConfig()->lang_flg-1==0))
		{
			str1=QStringLiteral("弹道解算结果与惯导定向角之差大于3密位,确定要替换弹道解算结果吗?");//Orientating angle	
		}
		else
		{
			str1=QStringLiteral("Difference of firing solution and orientating angle is greater than 3 mil,if replace the data of firing solution?");//
		}
		//原 if(IDOK == ::AfxMessageBox(str1, MB_OKCANCEL))
		if(PzMsg::confirm(nullptr, QStringLiteral("提示"), str1))
		{
			///替换
			hxj=6000.0-gddxj;
		}
		else
		{
			hxj=6000.0-ddshexiang;
		}

	}
	else
	{
		hxj=6000.0-gddxj;
	}
	
	if(hxj>3000.0)
	{
		hxj=hxj-6000.0;
	}	
	hxj=hxj/6000.0*360.0*deg2rad;
	for(i=0;i<bre3in.mubiaoNum;i++)
	{
		for(j=0;j<bre3in.danNum[i];j++)
		{
			//原 str1.Format(_T("gd%d%d.txt"),i,j);  UnicodeToChar(str1, cFilename, 9);
			//（cFilename[9] 在 i/j 超过一位时会溢出，见文件头 bug 第 5 条；
			//  这里用 QByteArray，文件名内容与原程序完全一致）
			str1=QString::asprintf("gd%d%d.txt",i,j);
			const QByteArray cFilename=str1.toLocal8Bit();
			QFile fp(pzDataFile(QString::fromLocal8Bit(cFilename)));//原 fp=fopen(cFilename,"w");
			if(fp.open(QIODevice::WriteOnly|QIODevice::Truncate))
			{
/////			UTMtoLL(bre3in.zhendiY,bre3in.zhendiX,&b,&l);//////2017-9-25 delete
				PzCoord::XYtoBL(bre3in.zhendiX,bre3in.zhendiY,&b,&l);
				fp.write(QString::asprintf("%2.7lf %2.7lf %d\n",b*deg2rad,l*deg2rad,bre3in.zhendiH).toLocal8Bit());
////			UTMtoLL(bre3in.mubiaoY[i],bre3in.mubiaoX[i],&b,&l);/////2017-9-25 delete
				PzCoord::XYtoBL(bre3in.mubiaoX[i],bre3in.mubiaoY[i],&b,&l);
				fp.write(QString::asprintf("%2.7lf %2.7lf %d\n",b*deg2rad,l*deg2rad,bre3in.mubiaoH[i]).toLocal8Bit());
				fp.write(QString::asprintf("%2.7lf",hxj).toLocal8Bit());
			}
			//原 fclose(fp);
		}
	}
}

//////////////////////////////////////////////////////////////////////////////
// 名称：GetSharedData()
// 功能：自动获取数据
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::GetSharedData(int zdflagin)（原 Ddxz.cpp 第 1179 行，第 1179~1540 行）
// 按“最近一次收到的报文/口令”填 DDIN：
//   zdflagin = 0 GNSS 阵地坐标 / 1 惯导阵地坐标 / 2 指挥车下发的阵地（按编号找）
//   RMessage_num = 1 简控弹（BRC4/BRC3）口令 / 2 制导弹口令 / 3 手工输入
// 不依赖弹道库；依赖 pzdata.h 里的共享数据（原共享内存）。
// 注意：本函数**不清 ddcs**（原程序也不清），返回的就是文件级 ddcs 的当前内容。
//////////////////////////////////////////////////////////////////////////////
DDIN PzDdxz::GetSharedData(int zdflagin)
{
	int  mbflag=0,zdflag=0;
	double utmx,utmy;
	double weidu,jingdu;
//	unsigned char send[3];
	//原 char chr[5],klchr[5],danshu[3];（配 UnicodeToChar(...,8/4/3) 会溢出，见 bug 第 4 条）
	QByteArray chr,klchr,danshu;
	QString lsstr,lsstr1;
	PLAN_LS_TASK_KL370 ls;				///制导弹口令
	TARGET lstar; 
	int i=0;
	MY_POSITION lsposi;
	int tarnum;				///目标个数
	int posinum;			///阵地个数
	int kl_num;				///制导弹口令个数
	int kltarnum;			///得到口令里的目标个数
	int zmdklnum;			///子母弹口令个数
	PLAN_SHOOT_KL zmdkl;
	tarnum=pzSys()->id_num.TARGET_ID;		///目标个数
	posinum=pzSys()->id_num.MY_POSITION_ID;	///阵地个数
	
	zmdklnum=pzSys()->id_num.plan_shoot_kl_num;
	zmdkl=pzSys()->plan_shoot_kl[zmdklnum-1];//（原程序未判个数，为 0 时下标 -1，见 bug 第 2 条）
	
	kl_num=pzSys()->id_num.ls_shoot_kl_num ;	///制导弹口令个数
	ls=pzSys()->kl370[kl_num-1];					///最后一个口令（同上，bug 第 2 条）
	///if(zmdkl.taskkl.task_target[0]=='M'||zmdkl.taskkl.task_target[0]=='Y')

//	navig_result.GDNAVIGX=105626190;
//	navig_result.GDNAVIGY=38774764;
	
	if(zdflagin==0)//GNSS
	{	
		jingdu=(double)navig_result_gnss.GDNAVIGX/1000000.0;	///单位0.000001度
		weidu=(double)navig_result_gnss.GDNAVIGY/1000000.0;
		if (jingdu==0 &&weidu==0)
		{
			if((pzSysConfig()->lang_flg-1==0))
			{
				emit statusMessage(QStringLiteral("无GNSS获取的阵地数据"));
			}
			else
			{
				emit statusMessage(QStringLiteral("No position coordinate from GNSS"));
			}
			return ddcs;
		}
//		LLtoUTM1(weidu,jingdu,&utmx,&utmy); //2017-9-25 delete
		PzCoord::BLtoXY(weidu,jingdu,&utmx,&utmy);
		ddcs.zhendiX=(PZLONG)(utmx+0.5);///////2017-9-25 XY正过来了
		ddcs.zhendiY=(PZLONG)(utmy+0.5);
		ddcs.zhendiH=navig_result_gnss.GDNAVIGH;
	}
	else if(zdflagin==1)//惯导
	{
		jingdu=(double)navig_result.GDNAVIGX/1000000.0;	///单位0.000001度
		weidu=(double)navig_result.GDNAVIGY/1000000.0;
		if (jingdu==0 &&weidu==0)
		{
			if((pzSysConfig()->lang_flg-1==0))
			{
				emit statusMessage(QStringLiteral("无惯导获取的阵地数据"));
			}
			else
			{
				emit statusMessage(QStringLiteral("No position coordinate from navigation!"));
			}		
			return ddcs;
		}
///		LLtoUTM1(weidu,jingdu,&utmx,&utmy);   ///2017-9-25 delete
		PzCoord::BLtoXY(weidu,jingdu,&utmx,&utmy);
		ddcs.zhendiX=(PZLONG)(utmx+0.5);   /////2017-9-25 XY正过来了
		ddcs.zhendiY=(PZLONG)(utmy+0.5);
		ddcs.zhendiH=navig_result.GDNAVIGH;
	}
	else
	{
	}
	if(pzSys()->id_num.RMessage_num==1)//简控弹BRC4,BRC3
	{
			///sys->id_num.RMessage_num=0;
			ddcs.flag=1;
			ddcs.mubiaoNum=1;
			dm_state.danzhong=zmdkl.taskkl.bomb;			///传递弹种信息
			for(int j=0;j<tarnum;j++)		///与已有的目标进行比较，取出目标坐标
			{
				lstar=pzSys()->target[j];
				if(!strcmp(zmdkl.taskkl.task_target,lstar.TGT_Code))
				{
					mbflag=1;
					ddcs.mubiaoX[0]=lstar.xyh.x;  ////2017-9-25 XY正过来了
					ddcs.mubiaoY[0]=lstar.xyh.y;
					ddcs.mubiaoH[0]=lstar.xyh.h;
					ddcs.danNum[0] =zmdkl.taskkl.bomb_num;
				}
			}
			if(mbflag==0)
			{
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("无此目标编号对应的目标坐标!"));
				}
				else
				{
					emit statusMessage(QStringLiteral("No target  data correlate with serial number of target!"));
				}					
				ddcs.mubiaoX[0]=0;
				ddcs.mubiaoY[0]=0;
				ddcs.mubiaoH[0]=0;
			}			
			if(zdflagin==2)//指挥车
			{
				for(i=0;i<posinum;i++)
				{
					lsposi=pzSys()->position[i];
					if(zmdkl.taskkl.firepos_type==lsposi.POS_type&&zmdkl.taskkl.firepos_num==lsposi.POS_ON)
					{
						zdflag=1;
						ddcs.zhendiX=lsposi.xyh.x;////2017-9-25 XY正过来了
						ddcs.zhendiY=lsposi.xyh.y;
						ddcs.zhendiH=lsposi.xyh.h;
					}
				}
				if(zdflag==0)
				{
					if((pzSysConfig()->lang_flg-1==0))
					{
						emit statusMessage(QStringLiteral("无此阵地编号对应的阵地坐标!"));
					}
					else
					{
						emit statusMessage(QStringLiteral("No position  coordinate correlate with serial number of position!"));
					}
						
					ddcs.zhendiX=0;
					ddcs.zhendiY=0;
					ddcs.zhendiH=0;
				}
			}		
	}
	else if(pzSys()->id_num.RMessage_num==2)////制导弹/if(ls.usebomb[0].target_code[0]=='M'||ls.usebomb[0].target_code[0]=='Y')	///如果共享内存口令来源于报文
	{
			///sys->id_num.RMessage_num=0;
			kltarnum=ddcs.mubiaoNum=ls.tar_num;
			ddcs.flag=1;
			dm_state.danzhong=ls.bomb;			///传递弹种信息
			if(ls.guidemode==1)
			{
				zhdh=ls.guidemode;
			}
			else if(ls.guidemode==2)
			{
				zhdh=ls.guidemode-2;
			}
			if(kltarnum>1)
			{
				for(i=0;i<kltarnum;i++)
				{
					for(int j=0;j<tarnum;j++)		///与已有的目标进行比较，取出目标坐标
					{
						lstar=pzSys()->target[j];
						if(!strcmp(ls.usebomb[i].target_code,lstar.TGT_Code))
						{
							mbflag=1;
							ddcs.mubiaoX[i]=lstar.xyh.x;////2017-9-25 XY正过来了
							ddcs.mubiaoY[i]=lstar.xyh.y;
							ddcs.mubiaoH[i]=lstar.xyh.h;
							ddcs.danNum[i]=ls.usebomb[i].bomb_num;
							
						}
					}
				}
			}
			else 
			{
				for(int j=0;j<tarnum;j++)		///与已有的目标进行比较，取出目标坐标
				{
					lstar=pzSys()->target[j];
					if(!strcmp(ls.usebomb[i].target_code,lstar.TGT_Code))
					{
						mbflag=1;
						ddcs.mubiaoX[0]=lstar.xyh.x;////2017-9-25 XY正过来了
						ddcs.mubiaoY[0]=lstar.xyh.y;
						ddcs.mubiaoH[0]=lstar.xyh.h;
						ddcs.danNum[0]=ls.usebomb[0].bomb_num;
					}
				}
			}
			if(mbflag==0)
			{
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("无此目标编号对应的目标坐标!"));
				}
				else
				{
					emit statusMessage(QStringLiteral("No target  data correlate with serial number of target!"));
				}	
				for(int j=0;j<kltarnum;j++)		///与已有的目标进行比较，取出目标坐标
				{
						//原程序这里用的是 i（循环结束后 = kltarnum）而不是 j：
						//mubiaoX[10] 越界写，见文件头 bug 第 3 条；保持原样。
						ddcs.mubiaoX[i]=0;
						ddcs.mubiaoY[i]=0;
						ddcs.mubiaoH[i]=0;
				}
			}
			
			if(zdflagin==2)//指挥车
			{
				for(i=0;i<posinum;i++)
				{
					lsposi=pzSys()->position[i];
					if(ls.firepos_type==lsposi.POS_type&&ls.firepos_num==lsposi.POS_ON)
					{
						zdflag=1;
						ddcs.zhendiX=lsposi.xyh.x;////2017-9-25 XY正过来了
						ddcs.zhendiY=lsposi.xyh.y;
						ddcs.zhendiH=lsposi.xyh.h;
					}
				}
				if(zdflag==0)
				{
					if((pzSysConfig()->lang_flg-1==0))
					{
						emit statusMessage(QStringLiteral("无此阵地编号对应的阵地坐标!"));
					}
					else
					{
						emit statusMessage(QStringLiteral("No position  coordinate correlate with serial number of position!"));
					}	
					ddcs.zhendiX=0;
					ddcs.zhendiY=0;
					ddcs.zhendiH=0;
				}	
			}
			
			
	}
	else if(pzSys()->id_num.RMessage_num==3&&pzSys()->id_num.Wx_task_num==1)			///手工输入数据
	{
			pzSys()->id_num.Wx_task_num=0;
			///sys->id_num.RMessage_num=0;
			lsstr=PzText::targetNumberBackContent(ls.tar_num);	///返回目标个数的宽字符
			chr=lsstr.toLocal8Bit();					///转换为普通字符
			kltarnum=std::atoi(chr.constData());						///得到目标个数
			ddcs.mubiaoNum=kltarnum;					///口令里的目标个数
			ddcs.flag=1;
			dm_state.danzhong=ls.bomb+2;
			if(ls.guidemode==1)
			{
				zhdh=ls.guidemode;
			}
			else if(ls.guidemode==2)
			{
				zhdh=ls.guidemode-2;
			}
			if(kltarnum>1)
			{
				for(i=0;i<kltarnum;i++)
				{
					for(int j=0;j<tarnum;j++)		///与已有的目标进行比较，取出目标坐标
					{
						lstar=pzSys()->target[j];
						//注意：原程序把 target_code[0]（ASCII 'P'）当序号传给 TargetCodeBackContent()，
						//那张表只有 10 项、原实现没有边界检查（越界读），见文件头 bug 第 11 条。
						lsstr=PzText::targetCodeBackContent(ls.usebomb[i].target_code[0]);	///取出目标编号内容
						klchr=lsstr.toLocal8Bit();
						//原 klchr[4]=0;（QByteArray 自带结尾 0）
						if(!strcmp(klchr.constData(),lstar.TGT_Code))
						{
							mbflag=1;
							ddcs.mubiaoX[i]=lstar.xyh.x;//注：界面输入的8，7，5，指挥车来的是7，8，5////2017-9-25 XY正过来了
							ddcs.mubiaoY[i]=lstar.xyh.y;
							ddcs.mubiaoH[i]=lstar.xyh.h;
							lsstr=PzText::targetNumberBackContent(ls.usebomb[i].bomb_num);
							danshu=lsstr.toLocal8Bit();
							ddcs.danNum[i]=std::atoi(danshu.constData());
							
						}
					}
				}
			}
			else 
			{
				for(int j=0;j<tarnum;j++)		///与已有的目标进行比较，取出目标坐标
				{
					lstar=pzSys()->target[j];
					//注意：同上，target_code[0]='P' 当序号用，原程序越界读，见 bug 第 11 条。
					lsstr=PzText::targetCodeBackContent(ls.usebomb[0].target_code[0]);
					klchr=lsstr.toLocal8Bit();
					//原 klchr[4]=0;
					if(!strcmp(klchr.constData(),lstar.TGT_Code))
					{
						mbflag=1;
						ddcs.mubiaoX[0]=lstar.xyh.x;
						ddcs.mubiaoY[0]=lstar.xyh.y;
						ddcs.mubiaoH[0]=lstar.xyh.h;
						lsstr=PzText::targetNumberBackContent(ls.usebomb[0].bomb_num);
						danshu=lsstr.toLocal8Bit();
						ddcs.danNum[0]=std::atoi(danshu.constData());
					}
				}
			}
			if(mbflag==0)
			{
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("无此目标编号对应的目标坐标!"));
				}
				else
				{
					emit statusMessage(QStringLiteral("No target  data correlate with serial number of target!"));
				}	
				for(int j=0;j<kltarnum;j++)		///与已有的目标进行比较，取出目标坐标
				{
						//原程序这里用 i（= kltarnum）作下标，越界，见 bug 第 3 条；保持原样。
						ddcs.mubiaoX[i]=0;
						ddcs.mubiaoY[i]=0;
						ddcs.mubiaoH[i]=0;
				}
				
			}
			
			if(zdflagin==2)
			{
				for(i=0;i<posinum;i++)
				{
					lsposi=pzSys()->position[i];
					if(ls.firepos_type==lsposi.POS_type&&ls.firepos_num==lsposi.POS_ON)
					{
						zdflag=1;
						ddcs.zhendiX=lsposi.xyh.x;
						ddcs.zhendiY=lsposi.xyh.y;
						ddcs.zhendiH=lsposi.xyh.h;
					}
				}
				if(zdflag==0)
				{
					if((pzSysConfig()->lang_flg-1==0))
					{
						emit statusMessage(QStringLiteral("无此阵地编号对应的阵地坐标!"));
					}
					else
					{
						emit statusMessage(QStringLiteral("No position  coordinate correlate with serial number of position!"));
					}	
					ddcs.zhendiX=0;
					ddcs.zhendiY=0;
					ddcs.zhendiH=0;
				}
			}
			
	}
	else
	{
		if((pzSysConfig()->lang_flg-1==0))
		{
			emit statusMessage(QStringLiteral("无报文数据!"));
		}
		else
		{
			emit statusMessage(QStringLiteral("No message data!"));
		}
	}
	
	return(ddcs);
}	

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRC3发送数据
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendBRC3Cs(float csk1,float csk2,float csfai,float cst)
//     （原 Ddxz.cpp 第 1547 行，第 1547~1636 行）
// 4 帧，每帧 3 字节、间隔 100ms：0x24=K1(×1000)、0x25=K2(×1000)、0x26=fai(×10)、0x27=T(×10)。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::SendBRC3Cs(float csk1,float csk2,float csfai,float cst)
{
	TWOUINT    canshu;
//	unsigned char send[5];
	YCHJ_APP_OBJ pSend;
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csk1*1000.0+0.5);
	pSend.Data[0]=0x24;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送K1
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc3_K1 data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc3_K1 data error!"));
	}
	QThread::msleep(100);//原 Sleep(100);////2016-8-7add

	
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csk2*1000.0+0.5);
	pSend.Data[0]=0x25;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送K2
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc3_K2 data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc3_K2 data error!"));
	}
    QThread::msleep(100);//原 Sleep(100);////2016-8-7add
	
/*	canshu.y1=(short)(csfai*10.0+0.5);
	send[0]=0x26;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//fai*/

	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csfai*10.0+0.5);
	pSend.Data[0]=0x26;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送fai
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc3_fai data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc3_fai data error!"));
	}
    QThread::msleep(100);//原 Sleep(100);////2016-8-7add

	
/*	canshu.y1=(short)(cst*10.0+0.5);
	send[0]=0x27;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//T*/

	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(cst*10.0+0.5);
	pSend.Data[0]=0x27;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送T
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc3_T data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc3_T data error!"));
	}
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：BRC4发送数据
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::SendBRC4Cs(float csk1,float csk2,float csfai,float cst)
//     （原 Ddxz.cpp 第 1643 行，第 1643~1741 行）
// 帧内容与 SendBRC3Cs 相同，只是告警文字是 brc4_xxx，原样保留。
//////////////////////////////////////////////////////////////////////////////
void  PzDdxz::SendBRC4Cs(float csk1,float csk2,float csfai,float cst)
{
	TWOUINT    canshu;
/*	unsigned char send[5];
	canshu.y1=(short)(csk1*1000.0+0.5);
	send[0]=0x24;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//K1*/

	YCHJ_APP_OBJ pSend;
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csk1*1000.0+0.5);
	pSend.Data[0]=0x24;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送K1
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc4_K1 data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc4_K1 data error!"));
	}
    QThread::msleep(100);//原 Sleep(100);////2016-8-7add

		
/*	canshu.y1=(short)(csk2*1000.0+0.5);
	send[0]=0x25;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//K2*/

	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csk2*1000.0+0.5);
	pSend.Data[0]=0x25;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送K2
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc4_K2 data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc4_K2 data error!"));
	}
	QThread::msleep(100);//原 Sleep(100);////2016-8-7add
	
/*	canshu.y1=(short)(csfai*10.0+0.5);
	send[0]=0x26;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//fai*/
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(csfai*10.0+0.5);
	pSend.Data[0]=0x26;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送fai
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc4_fai data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc4_fai data error!"));
	}
	QThread::msleep(100);//原 Sleep(100);////2016-8-7add
	
/*	canshu.y1=(short)(cst*10.0+0.5);
	send[0]=0x27;
	send[1]=canshu.y2[0];
	send[2]=canshu.y2[1];
	CanMessage.CanSendMessage(0,0,0x0a,send,3);//T*/
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
	pSend.Aim[1]=1;//0000,0010：火控操控台  0000,1000：地面发控装置
	pSend.Aim[3]=1;
	pSend.DataLen=3;
    canshu.y1=(short)(cst*10.0+0.5);
	pSend.Data[0]=0x27;
	pSend.Data[1]=canshu.y2[0];
	pSend.Data[2]=canshu.y2[1];//发送T
	
	//原 if(YCHJ_SendString(4,0,pSend)!=1) { AfxMessageBox(_T("send brc4_T data error!")); }
	if(PzCan::instance().send(pSend)!=true)
	{
		emit statusMessage(QStringLiteral("send brc4_T data error!"));
	}
}

//////////////////////////////////////////////////////////////////////////////
// 名称：
// 功能：转化
// 日期：
//////////////////////////////////////////////////////////////////////////////
// 原 CDdxz::LLtoUTM1(...)（原 Ddxz.cpp 第 1748~1798 行）：原程序用 "//DEL" 标记整段删掉
// （2017-9-25 起改用本文件的 LLtoUTM），这里逐字保留成注释，便于核对换算公式。
//////////////////////////////////////////////////////////////////////////////
//DEL void CDdxz::LLtoUTM1(double Lat, double Long,double *UTMNorthing, double *UTMEasting)
//DEL {
//DEL 	// TODO: Add extra cleanup here
//DEL 	//converts lat/long to UTM coords.  Equations from USGS Bulletin 1532
//DEL //East Longitudes are positive, West longitudes are negative.			///东经为正，西经为负
//DEL //North latitudes are positive, South latitudes are negative			///北纬为正，南纬为负
//DEL //Lat and Long are in decimal degrees								    ///经纬度用十进制表示
//DEL         //Written by Chuck Gantz- chuck.gantz@globalstar.com
//DEL         double a = 6378137;		///椭球长半径
//DEL         double b=6356752.3;
//DEL         double eccSquared = (a*a-b*b)/(a*a); ///e2
//DEL         double k0 = 0.9996;
//DEL         double LongOrigin;
//DEL         double eccPrimeSquared;												///e12
//DEL         double N, T, C, A, M;        
//DEL //Make sure the longitude is between -180.00 .. 179.9			///确保经度是-180.0到179.9
//DEL 		double LongTemp = (Long+180)-(int)((Long+180)/360)*360-180; ///由原始的经度数据得到经度的中间数据
//DEL 		double LatRad = Lat*deg2rad;		///纬度的角度到弧度						///latitude 纬度
//DEL         double LongRad = LongTemp*deg2rad;	///经度的角度到弧度
//DEL         double LongOriginRad;				///经度中间数据1
//DEL         int    ZoneNumber;					///带号
//DEL 		ZoneNumber = (int)((LongTemp + 180)/6) + 1;		///带号
//DEL         if( Lat >= 56.0 && Lat < 64.0 && LongTemp >= 3.0 && LongTemp < 12.0 )
//DEL                 ZoneNumber = 32;		///特殊带号 // Special zones for Svalbard
//DEL                 
//DEL         if( Lat >= 72.0 && Lat < 84.0 )
//DEL         {
//DEL           if(      LongTemp >= 0.0  && LongTemp <  9.0 ) ZoneNumber = 31;
//DEL           else if( LongTemp >= 9.0  && LongTemp < 21.0 ) ZoneNumber = 33;
//DEL           else if( LongTemp >= 21.0 && LongTemp < 33.0 ) ZoneNumber = 35;
//DEL           else if( LongTemp >= 33.0 && LongTemp < 42.0 ) ZoneNumber = 37;
//DEL          }
//DEL         LongOrigin = (ZoneNumber - 1)*6 - 180 + 3;  //+3 puts origin in middle of zone	///中央经线
//DEL         LongOriginRad = LongOrigin * deg2rad;		///换到弧度
//DEL         eccPrimeSquared = (eccSquared)/(1-eccSquared);	///e12
//DEL         N = a/sqrt(1-eccSquared*sin(LatRad)*sin(LatRad));		///return(a/sqrt(1.00-e2*sin(B)*sin(B)));
//DEL         T = tan(LatRad)*tan(LatRad);
//DEL         C = eccPrimeSquared*cos(LatRad)*cos(LatRad);
//DEL         A = cos(LatRad)*(LongRad-LongOriginRad);
//DEL         M = a*((1       - eccSquared/4          - 3*eccSquared*eccSquared/64    - 5*eccSquared*eccSquared*eccSquared/256)*LatRad
//DEL                                 - (3*eccSquared/8       + 3*eccSquared*eccSquared/32    + 45*eccSquared*eccSquared*eccSquared/1024)*sin(2*LatRad)
//DEL                                                                         + (15*eccSquared*eccSquared/256 + 45*eccSquared*eccSquared*eccSquared/1024)*sin(4*LatRad)
//DEL                                                                         - (35*eccSquared*eccSquared*eccSquared/3072)*sin(6*LatRad));
//DEL 		*UTMEasting = (double)(k0*N*(A+(1-T+C)*A*A*A/6+ (5-18*T+T*T+72*C-58*eccPrimeSquared)*A*A*A*A*A/120)+ 500000.0+ZoneNumber*1000000);
//DEL 
//DEL 		*UTMNorthing = (double)(k0*(M+N*tan(LatRad)*(A*A/2+(5-T+9*C+4*C*C)*A*A*A*A/24
//DEL                                  + (61-58*T+T*T+600*C-330*eccPrimeSquared)*A*A*A*A*A*A/720)));
//DEL         if(Lat < 0)
//DEL 				*UTMNorthing += 10000000.0; //10000000 meter offset for southern hemisphere
//DEL 	//CDialog::OnCancel(); 屏蔽esc键
//DEL }

//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::slj(double B, double L)（原 Ddxz.cpp 第 1803 行，第 1803~1828 行）
// 收敛角：入参 B=纬度(度)、L=经度(度)，返回 mil（6000 制）。不依赖弹道库。
// 注意椭球参数：原程序 2016 年从 BJ54 改成 CGCS2000（e=0.006739496775479）。
//////////////////////////////////////////////////////////////////////////////
double PzDdxz::slj(double B, double L)
{
	double g,rh;//r,,x1,y1
    double l,w,bf,t,c,e,h,q,m;//,n,k1,k2,k3,k4,u,v

    rh=180.0/3.1415926;
    l=L-(int(L/6)*6+3);
    w=(l/rh);

    bf=B;

    t=std::tan(bf/rh);
    c=std::cos(bf/rh);
// 	e=0.006738525415*c*c;	// BJ54
    e=0.006739496775479*c*c; // CGCS2000

    h=t*t;
    q=1+e;
    w=w*c;
    m=w*w;

    g=(t*w*(1+m*((q+e)*q/3+m*(2-h)/15)))*rh;
  //  g=g*16.6666667;//6000mil
	g=g*PzCoord::MIL/360;//17.7777778=6400mil/360°
    return(g);//mil
}

//////////////////////////////////////////////////////////////////////////////
// 对应原 CDdxz::Ddxz()（**声明**在原 Ddxz.h 第 20 行：“对弹道进行变位变形修正计算”，
// 但原 Ddxz.cpp 全文 1828 行里**没有这个函数的定义**，也没有任何调用点——
// 见本文件头 bug 第 1 条；原程序能链接通过，只是因为它从来没被调用）。
//
// 为了保持 Ddxz.h 的 19 个方法接口完整，这里给出与“没实现”等价的空实现。
// 将来若要把“变位变形修正”真正落地，**唯一**允许的弹道库入口是
// pzddlib::callDDbegin() / pzddlib::callDDend()（见文件上方），
// 写法按：
//      DDiniOut out;
//      if (!pzddlib::callDDbegin(ddin, &out)) { emit statusMessage("弹道库未接入"); return; }
//      ...用 out 做修正...
// 不要在别处直接写 DDbegin(...) / DDend(...)。
//////////////////////////////////////////////////////////////////////////////
void PzDdxz::Ddxz()
{
	// 原程序没有实现，也没有调用点；保持空实现。
}
