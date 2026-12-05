// ============================================================================
// pztxframe.cpp —— 原 CPzAppDlgDlg「校验 / 回执 / 分包定长 / 字段翻译」函数平移
//
// 原文件：PzAppDlgDlg.cpp（VC6/MFC 工程，GBK 已转 UTF-8）
// 本文件实现 pzprotocol.h 里声明的 24 个 PzProtocol 成员（方法名改成小驼峰）：
//   jiaoYan              原 Jiao_Yan             第 7735~7756 行
//   sendHuiZhi           原 Send_HuiZhi          第 7763~7817 行
//   decideIfNeed         原 Decide_If_Need       第 7824~7863 行
//   fenDingChang         原 Fen_Ding_Chang       第 7866~7914 行
//   fenDingChang1        原 Fen_Ding_Chang1      第 7921~7975 行
//   fenFdingChang        原 Fen_Fding_Chang      第 7982~8053 行
//   fen18FdingChang      原 Fen18_Fding_Chang    第 8060~8150 行
//   fen27DingChang       原 Fen27_Ding_Chang     第 8157~8201 行
//   fen61DingChang       原 Fen61_Ding_Chang     第 8204~8248 行
//   fen62FdingChang      原 Fen62_Fding_Chang    第 8255~8288 行
//   zihanshu1..3         原 zihanshu1..3          第 8294~8395 行
//   sendPeiZhi           原 sendpeizhi           第 8402~8458 行
//   sendZuwang           原 Send_Zuwang          第 8465~8517 行
//   shezhi               原 Shezhi               第 8524~8528 行
//   qixiang              原 qixiang              第 8535~8589 行
//   dealWithZhenDi       原 DealWithZhenDi       第 9182~9208 行
//   dealWithMBXZ         原 DealWithMBXZ         第 9215~9279 行
//   dealWithTime         原 DealWithTime         第 9286~9420 行
//   dealWithBW2          原 DealWithBW2          第 9427~9491 行
//   dealWithBianHao      原 DealWithBianHao      第 9498~9521 行
//   dealWithZYFS         原 DealWithZYFS         第 9528~9548 行
//   dealWithWCQK         原 DealWithWCQK         第 9555~9588 行
//
// 迁移约定见 pzprotocol.h 顶部。本文件只做“平台替换”，协议逻辑逐行照抄：
//   分支顺序、字节偏移、循环边界、magic 值、注释全部保留；不优化、不合并分支。
//
// 本文件用到的替换点（逐条说明见交付说明）：
//   1) CString → QString；CString::Format → QString::asprintf，宽度/精度原样不动。
//      ⚠ 实测（Qt 5.12.12/mingw）：QString::asprintf 的 %s 按 UTF-8 解释，
//        传 toLocal8Bit() 的 GBK 字节会变成 U+FFFD，所以 %s 参数一律用 toUtf8()。
//        toLocal8Bit() 只用在“按字节写文件”（qixiang），那里内容全是 ASCII，两种编码一样。
//   2) fopen/fscanf/fprintf → QFile + pzDataFile()（pzpaths.h）。文件格式、字段宽度、
//      进制（%x）、换行符与原程序完全一致：Addr.add 仍是 "营-连-炮[-方式]" 十六进制文本，
//      met0.dat 仍是原来那份纯文本格式（"wb" 二进制方式，"\n" 不转 CRLF）。
//   3) sysconfig-> → pzSysConfig()->、sys-> → pzSys()->、usedata-> → pzUseData()->（pzdata.h）。
//      原 PzAppDlg.h 的 #define mil 6000.0 → PzCoord::MIL（pzutil.h）。
//   4) ::FindWindow("StatusDlg") + ::SendMessage(WM_STATUS) → emit statusMessage()。
//   5) MessageBox/AfxMessageBox → emit statusMessage()。
//   6) Sleep(50) → QThread::msleep(50)（同样阻塞当前线程 50ms，时序不变）。
//   7) SendCData(...) → sendCData(...)（原样调用 pzresend.cpp 里的实现，本文件不重复实现）。
//   8) lang[n].MenuUnit[i][langID] → LanguageManager::instance().entry(
//                                          LanguageManager::sectionName(n), i)（language.h）。
//   9) 原类成员 combuf/ReceBuf/tempbuf/att 已按工程约定放进 PzProtocol
//      （pzprotocol.h 第 128~142 行），这里直接用成员名，不再另定义全局量。
//  10) 原函数里的 CWnd*/HWND 局部变量只为 FindWindow 服务，Qt 版删掉（见各函数注释）。
//  11) 原 VC6 允许 for(int ddd=...) 的循环变量在循环外继续使用（MS 扩展），
//      标准 C++ 不行；fen18FdingChang 里把 ddd 提到循环外（循环边界不变）。
//  12) 原程序在 fopen 失败时 yingdw/liandw/paodw/fangshi 是未初始化值（未定义行为），
//      这里声明时置 0；文件存在时（本工程 data 目录一直有 Addr.add）行为完全一致。
// ============================================================================

#include "pzprotocol.h"

#include "language.h"
#include "pzdata.h"
#include "pzpaths.h"
#include "pzutil.h"

