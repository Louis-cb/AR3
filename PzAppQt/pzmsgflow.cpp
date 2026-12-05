// ============================================================================
// pzmsgflow.cpp —— 「自由报文 / 串口接收 / 数据入库」的逐行移植
//
// 原文件：AR3\PzAppDlgDlg.cpp（GBK 转 UTF-8 版：pz_u8\PzAppDlgDlg.cpp）
// 本文件只实现 pzprotocol.h 中与本组功能对应的 13 个成员函数：
//
//   PzProtocol::reciveCom       ← CPzAppDlgDlg::OnOnCommMscomm1 原第 2738~2758 行
//                               + CPzAppDlgDlg::ReciveCom      原第 2760~2819 行
//   PzProtocol::baoWenPanduan   ← CPzAppDlgDlg::BaoWenPanduan  原第 2825~3235 行
//   PzProtocol::onComMsg        ← CPzAppDlgDlg::OnComMsg       原第 3241~3321 行
//   PzProtocol::insertSafe      ← CPzAppDlgDlg::InsertSAFE     原第 4580~4598 行
//   PzProtocol::insertTarget    ← CPzAppDlgDlg::InsertTarget   原第 4604~4628 行
//   PzProtocol::insertJzd       ← CPzAppDlgDlg::InsertJzd      原第 4635~4656 行
//   PzProtocol::insertBzd       ← CPzAppDlgDlg::InsertBZD      原第 4663~4685 行
//   PzProtocol::insertGunUnit   ← CPzAppDlgDlg::InsertGunUnit  原第 4692~4709 行
//   PzProtocol::insertZBD       ← CPzAppDlgDlg::InsertZBD      原第 4716~4732 行
//   PzProtocol::insertPrepos    ← CPzAppDlgDlg::InsertPREPOS   原第 4739~4757 行
//   PzProtocol::insertTrans     ← CPzAppDlgDlg::InsertTrans    原第 4763~4796 行
//   PzProtocol::dispose         ← CPzAppDlgDlg::Dispose        原第 7312~7728 行
//
// 迁移原则（与 pzprotocol.h 顶部约定一致）：
//   1. 函数体逐行照抄：分支顺序、字节偏移、循环边界、magic 值、原注释全部保留；
//      不优化、不合并分支。
//   2. 只换掉平台/框架相关写法：
//        CString                        → QString（取字节序列用 QByteArray + fromLocal8Bit）
//        CString::Format(_T("%d"), …)   → QString::sprintf("%d", …)
//        字面量 _T("…")                 → QStringLiteral("…")
//        sys-> / sysconfig-> / usedata-> → pzSys() / pzSysConfig() / pzUseData()（pzdata.h）
//        MessageBox/AfxMessageBox       → emit statusMessage(...)
//        FindWindow + SendMessage(WM_STATUS) → emit statusMessage(...)
//        YCHJ_SendString(4,0,pSend)     → PzCan::instance().send(pSend)（返回 false 即原 "!=1"）
//        m_mscomm1.GetInput()/GetElement → 入参 QByteArray（逐字节）
//        ADO insert into Recmsg         → PzMsgDb::instance().appendReceived(...)（原 SQL 留在注释里）
//        fopen("Addr.add")              → fopen(pzDataFile("Addr.add"))（pzpaths.h，同 pzdecode.cpp）
//   3. 原 CPzAppDlgDlg 的串口缓冲区 / 计数（iii、HaveData、Int、jishubao、combuf、
//      ReceBuf、tempbuf、point、att、jishuzuwang、alllen）已经是 PzProtocol 的成员
//      （pzprotocol.h 第 141~155 行，对应原 PzAppDlgDlg.h 第 114~122 行），
//      这里直接用成员名，不再另外定义、也不 extern。
//   4. 调用别人实现的方法（decodeFunc / jiaoYan / sendHuiZhi / sendZuwang /
//      decideIfNeed / qixiang）一律按 pzprotocol.h 里的名字调用，本文件不重复实现。
//   5. 原 OnComMsg 里的 HexToUnicodeString 在原工程是 CPzAppDlgDlg 的成员；Qt 版
//      pzresend.cpp / pzdecode.cpp 各自有一份文件级实现（两个都在匿名 namespace 里，
//      本文件看不到）。这里按 pzdecode.cpp 的做法在本文件内再放一份文件级 static
//      实现，函数体与原第 3349~3360 行逐行一致。
//   6. 原 VC6 的 MessageBox 第二/三参数（标题、按钮）在原代码里全部没有，默认即
//      MB_OK + "提示"，Qt 版直接变成提示栏文字，语义不变。
// ============================================================================

#include "pzprotocol.h"

#include "pzcan.h"
#include "pzdata.h"
#include "pzmsgdb.h"
#include "pzpaths.h"

#include <QByteArray>
#include <QString>

#include <cstdio>
#include <cstring>

namespace {

// ---------------------------------------------------------------------------
// 原 CPzAppDlgDlg::HexToUnicodeString（PzAppDlgDlg.cpp 第 3349~3360 行）
//   原：void HexToUnicodeString(const unsigned char *src,int src_len,CString *dest)
//   OnComMsg 用它把整帧字节转成大写十六进制串，作为 MsgContent 存进数据库。
//   Qt 版与 pzdecode.cpp 的 pzHexToUnicodeString 完全一致（各自文件级 static）。
// ---------------------------------------------------------------------------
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

} // namespace

