// ============================================================================
// pzresend.cpp —— 「组帧发送 / 报文重写 / 弹道文件发送」的逐行移植
//
// 原文件：AR3\PzAppDlgDlg.cpp（GBK 转 UTF-8 版：pz_u8\PzAppDlgDlg.cpp）
// 本文件只实现 pzprotocol.h 中与本组功能对应的 5 个成员函数：
//
//   PzProtocol::rsmsg      ← CPzAppDlgDlg::RSMSG       原第  4803~4981 行（惯导命令帧 0xA0~0xA6）
//   PzProtocol::onSendMsg  ← CPzAppDlgDlg::OnSendMsg   原第  4989~5284 行（各属性页发报文 0~7）
//   PzProtocol::rtsFile    ← CPzAppDlgDlg::RTSfile     原第  7104~7305 行（读/转化/发送小云生成的文件）
//   PzProtocol::reWrite    ← CPzAppDlgDlg::ReWrite     原第  8596~9160 行（报文重新写回通信）
//   PzProtocol::sendCData  ← CPzAppDlgDlg::SendCData   原第  9167~9176 行（按长度发送字符串）
//
// 迁移原则（与 pzprotocol.h 顶部约定一致）：
//   1. 函数体逐行照抄：分支顺序、字节偏移、循环边界、magic 值、原注释全部保留；
//      不优化、不合并分支。
//   2. 只换掉平台/框架相关写法：
//        CString                        → QString（取字节序列用 QByteArray + fromLocal8Bit）
//        sys-> / sysconfig-> / usedata-> → pzSys() / pzSysConfig() / pzUseData()
//        AfxMessageBox                  → emit statusMessage(...)
//        FindWindow + SendMessage(WM_*) → emit requestRefresh(...) / emit statusMessage(...)
//        YCHJ_SendString(4,0,pSend)      → PzCan::instance().send(pSend)（返回 false 即原"!=1"）
//        m_mscomm1.SetOutput(...)        → PzSerial::instance().send(data)
//        ADO insert into SendMsg        → PzMsgDb::instance().appendSent(...)（原 SQL 留在注释里）
//        fopen/fscanf/CFile             → QFile/QTextStream + pzDataFile()
//        WinExec/ShellExecute           → 本组 5 个函数原本就没有外部程序调用，无需替换
//        Sleep(n)                       → QThread::msleep(n)
//
// 3. 原 CPzAppDlgDlg 的成员 mytar/mycomm/mypos/... 与 pWnd/hWnd 处理见各函数内注释；
//    Insert* 现在已是 pzprotocol.h 里 PzProtocol 的成员（insertTarget/insertSafe/insertJzd/
//    insertBzd/insertPrepos/insertGunUnit/insertZBD/insertTrans），实现归 pzmsgflow.cpp，
//    本文件直接按成员名调用；HexToUnicodeString/UnicodeStringToHex/UnicodeToChar 只在
//    本文件内使用，做成 namespace { } 里的文件级实现。
// 4. 例外修正（主协调者 2026-11-16 决定）：原 UnicodeStringToHex 用 sscanf("0X??","%02X")
//    恒解析失败（见交付说明"原程序 bug"第 1 条），这里改为 sscanf(hex_str+2,"%2X")，
//    其余逻辑与原函数逐行一致；原写法保留在注释里。
// ============================================================================

#include "pzprotocol.h"

#include "pzcan.h"
#include "pzdata.h"
#include "pzmsgdb.h"
#include "pzpaths.h"
#include "pzserial.h"
#include "pzutil.h"

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QTextStream>
#include <QThread>

#include <cstdio>
#include <cstring>