#include <QFile>
#include <QStringList>
#include <QThread>

#include <cstring>
#include <ctime>

namespace {

// 原 StdAfx.h 第 161~165 行的 2 字节小端联合体（DealWithTime / DealWithBW2 用）。
// 字段名、类型与原工程一致（y1 是有符号 short int）。
union TWOINT   //2字节的整数
{
    short int     y1;
    unsigned char y2[2];
};

} // namespace

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Jiao_Yan（PzAppDlgDlg.cpp 第 7735~7756 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：校验
//日期：
/////////////////////////////////////////////////////////////////////////////
char PzProtocol::jiaoYan(unsigned char jishu)
{
	unsigned char bcc,bcc1;
	int i,j;
	char flag;
	bcc=combuf[jishu][2];
	i=(combuf[jishu][2]|(combuf[jishu][3]<<8));
	for(j=0;j<i-2;j++)
	{
		bcc+=combuf[jishu][j+3];//校验
	}
	bcc1=~bcc+1;//校验
	if(bcc1==combuf[jishu][i+1])//校验
	{
		flag=1;
	}
	else
	{
		flag=0;//
	}
	return flag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Send_HuiZhi（PzAppDlgDlg.cpp 第 7763~7817 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：发送回执
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::sendHuiZhi(unsigned char bwnum,int address,char jiaoyan)
{
	unsigned char i,bcc;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	unsigned char buf[10];
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);
		// %x = 十六进制；原程序把 int 写进 unsigned char（VC6 下越界 3 字节），这里按字节截断。
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}	
	buf[0]=0xEB;
	buf[1]=0x90;
	buf[2]=0x08;//固定长度
	buf[3]=0x00;
	if(address==2)//连
	{
		buf[4]=liandw<<4;
	}
	else if(address==1)//营
	{
		buf[4]=0x00;
	}
	buf[5]=liandw<<4|paodw;
	buf[6]=0x29;//命令码
	buf[7]=bwnum;
	if(jiaoyan==1)
	{
		buf[8]=0x00;
	}
	else if(jiaoyan==0)
	{
		buf[8]=0x01;
	}	
	bcc=0;
	for(i=2;i<9;i++)//校验和
	{
		bcc=bcc+buf[i];
	}
	buf[9]=~bcc+1;
	sendCData((char *) buf,10);//原 SendCData((char *) buf,10);
	QThread::msleep(50);//原 Sleep(50);
	QString mess;
	if((pzSysConfig()->lang_flg-1==0))
	{
		mess=QStringLiteral("发送回执完毕!");
	}
	else
	{
		mess=QStringLiteral("Send Receipt finish!");	
	}
	// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
	// 原：if(hWnd!=NULL)//窗口已经创建
	// 原：	::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0);
	emit statusMessage(mess);
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Decide_If_Need（PzAppDlgDlg.cpp 第 7824~7863 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::decideIfNeed()
{
	int flag=TRUE;
	int zushu=0;
	unsigned char bwh;
	zushu=ReceBuf[7];
	bwh=ReceBuf[6];
	bwh=(bwh/16)*10+bwh%16;
	switch(bwh)
	{
		case 10:
			flag=fenDingChang1(12,13,14);//
			break;
		case 11:
			flag=fenDingChang1(1,12,3);//
			break;
		case 16:
			flag=fenDingChang(1,40,3);//
			break;
		case 17:
			flag=fenFdingChang(1,55,3,zushu*55);//
			break;
		case 18:
			flag=fen18FdingChang();//
			break;
		case 27:
			flag=fen27DingChang(0,61,1);
			break;
		case 61:
			flag=fen61DingChang();//
			break;
		case 62:
			flag=fen62FdingChang();//
			break;
		default:
			flag=TRUE;
			break;
	}
   	return flag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen_Ding_Chang（PzAppDlgDlg.cpp 第 7866~7914 行）
// ---------------------------------------------------------------------------
//分检定长报文
int PzProtocol::fenDingChang(int lian,int len,int begin)//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
	int i=0;
	int j=0;
	char succflag=FALSE;
	int changelen=6;//
	unsigned char a=0;
	unsigned char tempbuf[MAXBUF]={0};//
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;//  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}	
	memcpy(tempbuf,ReceBuf,MAXBUF);
	while(changelen<MAXBUF-1)
	{
		if(succflag==TRUE)
		{
			ReceBuf[3]=0x00;
			ReceBuf[7]=a;
			if(a*len+8>MAXBUF)
			{
				emit statusMessage(QStringLiteral("数组溢出!"));//原 MessageBox(_T("数组溢出!"));//
				return 0;
			}
			for(i=0;i<a*len+1;i++)
			{
				ReceBuf[i+8]=tempbuf[j+i-lian];//
			}
			ReceBuf[2]=i+6;
			break;
		}
		else if((liandw==(ReceBuf[changelen+begin]>>4))&&(paodw==(ReceBuf[changelen+begin]&0x0f)))
		{
			j=changelen+begin;
			succflag=TRUE;
			a++;
			changelen+=len;//
		}
		else
		{
			changelen+=len;//
		}
	}
	return succflag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen_Ding_Chang1（PzAppDlgDlg.cpp 第 7921~7975 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::fenDingChang1(int lian,int len,int begin)//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
	int i=0;
	int j=0;
	int k=0;
	char succflag=FALSE;
	int changelen=6;
	unsigned char a=0;
	unsigned char tempbuf[MAXBUF]={0};
	unsigned char zushu;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	memcpy(tempbuf,ReceBuf,MAXBUF);
	zushu=ReceBuf[7];
	for(k=0;k<zushu;k++)
	{
		if((liandw==(ReceBuf[changelen+begin]>>4))&&(paodw==(ReceBuf[changelen+begin]&0x0f)))//
		{
			if(a==0)
			{
				j=changelen+begin;//
			}
			succflag=TRUE;
			a++;
			changelen+=len;//
		}
		if(succflag==TRUE)
		{
//			ReceBuf[2]=0x18;
			ReceBuf[3]=0x00;
			ReceBuf[7]=a;
			if(a*len+8>MAXBUF)
			{
				emit statusMessage(QStringLiteral("数组溢出!"));//原 MessageBox(_T("数组溢出!"));//
				return 0;
			}
			for(i=0;i<a*len+1;i++)
			{
				ReceBuf[i+8]=tempbuf[j+i-lian];//
			}	
		}
		else
		{
			changelen+=len;
		}
	}
	ReceBuf[2]=i+6;
	return succflag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen_Fding_Chang（PzAppDlgDlg.cpp 第 7982~8053 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::fenFdingChang(int lian,int len,int begin,int xxx)//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
int i=0;
int j=0;
	int k,l,n;
	int m=0;
	char succflag=FALSE;
	char biaoshi=0;
	int changelen=6;
	unsigned char a=0;
	unsigned char tempbuf[MAXBUF]={0};
	unsigned char zushu;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	memcpy(tempbuf,ReceBuf,MAXBUF);//
	zushu=ReceBuf[7];//
	for(n=0;n<zushu;n++)
	{
		if((liandw==(ReceBuf[changelen+begin]>>4))&&(paodw==(ReceBuf[changelen+begin]&0x0f)))//
		{
			j=changelen+begin;
			succflag=TRUE;
			a++;
			changelen+=len;
		}
		if(succflag==TRUE)
		{
			for(i=0;i<a*len;i++)//
			{
				ReceBuf[i+8]=tempbuf[j+i-lian];//
			}
			l=i+8;
			while(m<5)
			{
				m++;
				if(((tempbuf[xxx+8]>>4))==liandw&&((tempbuf[xxx+8]&0x0f))==0)//
				{//
					biaoshi=1;
					for(k=0;k<61;k++)
					{
						ReceBuf[l+k]=tempbuf[xxx+8+k];//
					}
					break;
				}
				else
				{
					xxx+=61;//
				}
			}		
			break;
		}
		else
		{
			changelen+=len;//
		}
	}
	if(biaoshi==0)
	{
		for(i=0;i<200;i++)
		{
			ReceBuf[i+l]=0x00;//
		}	
	}
	ReceBuf[2]=l+k-1;//
	return succflag;//
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen18_Fding_Chang（PzAppDlgDlg.cpp 第 8060~8150 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::fen18FdingChang()//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
	int i,m,n,xinzeng,z,kkk,k;
	char zushu,zhuanyi,fanye;
	char succflag=FALSE;
	char fanhui=FALSE;
	unsigned char a[7]={0};
	unsigned char tempbuf[MAXBUF]={0};
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	i=m=n=xinzeng=kkk=0;
	zhuanyi=0;
	fanye=0;
	z=3;
	zushu=ReceBuf[7];
	memcpy(tempbuf,ReceBuf,MAXBUF);
	for(n=0;n<zushu;n++)
	{
		a[z++]=tempbuf[55+kkk];//zuozhandanweizushu
		if((fanye==0)||(fanye==1))
		{
			for(int kk=0;kk<47;kk++)
			ReceBuf[8+kk+fanye*118]=tempbuf[8+kk+fanye*(353+9*a[3])];
		}
		else if(fanye==2)
		{
			for(int kk=0;kk<47;kk++)
			ReceBuf[8+kk+fanye*118]=tempbuf[8+kk+(353+9*a[3])+(353+9*a[4])];
		}
		// 原：for(int ddd=0;ddd<a[z-1];ddd++)  —— VC6 允许循环变量 ddd 在循环外继续用
		// （第 8108 行），标准 C++ 不允许，这里把 ddd 提到循环外，循环边界不变。
		int ddd;
		for(ddd=0;ddd<a[z-1];ddd++)
		{
			if(((liandw==(tempbuf[56+kkk+9*ddd]>>4))&&(paodw==(tempbuf[56+kkk+9*ddd]&0x0f)))||((liandw==(tempbuf[56+kkk+9*ddd]>>4))&&(0==(tempbuf[56+kkk+9*ddd]&0x0f))))
			{		
				succflag=TRUE;
				break;			
			}
		}
		if(succflag==TRUE)//zuozhandanweiyoubenpaohuozhebenpaoshangji
		{
			ReceBuf[55+118*(z-4)]=0x01;
			for(i=0;i<9;i++)
			{
				ReceBuf[i+56+118*(z-4)]=tempbuf[56+kkk+9*ddd+i];
			}
		}
		else//wubenpaorenwu
		{
			for(int ii=0;ii<10;ii++)
				ReceBuf[55+118*fanye+ii]=0x00;			
		}
		if((fanye==0)||(fanye==1))
			xinzeng=56+9*a[3]+(z-4)*(353+9*a[4]);
		else if(fanye==2)
			xinzeng=56+9*a[3]+(353+9*a[4])+(353+9*a[5]);
		while(m<5)
		{
			m++;
			if(((tempbuf[xinzeng]>>4))==liandw&&((tempbuf[xinzeng]&0x0f))==0)
			{
				zhuanyi=1;
				for(k=0;k<61;k++)
				{
					ReceBuf[(fanye)*118+65+k]=tempbuf[xinzeng+k];
				}
				break;
			}
			else
			{
				xinzeng+=61;
			}
		}
		fanye++;
		if(zhuanyi==0)
		{
			for(int ii=0;ii<61;ii++)
			ReceBuf[65+118*(fanye-1)+ii]=0x00;
		}
		zhuanyi=0;
		succflag=FALSE;
		fanhui=TRUE;
		m=0;
		kkk+=9*a[z-1]+353;
	}	
	return fanhui;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen27_Ding_Chang（PzAppDlgDlg.cpp 第 8157~8201 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::fen27DingChang(int lian,int len,int begin)//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
	int i=0;
	int j=0;
	int k;
	char succflag=FALSE;
	int changelen=6;
	unsigned char a=0;
	unsigned char tempbuf[MAXBUF]={0};
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	memcpy(tempbuf,ReceBuf,MAXBUF);
	for(k=0;k<5;k++)
	{
		if((liandw==(ReceBuf[changelen+begin]>>4))&&(0==(ReceBuf[changelen+begin]&0x0f)))//
		{
			j=changelen+begin;
			succflag=TRUE;
			a++;
			changelen+=len;
		}
		else if(succflag==TRUE)
		{	
			ReceBuf[3]=0x00;
		 //	ReceBuf[7]=a;
			for(i=0;i<a*len+1;i++)
			{
				ReceBuf[i+7]=tempbuf[j+i-lian];
			}
			ReceBuf[2]=i+5;//
			break;
		}
		else
		{
			changelen+=len;//
		}
	}
	return succflag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen61_Ding_Chang（PzAppDlgDlg.cpp 第 8204~8248 行）
// ---------------------------------------------------------------------------
//分检61号报文
int PzProtocol::fen61DingChang()//解析61号报文 
{
	int i=0;
	int j=0;
	char succflag=FALSE;
	int changelen=6;
	unsigned char a=0;//目标个数 
	unsigned char tempbuf[MAXBUF]={0};
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	memcpy(tempbuf,ReceBuf,MAXBUF);//
	while(changelen<MAXBUF-1)
	{
		if(succflag==TRUE)
		{
			ReceBuf[3]=0x00;//
			ReceBuf[10]=1;
			for(i=0;i<a*5+12;i++)
			{//
				ReceBuf[i+11]=tempbuf[j+i];//
			}
			ReceBuf[2]=i+9;
			break;
		}
		else if((liandw==(ReceBuf[changelen+5]>>4))&&(paodw==(ReceBuf[changelen+5]&0x0f)))//
		{
			j=changelen+5;
			succflag=TRUE;
			a=ReceBuf[changelen+8];//
			changelen+=12;
		}
		else
		{      
			a=ReceBuf[changelen+8];
			changelen=changelen+13+5*a;
		}
	}
	return succflag;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Fen62_Fding_Chang（PzAppDlgDlg.cpp 第 8255~8288 行）
// 注意：原函数用的是“类成员 tempbuf/att”（函数内没有再声明局部 tempbuf），
//       这里同样用 PzProtocol 的成员 tempbuf/att，zihanshu1..3 也读写这两个成员。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::fen62FdingChang()//lian组数与作战单位编号之间的字节数;len不算组数的循环体长度;begin组数到作战单位编码闭区间,一般情况下lian+2=begin
{
	int i,zushu,k,m,n;
	unsigned int  pointer=8;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	att=8;
	m=n=0;
	zushu=ReceBuf[7];
	memcpy(tempbuf,ReceBuf,MAXBUF);//
	memset(ReceBuf,0,2400);
	memcpy(ReceBuf,tempbuf,8);//
	for(i=0;i<zushu;i++)
	{
		for(n=0;n<47;n++)
		{
			ReceBuf[att++]=tempbuf[pointer++];
		}
		k=zihanshu1(pointer);//a是Recebuf的当前位置
	  	pointer=k;
		m=zihanshu3(pointer);//
		 pointer=m;
	}
	ReceBuf[2]=(att&0x00ff);//
	ReceBuf[3]=((att&0xff00)>>8);//
	memset(tempbuf,0,2400);//
	return 1;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::zihanshu1（PzAppDlgDlg.cpp 第 8294~8326 行）
// 用成员 tempbuf/att（与 Fen62_Fding_Chang 共享），不能用局部同名数组，否则行为与原程序不同。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::zihanshu1(int pt)
{
	int i,j,k;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	j=tempbuf[pt++];
	for(i=0;i<j;i++)
	{
		if(((liandw==(tempbuf[pt]>>4))&&(paodw==(tempbuf[pt]&0x0f)))||((liandw==(tempbuf[pt]>>4))&&(0==(tempbuf[pt]&0x0f))))
		{
			ReceBuf[att++]=0x01;//
			ReceBuf[att++]=tempbuf[pt];//
			pt++;
			ReceBuf[att++]=tempbuf[pt++];//
			ReceBuf[att++]=tempbuf[pt++];//
			k=zihanshu2(pt);
			pt=k;
			ReceBuf[att++]=tempbuf[pt++];//
			ReceBuf[att++]=tempbuf[pt++];//
		}
		else
		{
			pt+=6+5*tempbuf[pt+3];//
		}
	}
	return pt;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::zihanshu2（PzAppDlgDlg.cpp 第 8333~8355 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::zihanshu2(int pt)
{
	int i,j,k;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	i=tempbuf[pt++];
	ReceBuf[att++]=i;
	for(j=0;j<i;j++)
	{
		for(k=0;k<4;k++)
		{
			ReceBuf[att++]=tempbuf[pt++];//mubiaobioahao
		}
		ReceBuf[att++]=tempbuf[pt++];//danshu
	}
	return pt;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::zihanshu3（PzAppDlgDlg.cpp 第 8362~8395 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::zihanshu3(int pt)
{
	int i,j,flag;
	unsigned char yingdw=0,liandw=0,paodw=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		fp.close();//原 fclose(fp);//
	}
	flag=0;
	for(j=0;j<5;j++)
	{
		if(((tempbuf[pt]>>4))==liandw&&((tempbuf[pt]&0x0f))==0)
		{
			flag=1;
			for(i=0;i<61;i++)
			{
				ReceBuf[att++]=tempbuf[pt++];//
			}
		}
		else
			pt+=61;
	}
	if(flag==0)
	{
		for(i=0;i<61;i++)//
		{
			ReceBuf[att++]=0x00;//
		}
	}
	return pt;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::sendpeizhi（PzAppDlgDlg.cpp 第 8402~8458 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：发送数据
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::sendPeiZhi(int select)
{
	int jj;
	unsigned int  bccc;
	unsigned char bccc1,bu[13];
	unsigned char yingdw=0,liandw=0,paodw=0,fangshi=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x-%x",&yingdw,&liandw,&paodw,&fangshi);
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		if(addr.size()>3)fangshi=(unsigned char)addr.at(3).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	bu[0]=0xeb;//
	bu[1]=0x90;//
	bu[3]=0x00;//
	bu[4]=0xe2;//
	bu[5]=0xe0;//
	bu[6]=0xb0;
	if(select==1)//
	{
		bu[2]=0x09;
		bu[7]=0x01;
		bu[8]=liandw<<4|paodw;//
		bu[9]=0xd1;
	}
	else if(select==2)
	{
		bu[2]=0x0b;
		bu[7]=0x03;
		bu[8]=0x01;
		bu[9]=liandw<<4;
		bu[10]=0xd1;
		bu[11]=fangshi;
	}
	bccc=bu[2];
	for(jj=0;jj<bu[2]-2;jj++)
	{
		bccc+=bu[jj+3];
	}
	bccc1=(unsigned char)~bccc+1;
	if(select==1)
		bu[10]=bccc1;
	else
		bu[12]=bccc1;
	if(select==1)
	{
		sendCData((char *) bu,11);//原 SendCData((char *) bu,11);//
	}
//		myserial.WriteToPort((char *)bu,11);//发送数据到串口
	else if(select==2)
	{
		sendCData((char *) bu,13);//原 SendCData((char *) bu,13);//
	}
//		myserial.WriteToPort((char *)bu,13);//发送数据到串口
	QThread::msleep(50);//原 Sleep(50);
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Send_Zuwang（PzAppDlgDlg.cpp 第 8465~8517 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：发送数据
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::sendZuwang(unsigned char jishu,int address)
{
int i;
unsigned char bcc;
unsigned char buf[18];
struct tm *newtime;
time_t  long_time;
	
unsigned char yingdw=0,liandw=0,paodw=0,fangshi=0;//（原声明未初始化，见本文件头 12）
	// 原：FILE *fp;  fp=fopen("Addr.add","r");
	QFile fp(pzDataFile(QStringLiteral("Addr.add")));
	if(fp.open(QIODevice::ReadOnly|QIODevice::Text))//原 if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x-%x",&yingdw,&liandw,&paodw,&fangshi);//
		QStringList addr=QString::fromLocal8Bit(fp.readAll()).trimmed().split(QLatin1Char('-'));
		if(addr.size()>0)yingdw=(unsigned char)addr.at(0).toUInt(NULL,16);
		if(addr.size()>1)liandw=(unsigned char)addr.at(1).toUInt(NULL,16);
		if(addr.size()>2)paodw=(unsigned char)addr.at(2).toUInt(NULL,16);
		if(addr.size()>3)fangshi=(unsigned char)addr.at(3).toUInt(NULL,16);
		fp.close();//原 fclose(fp);
	}
	buf[0]=0xEB;
	buf[1]=0x90;
	buf[2]=0x10;//固定长度
	buf[3]=0x00;
	if(address==2)//连
	{
		buf[4]=liandw<<4;
	}
	else if(address==1)//营
	{
		buf[4]=0x00;
	}
	buf[5]=liandw<<4|paodw;
	buf[6]=0x46;
	buf[7]=0x01;
	buf[8]=0x01;
	buf[9]=0x06;
	buf[10]=0x00;
	buf[11]=0x01;
	buf[12]=buf[5];
	buf[13]=jishu;
	time(&long_time);
	newtime=localtime(&long_time);
	buf[14]=newtime->tm_hour;//时
	buf[15]=newtime->tm_min;//分
	buf[16]=newtime->tm_sec;//秒
	bcc=0;
	for(i=2;i<17;i++)//校验和
	{
		bcc=bcc+buf[i];
	}
	buf[17]=~bcc+1;
	sendCData((char *) buf,18);//原 SendCData((char *) buf,18);
//		myserial.WriteToPort((char *)buf,18);//发送数据到串口
	QThread::msleep(50);//原 Sleep(50);
//	MessageBox(_T("上报组网信息完毕!"));
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::Shezhi（PzAppDlgDlg.cpp 第 8524~8528 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：设置
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::shezhi()
{
	sendPeiZhi(1);//设置
	sendPeiZhi(2);//设置
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::qixiang（PzAppDlgDlg.cpp 第 8535~8589 行）
// met0.dat 的格式与原程序完全一致：每行的字段宽度/精度/编号（%d/%5d/%5.1f/%4.1f/%5u/%ld）
// 都照抄；原文件 "wb" 是二进制写，QFile 不加 QIODevice::Text 同样是二进制（"\n" 不转 CRLF）。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：气象
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::qixiang()
{
	long gaod,gaod1,l,l1,l4,l5;//
	int  i,k,kkk;
	// 原：FILE *fp;  fp=fopen("met0.dat","wb");//
	QFile fp(pzDataFile(QStringLiteral("met0.dat")));
	fp.open(QIODevice::WriteOnly|QIODevice::Truncate);//原 "wb"：只写+截断，二进制方式
		i=6666;
		fp.write(QString::asprintf("%d\n",i).toLocal8Bit());//原 fprintf(fp,"%d\n",i);
		fp.write(QString::asprintf(" %d%d\n",ReceBuf[7],ReceBuf[8]).toLocal8Bit());//原 fprintf(fp," %d%d\n",ReceBuf[7],ReceBuf[8]);//
		fp.write(QString::asprintf("%5d\n",ReceBuf[9]+ReceBuf[10]*0x100).toLocal8Bit());//原 fprintf(fp,"%5d\n",ReceBuf[9]+ReceBuf[10]*0x100);//
		i=11;
		for(k=1;k<4;k++)//
		{	
		 	i++;	///跳过低空层数字节																		
			l1=(unsigned)ReceBuf[i++];
			l=(unsigned)ReceBuf[i++]*0x100+l1;//
			l=(unsigned)ReceBuf[i++]*0x10000+l;//
			l=(unsigned)ReceBuf[i++]*0x1000000+l;	//		
			l1=(unsigned)ReceBuf[i++];//
			l4=(unsigned)ReceBuf[i++]*0x100+l1;	//			
			l1=(unsigned)ReceBuf[i++];
			l5=(unsigned)ReceBuf[i++]*0x100+l1;//
			fp.write(QString::asprintf("%5.1f     ",l5*0.1).toLocal8Bit());//原 fprintf(fp,"%5.1f     ",l5*0.1);
			fp.write(QString::asprintf("%4.1f ",l*0.1).toLocal8Bit());			///风向	
			fp.write(QString::asprintf("%4.1f\n",l4*0.1).toLocal8Bit());		///风速		
		 }
		 kkk=ReceBuf[i++];
		 for(k=0;k<kkk;k++)      ////924
		 {	
		 	gaod1=(unsigned)ReceBuf[i++];
		 	gaod1+=((unsigned)ReceBuf[i++])*0x100;//
		 	gaod1*=100;
		 	if(k<31)gaod=k*100;
		 	else if(k<61)gaod=(k-20)*300;//
		 	else gaod=(unsigned)(k-40)*600;//
		 	// 原 fprintf(fp,"%5u    ",gaod);（原程序把 long 传给 %u，这里显式按 32 位无符号处理，
		 	// 输出宽度/数值不变；见交付说明）
		 	fp.write(QString::asprintf("%5u    ",(unsigned)gaod).toLocal8Bit());//
			l1=(unsigned)ReceBuf[i++];
			l4=(unsigned)ReceBuf[i++]*0x100+l1;//
		 	l1=(unsigned)ReceBuf[i++];
			l=(unsigned)ReceBuf[i++]*0x100+l1;//
			l=(unsigned)ReceBuf[i++]*0x10000+l;//
			l=(unsigned)ReceBuf[i++]*0x1000000+l;//
			fp.write(QString::asprintf("%4.1f ",l*0.1).toLocal8Bit());//原 fprintf(fp,"%4.1f ",l*0.1);
			fp.write(QString::asprintf("%4.1f ",l4*0.1).toLocal8Bit());//原 fprintf(fp,"%4.1f ",l4*0.1);
			l1=(unsigned)ReceBuf[i++];
			l=(unsigned)ReceBuf[i++]*0x100+l1;//
			fp.write(QString::asprintf("%4.1f ",l*0.1).toLocal8Bit());//原 fprintf(fp,"%4.1f ",l*0.1);
			l1=(unsigned)ReceBuf[i++];//
			l=(unsigned)ReceBuf[i++]*0x100+l1;//
			l=(unsigned)ReceBuf[i++]*0x10000+l;//
			l=(unsigned)ReceBuf[i++]*0x1000000+l;//
			fp.write(QString::asprintf("%ld\n",l*10).toLocal8Bit());//原 fprintf(fp,"%ld\n",l*10);//
		 }
		 fp.close();//原 fclose(fp);
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithZhenDi（PzAppDlgDlg.cpp 第 9182~9208 行）
// 原 lang[10].MenuUnit[n][langID] → LanguageManager 的当前语言词条（langID 与原
// sysconfig->lang_flg-1 同值，保留参数只为与 pzprotocol.h 的原型一致）。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理阵地类型
//日期：
/////////////////////////////////////////////////////////////////////////////
QString PzProtocol::dealWithZhenDi(unsigned char buf,const QString &str,int langID)//阵地类型
{
	(void)langID;//原 lang[..][langID]：语言由 LanguageManager 统一维护，参数保留只为签名一致
	QString temp;
	if(buf==0)//发射阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),7).toUtf8().constData());//原 lang[10].MenuUnit[7][langID]
	}
	else if(buf==1)//技术阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),8).toUtf8().constData());//原 lang[10].MenuUnit[8][langID]
	}
	else if(buf==2)//机动阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),9).toUtf8().constData());//原 lang[10].MenuUnit[9][langID]
	}
	else if(buf==3)//其他
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),10).toUtf8().constData());//原 lang[10].MenuUnit[10][langID]
	}
	else
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),"error");
	}

	return temp;

}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithMBXZ（PzAppDlgDlg.cpp 第 9215~9279 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理目标性质
//日期：
/////////////////////////////////////////////////////////////////////////////
QString PzProtocol::dealWithMBXZ(unsigned char buf,const QString &str,int langID)//目标性质
{
	(void)langID;//原 lang[..][langID]：语言由 LanguageManager 统一维护，参数保留只为签名一致
	QString temp;
	if(buf==0)//炮兵阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),3).toUtf8().constData());//原 lang[9].MenuUnit[3][langID]
	}
	else if(buf==1)//导弹阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),4).toUtf8().constData());//原 lang[9].MenuUnit[4][langID]
	}
	else if(buf==2)//集结及地域行军
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),5).toUtf8().constData());//原 lang[9].MenuUnit[5][langID]
	}
	else if(buf==3)//集群装甲目标
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),6).toUtf8().constData());//原 lang[9].MenuUnit[6][langID]
	}
	else if(buf==4)//指挥机构
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),7).toUtf8().constData());//原 lang[9].MenuUnit[7][langID]
	}
	else if(buf==5)//通信枢纽
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),8).toUtf8().constData());//原 lang[9].MenuUnit[8][langID]
	}
	else if(buf==6)//军用机场
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),9).toUtf8().constData());//原 lang[9].MenuUnit[9][langID]
	}
	else if(buf==7)//防空兵阵地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),10).toUtf8().constData());//原 lang[9].MenuUnit[10][langID]
	}
	else if(buf==8)//后勤保障基地
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),11).toUtf8().constData());//原 lang[9].MenuUnit[11][langID]
	}
	else if(buf==9)//交通枢纽
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),12).toUtf8().constData());//原 lang[9].MenuUnit[12][langID]
	}
	else if(buf==10)//电信中心
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),13).toUtf8().constData());//原 lang[9].MenuUnit[13][langID]
	}
	else if(buf==11)//发电厂和电力设施
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),14).toUtf8().constData());//原 lang[9].MenuUnit[14][langID]
	}
	else if(buf==12)//石油化工厂
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),15).toUtf8().constData());//原 lang[9].MenuUnit[15][langID]
	}
	else if(buf==13)//其它
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(9),16).toUtf8().constData());//原 lang[9].MenuUnit[16][langID]
	}
	else
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),"error");
	}
	return temp;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithTime（PzAppDlgDlg.cpp 第 9286~9420 行）