// ============================================================================
// 原 CPzAppDlgDlg::OnOnCommMscomm1()（第 2738~2758 行）
//   + CPzAppDlgDlg::ReciveCom(WPARAM wp, LPARAM lp)（第 2760~2819 行）
//
// 原程序是 MSComm 控件事件 → 每收到 1 字节就 ::SendMessage(WM_COMM_RXCHAR, byte)
// → ON_MESSAGE(WM_COMM_RXCHAR,ReciveCom) → ReciveCom 往 combuf[Int] 里拼包，
// 拼满一包后 this->SendMessage(WM_COMM_CHULI,point) → ON_MESSAGE(WM_COMM_CHULI,Dispose)。
// Qt 版由 PzSerial::dataReceived(readyRead) 一次带回整批字节，函数体把两个原函数
// 合成一个：外层遍历字节（原 OnOnCommMscomm1 的 for 循环），内层是原 ReciveCom 的
// 完整函数体；原两条 Windows 消息改为直接函数调用（SendMessage 本来就是同步的，
// 调用顺序与原来完全一致）。
// ============================================================================
void PzProtocol::reciveCom(const QByteArray &data)
{
	// TODO: Add your control notification handler code here
	// 原：VARIANT variant_inp; COleSafeArray safearray_inp; long i=0; int len;
	//     unsigned char rxdata[1024];
	// 原：if(this->m_mscomm1.GetCommEvent()==2)
	//     {
	//         variant_inp=this->m_mscomm1.GetInput();
	//         safearray_inp=variant_inp;
	//         len=safearray_inp.GetOneDimSize();
	//         for(i=0;i<len;i++)
	//         {
	//             safearray_inp.GetElement(&i,&rxdata[i]);
	//             ::SendMessage(this->m_hWnd,WM_COMM_RXCHAR, rxdata[i], (LPARAM)0);
	//         }
	//     }
	// 移植：Qt 的 QSerialPort::readyRead 只在“收到数据”时触发，等价于 CommEvent==2；
	//       GetInput/GetOneDimSize 由入参 data 提供（rxdata[i] 即 data.at(i)）。
	long i=0;
	int len;
	len=data.size();//原 len=safearray_inp.GetOneDimSize();
	for(i=0;i<len;i++)
	{
		unsigned char wp=(unsigned char)data.at((int)i);//原 rxdata[i]，即 WM_COMM_RXCHAR 的 wParam

		// ====================================================================
		// 原 CPzAppDlgDlg::ReciveCom(WPARAM wp, LPARAM lp)（第 2760~2819 行）
		// 下面这些 static 局部量在循环里同样只初始化一次，等价于原函数的函数级 static。
		// ====================================================================
		static char Int_Flag=0;
		union  c
		{
			unsigned int  a;
			unsigned char b[2];
		};
		static union c d;
		combuf[Int][point]=wp;
		point++;
		if(Int_Flag)//eb90已经收到
		{	
			if(point==4)
			{
				d.b[0]=combuf[Int][2];//
				d.b[1]=combuf[Int][3];//
				if((d.a>400)||(d.a==0))//
				{
					point=0;
					Int_Flag=0;
				}
				else
				{
					d.a+=2;
				}
			}
			else if(point==d.a)//
			{
				Int++;
				Int=(Int+4)%4;//
				Int_Flag=0;//
				point=0;//
				HaveData++;//
				// 原：this->SendMessage(WM_COMM_CHULI,point);//
				//     → ON_MESSAGE(WM_COMM_CHULI,Dispose)，SendMessage 是同步的，
				//       这里直接调用，时序不变（Dispose 只用 combuf[iii]，wp/lp 无用）。
				dispose((unsigned char *)0,(int)point);//
			}
		}
		else
		{
			if(point==2)
			{
				if((combuf[Int][0]==0xEB)&&(combuf[Int][1]==0x90))//
				{
					Int_Flag=1;
				}
				else if(combuf[Int][1]==0xEB)//
				{
					combuf[Int][0]=0xEB;
					point=1;
					Int_Flag=0;
				}
				else
				{
					point=0;
					Int_Flag=0;
				}
			}
		}
	}
}