namespace {

// ---------------------------------------------------------------------------
// 原 StdAfx.h 第 161~196 行的三个共用体（原工程各界面共用，pztypes.h 里没有搬）。
// Win32 的 long 恒为 32 位，按 pztypes.h 的约定改用 PZLONG，其余字段与原名一致。
// ---------------------------------------------------------------------------
union TWOINT   //2字节的整数
{
	short int     y1;
	unsigned char y2[2];
};

union  FOURLONG
{
	PZLONG a;
	unsigned char b[4];
};

union  FOURFLOAT
{
	float c;
	char d[4];
};

// ---------------------------------------------------------------------------
// 原 CPzAppDlgDlg::HexToUnicodeString（PzAppDlgDlg.cpp 第 3349~3360 行）
//   原：void HexToUnicodeString(const unsigned char *src,int src_len,CString *dest)
//   逐字节 Format("%02X") 拼成大写十六进制串（数据库 MsgContent 列存的就是它）。
// ---------------------------------------------------------------------------
QString HexToUnicodeString(const unsigned char *src, int src_len)
{
	int i;
	QString temp;
	QString dest;
	dest.clear();//原 dest->Empty();
	for(i=0;i<src_len;i++)
	{
		temp=QStringLiteral("%1").arg((unsigned int)src[i],2,16,QLatin1Char('0')).toUpper();//原 temp.Format(_T("%02X"),(unsigned char)src[i]);
		dest+=temp;//原 *dest+=temp;
	}
	return dest;
}

// ---------------------------------------------------------------------------
// 原 CPzAppDlgDlg::UnicodeStringToHex（PzAppDlgDlg.cpp 第 5294~5319 行）
//   原：int UnicodeStringToHex(CString *src, unsigned char *dest)
//   把"EB9019..."这种 ANSI 十六进制串每 2 个字符解成一个字节，返回字节数 len/2。
//   Qt 版：src 是 QString，先按本地代码页转成 QByteArray（等价原 UnicodeToAnsi1(CP_ACP)）。
// ---------------------------------------------------------------------------
int UnicodeStringToHex(const QString &src, unsigned char *dest)
{
	int len,i;
	char hex_str[5]={'0','X',0,0,0};
	len =src.length();//原 len =src->GetLength();
	if(dest) 
	{
		QByteArray pAnsi = src.toLocal8Bit();//原 UnicodeToAnsi1(pUniCode,pAnsi,CP_ACP);
		for(i=0;i<len/2;i++)
		{
			// 原：hex_str[2]=pAnsi[i*2]; hex_str[3]=pAnsi[i*2+1]; sscanf(hex_str,"%02X",dest+i);
			// 输入是十六进制 ASCII 串时 pAnsi 长度 == len；这里对越界加一层保护，不改变正常取值。
			// ⚠ 原程序此处解析必然失败：hex_str 恒为 "0X??"，而 %02X 的宽度 2 只消费掉 "0X"
			//   （VC6/msvcrt 返回 0 且不写 dest，MinGW 返回 1 但值为 0），于是 ReWrite 的
			//   switch(pmsg[6]) 永远落到 default、"插入共享内存"实际无效。Qt 版修正：
			//   跳过 "0X" 前缀后用 %2X 取两位十六进制，先读入 unsigned int 再截断给
			//   unsigned char（原程序把 %02X 直接写进 dest+i，是 4 字节写 1 字节变量）。
			if(i*2+1 < pAnsi.size())
			{
				hex_str[2]=pAnsi.at(i*2);
				hex_str[3]=pAnsi.at(i*2+1);
				unsigned int value=0;
				// 原：sscanf(hex_str,"%02X",dest+i);（原程序此处恒失败，见上）
				if(sscanf(hex_str+2,"%2X",&value)==1)//Qt 版修正
				{
					dest[i]=(unsigned char)value;
				}
			}
		}		
	}
	return len/2;
}

// ---------------------------------------------------------------------------
// 原 StdAfx.cpp 第 250~268 行的 UnicodeToChar（宽串 → ANSI 文件名）
//   WideCharToMultiByte(CP_ACP, 0, ..., -1, ...) 的长度把结尾 0 也算进去，这里照抄。
// ---------------------------------------------------------------------------
int UnicodeToChar(const QString &strIn, char *pchOut, int nCharLen)
{
	if(pchOut == NULL)
	{
		return 0;
	}

	QByteArray ansi = strIn.toLocal8Bit();//原 WideCharToMultiByte(CP_ACP, ...)
	ansi.append('\0');//原 -1 长度包含结尾 0
	int nLen = ansi.size();//原 nLen = WideCharToMultiByte(CP_ACP, 0, (LPCWSTR)strIn.GetBuffer(...), -1, NULL, 0, NULL, NULL);
	nLen = qMin(nLen, nCharLen);//原 nLen = min(nLen, nCharLen);
	memcpy(pchOut, ansi.constData(), (size_t)nLen);//原 WideCharToMultiByte(..., pchOut, nLen, NULL, NULL);

	if(nLen < nCharLen)
	{
		pchOut[nLen] = 0;
	}

	return nLen;
}

// 原 CPzAppDlgDlg::Insert*（PzAppDlgDlg.cpp 第 4580~4796 行）现在是 PzProtocol 的成员：
// insertTarget / insertSafe / insertJzd / insertBzd / insertPrepos / insertGunUnit /
// insertZBD / insertTrans，由 pzmsgflow.cpp 实现，本文件只按成员名调用。

} // namespace

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理消息
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::rsmsg(int wp, int lp)
{
	TWOINT year;
	FOURLONG   juli;
	unsigned char send[23];
	YCHJ_APP_OBJ pSend;
	if(wp==0)//给惯导发送数据
	{
		if(lp==0)//发送自检信息
		{
		//	send[0]=0xa0;
		//	CanMessage.CanSendMessage(0,0,0x10,send,1);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=1;
			pSend.Data[0]=0xa0;
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}
			
		}
		else if (lp==1) //发送校正数据
		{
			send[0]=(char)0xA1;
			double B,L;//弧度
			QString xyError;
			PzCoord::XYtoBL((double)navig_result.GDNAVIGX,(double)navig_result.GDNAVIGY,&B,&L,&xyError);//原 XYtoBL(navig_result.GDNAVIGX,navig_result.GDNAVIGY,B,L);////已经转为度了,2017-9-25 XY正过来了
			if(!xyError.isEmpty())
			{
				emit statusMessage(xyError);//原 XYtoBL 内部 X 超界时的 AfxMessageBox
			}
			juli.a=L*1000000;	//需要发送的经度 
			send[1]=juli.b[0];
			send[2]=juli.b[1];
			send[3]=juli.b[2];
			send[4]=juli.b[3];
			juli.a=B*1000000;	//需要发送的纬度
			send[5]=juli.b[0];
			send[6]=juli.b[1];
			send[7]=juli.b[2];
			send[8]=juli.b[3];
			year.y1=navig_result.GDNAVIGH;//需要发送的高程 
			send[9]=year.y2[0];
			send[10]=year.y2[1];

		//	CanMessage.CanSendMessage(0,0,0x10,send,11);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=11;
			memcpy(pSend.Data,send,11);
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}

		}
		else if (lp==2) //发送惯导寻北
		{
		//	send[0]=0xa2;
		//	CanMessage.CanSendMessage(0,0,0x10,send,1);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=1;
			pSend.Data[0]=0xa2;
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}

		}
		else if (lp==3) //发送里程系数安装误差
		{
			send[0]=0xa3;
			year.y1=gd_wc.lcxs;
			send[1]=year.y2[0];
			send[2]=year.y2[1];
			year.y1=gd_wc.awwca;
			send[3]=year.y2[0];
			send[4]=year.y2[1];
			year.y1=gd_wc.awwcb;
			send[5]=year.y2[0];
			send[6]=year.y2[1];
			
			year.y1=gd_wc.awwcc;
			send[7]=year.y2[0];
			send[8]=year.y2[1];
			year.y1=gd_wc.awwcd;
			send[9]=year.y2[0];
			send[10]=year.y2[1];

			year.y1=gd_wc.awwce;
			send[11]=year.y2[0];
			send[12]=year.y2[1];
		//	CanMessage.CanSendMessage(0,0,0x10,send,13);//小胡结构体
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=13;
			memcpy(pSend.Data,send,13);
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}

		}
		else if (lp==4) //取回里程系数安装误差
		{
		//	send[0]=0xa4;
		//	CanMessage.CanSendMessage(0,0,0x10,send,1);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=1;
			pSend.Data[0]=0xa4;
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}
		}
		else if (lp==5) //取导航信息
		{
		//	send[0]=0xa5;
		//	CanMessage.CanSendMessage(0,0,0x10,send,1);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=1;
			pSend.Data[0]=0xa5;
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}
		}
		else if (lp==6) //结束导航
		{
		//	send[0]=0xa6;
		//	CanMessage.CanSendMessage(0,0,0x10,send,1);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
			pSend.Aim[4]=1;//0001,0000：惯性导航装置
			pSend.DataLen=1;
			pSend.Data[0]=0xa6;
	
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}
		}
	/*	else if (lp==7) //取对准数据
		{
			send[0]=0xa7;
			CanMessage.CanSendMessage(0,0,0x10,send,1);
		}
		else if (lp==8) //结束取对准数据
		{
			send[0]=0xa8;
			CanMessage.CanSendMessage(0,0,0x10,send,1);
		}*/
	}
}