// 原函数的 CWnd*/HWND 局部变量只用于 FindWindow+SendMessage，Qt 版删掉，
// 提示直接 emit statusMessage（与 pzprotocol.h 的约定一致）。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理延时
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::dealWithTime(const QString &str,unsigned char *buf,int flag)//flag---是否有延时
{
	union TWOINT  year;
	year.y2[0]=buf[0];
	year.y2[1]=buf[1];
	if(year.y1<2000 || year.y1>2099)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("年份超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Year is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if(buf[2]<1 || buf[2]>12)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("月份超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Month is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if(buf[3]<1 || buf[3]>31)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("日超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Day is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if(buf[4]<0 || buf[4]>23)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("时超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Hour is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if(buf[5]<0 || buf[5]>59)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("分超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Minute is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if(buf[6]<0 || buf[6]>59)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("秒超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Second is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	if((buf[7]<0 || buf[7]>99) && flag==1)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("延迟时间超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Delay time is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}		
	return 0;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithBW2（PzAppDlgDlg.cpp 第 9427~9491 行）
// 原 mil 是 PzAppDlg.h 的 #define mil 6000.0，这里用 pzutil.h 的 PzCoord::MIL（同值）。
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理超界
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::dealWithBW2(const QString &str, unsigned char *buf)
{
	union TWOINT  year;
	if(buf[0]<0 || buf[0]>4)//目前有5个弹种,包括BRE8
	{
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("弹种超界（5个弹种）!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Rocket type is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	year.y2[0]=buf[1];
	year.y2[1]=buf[2];
	if(year.y1<0 || year.y1>999)//范围
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("弹药限额超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Ammo quota is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	year.y2[0]=buf[3];
	year.y2[1]=buf[4];
	if(year.y1<0 || year.y1>PzCoord::MIL)//范围（原 year.y1>mil，mil=6000.0）
	{		
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str+QStringLiteral(":")+QStringLiteral("基准射向超界!");
		}
		else
		{
			mess=str+QStringLiteral(":")+QStringLiteral("Reference fire direction is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	return 0;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithBianHao（PzAppDlgDlg.cpp 第 9498~9521 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理编号
//日期：
/////////////////////////////////////////////////////////////////////////////
int PzProtocol::dealWithBianHao(const QString &str1,const QString &str2,unsigned char buf)//处理编号的范围
{
	if(buf<0 || buf>99)//范围
	{
		QString mess;
		if((pzSysConfig()->lang_flg-1==0))
		{
			mess=str1+QStringLiteral(":")+str2+QStringLiteral("超界!");//
		}
		else
		{
			mess=str1+QStringLiteral(":")+str2+QStringLiteral(" is over range!");	
		}
		// 原：hWnd = ::FindWindow(NULL, _T("StatusDlg")); if(hWnd!=NULL){ ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
		emit statusMessage(mess);
		return 1;
	}
	return 0;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithZYFS（PzAppDlgDlg.cpp 第 9528~9548 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：诸元方式
//日期：
/////////////////////////////////////////////////////////////////////////////
QString PzProtocol::dealWithZYFS(unsigned char buf,const QString &str,int langID)//
{
	(void)langID;//原 lang[..][langID]：语言由 LanguageManager 统一维护，参数保留只为签名一致
	QString temp;
	if(buf==0)//炮
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),47).toUtf8().constData());//原 lang[10].MenuUnit[47][langID]
	}
	else if(buf==1)//连
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),48).toUtf8().constData());//原 lang[10].MenuUnit[48][langID]
	}
	else if(buf==2)//营
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(10),49).toUtf8().constData());//原 lang[10].MenuUnit[49][langID]
	}
	else
	{
		temp=QString::asprintf("%s:%s\r\n",str.toUtf8().constData(),"error");
	}
	return temp;
}

// ---------------------------------------------------------------------------
// 原名：CPzAppDlgDlg::DealWithWCQK（PzAppDlgDlg.cpp 第 9555~9588 行）
// ---------------------------------------------------------------------------
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：完成任务情况
//日期：
/////////////////////////////////////////////////////////////////////////////
QString PzProtocol::dealWithWCQK(unsigned char buf,const QString &str,int langID)//
{
	(void)langID;//原 lang[..][langID]：语言由 LanguageManager 统一维护，参数保留只为签名一致
	QString temp;
	if(buf==0)//装填好wcqk[pmsg[17]]
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),52).toUtf8().constData());//原 lang[8].MenuUnit[52][langID]
	}
	else if(buf==1)//准备好
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),53).toUtf8().constData());//原 lang[8].MenuUnit[53][langID]
	}
	else if(buf==2)//放列完毕
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),54).toUtf8().constData());//原 lang[8].MenuUnit[54][langID]
	}
	else if(buf==3)//发射完毕
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),55).toUtf8().constData());//原 lang[8].MenuUnit[55][langID]
	}
	else if(buf==4)//探测完毕
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),56).toUtf8().constData());//原 lang[8].MenuUnit[56][langID]
	}
	else if(buf==5)//尚未完成
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),
		      LanguageManager::instance().entry(LanguageManager::sectionName(8),57).toUtf8().constData());//原 lang[8].MenuUnit[57][langID]
	}
	else//
	{
		temp=QString::asprintf("%s %s\r\n",str.toUtf8().constData(),"error");
	}
	return temp;

}