//////////////////////////////////////////////////////////////////////////////
//名称：BaoWenPanduan
//功能：报文判断
//日期：
/////////////////////////////////////////////////////////////////////////////
QString PzProtocol::baoWenPanduan(int flag)//2015-7-10
{
	QString str;
	switch(flag)
	{
		case 2://系统对时：年超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("系统对时：年超界");
			}
			else
			{
				str=QStringLiteral("System time setting：year error");
			}
			break;
		}
		case 3://系统对时：月超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("系统对时：月超界");
			}
			else
			{
				str=QStringLiteral("System time setting：month error");
			}
			break;
		}
		case 4://系统对时：日超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
			    str=QStringLiteral("系统对时：日超界");
			}
			else
			{
				str=QStringLiteral("System time setting：day error");
			}
			break;
		}
		case 5://系统对时：时超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
			    str=QStringLiteral("系统对时：时超界");
			}
			else
			{
				str=QStringLiteral("System time setting：hour error");
			}
			break;
		}
		case 6://系统对时：分超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("系统对时：分超界");
			}
			else
			{
				str=QStringLiteral("System time setting：minute error");
			}
			break;
		}
		case 7://系统对时：秒超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("系统对时：秒超界");
			}
			else
			{
				str=QStringLiteral("System time setting：second error");
			}
			break;
		}
		case 8://系统对时：延时超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("系统对时：延时超界");
			}
			else
			{
				str=QStringLiteral("System time setting：delay time error");
			}
			break;
		}
		case 201://指挥员规定：战斗类型超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("指挥员规定：战斗类型错误");
			}
			else
			{
				str=QStringLiteral("Commander’s criteria：Combat type error");
			}
			break;
		}
		case 202://指挥员规定：弹种超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("指挥员规定：弹种错误");
			}
			else
			{
				str=QStringLiteral("Commander’s criteria：Rocket type error");
			}
			break;
		}
		case 203://指挥员规定：弹药限额超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("指挥员规定：弹药限额错误");
			}
			else
			{
				str=QStringLiteral("Commander’s criteria：Ammo quota error");
			}
			break;
		}
		case 204://指挥员规定：基准射向超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("指挥员规定：基准射向错误");
			}
			else
			{
				str=QStringLiteral("Commander’s criteria：Reference fire direction error");
			}
			break;
		}
		case 901://通报目标：目标性质超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：目标性质错误");
			}
			else
			{
				str=QStringLiteral("Designate target：Target classification error");
			}
			break;
		}
		case 902://通报目标：年超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
			    str=QStringLiteral("通报目标：年超界");
			}
			else
			{
				str=QStringLiteral("Designate target：year error");
			}
			break;
		}
		case 903://通报目标：月超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：月超界");
			}
			else
			{
				str=QStringLiteral("Designate target：month error");
			}
			break;
		}
		case 904://通报目标：日超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：日超界");
			}
			else
			{
				str=QStringLiteral("Designate target：day error");
			}
			break;
		}
		case 905://通报目标：时超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：时超界");
			}
			else
			{
				str=QStringLiteral("Designate target：hour error");
			}
			break;
		}
		case 906://通报目标：分超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：分超界");
			}
			else
			{
				str=QStringLiteral("Designate target：minute error");
			}
			break;
		}
		case 907://通报目标：秒超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：秒超界");
			}
			else
			{
				str=QStringLiteral("Designate target：second error");
			}
			break;
		}
		case 908://通报目标：坐标数据超界
		case 909://通报目标：坐标数据超界通报目标：坐标数据超界
		case 910://通报目标：坐标数据超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：坐标数据超界");
			}
			else
			{
				str=QStringLiteral("Designate target：coordinates error");
			}
			break;
		}
		case 911://通报目标：重要性超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("通报目标：重要性错误");
			}
			else
			{
				str=QStringLiteral("Designate target：Target importance error");
			}
			break;
		}
		case 1001://阵地坐标：阵地类型超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("阵地坐标：阵地类型错误");
			}
			else
			{
				str=QStringLiteral("Designate target：Position type error");
			}
			break;
		}
		case 1002://阵地坐标：阵地编号超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("阵地坐标：阵地编号错误");
			}
			else
			{
				str=QStringLiteral("Designate target：Serial Num. error");
			}
			break;
		}
		case 1003://阵地坐标：坐标数据超界
		case 1004://阵地坐标：坐标数据超界
		case 1005://阵地坐标：坐标数据超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("阵地坐标：坐标数据错误");
			}
			else
			{
				str=QStringLiteral("Designate target：coordinates error");
			}
			break;
		}
		case 1201://安全区：安全区编号超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("安全区：安全区编号错误");
			}
			else
			{
				str=QStringLiteral("Safety zone：Serial Num. error");
			}
			break;
		}
		case 1202://安全区：坐标数据超界
		case 1203://安全区：坐标数据超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("安全区：坐标数据错误");
			}
			else
			{
				str=QStringLiteral("Safety zone：coordinates error");
			}
			break;
		}
		case 1401://保障点：保障点类型超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("保障点：保障点类型错误");
			}
			else
			{
				str=QStringLiteral("Support point：type error");
			}
			break;
		}
		case 6101://计划内/外射击口令：决定诸元超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：决定诸元错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Determine data mode error");
			}
			break;
		}
		case 6102://计划内/外射击口令：阵地类型超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：阵地类型错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Position type error");
			}
			break;
		}
		case 6103://计划内/外射击口令：阵地编号超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：阵地编号错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Serial Num. of position error");
			}
			break;
		}
		case 6104://计划内/外射击口令：目标个数超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：目标个数错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Target_num error");
			}
			break;
		}
		case 6105://计划内/外射击口令：弹种超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：弹种错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Rocket type error");
			}
			break;
		}
		case 6106://计划内/外射击口令：总弹数超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：总弹数错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Rockets per launcher error");
			}
			break;
		}
		case 6107://计划内/外射击口令：发射方式超界
		{
			if(pzSysConfig()->lang_flg-1==0)
			{
				str=QStringLiteral("计划内/外射击口令：发射方式错误");
			}
			else
			{
				str=QStringLiteral("Scheduled/Unscheduled fire：Firing Mode error");
			}
			break;
		}
		default:
			break;
	}
    return str;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：处理COM消息，串口信息
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::onComMsg(unsigned char *buf, int len)
{
	int i=0;
	BYTE cmdcode; 
   // CWnd *pWnd = NULL;
    // HWND hWnd = NULL;          ← 原局部量只服务于 FindWindow，Qt 版删除
	unsigned char endunit;
	QString sql,maxid_sql,msgcontent;
	unsigned int newid;


//   云水静2011-7-17加
	QString str="",mess;
	unsigned char* temp;
	unsigned char* pmsg;	
	int l;
	int flag=0;	

	// 原：len = (UINT)lp;//长度
	//     temp = (unsigned char*)wp;
	// 移植：长度与数据分别来自入参 len / buf。
	l = len;//长度
	temp = buf;
	pmsg = new unsigned char [l];
	memset(pmsg, 0, l);
	memcpy(pmsg, temp, l);//复制数据
		
	if((pmsg[0]==0xeb)&&(pmsg[1]==0x90))  //指挥车发来
	{
		cmdcode=((pmsg[6]/16)*10)+(pmsg[6]%16);
		endunit=((pmsg[5]/16)*10)+(pmsg[5]%16);
		// 原：HexToUnicodeString(pmsg,len-1,&msgcontent);
		pzHexToUnicodeString(pmsg,l-1,&msgcontent);
		// 原：try { … } catch(_com_error e) { … }
		//      Qt 版没有 ADO 异常，appendReceived 返回 false 即等价于原来 catch 到的错误。
		{
			//加入共享内存写入
			flag=decodeFunc(pmsg);//原：flag=DecodeFunc(pmsg);
			if(flag!=0)
			{
				// 原程序这里再声明一个 CString str，遮蔽上面同名的外层 str（照抄，不改名）
				QString str;
				str=baoWenPanduan(flag);//判断报文是否有误，有误的话不保存，2015-7-10（原：str=BaoWenPanduan(flag);）
				emit statusMessage(str);//原 AfxMessageBox(str);
				return;
			}
			/* 原程序用 ADO 连 Access 的 msg.mdb，取最新序号→删重→插入（原注释里的
			   “取最新的xh / 删除重复的xh值 / 插入新的数据”分段标记一并保留如下）：
			   取最新的xh：
				   if (theApp.m_pRecordset->State) theApp.m_pRecordset->Close();
				   theApp.m_pRecordset->Open((_variant_t)_T("select xh as lastxh from Recmsg where id=(select max(id) from Recmsg)"),\
					   _variant_t((IDispatch*)theApp.m_pConnection,true),adOpenStatic,adLockOptimistic,adCmdText);
				   if(!theApp.m_pRecordset->adoEOF) 
				   {
					   newid=((long)theApp.m_pRecordset->GetCollect("lastxh")%MAX_ITEM)+1;
				   }
				   else newid=1;
				   if (theApp.m_pRecordset->State) theApp.m_pRecordset->Close();
			   删除重复的xh值：
				   sql.Format(_T("delete from Recmsg where xh=%d"),newid);
				   theApp.m_pConnection->Execute((_bstr_t)sql,NULL,adCmdText);
			   插入新的数据：
				   sql.Format(_T("insert into Recmsg (xh,CmdCode,RecTime,SendUnit,MsgContent)\
				   values(%d,%d,NOW(),'%02d','"),newid,cmdcode,endunit);
				   sql=sql+msgcontent+"');";
				   theApp.m_pConnection->Execute((_bstr_t)sql,NULL,adCmdText);
			   原 SQL 里的 xh 是 (max(id) 的 xh % MAX_ITEM)+1，即 150 条环形覆盖；
			   Qt 版统一由 PzMsgDb::appendReceived 完成"取号 + insert into Recmsg"（见 pzmsgdb.cpp）。*/
			if(!PzMsgDb::instance().appendReceived((int)cmdcode, QString::number((int)endunit).rightJustified(2,QLatin1Char('0')), msgcontent))
			{
				QString stemp;
				if((pzSysConfig()->lang_flg-1==0))
				{
					// 原：stemp.Format(_T("插入报文出错%s"), e.ErrorMessage());
					stemp=QStringLiteral("插入报文出错")+PzMsgDb::instance().lastError();
				}
				else
				{
					// 原：stemp.Format(_T("Message error!%s"), e.ErrorMessage());
					stemp=QStringLiteral("Message error!")+PzMsgDb::instance().lastError();
				}			
				emit statusMessage(stemp);//原 AfxMessageBox(stemp);//e.Description()
			}	
		}	
	}
	// 原：delete[] pmsg;
	delete[] pmsg;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入安全区
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertSafe(SafeArea_DATA mySafe)//
{
	// 原：BYTE mm =usedata->usedata_num.safe_data_num;
	BYTE mm =pzUseData()->usedata_num.safe_data_num;             
	BYTE buff1,buff2;
	buff1=mySafe.Safe_code;//按安全区编号区分
	for(int i=0;i<mm;i++)
	{		
		buff2=pzUseData()->safe_data[i].Safe_code;
		if(buff2==buff1) 
		{ 	
			pzUseData()->safe_data[i]=mySafe;
			return;
		}
	}
	pzUseData()->usedata_num.safe_data_num=mm+1;
	pzUseData()->safe_data[mm]=mySafe;

	return ;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入通报目标
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertTarget(TARGET myTar)//
{
	QString str1,str2;
	int mm =pzSys()->id_num.TARGET_ID;
	char buff1[5]={0};
	char buff2[5]={0};
	memcpy(buff1,myTar.TGT_Code,4);
	buff1[4]='\0';
	str1=QString::fromLocal8Bit(buff1);//原 str1=buff1;
	for(int i=0;i<mm;i++)
	{		
		memcpy(buff2,pzSys()->target[i].TGT_Code,4);
		
		buff2[4]='\0';
		str2=QString::fromLocal8Bit(buff2);//原 str2=buff2;
		if(str2==str1) 
		{ 		
			pzSys()->target[i]=myTar;	
			return;
		}
	}
	pzSys()->id_num.TARGET_ID=mm+1;
	pzSys()->target[mm]=myTar; 
 	return ;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入校正点数据
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertJzd(JZDOT_DATA myJzd)//
{
	QString str1,str2;
	BYTE mm =pzUseData()->usedata_num.jzdot_data_num;             
	char buff1;
	char buff2;
	buff1=myJzd.jz_code;
	// 原：str1=buff1;（CString 的 operator=(char) 生成 1 个字符的串）
	str1=QString(QChar((unsigned char)buff1));
	for(int i=0;i<mm;i++)
	{		
		buff2=pzUseData()->jzdot_data[i].jz_code;
		str2=QString(QChar((unsigned char)buff2));//原 str2=buff2;
		if(str2==str1) 
		{ 	
			pzUseData()->jzdot_data[i]=myJzd;
			return;
		}
	}
	pzUseData()->usedata_num.jzdot_data_num=mm+1;
	pzUseData()->jzdot_data[mm]=myJzd;
	return ;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入保障点
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertBzd(BZDOT_DATA myBzd)//
{
	int mm = pzUseData()->usedata_num.bzdot_data_num;
	 
	 if(mm>3)
	 {		
		//  MessageBox(_T("保障点数目超限，如需在新位置生成，请删除旧保障点！"),_T("提示"),MB_OK);
		//  bShowBZDflag=false;
		//  return;
	 }
	for(int i=0; i<mm; i++)
	{
		if((myBzd.xyh.x ==pzUseData()->bzdot_data[i].xyh.x)&&(myBzd.xyh.y ==pzUseData()->bzdot_data[i].xyh.y)&&(myBzd.xyh.h ==pzUseData()->bzdot_data[i].xyh.h))   
		{			 
			pzUseData()->bzdot_data[i]=myBzd;
			return ;			           
		}		 
	 }
	 pzUseData()->usedata_num.bzdot_data_num =mm+1;
	 pzUseData()->bzdot_data[mm] =myBzd;
	 return;

}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入本炮坐标
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertGunUnit(MY_POSITION myPos)//
{
	int mm =pzSys()->id_num.MY_POSITION_ID;
	
    unsigned char cZhanCode;            
	// 原：cZhanCode = mypos.station_code;
	//     这里 mypos 是原 CPzAppDlgDlg 的成员（PzAppDlgDlg.h 第 58 行），不是形参 myPos，
	//     属原程序笔误；两个调用点（decodeFunc / reWrite）传进来的实参都叫 mypos 且刚被赋值，
	//     所以两者取值相同，Qt 版按等价语义改用形参 myPos。
	cZhanCode = myPos.station_code;
	for(int i=0;i<mm;i++)
	{
		if(pzSys()->position[i].station_code==cZhanCode) 
		{   
			  pzSys()->position[i]=myPos;
		      return ;			 
		}
	}
	pzSys()->id_num.MY_POSITION_ID=mm+1;
    pzSys()->position[mm]=myPos; 
	return ;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入遮蔽顶
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertZBD(ZBD_DATA myZbd)//
{
	int mm= pzUseData()->usedata_num.zbd_data_num;
	QString str,str1;
	for(int i=0;i<mm;i++)
	{
		str.sprintf("%d",myZbd.zb_code);//原 str.Format(_T("%d"),myZbd.zb_code);
		str1.sprintf("%d",pzUseData()->zbd_data[i].zb_code);//原 str1.Format(_T("%d"),usedata->zbd_data[i].zb_code);
		if(str==str1) 
		{ 
			pzUseData()->zbd_data[i]=myZbd;
			return ;
		}		
	}
	pzUseData()->usedata_num.zbd_data_num= mm+1;
	pzUseData()->zbd_data[mm]=myZbd;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：/插入通报预选阵地
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertPrepos(PRE_POSITION myPrePos)
{
	int mm=pzSys()->id_num.PRE_POSITION_NUM;
	QString str,str1;
	for(int i=0;i<mm;i++)
	{
		// 原：str.Format((_T("%d)),(_T(%d")),myPrePos.POS_type,myPrePos.POS_ON);  //091013new add
		//     原工程的格式串本身就是坏的（见交付说明“原程序 bug”），照抄不改。
		str.sprintf("%d)),(_T(%d",myPrePos.POS_type,myPrePos.POS_ON);  //091013new add
		// 原：str1.Format((_T("%d)),(_T(%d")),sys->pre_position[i].POS_type,sys->pre_position[i].POS_ON);
		str1.sprintf("%d)),(_T(%d",pzSys()->pre_position[i].POS_type,pzSys()->pre_position[i].POS_ON);
		if(str==str1) 
		{ 
			pzSys()->pre_position[i]=myPrePos;
		   	return;						
		}
		
	}
	pzSys()->id_num.PRE_POSITION_NUM=mm+1;
	pzSys()->pre_position[mm]=myPrePos;
	return;
}

//////////////////////////////////////////////////////////////////////////////
//名称：
//功能：插入阵地转移数据
//日期：
/////////////////////////////////////////////////////////////////////////////
void PzProtocol::insertTrans(POS_ZY_KL myposzy)//
{
    unsigned char zy_unit;//转移单位
	zy_unit = myposzy.zy_unit;

	pzSys()->pos_zy[1] = myposzy;///都放到1数组里面，用来画图

  /*  if(zy_unit ==0x10)
	{
		sys->pos_zy[1] = myposzy;
		
	}
    if(zy_unit ==0x20)
	{
		sys->pos_zy[2] = myposzy;
		
	}   
	if(zy_unit ==0x30)
	{
		sys->pos_zy[3] = myposzy;
		
	}*//////2017-11-29 delete
//-------------------------20090619-----------------------------------------------------
/*	if(zy_unit ==0x40)
	{
		sys->bty4_zy = posZykl;
		sys->bty4_zy.dot[sys->bty4_zy.dot_num].x=pos.xyh.x;
        sys->bty4_zy.dot[sys->bty4_zy.dot_num].y=pos.xyh.y;
		sys->bty4_zy.dot[sys->bty4_zy.dot_num].h=pos.xyh.h;
		sys->bty4_zy.dot_num=sys->bty4_zy.dot_num+1;
	}*/
//----------------------------------------------------------------------------------
   
}

void PzProtocol::dispose(unsigned char *buf, int len)//此函数将不是本单位的数据剔除掉，拼接出完整的信息并发送消息给数据库操作
{
	// 原 Dispose(WPARAM wp,LPARAM lp)：wp/lp（即本函数的 buf/len）在原实现里从头到尾
	// 都没有被使用——数据一律取自共享缓冲 combuf[iii] / ReceBuf，这里照样保留形参不用。
	unsigned char huizhi,yuejiyufou,bwaddress,JiaoOk,bao_wen_hao,we_wanted;
	unsigned char flag,jixu,baoshu,baohao,yhaishil,HaveBw,bcc,bcc1;
	unsigned int changdu,i,j,jx;
	// 原：unsigned char yingdw,liandw,paodw,send[3];
	//     原程序在 Addr.add 打不开时直接用这三个未初始化值（未定义行为），这里按
	//     pztxframe.cpp 的同一处理在声明时置 0；文件存在时行为与原来完全一致。
	unsigned char yingdw=0,liandw=0,paodw=0,send[3];
	// 原：CWnd *pWnd = NULL;  HWND hWnd = NULL;   ← 只服务于 FindWindow，Qt 版删除
	FILE *fp;
	// 原：fp=fopen("Addr.add","r");
	fp=fopen(pzDataFile(QStringLiteral("Addr.add")).toLocal8Bit().constData(),"r");
	if(fp)
	{
		// 原：fscanf(fp,"%x-%x-%x",&yingdw,&liandw,&paodw);
		//     原写法用 %x（4 字节）往 unsigned char 变量里写，是越界写（原程序隐藏 bug），
		//     这里先读进 unsigned int 再截断赋值，取值与文件内容一致（同 pzdecode.cpp）。
		unsigned int yingdw_w=0,liandw_w=0,paodw_w=0;
		fscanf(fp,"%x-%x-%x",&yingdw_w,&liandw_w,&paodw_w);
		yingdw=(unsigned char)yingdw_w;
		liandw=(unsigned char)liandw_w;
		paodw=(unsigned char)paodw_w;
		fclose(fp);
	}	
    HaveBw=0;
	yuejiyufou=0;
	if (HaveData>0)
	{
		huizhi=(combuf[iii][5]&0xf0);//数据源头
		bao_wen_hao=combuf[iii][6]&0xff;
//		if(yuejiyufou==1)//yueji
//		{
			if(huizhi==0)
			{
				bwaddress=1;//营指挥车
			}
			else
			{
				bwaddress=2;//连指挥车
			}
//		}
		JiaoOk=jiaoYan(iii);//原 JiaoOk=Jiao_Yan(iii);
		if(JiaoOk)
		{
			if((bao_wen_hao!=41)&&(bao_wen_hao!=21)&&(bao_wen_hao!=67)&&(bao_wen_hao!=129)&&(bao_wen_hao!=1)&&(bao_wen_hao!=5)&&(bao_wen_hao!=6)&&(bao_wen_hao!=177)&&(bao_wen_hao!=70))
				{
					if(yuejiyufou==0)//feiyueji
					{
						sendHuiZhi(bao_wen_hao,2,JiaoOk);//原 Send_HuiZhi(bao_wen_hao,2,JiaoOk);
					}
					else if(yuejiyufou==1)//yueji
					{
						sendHuiZhi(bao_wen_hao,bwaddress,JiaoOk);//原 Send_HuiZhi(bao_wen_hao,bwaddress,JiaoOk);
					}
					jixu=1;
					flag=TRUE;
				}
				else if((bao_wen_hao==21)||(bao_wen_hao==6))
				{
					jixu=1;
					flag=TRUE;
				}
				else if(bao_wen_hao==54)//收到指挥车结束导航命令
				{
					send[0]=0xA9;
					send[1]=0xF7;
					if(pzSys()->define.dantype==2)///BRE3A
					{
						send[2]=0xbe;
					}
					else if(pzSys()->define.dantype==3||pzSys()->define.dantype==4)//2014-12-4   BRE6/BRE8
					{
						send[2]=0x37;
					}
			//		CanMessage.CanSendMessage(0,0,0x20,send,3);
					YCHJ_APP_OBJ pSend;
					memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
					pSend.CANInd=0;
					pSend.Level=0;
					pSend.Source=0;
					pSend.Aim[5]=1;//0010,0000：GNSS定位装置
					pSend.DataLen=3;
					memcpy(pSend.Data,send,3);
		
					if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
					{
						emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
					}

				}
				else if(bao_wen_hao==53)//收到指挥车转移口令
				{
					send[0]=0xA9;
					send[1]=0xF6;
					if(pzSys()->define.dantype==2)//BRE3A
					{
						send[2]=0xbe;
					}
					else if(pzSys()->define.dantype==3||pzSys()->define.dantype==4)//2014-12-4   BRE6/BRE8
					{
						send[2]=0x37;
					}
				//	CanMessage.CanSendMessage(0,0,0x20,send,3);
					YCHJ_APP_OBJ pSend;
					memset(&pSend,0,sizeof(YCHJ_APP_OBJ));
					pSend.CANInd=0;
					pSend.Level=0;
					pSend.Source=0;
					pSend.Aim[5]=1;//0010,0000：GNSS定位装置
					pSend.DataLen=3;
					memcpy(pSend.Data,send,3);
		
					if(PzCan::instance().send(pSend)!=true)//设备类型号 USBcan2,为4，设备索引号,对应已经打开的设备，为0（原：YCHJ_SendString(4,0,pSend)!=1）
					{
						emit statusMessage(QStringLiteral("send data error!"));//原 AfxMessageBox(_T("send data error!"));
					}
				}
				else if(bao_wen_hao==41)
				{
					QString mess;
					if((pzSysConfig()->lang_flg-1==0))
					{
						mess=QStringLiteral("收到回执!");
					}
					else
					{
						mess=QStringLiteral("Receive Receipt!");		
					}
					// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
					//     if(hWnd!=NULL)//窗口已经创建
					//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
					emit statusMessage(mess);
					flag=FALSE;
					jixu=0;
				}
				else if(bao_wen_hao==67)/////收到指挥车组网命令
				{
					jishuzuwang++;					
					sendZuwang(jishuzuwang,bwaddress);	//上报组网信息（原 Send_Zuwang(jishuzuwang,bwaddress);）
				}
				else if(bao_wen_hao==129)
				{
					QString mess;
					if((pzSysConfig()->lang_flg-1==0))
					{
						mess=QStringLiteral("电台设置成功!");
					}
					else
					{
						mess=QStringLiteral("Radio setting OK!");		
					}
					// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
					//     if(hWnd!=NULL)//窗口已经创建
					//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
					emit statusMessage(mess);
					flag=FALSE;
					jixu=0;
				}
				else if(bao_wen_hao==111)
				{					
					if((pzSysConfig()->lang_flg-1==0))
					{
						emit statusMessage(QStringLiteral("通控器正常!"));//原 MessageBox(_T("通控器正常!"));
					}
					else
					{
						emit statusMessage(QStringLiteral("Communication controller OK!"));//原 MessageBox(_T("Communication controller OK!"));
					}
					flag=FALSE;
					jixu=0;
				}		
				else if(bao_wen_hao==177)
				{
					QString mess;
					if((pzSysConfig()->lang_flg-1==0))
					{
						mess=QStringLiteral("炮车与通控器信息同步!");
					}
					else
					{
						mess=QStringLiteral("Launcher and Communication controller are in-phase!");		
					}
					// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
					//     if(hWnd!=NULL)//窗口已经创建
					//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
					emit statusMessage(mess);
					jixu=0;
					flag=FALSE;
				}			
				else if((bao_wen_hao==1)||(bao_wen_hao==5)||(bao_wen_hao==70))
				{
					emit statusMessage(QStringLiteral("指挥车发来多余的报文!"));//原 MessageBox(_T("指挥车发来多余的报文!"));
					flag=FALSE;
					jixu=0;
				}
		}
		else
		{
			if(yuejiyufou==0)//feiyueji
			{
				sendHuiZhi(bao_wen_hao,2,JiaoOk);//原 Send_HuiZhi(bao_wen_hao,2,JiaoOk);//
			}
			else if(yuejiyufou==1)//yueji
			{
				sendHuiZhi(bao_wen_hao,bwaddress,JiaoOk);//原 Send_HuiZhi(bao_wen_hao,bwaddress,JiaoOk);
			}				
			if((pzSysConfig()->lang_flg-1==0))
			{
				emit statusMessage(QStringLiteral("收到报文有误!"));//原 MessageBox(_T("收到报文有误!"));//
			}//
			else
			{
				emit statusMessage(QStringLiteral("Receive message error!"));	//原 MessageBox(_T("Receive message error!"));	//
			}
			flag=FALSE;
			jixu=0;
		}
		if(jixu)//
		{
			changdu=2+combuf[iii][2]+combuf[iii][3]*256;//校验和与eb,90全部之和
			///////////////////////
			baoshu=combuf[iii][7];
			baohao=combuf[iii][8];
			///////////////////////
			if(combuf[iii][8]==0x01)//diyibao
			{
				memset(&ReceBuf[0],0,2400);//
				alllen=0;
				jishubao=1;
				ReceBuf[5]=combuf[iii][5];
				yhaishil=ReceBuf[5];
				bao_wen_hao=combuf[iii][6];
				alllen+=(changdu-5);
				memcpy(&ReceBuf[7],&combuf[iii][11],changdu-5);
			}
			else
			{
				jishubao++;
				jx=alllen;
				alllen+=(changdu-12);
				memcpy(&ReceBuf[jx],&combuf[iii][11],changdu-12);
			}
			if(jishubao!=baohao)//
			{
				jishubao=0;			
			}
			else
			{
				if(baoshu==baohao)//
				{
					if(jishubao==baoshu)//
					{
						jishubao=0;
						ReceBuf[0]=0xeb;
						ReceBuf[1]=0x90;
						alllen--;//将校验码算进去
						ReceBuf[2]=alllen;
						ReceBuf[3]=alllen>>8;
						ReceBuf[4]=liandw<<4|paodw;
						ReceBuf[6]=bao_wen_hao;
//						ReceBuf[9]=alllen-10;
//						ReceBuf[10]=(alllen-10)>>8;
						bcc=ReceBuf[2];
						for(j=0;j<alllen-2;j++)
						{
							bcc+=ReceBuf[j+3];
						}
						bcc1=~bcc+1;
						ReceBuf[alllen+1]=bcc1;//
						alllen=0;
						HaveBw=1;	//			
					}
					else
					{
						jishubao=0;
						emit statusMessage(QStringLiteral("数据丢包!"));//原 MessageBox(_T("数据丢包!"));//
					}
				}
			}
		}
		iii++;
		iii=(iii+4)%4;
		HaveData--;
	}
	if(HaveBw&&flag)//
	{
		HaveBw=0;
		we_wanted=decideIfNeed();//收到（原 Decide_If_Need();）
		if(we_wanted)
		{
			if(bao_wen_hao==36)//收到指挥车暂停射击命令
			{
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("收到指挥车暂停射击命令!"));//原 MessageBox(_T("收到指挥车暂停射击命令!"));
					mess=QStringLiteral("收到指挥车暂停射击命令!");
				}
				else
				{
					emit statusMessage(QStringLiteral("Receive Suspend fire!"));//原 MessageBox(_T("Receive Suspend fire!"));
					mess=QStringLiteral("Receive Suspend fire!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}
			else if(bao_wen_hao==37)//收到指挥车停止射击命令
			{			
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("收到指挥车停止射击命令!"));//原 MessageBox(_T("收到指挥车停止射击命令!"));
					mess=QStringLiteral("收到指挥车停止射击命令!");
				}
				else
				{
					emit statusMessage(QStringLiteral("Receive Stop Fire!"));//原 MessageBox(_T("Receive Stop Fire!"));
					mess=QStringLiteral("Receive Stop Fire!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}
			else if(bao_wen_hao==38)//收到指挥车战斗结束命令
			{
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("收到指挥车战斗结束命令!"));//原 MessageBox(_T("收到指挥车战斗结束命令!"));
					mess=QStringLiteral("收到指挥车战斗结束命令!");
				}
				else
				{
					emit statusMessage(QStringLiteral("Receive End combat!"));//原 MessageBox(_T("Receive End combat!"));
					mess=QStringLiteral("Receive End combat!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}	
			else if(bao_wen_hao==53)//收到指挥车开始转移命令
			{				
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("收到指挥车开始转移命令!"));//原 MessageBox(_T("收到指挥车开始转移命令!"));
					mess=QStringLiteral("收到指挥车开始转移命令!");
				}
				else
				{
					emit statusMessage(QStringLiteral("Receive Start transfer!"));//原 MessageBox(_T("Receive Start transfer!"));
					mess=QStringLiteral("Receive Start transfer!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}	
			else if(bao_wen_hao==7)//qixiang
			{
				qixiang();
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					emit statusMessage(QStringLiteral("气象报文接收完毕!"));//原 MessageBox(_T("气象报文接收完毕!"));
					mess=QStringLiteral("气象报文接收完毕!");
				}
				else
				{
					emit statusMessage(QStringLiteral("Receive AR meteorological message finish!"));//原 MessageBox(_T("Receive AR meteorological message finish!"));
					mess=QStringLiteral("Receive AR meteorological message finish!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}
			else if(bao_wen_hao==67)//收到指挥车组网命令
			{
				QString mess;
				if((pzSysConfig()->lang_flg-1==0))
				{
					mess=QStringLiteral("收到指挥车组网命令!");
				}
				else
				{
					mess=QStringLiteral("Receive report of Networking!");	
				}
				// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
				//     if(hWnd!=NULL)//窗口已经创建
				//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
				emit statusMessage(mess);
			}
			else 
			{
				//数据分解完后发送此消息
				i=(ReceBuf[2]|(ReceBuf[3]<<8))+2;
				// 原：this->SendMessage(WM_USER_COMMESSAGE,(LPARAM)ReceBuf,i);
				//     → ON_MESSAGE(WM_USER_COMMESSAGE,OnComMsg)
				onComMsg(ReceBuf,(int)i);
			}			
		}
		else
		{
			QString mess;
			if((pzSysConfig()->lang_flg-1==0))
			{
				mess=QStringLiteral("收到通信控制器发来的数据,但没有本炮内容!");
			}
			else
			{
				mess=QStringLiteral("Receive data of Communication Controller,but no this launcher content!");	
			}
			// 原：HWND hWnd = ::FindWindow(NULL, _T("StatusDlg"));
			//     if(hWnd!=NULL)//窗口已经创建
			//     { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
			emit statusMessage(mess);
		}	
	}
}