//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：发送消息
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::onSendMsg(int wp, int lp)
{
	QFile fp;//原 FILE *fp;
	unsigned char paodw,liandw,danwei,bcc,bcc1;
	unsigned char sendmsg[350]={0xeb,0x90};
	TWOINT year;
	unsigned char cmdcode; 
	unsigned char endunit=0;
	QString sql,maxid_sql,msgcontent;
	unsigned int newid,j;
	int len;
	fp.setFileName(pzDataFile(QStringLiteral("Addr.add")));//原 fp=fopen("Addr.add","r");
	if(fp.open(QIODevice::ReadOnly))//原 if(fp)
	{
		// 原：fscanf(fp,"%d-%d-%d-%d",&danwei,&liandw,&paodw,&danwei);
		// 注意原程序把 %d 直接写进 unsigned char（4 字节写 1 字节变量），这里按"取低字节"的等价语义赋值；
		// 第 1 个和第 4 个都写 danwei，是原程序的笔误，照抄。
		QByteArray addrBuf = fp.readAll();
		int field1=0,field2=0,field3=0,field4=0;
		sscanf(addrBuf.constData(),"%d-%d-%d-%d",&field1,&field2,&field3,&field4);
		danwei=(unsigned char)field1;
		liandw=(unsigned char)field2;
		paodw=(unsigned char)field3;
		danwei=(unsigned char)field4;
		fp.close();
	}
	switch(wp)
	{
		case 0://上报自由报文
			len=lp+12;
			sendmsg[2]=((len-2)&0xff);
			sendmsg[3]=((len-2)>>8);
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x06;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;
			sendmsg[9]=((len-12)&0xff);
			sendmsg[10]=((len-12)>>8);

			memcpy(sendmsg+11,&pzSysConfig()->free_buffer,lp);
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;
			break;
		case 1:
			len=27;
			sendmsg[2]=0x19;
			sendmsg[3]=0x00;
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x19;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;
			sendmsg[9]=0x0f;
			sendmsg[10]=0x00;
			sendmsg[11]=0x01;

			memcpy(sendmsg+12,&pzSys()->dan_yao[0],sizeof(AMMO_TYPE_NUM));
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;
			break;
		case 2://上报分队状况

			len=33;
			sendmsg[2]=0x1f;///长度，去掉EB90
			sendmsg[3]=0x00;
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x20;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;
			sendmsg[9]=0x15;
			sendmsg[10]=0x00;
			sendmsg[11]=0x01;
			
			memcpy(sendmsg+12,&pzUseData()->fdzk_data[0],sizeof(FDZK_DATA));
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;
			
			break;
		case 3://上报开始诸元(简控弹)
		/*	if(sys->define.dantype==2||sys->define.dantype==3 ||sys->define.dantype==4) //如果指挥员规定的弹种是BRE3/BRE6加BRE8
			{
				len=41;
				sendmsg[2]=0x27;
				sendmsg[3]=0x00;
				sendmsg[4]=(liandw<<4);//shouzhan
				sendmsg[5]=(liandw<<4)|paodw;//fazhan
				sendmsg[6]=0x63;
				sendmsg[7]=0x01;
				sendmsg[8]=0x01;
				sendmsg[9]=0x1d;
				sendmsg[10]=0x00;
				sendmsg[11]=0x01;
				
				memcpy(sendmsg+12,&sys->Report_brekl[0],sizeof(REPORT_BRE_ELAZ));
				bcc=sendmsg[2];
				for(j=0;j<len-4;j++)
				{
					bcc+=sendmsg[j+3];
				}
				bcc1=~bcc+1;
				sendmsg[len-1]=bcc1;

			}
			else if(sys->define.dantype==1||sys->define.dantype==0)//简控弹
			{*/
				len=50;
				sendmsg[2]=0x30;///长度，去掉EB90
				sendmsg[3]=0x00;
				sendmsg[4]=(liandw<<4);//shouzhan
				sendmsg[5]=(liandw<<4)|paodw;//fazhan
				sendmsg[6]=0x21;
				sendmsg[7]=0x01;
				sendmsg[8]=0x01;
				sendmsg[9]=0x26;
				sendmsg[10]=0x00;
				sendmsg[11]=0x01;
				
				memcpy(sendmsg+12,&pzSys()->Report_kl[0],sizeof(REPORT_ELAZ));
				bcc=sendmsg[2];
				for(j=0;j<len-4;j++)
				{
					bcc+=sendmsg[j+3];
				}
				bcc1=~bcc+1;
				sendmsg[len-1]=bcc1;
		//	}
		//	else
		//	{
		//	}
			break;
		case 4://上报当前位置
			len=26;
			sendmsg[2]=0x18;///长度，去掉EB90
			sendmsg[3]=0x00;
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x22;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;						
			sendmsg[9]=0x0E;
			sendmsg[10]=0x00;
			sendmsg[11]=0x01;

			memcpy(sendmsg+12,&pzSys()->position[0].station_code,1);
			memcpy(sendmsg+13,&pzSys()->position[0].POS_type,1);
			memcpy(sendmsg+14,&pzSys()->position[0].POS_ON,1);
			memcpy(sendmsg+15,&pzSys()->position[0].xyh,sizeof(XYH_COOR));
			
		//	memcpy(sendmsg+12,&sys->position[0],sizeof(MY_POSITION));2012-8-30修改，原因，MY_POSITION是为阵地坐标定义的，作战单位编码在最前面，而报告当前位置中，作战单位编码在最后面，注意
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;
			
			break;
		case 5://上报完成任务情况
			len=27;
			sendmsg[2]=0x19;///长度，去掉EB90
			sendmsg[3]=0x00;
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x23;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;
			sendmsg[9]=0x0f;
			sendmsg[10]=0x00;
			sendmsg[11]=0x01;
			
			memcpy(sendmsg+12,&pzUseData()->task_data[0],sizeof(Task_state));
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;

			break;
		case 6://上报瞄准点分化

			len=16;
			sendmsg[2]=0x0e;///长度，去掉EB90
			sendmsg[3]=0x00;
			sendmsg[4]=(liandw<<4);//shouzhan
			sendmsg[5]=(liandw<<4)|paodw;//fazhan
			sendmsg[6]=0x44;
			sendmsg[7]=0x01;
			sendmsg[8]=0x01;
			sendmsg[9]=0x04;
			sendmsg[10]=0x00;
			sendmsg[11]=0x01;
			
			memcpy(sendmsg+12,&pzUseData()->mzd_data[0],sizeof(MZD_DATA));
			bcc=sendmsg[2];
			for(j=0;j<len-4;j++)
			{
				bcc+=sendmsg[j+3];
			}
			bcc1=~bcc+1;
			sendmsg[len-1]=bcc1;
			break;
		case 7://报告开始诸元参数(63号报文)制导弹    2015-7-29 yunshuijing
			
				len=34+pzSys()->Report_brekl[0].mbgs*5+2;//加了目标编号和使用弹数的循环，加2表示加了EB90
				year.y1=len-2;
				sendmsg[2]=year.y2[0];
				sendmsg[3]=year.y2[1];
				sendmsg[4]=(liandw<<4);//shouzhan
				sendmsg[5]=(liandw<<4)|paodw;//fazhan
				sendmsg[6]=0x63;
				sendmsg[7]=0x01;
				sendmsg[8]=0x01;
				year.y1=24+pzSys()->Report_brekl[0].mbgs*5;
				sendmsg[9]=year.y2[0];
				sendmsg[10]=year.y2[1];
				sendmsg[11]=0x01;
				sendmsg[12]=pzSys()->Report_brekl[0].fire_unit;
				sendmsg[13]=pzSys()->Report_brekl[0].mbgs;
				// ⚠ 移植注：原程序写的是 for(int i=...) ，VC6 允许 for 里声明的 i 泄漏到循环外，
				//    循环后的 sendmsg[14+i*5]…sendmsg[34+i*5] 还在用 i；标准 C++ 不允许，
				//    因此把 i 提到循环外声明（取值为循环结束时的 mbgs，与 VC6 实际行为一致）。
				int i;
				for(i=0;i<pzSys()->Report_brekl[0].mbgs;i++)
				{
					memcpy(sendmsg+14+i*5,&pzSys()->Report_brekl[0].usebomb[i],5);
				}
				sendmsg[14+i*5]=pzSys()->Report_brekl[0].bomb;
				sendmsg[15+i*5]=pzSys()->Report_brekl[0].all_num;
				sendmsg[16+i*5]=pzSys()->Report_brekl[0].shoot_style;
				sendmsg[17+i*5]=pzSys()->Report_brekl[0].fire_id;
				sendmsg[18+i*5]=pzSys()->Report_brekl[0].fire_time.hour;
				sendmsg[19+i*5]=pzSys()->Report_brekl[0].fire_time.min;
				sendmsg[20+i*5]=pzSys()->Report_brekl[0].fire_time.sec;
				sendmsg[21+i*5]=pzSys()->Report_brekl[0].command_sign;
				memcpy(sendmsg+22+i*5,&pzSys()->Report_brekl[0].zhuyuan,sizeof(BRE_ZHUYUAN));//12个字节
				sendmsg[34+i*5]=pzSys()->Report_brekl[0].zdfs;
				
			//	memcpy(sendmsg+12,&sys->Report_brekl[0],sizeof(REPORT_BRE_ELAZ));

				bcc=sendmsg[2];
				for(j=0;j<len-4;j++)
				{
					bcc+=sendmsg[j+3];
				}
				bcc1=~bcc+1;
				sendmsg[len-1]=bcc1;
			break;
	}
	sendCData((char *) sendmsg,len);//原 SendCData((char *) sendmsg,len);
//	myserial.WriteToPort((char *)sendmsg,len);//发送数据到串口
	QThread::msleep(50);//原 Sleep(50);
	msgcontent=HexToUnicodeString((unsigned char *)sendmsg,len);//原 HexToUnicodeString((unsigned char *)sendmsg,len,&msgcontent);以前用len-1，是没保存校验和，现改为Len，把校验和也保存在数据库中，2015-7-30 add yunshuijing
	cmdcode=((sendmsg[6]/16)*10)+(sendmsg[6]%16);
	/* 原程序用 ADO 连 Access 的 msg.mdb，取最新序号→删重→插入：
		   if (theApp.m_pRecordset->State) theApp.m_pRecordset->Close();
		   theApp.m_pRecordset->Open((_variant_t)_T("select xh as lastxh from SendMsg where id=(select max(id) from SendMsg)"),\
			   _variant_t((IDispatch*)theApp.m_pConnection,true),adOpenStatic,adLockOptimistic,adCmdText);
		   if(!theApp.m_pRecordset->adoEOF) 
		   {
			   newid=((long)theApp.m_pRecordset->GetCollect("lastxh")%MAX_ITEM)+1;
		   }
		   else 
			   newid=1;
		   if (theApp.m_pRecordset->State) theApp.m_pRecordset->Close();
		   sql.Format(_T("delete from SendMsg where xh=%d"),newid);
		   theApp.m_pConnection->Execute((_bstr_t)sql,NULL,adCmdText);
		   sql.Format(_T("insert into SendMsg (xh,CmdCode,RecTime,SendUnit,MsgContent)\
		   values(%d,%d,NOW(),'%02d','"),newid,cmdcode,endunit);
		   sql=sql+msgcontent+"');";
		   theApp.m_pConnection->Execute((_bstr_t)sql,NULL,adCmdText);
	   原 SQL 里的 xh 是 (max(id) 的 xh % MAX_ITEM)+1，即 150 条环形覆盖；
	   Qt 版统一由 PzMsgDb::appendSent 完成"取号 + insert into SendMsg"（见 pzmsgdb.cpp）。*/
	if(!PzMsgDb::instance().appendSent((int)cmdcode, QString::number((int)endunit).rightJustified(2,QLatin1Char('0')), msgcontent))
	{
		// 原：catch(_com_error e) { CString stemp; stemp.Format(_T("save message error: %s"), e.ErrorMessage()); AfxMessageBox(stemp); }
		emit statusMessage(QStringLiteral("save message error: ") + PzMsgDb::instance().lastError());
	}
}




