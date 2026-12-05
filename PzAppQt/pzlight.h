#ifndef PZLIGHT_H
#define PZLIGHT_H

// ============================================================================
// 自检指示灯（灰 / 绿 / 红 / 黄）
//
// 原程序用 4 张 bmp 当指示灯，路径写死在宏里（PzAppDlgDlg.h、GunInfo.h）：
//     #define GRAYLIGHT_DIRECT    _T("AR3hh\\res\\gray.bmp")
//     #define GREENLIGHT_DIRECT   _T("AR3hh\\res\\green.bmp")
//     #define REDLIGHT_DIRECT     _T("AR3hh\\res\\red.bmp")
//     #define YELLOWLIGHT_DIRECT  _T("AR3hh\\res\\yellow.bmp")
// 用法（原 CPzAppDlgDlg::SetFontPic / CGunInfo::SetFontPic）：
//     pWnd->ModifyStyle(0, SS_BITMAP);
//     temp1 = (HBITMAP)::LoadImage(0, GRAYLIGHT_DIRECT, IMAGE_BITMAP, 0, 0,
//                                  LR_CREATEDIBSECTION | LR_DEFAULTSIZE | LR_LOADFROMFILE);
//     pWnd->SetBitmap(temp1);
//     DeleteObject(temp1);
// 也就是说：**图片是运行期从 exe 同级的 AR3hh\res\ 目录读的**，不是 .rc 里的资源，
// 所以这里同样按数据目录查找（pzDataFile），四张 20x20 的 24 位 BMP 已原样复制到
//     PzAppQt/data/AR3hh/res/{gray,green,red,yellow}.bmp
//
// 主界面 7 个灯（IDC_STA_FIRECOM / SD / GD / RYW / LYW / GNDCTRL / GNSS）与
// 火炮信息页 21 个灯（IDC_STATIC_*_PIC）都用这一套。
// ============================================================================

#include <QPixmap>
#include <QString>

class QLabel;
class QWidget;

// 与两个界面类里的 enum LightState 取值顺序一致：
//     LightGray = 0, LightGreen, LightRed, LightYellow
enum PzLightState
{
    PzLightGray = 0,
    PzLightGreen,
    PzLightRed,
    PzLightYellow
};

// 取某状态的图片（带缓存）。图片缺失时自动画一个同色圆点兜底，不会崩。
QPixmap pzLightPixmap(int state);

// 把某个 QLabel 显示成某状态的灯。
// 原程序 CStatic + SS_BITMAP 是按图片原始大小显示的（20x20），
// 这里按控件高度等比缩放（保持正方形），居中绘制，控件本身的文字会被清掉。
void pzSetLight(QLabel *label, int state);

// 在 root 下按 objectName 找控件再设灯（原 GetDlgItem(IDC_...) 的等价写法）。
void pzSetLightByName(QWidget *root, const char *name, int state);

#endif // PZLIGHT_H
