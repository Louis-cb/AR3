// ============================================================================
// pzcanparse.cpp —— 原 CPzAppDlgDlg 的「CAN 收帧 / 拆帧」三条函数逐行平移
//
//   原 PzAppDlgDlg.cpp 第 1211..1245 行  CPzAppDlgDlg::OnCanMsg(WPARAM,LPARAM)
//        → PzProtocol::onCanMsg(const QVector<YCHJ_APP_OBJ> &frames)
//   原 PzAppDlgDlg.cpp 第 1251..1400 行  CPzAppDlgDlg::DealWithLength(...)
//        → PzProtocol::dealWithLength(unsigned char, unsigned char, int)
//   原 PzAppDlgDlg.cpp 第 1402..2730 行  CPzAppDlgDlg::DealWithCanMsg(WPARAM,LPARAM)
//        → PzProtocol::dealWithCanMsg(const QVector<YCHJ_APP_OBJ> &frames)
//   （原文第 2731~2737 行已经是 BEGIN_EVENTSINK_MAP(...) 那段消息映射，不属于
//     DealWithCanMsg，没有平移。）
//
// 迁移原则：只换平台，不换逻辑
//   * 分支顺序、字节偏移、循环边界、magic 值（0x41/0x50/0xAA/0x54/0xa9…）、
//     每一行注释全部照抄；
//   * sys->xxx / sysconfig->xxx / usedata->xxx
//        → pzSys()->xxx / pzSysConfig()->xxx / pzUseData()->xxx
//   * CString → QString；报文里的二进制仍然走 unsigned char*/memcpy/memset（原样保留）
//   * lang[0].MenuUnit[26][sysconfig->lang_flg-1]
//        → LanguageManager::instance().entry("mainpage", 26)
//     （language.cpp 的节顺序与原 ReadIniFile() 的 section[] 完全一致，
//      "mainpage" 第 26 条就是“CAN总线来的报文少字节/Missing bit of message from CAN”）
//   * ::FindWindow(NULL,_T("xxxDlg")) + pWnd->SendMessage(WM_yyy, w, l)
//        → emit requestRefresh(pzRefresh(PzPageXxx, w), l);
//   * ::FindWindow(NULL,_T("StatusDlg")) + ::SendMessage(hWnd,WM_STATUS,&mess,0)
//        → emit statusMessage(mess);
//   * CWnd* / HWND / WPARAM / LPARAM 一律不出现（只有原程序自带的两处 /* */ 注释块里
//     逐字保留了这些字样，代码里一处都没有：HANDLE 类参数全部换成 int / 信号）；
//     不需要 m_pMainWnd、不需要窗口指针。
//
// ★★ requestRefresh(which, param) 的编码（给 MainWindow 转发用）★★
//     which 高 16 位 = 目标界面（原 ::FindWindow 的窗口名，见下面 PzRefreshPage）
//     which 低 16 位 = 原 SendMessage 的 wParam
//     param          = 原 SendMessage 的 lParam
//   例：原文 hWnd=::FindWindow(NULL,_T("GunInfoDlg")); pWnd->SendMessage(WM_GUNINFO,16,2);
//       → emit requestRefresh((PzPageGunInfo<<16)|16, 2);
//       MainWindow 解出 page=GunInfo、wParam=16、lParam=2 后调用
//         WM_FIREINFO  → FireCtrl::onFireInfoMsg(wParam, lParam)
//         WM_GUNINFO   → GunInfo::onGunInfoMsg(wParam, lParam)
//         WM_GDINFO    → InitSetting::onGdInfoMsg(wParam, lParam)
//         WM_GNSSMsg   → InitSetting::onGnssMsg(wParam, lParam)
//         WM_SELFCHECK → MainWindow::dispatchSelfCheck(wParam, param)
//         WM_INITPAGE  → MainWindow::dispatchGunTilt / dispatchGunFeedback /
//                        dispatchNavigationResult（按 wParam 1/4/5 分）
//         WM_DDJS      → Ddjs 界面（原 CDdjs::OnDdjsMsg）
//         WM_STATUS    → 本移植统一走 statusMessage()，不再占 which 编号
//     这些槽在 forms/*.h 与 mainwindow.h 里都已经存在，MainWindow 只要按上表转发即可。
//
// ⚠️⚠️ 原程序里发现的缺陷（按“原封不动”要求一律保留原逻辑，只在注释里标出）⚠️⚠️
//   1) OnCanMsg 第 1221 行（DealWithCanMsg 第 1427 行同）
//        memcpy(&pBjmStu,(void*)wp,lp*sizeof(YCHJ_APP_OBJ));
//      把 lp 个 YCHJ_APP_OBJ（每个含 Data[9600]）拷进 1 个结构体，lp>1 必然写爆栈。
//      Qt 版按“只取第一帧”实现：memcpy 1 个 sizeof(YCHJ_APP_OBJ)，不再溢出；
//      并且 DealWithCanMsg 改为按 frames 逐帧遍历（原文两份都只处理了第一帧）。
//   2) OnCanMsg 长度校验失败的分支 return 前没有 delete[] pmsg —— 内存泄漏，保留原样。
//   3) DealWithLength 里 if(temp==0x54 && temp==0x00)、(temp==0x54 && temp==0x01)、
//      (temp==0x54 && temp==0x02) 恒为假（同一变量不可能既等于 0x54 又等于 0/1/2），
//      0x54 火控机/随动/药温自检的三个长度判断永远走不到。
//      （后面也没有单独的 temp==0x54 分支，所以 0x54 报文实际不做长度校验。）
//   4) case 0x53 里 FindWindow("GunInfoDlg") 之后没有判 hWnd!=NULL 就直接用 pWnd，
//      窗口没创建时空指针解引用（原程序会崩）。
//   5) case 0x54 的 case 01:/case 02: 是**八进制**常量（01==1、02==2，值上凑巧没错）。
//   6) DealWithCanMsg 里大量 `pmsg[1]-1` 直接当数组下标（pmsg[1]==0 时写成 [-1]，越界）。
//   7) 大量 `if(pmsg[1]>10 || pmsg[1]<0)`：pmsg[1] 是 unsigned char，“<0”永远为假，
//      实际只判了上界。属于原程序写法问题，保留。
//   8) 0x62/0x63 选弹分支里 fashe_num 没有在每次进入 case 时清零，只靠函数入口初始化；
//      原程序每次调用只处理一帧，所以没问题。本移植把局部量放进“每帧”的作用域，
//      同样是每帧从 0 开始（见 dealWithCanMsg 开头的说明），不改变原逻辑。
//   9) case 0xa9 / 0xF7（导航结束）里 ::FindWindow("AR3MapDlg") + MessageBox(MB_YESNO)
//      “是否启动地图”的那一段：if 分支里原程序只有两行已注释掉的 ShowWindow/
//      BringWindowToTop，else 分支里 new CAR3Map/Create 也全是注释。Qt 版地图页随主框架
//      启动就已创建（恒走 if 分支），两支都没有动作，所以整段只逐字保留成注释、不发信号。
//      （以后若要“收到 F7 就切到地图页”，那里留了一行可取消注释的 emit。）
// ============================================================================