//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：转化
//日期：
/////////////////////////////////////////////////////////////////////////////
// ↑ 这是原文件里 UnicodeStringToHex 的分隔注释（OnSendMsg 行范围末尾带进来的边界注释）。
//   本文件不实现该函数；它的等价实现见本文件顶部的 UnicodeStringToHex()。

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：/读取，转化，发送小云生成的文件
//日期：//2013-5-8发现一个问题，如果没有惯导文件00.txt等文件，会报错
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::rtsFile(int num, int dan[10])
{
	QFile fp;//原 FILE *fp;
	QString str1;
	unsigned char fasongtime[1208]={0x2b,0xaa,0x55,0xaa,0x2f,0xb1,0x04};//
	char fasongtheta[1208]={(char)(0x2c),(char)(0xaa),(char)(0x55),(char)(0xaa),(char)(0x24),(char)(0xb1),(char)(0x04)};
	char cFilename[7],bcc,jishu;//处理回车换行符
	unsigned char fasongcanshu[58]={0};//
	double xx,yy;//
	int i,j,k,m;
	typedef union  o
	{
		unsigned short  l;
		unsigned char m[2];
	}DATA_INT;
	DATA_INT p;//

	typedef union  oo
	{
		short  ll;
		unsigned char mm[2];
	}DATA_INTT;
	DATA_INTT pp;//

	typedef union  a
	{
		int  b;
		char c[4];
	}DATA_FLOAT;
	DATA_FLOAT d;	
	fp.setFileName(pzDataFile(QStringLiteral("OutData_time.txt")));//原 fp=fopen("OutData_time.txt","r");//文件
	// ⚠ 移植注：原程序没有判断 fopen 的返回值，文件缺失时下一行 fscanf(fp,...) 直接崩
	//   （函数头 2013-5-8 的注释说的就是这个）；这里改为提示后返回，正常路径与原程序一致。
	if(!fp.open(QIODevice::ReadOnly))
	{
		emit statusMessage(QStringLiteral("open OutData_time.txt error!"));
		return;
	}
	QTextStream inTime(&fp);
	for(j=0;j<600;j++)
	{
		inTime>>xx;//原 fscanf(fp,"%lf",&xx);//
		p.l=(unsigned short)(xx*200+1E-12);///加一个很小的数，为了处理舍入的误差如2.3000*200后为459.999999，再强制转化后就截断了，就成459，非460
		fasongtime[2*j+7]=p.m[0];//时间 
		fasongtime[2*j+8]=p.m[1];//	//时间	
	}
	fp.close();
	bcc=fasongtime[4];
	for(i=5;i<1207;i++)
	{
		bcc+=fasongtime[i];//时间
	}
	fasongtime[1207]=bcc; //时间
	QFile f;
	f.setFileName(pzDataFile(QStringLiteral("12344_time.dat")));//原 f.Open(_T("12344_time.dat"),CFile::modeCreate|CFile::modeWrite);//时间
	f.open(QIODevice::WriteOnly);
	f.write((const char *)fasongtime,1208);//原 f.Write(fasongtime,1208);
	f.close();//原 f.Close();
	///////////////////此处调用张宏强发送函数
//	CanMessage.CanSendMessage(0,0,0x0a,fasongtime,1208);
	///////////////////此处调用张宏强发送函数
	YCHJ_APP_OBJ pSend;
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
//	pSend.Aim[1]=1;//0000,1000：地面发控装置0000,0010：火控操控台
	pSend.Aim[3]=1;
	pSend.DataLen=1208;
	memcpy(pSend.Data,fasongtime,1208);
		
	if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
	{
		emit statusMessage(QStringLiteral("send time data error!"));//原 AfxMessageBox(_T("send time data error!"));
	}
	QThread::msleep(500);//2016-8-2使用新AR3炮长台     100 to 500 2017-10-24（原 Sleep(500)）


	fp.setFileName(pzDataFile(QStringLiteral("OutData_theta.txt")));//原 fp=fopen("OutData_theta.txt","r");//theta
	// ⚠ 移植注：同 OutData_time.txt，原程序没有判断 fopen 返回值。
	if(!fp.open(QIODevice::ReadOnly))
	{
		emit statusMessage(QStringLiteral("open OutData_theta.txt error!"));
		return;
	}
	QTextStream inTheta(&fp);
	for(j=0;j<600;j++)
	{
		inTheta>>xx;//原 fscanf(fp,"%lf",&xx);//theta
		pp.ll=(short)(xx*500);/////+1E-12加一个很小的数，为了处理舍入的误差,时间文件的加了，倾角的先不加
		fasongtheta[2*j+7]=pp.mm[0];//theta
		fasongtheta[2*j+8]=pp.mm[1];//theta
	}
	fp.close();
	bcc=fasongtheta[4];//theta
	for(i=5;i<1207;i++)//theta
	{
		bcc+=fasongtheta[i];//theta
	}
	fasongtheta[1207]=bcc;
	f.setFileName(pzDataFile(QStringLiteral("12344_theta.dat")));//原 f.Open(_T("12344_theta.dat"),CFile::modeCreate|CFile::modeWrite);//theta
	f.open(QIODevice::WriteOnly);
	f.write((const char *)fasongtheta,1208);//原 f.Write(fasongtheta,1208);//theta
	f.close();//原 f.Close();
	///////////////////此处调用张宏强发送函数
//	CanMessage.CanSendCharMessage(0,0,0x0a,fasongtheta,1208);
	///////////////////此处调用张宏强发送函数
	memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
	pSend.CANInd=0;
	pSend.Level=0;
	pSend.Source=0;
//	pSend.Aim[1]=1;//0000,1000：地面发控装置0000,0010：火控操控台
	pSend.Aim[3]=1;
	pSend.DataLen=1208;
	memcpy(pSend.Data,fasongtheta,1208);
		
	if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
	{
		emit statusMessage(QStringLiteral("send theta data error!"));//原 AfxMessageBox(_T("send theta data error!"));
	}
    QThread::msleep(500);//2016-8-2使用新AR3炮长台     100 to 500 2017-10-24（原 Sleep(500)）
	jishu=0;
	for(i=0;i<num;i++)
	{
		fasongcanshu[1]+=dan[i];	
	}
	for(i=0;i<num;i++)//惯导文件
	{
		for(j=0;j<dan[i];j++)//惯导文件
		{
			fasongcanshu[0]=0x2d;
			fasongcanshu[2]=++jishu;
			fasongcanshu[3]=0xaa;
			fasongcanshu[4]=0x55;
			fasongcanshu[5]=0xaa;
			fasongcanshu[6]=0x26;
			fasongcanshu[7]=0x31;
			fasongcanshu[8]=0x00;
			str1=QStringLiteral("%1%2.txt").arg(i).arg(j);//原 str1.Format(_T("%d%d.txt"),i,j);//惯导文件
			UnicodeToChar(str1, cFilename, 7);//原 UnicodeToChar(str1, cFilename, 7);//惯导文件
			// 原 fp=fopen(cFilename,"r");——cFilename 最多 6 个有效字符，按 6 字节取，避免原程序
			// 文件名超过缓冲区时没有 0 结尾的越界问题（原 bug，见交付说明）。
			fp.setFileName(pzDataFile(QString::fromLocal8Bit(cFilename,6)));
			// ⚠ 移植注：原程序同样不判断 fopen 返回值；缺文件时 fscanf(fp,...) 会崩，
			//   这里提示后跳过该文件，继续按原顺序处理后面的数据。
			if(!fp.open(QIODevice::ReadOnly))
			{
				emit statusMessage(QStringLiteral("open file error: ") + QString::fromLocal8Bit(cFilename,6));
				continue;
			}
			QTextStream inCanshu(&fp);
			for(k=0;k<2;k++)
			{
				inCanshu>>yy;//原 fscanf(fp,"%lf",&yy);
				d.b=yy*1000000;
				fasongcanshu[9+k*4]=d.c[0];
				fasongcanshu[10+k*4]=d.c[1];
				fasongcanshu[11+k*4]=d.c[2];
				fasongcanshu[12+k*4]=d.c[3];
			}
			// 原：fscanf(fp,"%d",&pp.ll);——%d 要写 4 字节而 pp.ll 只有 2 字节（原程序越界），
			//     这里按"取低 16 位"的等价语义读入。
			{
				int value=0;
				inCanshu>>value;
				pp.ll=(short)value;
			}
			fasongcanshu[17]=pp.mm[0];
			fasongcanshu[18]=pp.mm[1];	
			for(k=0;k<3;k++)
			{
				inCanshu>>yy;//原 fscanf(fp,"%lf",&yy);
				d.b=yy*1000;
				fasongcanshu[19+k*4]=d.c[0];
				fasongcanshu[20+k*4]=d.c[1];
				fasongcanshu[21+k*4]=d.c[2];
				fasongcanshu[22+k*4]=d.c[3];
			}
			for(k=0;k<2;k++)
			{
				inCanshu>>yy;//原 fscanf(fp,"%lf",&yy);
				d.b=yy*1000000;
				fasongcanshu[31+k*4]=d.c[0];
				fasongcanshu[32+k*4]=d.c[1];
				fasongcanshu[33+k*4]=d.c[2];
				fasongcanshu[34+k*4]=d.c[3];
			}
			// 原：fscanf(fp,"%d",&pp.ll);（同上，%d 写 2 字节变量越界）
			{
				int value=0;
				inCanshu>>value;
				pp.ll=(short)value;
			}
			fasongcanshu[39]=pp.mm[0];
			fasongcanshu[40]=pp.mm[1];
			for(k=0;k<3;k++)
			{
				inCanshu>>yy;//原 fscanf(fp,"%lf",&yy);
				d.b=yy*100;
				fasongcanshu[41+k*4]=d.c[0];
				fasongcanshu[42+k*4]=d.c[1];
				fasongcanshu[43+k*4]=d.c[2];
				fasongcanshu[44+k*4]=d.c[3];
			}			
			fp.close();	
			fasongcanshu[53]=0x00;
			fasongcanshu[54]=0x00;
			fasongcanshu[55]=0x00;
			fasongcanshu[56]=0x00;
			bcc=fasongcanshu[6];
			for(m=7;m<57;m++)
			{
				bcc+=fasongcanshu[m];
			}
			fasongcanshu[ 57]=bcc;			
			
			QString str;
			str=QStringLiteral("12344_zuobiao%1%2.dat").arg(i).arg(j);//原 str.Format(_T("12344_zuobiao%d%d.dat"),i,j);
			f.setFileName(pzDataFile(str));//原 f.Open(str,CFile::modeCreate|CFile::modeWrite);			
			f.open(QIODevice::WriteOnly);
			f.write((const char *)fasongcanshu,58);//原 f.Write(fasongcanshu,58);
			f.close();//原 f.Close();			
			///////////////////此处调用张宏强发送函数
//			CanMessage.CanSendMessage(0,0,0x0a,fasongcanshu,58);
			memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
			pSend.CANInd=0;
			pSend.Level=0;
			pSend.Source=0;
	//		pSend.Aim[1]=1;//0000,1000：地面发控装置0000,0010：火控操控台
			pSend.Aim[3]=1;
			pSend.DataLen=58;
			memcpy(pSend.Data,fasongcanshu,58);
		
			if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
			{
				emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
			}
			QThread::msleep(500);//2016-8-2使用新AR3炮长台     100 to 500 2017-10-24（原 Sleep(500)）
		}
	}
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：接收数据
//日期：
/////////////////////////////////////////////////////////////////////////////
// ↑ 这是原文件里 Dispose 的分隔注释（RTSfile 行范围末尾带进来的边界注释）。
//   本文件不实现 Dispose；它由 pzmsgflow.cpp 负责。

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：重写，插入共享内存用
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::reWrite(const QString &src)
{
	PLAN_LS_TASK_KL370   mytask;//制导弹射击口令BRE3,BRE6（计划内/外）
	PLAN_SHOOT_KL        mykl;//简控弹计划内射击口令BRC4，BRC3
	LS_SHOOT_KL          my_LS_kl;//简控弹计划外射击口令BRC4，BRC3
	// 原 CPzAppDlgDlg 的成员变量（PzAppDlgDlg.h 第 52~60 行）。PzProtocol 不再持有这些
	// 中间量，这里改成本函数内的同名局部变量；原成员同样没有初始化，保持同样的语义。
	TARGET               mytar;
	COMMANDER            mycomm;
	JZDOT_DATA           myjzd;
	SafeArea_DATA        mysafe;  //安全区
	BZDOT_DATA           mybzd;   //保障点
	PRE_POSITION         myprepos;//预选阵地
	MY_POSITION          mypos;   //本炮坐标
	ZBD_DATA             myzbd;   //遮蔽顶
	POS_ZY_KL            myposzy; //27转移路线
	// 原程序的 CWnd *pWnd = NULL; HWND hWnd = NULL; 只用于 FindWindow+SendMessage，
	// 已按约定换成 emit requestRefresh/statusMessage，这里不再声明。
	QFile fp;//原 FILE *fp;
	TWOINT     year;//弹药限额
	FOURLONG   juli;//距离
	FOURFLOAT  azbl;
	char i;
	unsigned char paodw,liandw,danwei;
	// ⚠ 移植注 1：原程序这里是 `unsigned char pmsg[1024];`（未初始化）。这里清零只是为了让
	//    src 过短（不足 14 个 hex 字符）时 pmsg[6] 不是随机值；正常报文会被下面整帧写满。
	// ⚠ 移植注 2：原 UnicodeStringToHex() 用 `sscanf(hex_str,"%02X",...)` 解析，"0X"+两位十六
	//    进制里宽度 2 只吃掉 "0X"（VC6/msvcrt 返回 0 且不写目标、MinGW 返回 1 但值 0），
	//    原程序的 ReWrite 因此一直解析失败、switch 落到 default。按主协调者决定，Qt 版已把
	//    UnicodeStringToHex 改成 `sscanf(hex_str+2,"%2X",...)`（见本文件顶部该函数注释），
	//    所以本函数在 Qt 版里会真正按报文代号分支；除这一处修正外逻辑与原程序逐行一致。
	unsigned char    pmsg[1024]={0};
	UnicodeStringToHex(src,pmsg);//原 UnicodeStringToHex(src,pmsg);
	switch(pmsg[6])
	{
		case 0x02://指挥员规定
		{
			mycomm.ammotype=pmsg[7];
			mycomm.dantype=pmsg[8];//弹种
			year.y2[0]=pmsg[9];
			year.y2[1]=pmsg[10];								
			mycomm.dylimit=year.y1;//弹药限额
			year.y2[0]=pmsg[11];
			year.y2[1]=pmsg[12];
			mycomm.jzsx=year.y1;//基准射向
			year.y2[0]=pmsg[13];
			year.y2[1]=pmsg[14];
			mycomm.leftlimit=year.y1;//左方向射界
			year.y2[0]=pmsg[15];
			year.y2[1]=pmsg[16];
			mycomm.rightlimit=year.y1;//右方向射界
			juli.b[0]=pmsg[17];
			juli.b[1]=pmsg[18];
			juli.b[2]=pmsg[19];
			juli.b[3]=pmsg[20];
			mycomm.maxdis=juli.a;//最大射距离
			juli.b[0]=pmsg[21];
			juli.b[1]=pmsg[22];
			juli.b[2]=pmsg[23];
			juli.b[3]=pmsg[24];
			mycomm.mindis=juli.a;//最小射距离
			mycomm.coor_type=pmsg[25];//使用坐标系
			pzSys()->define=mycomm;
			// 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));
			//     if(hWnd!=NULL)//窗口已经创建
			//     { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,1); }
			emit requestRefresh(3,1);//原 WM_INITPAGE,3,1
			    QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					mess=QStringLiteral("插入指挥员规定!");
				}
				else
				{
					mess=QStringLiteral("Insert Commander stipulation!");		
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL) ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0);
				emit statusMessage(mess);//原 WM_STATUS
			break;
		}
		case 0x09://目标
			for(i=0;i<pmsg[7];i++)
			{
				mytar.TGT_Code[0]=pmsg[8+29*i];
				mytar.TGT_Code[1]=pmsg[9+29*i];
				mytar.TGT_Code[2]=pmsg[10+29*i];
				mytar.TGT_Code[3]=pmsg[11+29*i];
				mytar.TGT_Code[4]='\0';
				mytar.type=pmsg[12+29*i];//目标类型
				year.y2[0]=pmsg[13+29*i];
				year.y2[1]=pmsg[14+29*i];
				mytar.date_time.date.year=year.y1;//年
				mytar.date_time.date.month=pmsg[15+29*i];//月
				mytar.date_time.date.day=pmsg[16+29*i];//日
				mytar.date_time.time.hour=pmsg[17+29*i];//时
				mytar.date_time.time.min=pmsg[18+29*i];//分
				mytar.date_time.time.sec=pmsg[19+29*i];//秒
				juli.b[0]=pmsg[20+29*i];
				juli.b[1]=pmsg[21+29*i];
				juli.b[2]=pmsg[22+29*i];
				juli.b[3]=pmsg[23+29*i];
				mytar.xyh.x=juli.a;	//坐标			
				juli.b[0]=pmsg[24+29*i];
				juli.b[1]=pmsg[25+29*i];
				juli.b[2]=pmsg[26+29*i];
				juli.b[3]=pmsg[27+29*i];
				mytar.xyh.y=juli.a;////坐标
				year.y2[0]=pmsg[28+29*i];
				year.y2[1]=pmsg[29+29*i];
				mytar.xyh.h=year.y1;////坐标			
				year.y2[0]=pmsg[30+29*i];
				year.y2[1]=pmsg[31+29*i];
				mytar.face=year.y1;	//幅员;正面		
				year.y2[0]=pmsg[32+29*i];
				year.y2[1]=pmsg[33+29*i];
				mytar.depth=year.y1;//纵深				
				year.y2[0]=pmsg[34+29*i];
				year.y2[1]=pmsg[35+29*i];
				mytar.posture=year.y1;	//态势		
				mytar.importance=pmsg[36+29*i];	//重要性
				insertTarget(mytar);//插入目标
			}
	/*		/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,0,0);
			}					
			/////给郭立川态势*/	
			break;
		case 0x10://阵地
			mypos.POS_type=pmsg[8];//阵地类型
			mypos.POS_ON=pmsg[9];//阵地编号
			juli.b[0]=pmsg[10];
			juli.b[1]=pmsg[11];
			juli.b[2]=pmsg[12];
			juli.b[3]=pmsg[13];
			mypos.xyh.x=juli.a;//mypos.xyh.x
			juli.b[0]=pmsg[14];
			juli.b[1]=pmsg[15];
			juli.b[2]=pmsg[16];
			juli.b[3]=pmsg[17];
			mypos.xyh.y=juli.a;//mypos.xyh.y
			year.y2[0]=pmsg[18];
			year.y2[1]=pmsg[19];
			mypos.xyh.h=year.y1;
			mypos.station_code=pmsg[20];//单位编码
			insertGunUnit(mypos);
		/*	/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,1,0);
			}*/		
			break;
		case 0x11://校正点
			fp.setFileName(pzDataFile(QStringLiteral("Addr.add")));//原 fp=fopen("Addr.add","r");
			if(fp.open(QIODevice::ReadOnly))//原 if(fp)
			{
				// 原：fscanf(fp,"%d-%d-%d-%d",&danwei,&liandw,&paodw,&danwei);//
				// 同 onSendMsg：%d 写进 unsigned char 属原程序越界写法，这里取低字节；第 4 个又写回 danwei。
				QByteArray addrBuf = fp.readAll();
				int field1=0,field2=0,field3=0,field4=0;
				sscanf(addrBuf.constData(),"%d-%d-%d-%d",&field1,&field2,&field3,&field4);
				danwei=(unsigned char)field1;
				liandw=(unsigned char)field2;
				paodw=(unsigned char)field3;
				danwei=(unsigned char)field4;
				fp.close();
			}
			danwei=((liandw<<4)|paodw);
			for(i=0;i<pmsg[7];i++)//校正点组数
			{
				if(danwei==pmsg[9+i*12])
				{
					myjzd.jz_code=pmsg[8+i*12];//校正点编号
					myjzd.unit=danwei;//单位
					juli.b[0]=pmsg[10+i*12];
					juli.b[1]=pmsg[11+i*12];
					juli.b[2]=pmsg[12+i*12];
					juli.b[3]=pmsg[13+i*12];												
					myjzd.xyh.x=juli.a;//坐标
					juli.b[0]=pmsg[14+i*12];
					juli.b[1]=pmsg[15+i*12];
					juli.b[2]=pmsg[16+i*12];
					juli.b[3]=pmsg[17+i*12];
					myjzd.xyh.y=juli.a;////坐标
					year.y2[0]=pmsg[18+i*12];
					year.y2[1]=pmsg[19+i*12];
					myjzd.xyh.h=year.y1;////坐标
					insertJzd(myjzd);//插入
				}
			}
			/////给郭立川态势
	/*		hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,2,0);
			}*/
			// 原：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));	///更新主窗口信息
			//     if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO ,1,6); }
			emit requestRefresh(1,6);//原 WM_GDINFO,1,6
			break;
		case 0x12://安全区
			for(i=0;i<pmsg[7];i++)
			{
				mysafe.Safe_code=pmsg[8+i*112];
				mysafe.Dot_num=pmsg[9+i*112];
				for(int j=0;j<mysafe.Dot_num;j++ )//顶点数
				{
					mysafe.Dot_xh[j]=pmsg[(10+i*112+j*11)];    //顶点编号
					juli.b[0]=pmsg[11+i*112+j*11];
					juli.b[1]=pmsg[12+i*112+j*11];
					juli.b[2]=pmsg[13+i*112+j*11];
					juli.b[3]=pmsg[14+i*112+j*11];
					mysafe.xyh[j].x=juli.a;//坐标
					juli.b[0]=pmsg[15+i*112+j*11];
					juli.b[1]=pmsg[16+i*112+j*11];
					juli.b[2]=pmsg[17+i*112+j*11];
					juli.b[3]=pmsg[18+i*112+j*11];
					mysafe.xyh[j].y=juli.a;//坐标
					year.y2[0]=pmsg[19+i*112+j*11];
					year.y2[1]=pmsg[20+i*112+j*11];
					mysafe.xyh[j].h=year.y1;//坐标
				}	
				insertSafe(mysafe);//插入
			}
		/*	/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,3,0);
			}				
			/////给郭立川态势*/
			break;
		case 0x13://遮蔽顶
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
				myzbd.zb_dis=juli.a;//坐标
				year.y2[0]=pmsg[18+22*i];
				year.y2[1]=pmsg[19+22*i];
				myzbd.zb_gd=year.y1;//坐标
				juli.b[0]=pmsg[20+22*i];
				juli.b[1]=pmsg[21+22*i];
				juli.b[2]=pmsg[22+22*i];
				juli.b[3]=pmsg[23+22*i];
				myzbd.xyh.x=juli.a;//坐标
				juli.b[0]=pmsg[24+22*i];
				juli.b[1]=pmsg[25+22*i];
				juli.b[2]=pmsg[26+22*i];
				juli.b[3]=pmsg[27+22*i];
				myzbd.xyh.y=juli.a;//坐标
				year.y2[0]=pmsg[28+22*i];
				year.y2[1]=pmsg[29+22*i];
				myzbd.xyh.h=year.y1;//坐标											
				insertZBD(myzbd);//插入
			}
	/*		/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,4,0);
			}				
			/////给郭立川态势*/
			break;
		case 0x14://保障点
			for(i=0;i<pmsg[7];i++)
			{
				mybzd.GiveDot_flag=pmsg[8+31*i];
				juli.b[0]=pmsg[9+31*i];
				juli.b[1]=pmsg[10+31*i];
				juli.b[2]=pmsg[11+31*i];
				juli.b[3]=pmsg[12+31*i];
				mybzd.xyh.x=juli.a;//坐标
				juli.b[0]=pmsg[13+31*i];
				juli.b[1]=pmsg[14+31*i];
				juli.b[2]=pmsg[15+31*i];
				juli.b[3]=pmsg[16+31*i];
				mybzd.xyh.y=juli.a;//坐标
				year.y2[0]=pmsg[17+31*i];
				year.y2[1]=pmsg[18+31*i];
				mybzd.xyh.h=year.y1;//坐标
				memcpy(&mybzd.place_name,pmsg+19+31*i,20);
				insertBzd(mybzd);//插入
			}	
	/*		/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,5,0);
			}				
			/////给郭立川态势*/
			break;
		case 0x16://计划内射击口令
			  pzSys()->id_num.RMessage_num=1;
				mykl.flag =(pmsg[8]&0x0f)>>4;//决定开始诸元方式
				mykl.taskkl.fire_unit=pmsg[9];//单位编号
				mykl.taskkl.firepos_type=pmsg[10];//阵地类型
				mykl.taskkl.firepos_num=pmsg[11];//阵地编号
				mykl.taskkl.task_target[0]=pmsg[12];//目标编号
				mykl.taskkl.task_target[1]=pmsg[13];//目标编号
				mykl.taskkl.task_target[2]=pmsg[14];//目标编号
				mykl.taskkl.task_target[3]=pmsg[15];//目标编号
				mykl.taskkl.task_target[4]=0;//目标编号
				mykl.taskkl.bomb=pmsg[16];//弹种
				mykl.taskkl.bomb_num=pmsg[17];//弹数
				mykl.taskkl.shootstyle=pmsg[18];//发射方式
				mykl.taskkl.fire_id=pmsg[19];//射击时机
				mykl.taskkl.fire_time.hour=pmsg[20];//射击时机
				mykl.taskkl.fire_time.min=pmsg[21];//射击时机
				mykl.taskkl.fire_time.sec=pmsg[22];//射击时机
				mykl.taskkl.command_sign=pmsg[23];//指挥信号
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
				mykl.EL_AZ.K1=azbl.c;//K1
				azbl.d[0]=pmsg[36];
				azbl.d[1]=pmsg[37];
				azbl.d[2]=pmsg[38];
				azbl.d[3]=pmsg[39];
				mykl.EL_AZ.K2=azbl.c;//k2
				azbl.d[0]=pmsg[40];
				azbl.d[1]=pmsg[41];
				azbl.d[2]=pmsg[42];
				azbl.d[3]=pmsg[43];
				mykl.EL_AZ.count_valu=azbl.c;//fai
				azbl.d[0]=pmsg[44];
				azbl.d[1]=pmsg[45];
				azbl.d[2]=pmsg[46];
				azbl.d[3]=pmsg[47];
				mykl.EL_AZ.Open_time=azbl.c;//T			  
				pzSys()->plan_shoot_kl[(pzSys()->id_num.plan_shoot_kl_num)++]=mykl;
				if(pzSys()->id_num.plan_shoot_kl_num>29)
					pzSys()->id_num.plan_shoot_kl_num=0;
				// 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
				//     if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
				emit requestRefresh(3,3);//原 WM_INITPAGE,3,3
			break;
			case 0x17://计划外射击口令，BRC4,BRC3    2011-11-9add
			{
				// ⚠ 移植注：原程序写的是 for (int j=...)，VC6 允许 j 泄漏到循环外继续用
				//    （下面 my_LS_kl.pos_zy[0].dot_num=pmsg[123+40*j] 等还在用 j），
				//    标准 C++ 不允许，故把 j 提到循环外声明（循环结束后 j==lskl_num）。
				int j;
				pzSys()->id_num.RMessage_num=1;
				my_LS_kl.lskl_num=pmsg[7];			
				for (j=0;j<my_LS_kl.lskl_num;j++)
				{
					my_LS_kl.flag =(pmsg[8+55*j]&0x0f)>>4;//决定开始诸元方式
					my_LS_kl.kl[j].taskkl.fire_unit=pmsg[9+55*j];//单位编号
					my_LS_kl.kl[j].taskkl.firepos_type=pmsg[10+55*j];//阵地类型
					my_LS_kl.kl[j].taskkl.firepos_num=pmsg[11+40*j];//阵地编号
					my_LS_kl.kl[j].taskkl.task_target.TGT_Code[0]=pmsg[12+55*j];//目标编号
					my_LS_kl.kl[j].taskkl.task_target.TGT_Code[1]=pmsg[13+55*j];//目标编号
					my_LS_kl.kl[j].taskkl.task_target.TGT_Code[2]=pmsg[14+55*j];//目标编号
					my_LS_kl.kl[j].taskkl.task_target.TGT_Code[3]=pmsg[15+55*j];//目标编号
					my_LS_kl.kl[j].taskkl.task_target.TGT_Code[4]=0;//目标编号
					my_LS_kl.kl[j].taskkl.task_target.type=pmsg[16+55*j];//目标性质
					azbl.d[0]=pmsg[17+55*j];
					azbl.d[1]=pmsg[18+55*j];
					azbl.d[2]=pmsg[19+55*j];
					azbl.d[3]=pmsg[20+55*j];
					my_LS_kl.kl[j].taskkl.task_target.xyh.x=azbl.c;//目标坐标
					azbl.d[0]=pmsg[21+55*j];
					azbl.d[1]=pmsg[22+55*j];
					azbl.d[2]=pmsg[23+55*j];
					azbl.d[3]=pmsg[24+55*j];
					my_LS_kl.kl[j].taskkl.task_target.xyh.y=azbl.c;//目标坐标
					memcpy(&(my_LS_kl.kl[j].taskkl.task_target.xyh.h),pmsg+25+55*j,2);//目标坐标
					memcpy(&(my_LS_kl.kl[j].taskkl.task_target.face),pmsg+27+55*j,2);//目标正面
					memcpy(&(my_LS_kl.kl[j].taskkl.task_target.depth),pmsg+29+55*j,2);//目标纵深
					my_LS_kl.kl[j].taskkl.bomb=pmsg[31+55*j];//弹种
					my_LS_kl.kl[j].taskkl.bomb_num=pmsg[32+55*j];////弹数
					my_LS_kl.kl[j].taskkl.shootstyle=pmsg[33+55*j];////发射方式
					my_LS_kl.kl[j].taskkl.fire_id=pmsg[34+55*j];//	//射击时机			
					my_LS_kl.kl[j].taskkl.fire_time.hour=pmsg[35+55*j];////射击时机
					my_LS_kl.kl[j].taskkl.fire_time.min=pmsg[36+55*j];//////射击时机射击时机
					my_LS_kl.kl[j].taskkl.fire_time.sec=pmsg[37+55*j];////射击时机
					my_LS_kl.kl[j].taskkl.command_sign=pmsg[38+55*j];////射击时机
					azbl.d[0]=pmsg[39+55*j];
					azbl.d[1]=pmsg[40+55*j];
					azbl.d[2]=pmsg[41+55*j];
					azbl.d[3]=pmsg[42+55*j];					
					my_LS_kl.kl[j].EL_AZ.EL=azbl.c;//表尺
					azbl.d[0]=pmsg[43+55*j];
					azbl.d[1]=pmsg[44+55*j];
					azbl.d[2]=pmsg[45+55*j];
					azbl.d[3]=pmsg[46+55*j];
					my_LS_kl.kl[j].EL_AZ.AZ=azbl.c;//方位
					azbl.d[0]=pmsg[47+55*j];
					azbl.d[1]=pmsg[48+55*j];
					azbl.d[2]=pmsg[49+55*j];
					azbl.d[3]=pmsg[50+55*j];
					my_LS_kl.kl[j].EL_AZ.K1=azbl.c;//K1
					azbl.d[0]=pmsg[51+55*j];
					azbl.d[1]=pmsg[52+55*j];
					azbl.d[2]=pmsg[53+55*j];
					azbl.d[3]=pmsg[54+55*j];
					my_LS_kl.kl[j].EL_AZ.K2=azbl.c;//k2
					azbl.d[0]=pmsg[55+55*j];
					azbl.d[1]=pmsg[56+55*j];
					azbl.d[2]=pmsg[57+55*j];
					azbl.d[3]=pmsg[58+55*j];
					my_LS_kl.kl[j].EL_AZ.count_valu=azbl.c;//fai
					azbl.d[0]=pmsg[59+55*j];
					azbl.d[1]=pmsg[60+55*j];
					azbl.d[2]=pmsg[61+55*j];
					azbl.d[3]=pmsg[62+55*j];
					my_LS_kl.kl[j].EL_AZ.Open_time=azbl.c;//T
				}

				my_LS_kl.pos_zy[0].dot_num=pmsg[123+40*j];//现在这个j是最大组数,经过点的个数				
				my_LS_kl.pos_zy[0].zy_unit=pmsg[63+40*j];//转移单位
				my_LS_kl.pos_zy[0].zypos_type=pmsg[64+40*j];//转移阵地类型
				my_LS_kl.pos_zy[0].zypos_num=pmsg[65+40*j];//转移阵地编号
				memcpy(&(my_LS_kl.pos_zy[0].zy_time.date.year),pmsg+66+40*j,2);//转移时间
				my_LS_kl.pos_zy[0].zy_time.date.month=pmsg[68+40*j];////转移时间
				my_LS_kl.pos_zy[0].zy_time.date.day=pmsg[69+40*j];////转移时间
				my_LS_kl.pos_zy[0].zy_time.time.hour=pmsg[70+40*j];////转移时间
				my_LS_kl.pos_zy[0].zy_time.time.min=pmsg[71+40*j];////转移时间
				my_LS_kl.pos_zy[0].zy_time.time.sec=pmsg[72+40*j];////转移时间
				for (int k=0;k<my_LS_kl.pos_zy[0].dot_num;k++)//转移路线，最大5个坐标点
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
					memcpy(&(my_LS_kl.pos_zy[0].dot[k].h),pmsg+81+40*j+10*k,2);//（pztypes.h 的 POS_ZY_KL.dot 已改回 XYH_COOR，带 h，可直接写）
				}
																														
				pzSys()->ls_shoot_kl=my_LS_kl;
		//		sys->ls_shoot_kl[(sys->id_num.ls_shoot_kl_num)++]=my_LS_kl;
				if(pzSys()->id_num.ls_shoot_kl_num>29)
					pzSys()->id_num.ls_shoot_kl_num=0;

				// 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
				//     if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
				emit requestRefresh(3,3);//原 WM_INITPAGE,3,3
			}
			break;
		case 0x27://阵地转移口令
			myposzy.zy_unit=pmsg[7];//单位
			myposzy.zypos_type=pmsg[8];//阵地类型
			myposzy.dot_num=pmsg[9];//转移阵地编号
			year.y2[0]=pmsg[10];
			year.y2[1]=pmsg[11];
			myposzy.zy_time.date.year=year.y1;//转移时间
			myposzy.zy_time.date.month=pmsg[12];//转移时间
			myposzy.zy_time.date.day=pmsg[13];//转移时间
			myposzy.zy_time.time.hour=pmsg[14];//转移时间
			myposzy.zy_time.time.min=pmsg[15];//转移时间
			myposzy.zy_time.time.sec=pmsg[16];//转移时间
			myposzy.dot_num=pmsg[71-4];//经过点数
			for(i=0;i<myposzy.dot_num;i++)//转移路线
			{
				juli.b[0]=pmsg[17+10*i];
				juli.b[1]=pmsg[18+10*i];
				juli.b[2]=pmsg[19+10*i];
				juli.b[3]=pmsg[20+10*i];
				myposzy.dot[i].x=juli.a;//转移路线
				juli.b[0]=pmsg[21+10*i];
				juli.b[1]=pmsg[22+10*i];
				juli.b[2]=pmsg[23+10*i];
				juli.b[3]=pmsg[24+10*i];
				myposzy.dot[i].y=juli.a;//转移路线
				year.y2[0]=pmsg[25+10*i];
				year.y2[1]=pmsg[26+10*i];
				myposzy.dot[i].h=year.y1;//转移路线（pztypes.h 的 POS_ZY_KL.dot 已改回 XYH_COOR，带 h）
			}	
			insertTrans(myposzy);//插入
	/*		/////给郭立川态势//////
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPDAOHANGLINE,0,0);
			}
			/////给郭立川态势*/
			break;
		case 0x28://预选阵地
			for(i=0;i<pmsg[7];i++)
			{
				myprepos.POS_type=pmsg[8+12*i];//阵地类型
				myprepos.POS_ON=pmsg[9+12*i];//阵地编号
				juli.b[0]=pmsg[10+12*i];
				juli.b[1]=pmsg[11+12*i];
				juli.b[2]=pmsg[12+12*i];
				juli.b[3]=pmsg[13+12*i];
				myprepos.xyh.x=juli.a;//坐标
				juli.b[0]=pmsg[14+12*i];
				juli.b[1]=pmsg[15+12*i];
				juli.b[2]=pmsg[16+12*i];
				juli.b[3]=pmsg[17+12*i];
				myprepos.xyh.y=juli.a;////坐标
				year.y2[0]=pmsg[18+12*i];
				year.y2[1]=pmsg[19+12*i];
				myprepos.xyh.h=year.y1;////坐标
				insertPrepos(myprepos);//插入
			}
	/*		/////给郭立川态势
			hWnd = ::FindWindow(NULL, _T("综合态势显示"));
			if(hWnd!=NULL)//窗口已经创建
			{
				pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
				pWnd->SendMessage(WM_MAPSHOWTAISHI,6,0);
			}
			/////给郭立川态势*/
			break;
		case 0x61://61号报文，计划内外射击口令，制导弹
			pzSys()->id_num.RMessage_num=2;
			mytask.decidemode  =(pmsg[8]&0x0f)>>4;//决定方式
			mytask.guidemode   =pmsg[9];//制导
			mytask.fire_unit   =pmsg[11];//单位
			mytask.firepos_type=pmsg[12];//阵地类型
			mytask.firepos_num =pmsg[13];//阵地编号
			mytask.tar_num     =pmsg[14];//目标个数
			for (i=0;i<pmsg[14];i++) 
			{
				mytask.usebomb[i].target_code[0]=pmsg[15+5*i];//目标编号
				mytask.usebomb[i].target_code[1]=pmsg[16+5*i];//目标编号
				mytask.usebomb[i].target_code[2]=pmsg[17+5*i];//目标编号
				mytask.usebomb[i].target_code[3]=pmsg[18+5*i];//目标编号
				mytask.usebomb[i].target_code[4]=0;//目标编号
				mytask.usebomb[i].bomb_num      =pmsg[19+5*i];//使用弹数
			}
			mytask.bomb          =pmsg[15+5*i];////i已经加1了，=pmsg[20+(i-1)*5]弹种
			mytask.bomb_num      =pmsg[16+5*i];//弹数
			mytask.shootstyle    =pmsg[17+5*i];//发射方式
			mytask.fire_id       =pmsg[18+5*i];//射击时机
			mytask.fire_time.hour=pmsg[19+5*i];//射击时机
			mytask.fire_time.min =pmsg[20+5*i];//射击时机
			mytask.fire_time.sec =pmsg[21+5*i];//射击时机
			pzSys()->kl370[(pzSys()->id_num.ls_shoot_kl_num)++]=mytask; //
			if(pzSys()->id_num.ls_shoot_kl_num>119)
				pzSys()->id_num.ls_shoot_kl_num=0;
			// 原：hWnd = ::FindWindow(NULL, _T("MainDlg"));	///更新主窗口信息
			//     if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE ,3,3); }
			emit requestRefresh(3,3);//原 WM_INITPAGE,3,3
			break;
		default:
			break;
	}
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：发送数据
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::sendCData(const char *str, int len)
{
		QByteArray sendArr;
		sendArr.resize(len);//原 sendArr.SetSize(len);//changdu
		for(int p=0;p<len;p++)
		{
			sendArr[p]=(char)str[p];//原 sendArr.SetAt(p,(BYTE)str[p]);
		}
		PzSerial::instance().send(sendArr);//原 this->m_mscomm1.SetOutput(COleVariant(sendArr));//串口发送
}
//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理阵地类型
//日期：
/////////////////////////////////////////////////////////////////////////////
// ↑ 这是原文件里 DealWithZhenDi 的分隔注释（SendCData 行范围末尾带进来的边界注释）。
//   本文件不实现 DealWithZhenDi；它由 pztxframe.cpp 的 PzProtocol::dealWithZhenDi 负责。