#include "pzcan.h"        // YCHJ_APP_OBJ（放在 pzprotocol.h 之前，保证它先可见）
#include "pzprotocol.h"

#include "pzdata.h"       // pzSys() / pzSysConfig() / pzUseData() 与各设备全局量
#include "language.h"     // LanguageManager::instance().entry()（原 lang[x].MenuUnit[y]）

#include <cstring>        // memcpy / memset：原样保留

namespace {

// ---------------------------------------------------------------------------
// 原 StdAfx.h 第 161~190 行的协议小端联合体（字段顺序、字节数与原文件一致；
// 原文件用 UINT，这里写成等价的无符号类型）
// ---------------------------------------------------------------------------
union TWOINT   //2字节的整数
{
	short int     y1;
	unsigned char y2[2];
};

union TWOUINT   //2字节的整数
{
	unsigned short     y1;
	unsigned char      y2[2];
};

union FOURUINT   //4字节的无符号整数
{
	unsigned int      y1;      // 原 UINT
	unsigned char y2[4];
};

union FOURINT   //4字节的整数
{
	int           y1;
	unsigned char y2[4];
};

union  FOURLONG
{
	PZLONG a;                  // 原 long：VC6/Windows 恒为 32 位；按 pztypes.h 约定换成 PZLONG
	unsigned char b[4];
};

// ---------------------------------------------------------------------------
// requestRefresh() 的 which 高 16 位：原 ::FindWindow(NULL, _T("xxxDlg")) 的目标窗口
// （编号只是内部分配，改名/加页面不影响三个函数的逻辑）
// ---------------------------------------------------------------------------
// PzRefreshPage 枚举与 pzRefresh() 已上移到 pzprotocol.h（MainWindow 也要用）。


} // namespace

// ============================================================================
// 原：void CPzAppDlgDlg::OnCanMsg(WPARAM wp, LPARAM lp)   （第 1211~1245 行）
//
// 原文 wp = YCHJ_APP_OBJ 数组首址，lp = 帧数；函数里只取第一帧
// （memcpy(&pBjmStu,(void*)wp,lp*sizeof(YCHJ_APP_OBJ)) 把 lp 个结构体拷进 1 个，
//   是原程序的缓冲区溢出 bug，见文件头 1)）。
// Qt 版入参改成帧数组，按“只取 frames.at(0)”实现；后面的 DealWithCanMsg
// 由它自己逐帧处理（原文也是把 wp/lp 原样往下传的）。
// ============================================================================
void PzProtocol::onCanMsg(const QVector<YCHJ_APP_OBJ> &frames)
{
	// 原 int i=0;（本函数没用到，照抄保留）
	int i=0;
	// 原 CString str="",mess;（str 也没用到，照抄保留）
	QString str="",mess;
	unsigned char* pmsg;	
	int len;

		YCHJ_APP_OBJ pBjmStu;
		memset(&pBjmStu,0,sizeof(YCHJ_APP_OBJ));
		// 原文：memcpy(&pBjmStu,(void*)wp,lp*sizeof(YCHJ_APP_OBJ));   ← 缓冲区溢出 bug（文件头 1)）
		// Qt 版：只取第一帧，只拷 1 个结构体。frames 为空时保持 memset 后的全 0（等价原 lp=0）。
		if (!frames.isEmpty())
		{
			memcpy(&pBjmStu,&frames.at(0),sizeof(YCHJ_APP_OBJ));
		}
		pmsg = new unsigned char [pBjmStu.DataLen];
		memset(pmsg, 0, pBjmStu.DataLen);		///初始化为0
		memcpy(pmsg, pBjmStu.Data, pBjmStu.DataLen);		///把底层数据放入变量里面
		len = pBjmStu.DataLen;//长度


 //火控操作显示台发来
		if(dealWithLength(pmsg[0],pmsg[1],len)==1)//数据处理
		{
			// 原：mess=lang[0].MenuUnit[26][sysconfig->lang_flg-1];
			//     （0 = 中文“CAN总线来的报文少字节”，1 = 英文“Missing bit of message from CAN”）
			mess=LanguageManager::instance().entry("mainpage",26);
			// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
			//       if(hWnd!=NULL)//窗口已经创建
			//       { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
			// 原提示栏 StatusDlg 的 IDC_STATIC_TAG 显示这句提示，这里改发 statusMessage。
			emit statusMessage(mess);
			// ⚠️ 原文此处直接 return，没有 delete[] pmsg（原程序内存泄漏，保留原样，见文件头 2)）
			return;
		}
		else
		{
			dealWithCanMsg(frames);
		}		
	delete[] pmsg;

}

// ============================================================================
// 原：int CPzAppDlgDlg::DealWithLength(unsigned char temp, unsigned char temp1, int len)
//     （第 1251~1400 行，逐行照抄；temp1 原文就没用到）
// 返回 1 = 长度不合法。
// ⚠️ 0x54 的三个分支恒为假，见文件头 3)。
// ============================================================================
int PzProtocol::dealWithLength(unsigned char temp, unsigned char temp1, int len)
{
	if(temp==0x41 || temp==0x50 ||temp==0x51 ||temp==0x53 ||temp==0x15)//0x41操瞄解算 0x50主界面姿态角0x51药温 5
	{
		if(len<5)////判断长度
		{
			return 1;
		}
	}
	if(temp==0x52)////判断长度
	{
		if(len<6)
		{
			return 1;
		}
	}
	if(temp==0x54 && temp==0x00)//火控机自检3个字节，2014-11-29
	{
		if(len<3)////判断长度
		{
			return 1;
		}
	}
	if(temp==0x54 && temp==0x01)//随动自检4个字节，2014-11-29
	{	
		if(len<4)////判断长度
		{
			return 1;
		}
	}
	if(temp==0x54 && temp==0x02)//药温自检4个字节，2014-11-29	
	{
		if(len<4)////判断长度
		{
			return 1;
		}
	}
	if(temp==0x73 ||temp==0x75||temp==0x76)//判断长度
	{
		if(len<4)//判断长度
		{
			return 1;
		}
	}
	if(temp==0xe0||temp==0xe1||temp==0xe2||temp==0xe3||temp==0xe7||temp==0x64||temp==0x65||temp==0x66||temp==0x67||temp==0x69||temp==0x6d||temp==0x74||temp==0x79)
	{
		if(len<3)//判断长度
		{
			return 1;
		}
	}
	if(temp==0xe4)
	{
		if(len<31)//判断长度
		{
			return 1;
		}
	}
	if(temp==0xe5)
	{
		if(len<14)//判断长度
		{
			return 1;
		}
	}
	if(temp==0x60 || temp==0x61||temp==0x68||temp==0x6b||temp==0x6c)
	{
		if(len<2)//判断长度
		{
			return 1;
		}
	}
	if(temp==0x62|| temp==0x63)
	{
		if(len<12)//判断长度
		{
			return 1;
		}
	}
	if(temp==0x70)
	{
		if(len<11)//判断长度
		{
			return 1;
		}
	}
	if(temp==0x71)
	{
		if(len<7)//判断长度
		{
			return 1;
		}
	}
	if(temp==0x72||temp==0x77||temp==0x78||temp==0x7a)
	{
		if(len<1)//判断长度
		{
			return 1;
		}
	}
/*	if(temp==0xa9)//GNSS信息
	{
		if(len<2)
		{
			return 1;
		}
	}*/
/*
0x41操瞄解算 5
0x50主界面姿态角 5
0x51药温 5
0x52主界面方位表尺 6
0x53火控机状态灯 5	
0x54火控机自检 4	
0x15安装表尺方位5	
0xe0惯导自检3	
0xe1惯导启动3
0xe2惯导寻北3	
0xe3里程系数3	
0xe4惯导导航信息31	
0xe5惯导发送里程系数14	  
0xe7惯导接收校正点状态3	
0x60发射方式2	
0x61发射弹种2	
0x62发射弹数选弹结果12	
0x63返回单选火箭弹选弹结果12
0x64返回K1	3
0x65返回K2	3
0x66返回fai	3
0x67返回T	3
0x68飞控文件 2	
0x69惯导文件 3	
0x6b时间文件 2		
0x6c倾角文件 2	  
0x6d坐标文件 3	
0x70地面发控自检 11
0x71火箭弹检测 7
0x72计时 1
0x73返回T 4
0x74地面计算T 3
0x75弹上返回T 4
0x76分布执行 4
0x77发射前准备完成 1
0x78发射流程开始 1
0x79发射结果 3
0x7a发射流程结束 1	
*/
	return 0;

}

// ============================================================================
// 原：int CPzAppDlgDlg::DealWithCanMsg(WPARAM wp, LPARAM lp)   （第 1402~2730 行）
//
// 原文同样 memcpy 了 lp 个结构体（第 1427 行，溢出 bug）；这里按 frames 逐帧处理：
// 每一帧跑一遍原文的函数体，等价于原程序“一次回调处理一帧”的用法，
// 并且在 lp>1 时不再丢帧、不再越界。
// 原文里的 return 1 是“这一帧弹号/长度不对，立刻退函数”的意思，这里保留：
// 一旦某帧返回 1，后续帧不再处理，函数返回 1（与原文单帧调用的行为完全一致）。
// ============================================================================
int PzProtocol::dealWithCanMsg(const QVector<YCHJ_APP_OBJ> &frames)
{
	// ------------------------------------------------------------------
	// 原文没有这个循环（原文第 1427 行的 memcpy 把 lp 个结构体拷进 1 个，见文件头 1)）；
	// Qt 版按 frames 逐帧拆：循环体 = 原文函数体（第 1404~2728 行）原样搬进来，
	//   * 局部量（year/canshu/juli/hangxiang/hengqing/jishu/stest/str/mess/pmsg/len/
	//     fashe_num/flag/pBjmStu）每帧重新初始化，等价原文“每次回调一份新局部量”；
	//   * static BYTE currtype 放在循环体里仍然是函数级静态变量（只初始化一次），
	//     跨帧、跨调用都保持原值，与原文完全一致。
	// ------------------------------------------------------------------
	for (int frameIndex = 0; frameIndex < frames.size(); ++frameIndex)
	{
		const YCHJ_APP_OBJ &frame = frames.at(frameIndex);

	// 原 int i=0;（本函数没用到，照抄保留）
	int i=0;
	union TWOINT     year;//共用体
	union TWOUINT    canshu;///共用体
	union FOURLONG   juli;///共用体
	union FOURUINT   hangxiang;///共用体
	union FOURINT    hengqing;///共用体
	BYTE jishu; 
	static BYTE currtype=4;//原来是3（BRE6）,默认为BRE8
	char stest[21];


//   云水静2011-7-17加
	// 原 CString str="",mess;（str 只在原注释掉的 str.Format 里出现）
	QString str="",mess;
//	unsigned char* temp;
	unsigned char* pmsg;	
	int len;
	int fashe_num=0;//////////2012-7-25add

	int flag=0;	

	YCHJ_APP_OBJ pBjmStu;
	memset(&pBjmStu,0,sizeof(YCHJ_APP_OBJ));
	// 原文：memcpy(&pBjmStu,(void*)wp,lp*sizeof(YCHJ_APP_OBJ));   ← 只拷第一帧即溢出（文件头 1)）
	memcpy(&pBjmStu,&frame,sizeof(YCHJ_APP_OBJ));
	pmsg = new unsigned char [pBjmStu.DataLen];
	memset(pmsg, 0, pBjmStu.DataLen);		///初始化为0
	memcpy(pmsg, pBjmStu.Data, pBjmStu.DataLen);		///把底层数据放入变量里面
	len = pBjmStu.DataLen;//长度

	switch(pmsg[0])
	{
	case 0x31:///清空上次显示的数据
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL)//窗口已经创建
				//       { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,15,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,15),0);//原 WM_FIREINFO,15,0：清空上次显示的数据
	break;
	case 0x41:///操瞄解算结果				
				year.y2[0]=pmsg[1];
				year.y2[1]=pmsg[2];
				jiesuan.AZ=year.y1/10.0;
				year.y2[0]=pmsg[3];
				year.y2[1]=pmsg[4];
				jiesuan.BL=year.y1/10.0;//改为有符号整形，			
				// 原文：hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GUNINFO,16,0); }
				emit requestRefresh(pzRefresh(PzPageGunInfo,16),0);//原 WM_GUNINFO,16,0
	break;
	case 0x50://更新主界面姿态角
				year.y2[0]=pmsg[1];
				year.y2[1]=pmsg[2];
				zitaijiao.hengqing=year.y1/10.0;
				year.y2[0]=pmsg[3];
				year.y2[1]=pmsg[4];
				zitaijiao.zongqing=year.y1/10.0;
				// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));			///更新主界面姿态角
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE,1,0); }
				emit requestRefresh(pzRefresh(PzPageMain,1),0);//原 WM_INITPAGE,1,0
	break;
	case 0x51:	/// 向弹道解算界面发送药温
				year.y2[0]=pmsg[1];
				year.y2[1]=pmsg[2];
				// 原 sys->yaowen.yao_temp（共享内存）
				pzSys()->yaowen.yao_temp=year.y1;///10.0;	
				year.y2[0]=pmsg[3];
				year.y2[1]=pmsg[4];
				yaowen.hjwendu=year.y1;///10.0;	使用了共享内存，不需要发消息了	
				// 原文：hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));			
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GUNINFO,17,0); }
				emit requestRefresh(pzRefresh(PzPageGunInfo,17),0);//原 WM_GUNINFO,17,0
	break;
	case 0x52://更新主界面炮管方位表尺
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				fankui.AZ=canshu.y1/10.0;/////这个是正数
				year.y2[0]=pmsg[3];
				year.y2[1]=pmsg[4];
				fankui.BL=year.y1/10.0;////这个有负数
				fankui.dwflag=pmsg[5];						
				// 原文：hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GUNINFO,16,2); }
				emit requestRefresh(pzRefresh(PzPageGunInfo,16),2);//原 WM_GUNINFO,16,2
				// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));			///更新主界面炮管方位表尺
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE,4,0); }
				emit requestRefresh(pzRefresh(PzPageMain,4),0);//原 WM_INITPAGE,4,0//方位，表尺
	break;
	case 0x53:
				stest[0]=(pmsg[2]>>3)&0x01;		//PLC电源状态
				stest[1]=pmsg[1]&0x01;//1号管弹解脱到位
				stest[2]=(pmsg[2]>>4)&0x01;//千斤顶放列
				stest[3]=pmsg[2]&0x01;//千斤顶支撑到位
				stest[4]=(pmsg[2]>>7)&0x01;//自动指示
				stest[5]=(pmsg[2]>>6)&0x01;//传动指示
				stest[6]=(pmsg[2]>>1)&0x01;//射击区
				stest[7]=(pmsg[2]>>5)&0x01;//千斤顶收起
				
				stest[8]=(pmsg[3]>>4)&0x01;//2号管弹解脱到位
				stest[9]=(pmsg[3]>>5)&0x01;//3号管弹解脱到位

				stest[10]=(pmsg[1]>>1)&0x01;//4号管弹解脱到位
				stest[11]=(pmsg[1]>>4)&0x01;//5号管弹解脱到位
				stest[12]=(pmsg[1]>>5)&0x01;//6号管弹解脱到位
				stest[13]=(pmsg[1]>>6)&0x01;//7号管弹解脱到位
				stest[14]=(pmsg[4]>>4)&0x01;//左箱插接信号2012-8-30
				stest[15]=(pmsg[3]>>1)&0x01;//右箱插接信号2012-8-30
				stest[16]=(pmsg[1]>>7)&0x01;//8号管弹解脱到位


				stest[17]=(pmsg[2]>>2)&0x01;//行军固定器解脱到位     //2017-1-22 add
				stest[18]=(pmsg[3]>>2)&0x01;//左箱锁紧信号
				stest[19]=(pmsg[1]>>2)&0x01;//右箱锁紧信号
				stest[20]=(pmsg[3]>>6)&0x01;//前挡弹锁紧指示

				// 原文：hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));
				//       if(hWnd!=NULL)//窗口已经创建
				//       { pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄 }
				//       for(jishu=0;jishu<16;jishu++) { pWnd->SendMessage(WM_GUNINFO,jishu,stest[jishu]); }
				//       pWnd->SendMessage(WM_GUNINFO,18,stest[16]);
				//       pWnd->SendMessage(WM_GUNINFO,19,stest[17]);////2017-1-22 add
				//       pWnd->SendMessage(WM_GUNINFO,20,stest[18]);
				//       pWnd->SendMessage(WM_GUNINFO,21,stest[19]);
				//       pWnd->SendMessage(WM_GUNINFO,22,stest[20]);
				// ⚠️ 原文这里没判 hWnd!=NULL 就直接用 pWnd（文件头 4)）；Qt 版没有窗口指针，天然安全。
				for(jishu=0;jishu<16;jishu++)
				{			
					emit requestRefresh(pzRefresh(PzPageGunInfo,jishu),stest[jishu]);		
				}		
				emit requestRefresh(pzRefresh(PzPageGunInfo,18),stest[16]);

				emit requestRefresh(pzRefresh(PzPageGunInfo,19),stest[17]);////2017-1-22 add
				emit requestRefresh(pzRefresh(PzPageGunInfo,20),stest[18]);
				emit requestRefresh(pzRefresh(PzPageGunInfo,21),stest[19]);
				emit requestRefresh(pzRefresh(PzPageGunInfo,22),stest[20]);




	break;		
	case 0x54:
	{
					switch(pmsg[1])///火控计算机自检结果
					{
						case 0x00:
							if(pmsg[2]==0x00)//自检正确
							{	
								// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
								//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,2,1); }
								emit requestRefresh(pzRefresh(PzPageMain,2),1);//原 WM_SELFCHECK,2,1
							}
							else if(pmsg[2]>=0x01  && pmsg[2]<=0x0F )//自检错误     2019-10-31change
							{
								// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
								//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,2,0); }
								emit requestRefresh(pzRefresh(PzPageMain,2),0);//原 WM_SELFCHECK,2,0
							}
							else//未自检到
							{
								// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
								//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,2,2); }
								emit requestRefresh(pzRefresh(PzPageMain,2),2);//原 WM_SELFCHECK,2,2
							}
							break;
						case 01:///随动自检结果
							if(pmsg[2]==0x00&&pmsg[3]==0x00)//方位高低同时自检正常
							{	
								// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
								//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,3,0); }
								emit requestRefresh(pzRefresh(PzPageMain,3),0);//原 WM_SELFCHECK,3,0
							}
							else//自检异常
							{
								// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
								//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,3,1); }
								emit requestRefresh(pzRefresh(PzPageMain,3),1);//原 WM_SELFCHECK,3,1
							}
							break;
						case 02:	///药温自检结果
							switch(pmsg[2])
							{
								case (char)0x01://左箱药温自检   2016-9-12 右改为左
									if (pmsg[3] == (char)0x00)//左箱药温自检正确 2016-9-12 右改为左
									{
										// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
										//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,5,0); }
										emit requestRefresh(pzRefresh(PzPageMain,5),0);//原 WM_SELFCHECK,5,0
									}
									else //左箱药温自检错误   2016-9-12 右改为左
									{
										// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
										//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,5,1); }
										emit requestRefresh(pzRefresh(PzPageMain,5),1);//原 WM_SELFCHECK,5,1
									}
									break;
								case (char)0x02://右箱药温自检   2016-9-12 左改为右
									if (pmsg[3] == (char)0x00)//右箱药温自检正确2016-9-12 左改为右
									{
										// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
										//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,5,2); }
										emit requestRefresh(pzRefresh(PzPageMain,5),2);//原 WM_SELFCHECK,5,2
									}
									else //右箱药温自检错误
									{
										// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
										//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,5,3); }
										emit requestRefresh(pzRefresh(PzPageMain,5),3);//原 WM_SELFCHECK,5,3
									}
									break;
								default:
									break;		
							}						
					}					
	break;
	}
	case 0x15:
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				install.AZ=canshu.y1/10.0;
				canshu.y2[0]=pmsg[3];
				canshu.y2[1]=pmsg[4];
				install.BL=canshu.y1/10.0;

				// 原文：hWnd = ::FindWindow(NULL, _T("GunInfoDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GUNINFO,16,1); }
				emit requestRefresh(pzRefresh(PzPageGunInfo,16),1);//原 WM_GUNINFO,16,1
	break;
    case 0xe0://接收惯导自检信息:
				gd_selfcheck.GDZhuangTai=pmsg[1];
				gd_selfcheck.GDGZZT=pmsg[2];
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,0); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),0);//原 WM_GDINFO,1,0
				if(pmsg[1]==0x0F)//自检正常
				{	
					// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,4,0); }
					emit requestRefresh(pzRefresh(PzPageMain,4),0);//原 WM_SELFCHECK,4,0
				}
				else//自检异常
				{
					// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,4,1); }
					emit requestRefresh(pzRefresh(PzPageMain,4),1);//原 WM_SELFCHECK,4,1
				}
	break;
	case 0xe1:  //接收惯导启动结果 0-启动完毕 其他-故障
				gd_start.GDQingDongJieGuo=pmsg[1];
				gd_start.GDZhuangTai=pmsg[2];			
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,1); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),1);//原 WM_GDINFO,1,1
	break;
	case 0xe2://返回惯导寻北状态
				gd_findnorth.GDXunbeiJieGuo=pmsg[1];
				gd_findnorth.GDZhuangTai=pmsg[2];
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,2); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),2);//原 WM_GDINFO,1,2
	break;
	case 0xe3://返回惯导接收里程系数以及安装误差状态
				gd_answer.GDXunbeiJieGuo=pmsg[1];
				gd_answer.GDZhuangTai=pmsg[2];
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,3); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),3);//原 WM_GDINFO,1,3
	break;
	case 0xe4://火炮当前状态  	//返回惯导导航信息
				juli.b[0]=pmsg[1];
				juli.b[1]=pmsg[2];
				juli.b[2]=pmsg[3];
				juli.b[3]=pmsg[4];
				navig_result.GDNAVIGX=juli.a;
				juli.b[0]=pmsg[5];
				juli.b[1]=pmsg[6];
				juli.b[2]=pmsg[7];
				juli.b[3]=pmsg[8];
				navig_result.GDNAVIGY=juli.a;
				year.y2[0]=pmsg[9];
				year.y2[1]=pmsg[10];
				navig_result.GDNAVIGH=year.y1;
				hangxiang.y2[0]=pmsg[11];
				hangxiang.y2[1]=pmsg[12];
				hangxiang.y2[2]=pmsg[13];
				hangxiang.y2[3]=pmsg[14];
				navig_result.hangxiangjiao=hangxiang.y1;
				hangxiang.y2[0]=pmsg[15];
				hangxiang.y2[1]=pmsg[16];
				hangxiang.y2[2]=pmsg[17];
				hangxiang.y2[3]=pmsg[18];
				navig_result.dingxiangjiao=hangxiang.y1;
				hengqing.y2[0]=pmsg[19];	
				hengqing.y2[1]=pmsg[20];	
				hengqing.y2[2]=pmsg[21];
				hengqing.y2[3]=pmsg[22];
				navig_result.zongqing=hengqing.y1;
				hengqing.y2[0]=pmsg[23];	
				hengqing.y2[1]=pmsg[24];	
				hengqing.y2[2]=pmsg[25];
				hengqing.y2[3]=pmsg[26];
				navig_result.hengqing=hengqing.y1;
				hangxiang.y2[0]=pmsg[27];
				hangxiang.y2[1]=pmsg[28];
				hangxiang.y2[2]=pmsg[29];
				hangxiang.y2[3]=0x00;
				navig_result.lc=hangxiang.y1;
				navig_result.GDZhuangTai=pmsg[30];
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,4); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),4);//原 WM_GDINFO,1,4
				// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));			///更新主界面炮管方位表尺
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_INITPAGE,5,0); }
				emit requestRefresh(pzRefresh(PzPageMain,5),0);//原 WM_INITPAGE,5,0//炮车XYH
				break;
			case 0xe5://惯导发送里程系数，安装误差
				year.y2[0]=pmsg[1];
				year.y2[1]=pmsg[2];
				gd_wc.lcxs=year.y1;//惯导发送里程系数，安装误差
				year.y2[0]=pmsg[3];
				year.y2[1]=pmsg[4];			
				gd_wc.awwca=year.y1;//惯导发送里程系数，安装误差
				year.y2[0]=pmsg[5];
				year.y2[1]=pmsg[6];
				gd_wc.awwcb=year.y1;//惯导发送里程系数，安装误差
				year.y2[0]=pmsg[7];
				year.y2[1]=pmsg[8];
				gd_wc.awwcc=year.y1;//惯导发送里程系数，安装误差
				year.y2[0]=pmsg[9];
				year.y2[1]=pmsg[10];//惯导发送里程系数，安装误差
				gd_wc.awwcd=year.y1;
				year.y2[0]=pmsg[11];
				year.y2[1]=pmsg[12];
				gd_wc.awwce=year.y1;//惯导发送里程系数，安装误差
				gd_wc.GDZhuangTai=pmsg[13];

				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,5); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),5);//原 WM_GDINFO,1,5
				break;
			case 0xe6://接收惯导返回发送对准数据信息  	//对准数据
			/*	year.y2[0]=pmsg[9];
				year.y2[1]=pmsg[10];
				navig_result.GDNAVIGH=year.y1;
				hangxiang.y2[0]=pmsg[11];
				hangxiang.y2[1]=pmsg[12];
				hangxiang.y2[2]=pmsg[13];
				hangxiang.y2[3]=pmsg[14];
				navig_result.hangxiangjiao=hangxiang.y1;
				hengqing.y2[0]=pmsg[15];	
				hengqing.y2[1]=pmsg[16];	
				hengqing.y2[2]=pmsg[17];
				hengqing.y2[3]=pmsg[18];
				navig_result.zongqing=hengqing.y1;
				hengqing.y2[0]=pmsg[19];	
				hengqing.y2[1]=pmsg[20];	
				hengqing.y2[2]=pmsg[21];
				hengqing.y2[3]=pmsg[22];
				navig_result.hengqing=hengqing.y1;
				year.y2[0]=pmsg[23];
				year.y2[1]=pmsg[24];
				navig_result.EastV=year.y1;
				year.y2[0]=pmsg[25];
				year.y2[1]=pmsg[26];
				navig_result.NorthV=year.y1;
				year.y2[0]=pmsg[27];
				year.y2[1]=pmsg[28];
				navig_result.SpaceV=year.y1;
				navig_result.GDZhuangTai=pmsg[29];
				hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				if(hWnd!=NULL)//窗口已经创建
				{
					pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
					pWnd->SendMessage(WM_GDINFO,1,6);
				}	*/
				break;
			case 0xe7://返回惯导接收校正点坐标状态00-right，01-error
				gd_answer.GDJiaoZD=pmsg[1];
				gd_answer.GDZhuangTai=pmsg[2];
				// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GDINFO,1,7); }
				emit requestRefresh(pzRefresh(PzPageInitSet,1),7);//原 WM_GDINFO,1,7
				break;
			case 0x60:// 返回发射方式0车内1车外
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,2,pmsg[1]); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,2),pmsg[1]);//原 WM_FIREINFO,2,pmsg[1]
				break;	
			case 0x61://返回发射弹种，0-BRC3，1-BRC4，2-BRE3,3-BRE6,4-BRE8  //火控是BRC3、BRC4 ，指挥车是BRC4、BRC3
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL)
				//       { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,0,pmsg[1]); currtype=pmsg[1]; }
				// ⚠️ 原程序只在窗口存在时才更新 currtype（“窗口已经创建”才赋），这里保留该条件语义：
				//     窗口在 Qt 版里恒存在，所以等价于无条件赋值。
				emit requestRefresh(pzRefresh(PzPageFireCtrl,0),pmsg[1]);//原 WM_FIREINFO,0,pmsg[1]
				currtype=pmsg[1];
				break;
			case 0x62://发射弹数选弹结果
			case 0x63://返回单选火箭弹选弹结果			
				switch(currtype)
				{					
					case 0x00://BRC3
					case 0x01://BRC4
						for(jishu=0;jishu<10;jishu++ )
						{
							dm_brc_state.danhao[jishu]=pmsg[jishu+2];
							if(pmsg[jishu+2]==2)
							{
								fashe_num++;
							}
						}
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送选弹结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Choose Rocket number error!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					case 0x02://BRE3
						for(jishu=0;jishu<10;jishu++ )
						{
							dm_bre_state.danhao[jishu]=pmsg[jishu+2];
							if(pmsg[jishu+2]==2)
							{
								fashe_num++;
							}
						}
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送选弹结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Choose Rocket number error!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;						
					case 0x03://BRE6
						for(jishu=0;jishu<10;jishu++ )
						{
							dm_bre_state.danhao[jishu]=pmsg[jishu+2];
							if(pmsg[jishu+2]==2)
							{
								fashe_num++;
							}
						}
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送选弹结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Choose Rocket number error!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					case 0x04://加BRE8,与BRE6一样
						for(jishu=0;jishu<10;jishu++ )
						{
							dm_bre_state.danhao[jishu]=pmsg[jishu+2];
							if(pmsg[jishu+2]==2)
							{
								fashe_num++;
							}
						}
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送选弹结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Choose Rocket number error!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					default:
						break;
				}
				if(fashe_num!=pmsg[1])
				{
					// 原文此处又声明了一次 CWnd *pWnd = NULL; HWND hWnd = NULL; CString mess;（遮蔽外层同名变量）
					QString mess;
					if((pzSysConfig()->lang_flg-1==0))
					{
						mess=QString::fromUtf8("发射弹数与选中弹数不匹配!");
					}
					else
					{
						mess=QString::fromUtf8("Firing rockets number and chosen rockets number aren't matching!");		
					}
					// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
					//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
					emit statusMessage(mess);
				//	return;//加上return，不匹配的情况数据不显示出来，直接跳出，不加return，就把数据情况显示出来
				}
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL)
				//       { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,1,pmsg[1]);
				//                                      pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,1),pmsg[1]);//原 WM_FIREINFO,1,pmsg[1]
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x64://返回K1
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				dm_state.K1=canshu.y1*0.001;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,3,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,3),0);//原 WM_FIREINFO,3,0
				break;
			case 0x65://返回K2
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				dm_state.K2=canshu.y1*0.001;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,4,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,4),0);//原 WM_FIREINFO,4,0
				break;
			case 0x66://返回fai
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				dm_state.fi=canshu.y1*0.1;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,5,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,5),0);//原 WM_FIREINFO,5,0
				break;
			case 0x67://返回T
				canshu.y2[0]=pmsg[1];
				canshu.y2[1]=pmsg[2];
				dm_state.T=canshu.y1*0.1;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,6,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,6),0);//原 WM_FIREINFO,6,0
				break;
			case 0x68://返回飞控文件
				switch(pmsg[1])
				{
					case 0x02:
					//	AfxMessageBox(_T("飞控文件接收正常"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,0,0); }
						emit requestRefresh(pzRefresh(PzPageDdjs,0),0);//原 WM_DDJS,0,0
						break;
					case 0x03 :
					//	AfxMessageBox(_T("飞控文件接收错误"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,0,1); }
						emit requestRefresh(pzRefresh(PzPageDdjs,0),1);//原 WM_DDJS,0,1
						break;
				}
				break;
			case 0x69://返回惯导参数文件
				switch(pmsg[2])
				{
				case 0x02:
				//	str.Format(_T("第%d个惯导参数文件接收正常"),pmsg[1]);
				//	AfxMessageBox(str);
					// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,1,pmsg[1]); }
					emit requestRefresh(pzRefresh(PzPageDdjs,1),pmsg[1]);//原 WM_DDJS,1,pmsg[1]
					break;
				case 0x03:
				//	str.Format(_T("第%d个惯导参数文件接收错误"),pmsg[1]);
				//	AfxMessageBox(str);
					// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,2,pmsg[1]); }
					emit requestRefresh(pzRefresh(PzPageDdjs,2),pmsg[1]);//原 WM_DDJS,2,pmsg[1]
					break;
				default:
					break;
				}			
				break;
			case 0x6b://返回时间文件
				switch(pmsg[1])
				{
					case 0x02:
					//	AfxMessageBox(_T("弹道时间参数文件接收正常"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,3,0); }
						emit requestRefresh(pzRefresh(PzPageDdjs,3),0);//原 WM_DDJS,3,0
						break;
					case 0x03 :
					//	AfxMessageBox(_T("弹道时间参数文件接收错误"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,3,1); }
						emit requestRefresh(pzRefresh(PzPageDdjs,3),1);//原 WM_DDJS,3,1
						break;
				}
				break;
			case 0x6c://返回倾角文件
				switch(pmsg[1])
				{
					case 0x02:
					//	AfxMessageBox(_T("弹道倾角参数文件接收正常"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,4,0); }
						emit requestRefresh(pzRefresh(PzPageDdjs,4),0);//原 WM_DDJS,4,0
						break;
					case 0x03 :
					//	AfxMessageBox(_T("弹道倾角参数文件接收错误"));
						// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,4,1); }
						emit requestRefresh(pzRefresh(PzPageDdjs,4),1);//原 WM_DDJS,4,1
						break;
				}
				break;
			case 0x6d://返回坐标参数文件
				switch(pmsg[2])
				{
				case 0x02:
				//	str.Format(_T("第%d个坐标参数文件接收正常"),pmsg[1]);
				//	AfxMessageBox(str);
					// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,5,pmsg[1]); }
					emit requestRefresh(pzRefresh(PzPageDdjs,5),pmsg[1]);//原 WM_DDJS,5,pmsg[1]
					break;
				case 0x03:
				//	str.Format(_T("第%d个坐标参数文件接收错误"),pmsg[1]);
				//	AfxMessageBox(str);
					// 原文：hWnd = ::FindWindow(NULL, _T("DdjsDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_DDJS,6,pmsg[1]); }
					emit requestRefresh(pzRefresh(PzPageDdjs,6),pmsg[1]);//原 WM_DDJS,6,pmsg[1]
					break;
				default:
					break;
				}
				break;
			case 0x70://返回地面发控自检结果
				dm_selfcheck.zhuban  = pmsg[1];//返回地面发控自检结果
				dm_selfcheck.canshu1 = pmsg[2];//返回地面发控自检结果
				dm_selfcheck.canshu2 = pmsg[3];//返回地面发控自检结果
				dm_selfcheck.dankong1= pmsg[4];//返回地面发控自检结果
				dm_selfcheck.dankong2= pmsg[5];//返回地面发控自检结果
				dm_selfcheck.dankong3= pmsg[6];//返回地面发控自检结果
				dm_selfcheck.dankong4= pmsg[7];//返回地面发控自检结果
				dm_selfcheck.dankong5= pmsg[8];//返回地面发控自检结果
				dm_selfcheck.fasheban= pmsg[9];//返回地面发控自检结果
				dm_selfcheck.gongdianban=pmsg[10];//返回地面发控自检结果
				// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,6,0); }
				emit requestRefresh(pzRefresh(PzPageMain,6),0);//原 WM_SELFCHECK,6,0
				break;
			case 0x71://返回火箭弹检测结果
				switch(currtype)
				{
					case 0x00://BRC3
					case 0x01://BRC4						
						dm_brc_state.duijie[pmsg[1]-1]   = pmsg[2];
						dm_brc_state.battery1[pmsg[1]-1] = pmsg[3];
						dm_brc_state.battery2[pmsg[1]-1] = pmsg[4];
						canshu.y2[0]=pmsg[5];
						canshu.y2[1]=pmsg[6];
						dm_brc_state.dianzu[pmsg[1]-1]   = canshu.y1*0.1;					
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送火箭弹检测结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket test result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					case 0x02://BRE3
						dm_bre_state.duijie[pmsg[1]-1]   = pmsg[2];
						dm_bre_state.battery1[pmsg[1]-1] = pmsg[3];
						dm_bre_state.battery2[pmsg[1]-1] = pmsg[4];
						canshu.y2[0]=pmsg[5];
						canshu.y2[1]=pmsg[6];
						dm_bre_state.dianzu[pmsg[1]-1]   = canshu.y1*0.1;
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送火箭弹检测结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket test result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					case 0x03://BRE6						
						dm_bre_state.duijie[pmsg[1]-1]   = pmsg[2];
						dm_bre_state.battery1[pmsg[1]-1] = pmsg[3];
						dm_bre_state.battery2[pmsg[1]-1] = pmsg[4];
						canshu.y2[0]=pmsg[5];
						canshu.y2[1]=pmsg[6];
						dm_bre_state.dianzu[pmsg[1]-1]   = canshu.y1*0.1;
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送火箭弹检测结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket test result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return  1;
						}
						break;
					case 0x04://加BRE8，与BRE6一样						
						dm_bre_state.duijie[pmsg[1]-1]   = pmsg[2];
						dm_bre_state.battery1[pmsg[1]-1] = pmsg[3];
						dm_bre_state.battery2[pmsg[1]-1] = pmsg[4];
						canshu.y2[0]=pmsg[5];
						canshu.y2[1]=pmsg[6];
						dm_bre_state.dianzu[pmsg[1]-1]   = canshu.y1*0.1;
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送火箭弹检测结果错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket test result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;
					default:
						break;
				}
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x72://计时,发射前准备流程开始
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,8,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,8),0);//原 WM_FIREINFO,8,0
				break;
			case 0x73://弹上返回T
				canshu.y2[0]=pmsg[2];
				canshu.y2[1]=pmsg[3];
				dm_brc_state.T[pmsg[1]-1]=canshu.y1*0.01;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x74://地面计算deT
				year.y2[0]=pmsg[1];
				year.y2[1]=pmsg[2];
				dm_state.deT=year.y1*0.01;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,7,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,7),0);//原 WM_FIREINFO,7,0
				break;
			case 0x75://弹上返回deT
				year.y2[0]=pmsg[2];
				year.y2[1]=pmsg[3];
				dm_brc_state.deT[pmsg[1]-1]=year.y1*0.01;
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x76://分步执行情况(BRE3,BRE6),加BRE8
				switch(currtype)
				{
					case 0x02://BRE3
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送分步执行情况弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of execution step by step is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;				
					case 0x03://BRE6
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送分步执行情况弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of execution step by step is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;	
					case 0x04://加BRE8,与BRE8一样
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送分步执行情况弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of execution step by step is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						break;	
					default:
						break;
				}
				switch(pmsg[2])
				{
					case 0x00://步骤1
						dm_bre_state.step1[pmsg[1]-1]=pmsg[3];
						break;
					case 0x01://步骤2
						dm_bre_state.step2[pmsg[1]-1]=pmsg[3];
						break;
					case 0x02://步骤3
						dm_bre_state.step3[pmsg[1]-1]=pmsg[3];
						break;
					case 0x03://步骤4
						dm_bre_state.step4[pmsg[1]-1]=pmsg[3];
						break;
					case 0x04://步骤5
						dm_bre_state.step5[pmsg[1]-1]=pmsg[3];
						break;
					case 0x05://步骤6
						dm_bre_state.step6[pmsg[1]-1]=pmsg[3];
						break;
					case 0x06://步骤7
						dm_bre_state.step7[pmsg[1]-1]=pmsg[3];
						break;
					case 0x07://步骤8
						dm_bre_state.step8[pmsg[1]-1]=pmsg[3];
						break;
					case 0x08://步骤9
						dm_bre_state.step9[pmsg[1]-1]=pmsg[3];
						break;
					case 0x09://步骤10
						dm_bre_state.step10[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0a://步骤11
						dm_bre_state.step11[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0b://步骤12
						dm_bre_state.step12[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0c://步骤13
						dm_bre_state.step13[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0d://步骤14
						dm_bre_state.step14[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0e://步骤15
						dm_bre_state.step15[pmsg[1]-1]=pmsg[3];
						break;
					case 0x0f://步骤16
						dm_bre_state.step16[pmsg[1]-1]=pmsg[3];
						break;
					case 0x10://步骤17
						dm_bre_state.step17[pmsg[1]-1]=pmsg[3];
						break;
					default:
						break;
				}
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x77://发射前准备完成
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,9,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,9),0);//原 WM_FIREINFO,9,0
				break;
			case 0x78://发射流程开始
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,10,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,10),0);//原 WM_FIREINFO,10,0
				break;
			case 0x79://发射结果
				switch(currtype)
				{
					case 0x00://BRC3
					case 0x01://BRC4
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送发射结果弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of firing result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						dm_brc_state.result[pmsg[1]-1]=pmsg[2];
						break;
					case 0x02://BRE3
						if(pmsg[1]>10 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送发射结果弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of firing result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						dm_bre_state.result[pmsg[1]-1]=pmsg[2];
						break;
					case 0x03://BRE6
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送发射结果弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of firing result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						dm_bre_state.result[pmsg[1]-1]=pmsg[2];
						break;
					case 0x04://加BRE8,与BRE6一样
						if(pmsg[1]>8 || pmsg[1]<0)
						{
							if((pzSysConfig()->lang_flg-1==0))
							{
								mess=QString::fromUtf8("地面发控发送发射结果弹号错误!");
							}
							else
							{
								mess=QString::fromUtf8("Rocket number of firing result is wrong!");		
							}
							// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
							//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
							emit statusMessage(mess);
							return 1;
						}
						dm_bre_state.result[pmsg[1]-1]=pmsg[2];
						break;
					default:
						break;
				}
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,13,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,13),0);//原 WM_FIREINFO,13,0
				break;
			case 0x7a://发射流程结束
				// 原文：hWnd = ::FindWindow(NULL, _T("FireCtrlDlg"));
				//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_FIREINFO,11,0); }
				emit requestRefresh(pzRefresh(PzPageFireCtrl,11),0);//原 WM_FIREINFO,11,0
				break;

			case 0xa9://///GNSS信息

				if(pmsg[1]==0xF0)			///自检命令为F0
				{	
					// 原文：hWnd = ::FindWindow(NULL, _T("MainDlg"));
					//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_SELFCHECK,7,0); }//自检异常if(pmsg[1]!=0xF0)pWnd->SendMessage(WM_SELFCHECK,7,1);
					emit requestRefresh(pzRefresh(PzPageMain,7),0);//原 WM_SELFCHECK,7,0
				}		
				else if(pmsg[1]==0xF6)			///导航命令为F6
				{			
						juli.b[0]=pmsg[9];
						juli.b[1]=pmsg[10];
						juli.b[2]=pmsg[11];
						juli.b[3]=pmsg[12];
						pzSysConfig()->GpsInfo.GpsLatitude=juli.a;///纬度
						juli.b[0]=pmsg[13];
						juli.b[1]=pmsg[14];
						juli.b[2]=pmsg[15];
						juli.b[3]=pmsg[16];
						pzSysConfig()->GpsInfo.GpsLongitude=juli.a;	///经度
						year.y2[0]=pmsg[17];
						year.y2[1]=pmsg[18];
						pzSysConfig()->GpsInfo.GpsHeight=year.y1;

						// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GNSSMsg,1,1); }
						emit requestRefresh(pzRefresh(PzPageInitSet,1),1);//原 WM_GNSSMsg,1,1
				}
				else if(pmsg[1]==0xF7)			///导航结束命令为F7
				{
					


	
		// 原文（第 2641~2656 行）：
		//   hWnd = ::FindWindow(NULL, _T("AR3MapDlg"));
		//   if(hWnd!=NULL)//窗口已经创建
		//   { pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄
		//     //	pWnd->ShowWindow(SW_SHOWNORMAL);
		//     //	pWnd->BringWindowToTop();
		//   }
		//   else //窗口没有创建
		//   { if(MessageBox(_T("Start-up map Yes or No?Advise No when position is fire position!(是否启动地图，进入发射阵地建议不启动地图)"),_T("提示"),MB_YESNO)==IDYES)//2015-7-27 add
		//     { //	AR3map=new CAR3Map;
		//       //	AR3map->Create(IDD_DLG_Map,NULL);
		//       //	AR3map->ShowWindow(SW_SHOWNORMAL);
		//     }
		//   }
		// Qt 版：地图页（AR3Map）随主框架启动就已创建 ⇒ 恒走“窗口已经创建”分支，
		// 而该分支里原程序只有两行已注释掉的 ShowWindow/BringWindowToTop，没有任何动作；
		// 所以这里既不弹“是否启动地图”对话框、也不发信号（与原文等价）。
		// 若将来要“收到 F7 就切到地图页”，在下面取消注释即可：
		// emit requestRefresh(pzRefresh(PzPageAr3Map,0),0);
		///没处理结束导航  2016-8-25
		
				/*		hWnd = ::FindWindow(NULL, _T("综合态势显示"));
						if(hWnd!=NULL)//窗口已经创建
						{
							pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
							pWnd->SendMessage(WM_MAPENDDH,0,0);
						}	
						else
						{
							if(MessageBox(_T("Start-up map Yes or No?Advise No when position is fire position!(是否启动地图，进入发射阵地建议不启动地图)"),_T("提示"),MB_YESNO)==IDYES)//2015-7-27 add
							{
							WinExec("c:\\AR3hh\\AR3GIS.exe", SW_SHOW);
							do 
							{
								hWnd = ::FindWindow(NULL, _T("综合态势显示"));
							} while(hWnd == NULL);
							pWnd=CWnd::FromHandle(hWnd); //得到窗口的句柄	
							pWnd->SendMessage(WM_MAPENDDH,0,0);
							}
							
						}*/
	
				}
/////////注：提示收到定位数据，手工给地图定位，不自动启地图//////////////					
				else if(pmsg[1]==0xF8)///定位命令暂定为F8
				{
						juli.b[0]=pmsg[9];
						juli.b[1]=pmsg[10];
						juli.b[2]=pmsg[11];
						juli.b[3]=pmsg[12];
						navig_result_gnss.GDNAVIGY=juli.a;	///纬度
						pzSysConfig()->GpsInfo.GpsLatitude=juli.a;///纬度
						juli.b[0]=pmsg[13];
						juli.b[1]=pmsg[14];
						juli.b[2]=pmsg[15];
						juli.b[3]=pmsg[16];
						navig_result_gnss.GDNAVIGX=juli.a;	///经度
						pzSysConfig()->GpsInfo.GpsLongitude=juli.a;	///经度
						year.y2[0]=pmsg[17];
						year.y2[1]=pmsg[18];
						navig_result_gnss.GDNAVIGH=year.y1;
						pzSysConfig()->GpsInfo.GpsHeight=year.y1;

						// 原文：hWnd = ::FindWindow(NULL, _T("InitSettingDlg"));
						//       if(hWnd!=NULL) { pWnd=CWnd::FromHandle(hWnd); pWnd->SendMessage(WM_GNSSMsg,0,1); }
						emit requestRefresh(pzRefresh(PzPageInitSet,0),1);//原 WM_GNSSMsg,0,1
						QString mess;
						if((pzSysConfig()->lang_flg-1==0))
						{
							mess=QString::fromUtf8("收到GNSS的定位数据!");
						}
						else
						{
							mess=QString::fromUtf8("Receive Initial Data from GNSS!");		
						}
						// 原文：hWnd = ::FindWindow(NULL, _T("StatusDlg"));
						//       if(hWnd!=NULL) { ::SendMessage(hWnd,WM_STATUS,(WPARAM)&mess,0); }
						emit statusMessage(mess);
				}
				else
				{
				}					
				break;
			default:
				break;
		}		
	// 原文：delete[] pmsg;（每帧处理完释放；中间的 return 1 分支和原文一样会跳过这一句）
    delete[] pmsg;
	}   // for (frameIndex)
	return 0;

}
