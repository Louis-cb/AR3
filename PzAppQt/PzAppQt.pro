# PzAppQt：VC6/MFC 火控软件界面移植（Qt 5.12 / C++11）
# Qt Creator 直接打开本 .pro 文件即可；Linux 下同样使用 qmake 构建。

QT += widgets sql serialport

TARGET = PzAppQt
TEMPLATE = app

CONFIG += c++11
DEFINES += QT_DEPRECATED_WARNINGS

INCLUDEPATH += $$PWD $$PWD/forms

# 数据文件目录（原工程根目录下的 *.dat/*.txt 等已迁到 PzAppQt/data）。
#
# 原来这里用 DEFINES += PZ_SOURCE_DIR=\\\"$$PWD\\\" 把源码目录编进程序做兜底，
# 但源码路径一旦含空格（例如 …\DeepSeek Harness\workspace\…），make 会把
#   -DPZ_SOURCE_DIR="D:/DeepSeek Harness/…
# 按空格切成两段，g++ 直接报 “No such file or directory”，整个工程编译不过。
# 现在改成运行期查找（见 pzpaths.h）：先看 exe 旁的 data，再逐级向上找，
# 因此不需要把源码路径编进程序，路径含空格、括号或换到 Linux 都不受影响。
#
# 构建结束后把 data 目录复制到可执行文件旁，保持原程序“相对文件名直接打开”的用法。
#
# 这一步是**尽力而为**：命令前面加 `-`，make 会忽略它的失败。原因是 Windows 的 xcopy
# 对含括号/空格的路径非常挑剔——源码路径是 `…\PzAppDlg(2019-11-07)\…` 这种形式时，
# make 通过 cmd 调用 xcopy 的引号处理会出问题，xcopy 报 “Invalid number of parameters”
# 并返回 4；可执行文件其实已经链好了，却会让整个构建算失败（原来的 .pro 就有这个问题）。
#
# 复制失败也不影响程序运行：pzpaths.h 在运行期会从 exe 目录逐级向上找 data 目录，
# Qt Creator 的影子构建目录（PzAppQt 的同级目录）能直接找到源码里的 data。
# 要发布独立可执行包时，手工把 PzAppQt\data 复制到 exe 旁边即可（或用 windeployqt 后再拷）。
PZ_DATA_SRC = $$PWD/data

win32 {
    CONFIG(debug, debug|release) {
        PZ_DATA_DST = $$OUT_PWD/debug/data
    } else {
        PZ_DATA_DST = $$OUT_PWD/release/data
    }
} else {
    PZ_DATA_DST = $$OUT_PWD/data
}

QMAKE_POST_LINK += -$$QMAKE_COPY_DIR \"$$PZ_DATA_SRC\" \"$$PZ_DATA_DST\"

# 关闭 Windows 显示缩放：main.cpp 里调用 SetProcessDPIAware()
win32: LIBS += -luser32

SOURCES += \
    main.cpp \
    mainwindow.cpp \
    pagehost.cpp \
    language.cpp \
    langdata.cpp \
    pzutil.cpp \
    pzbasemap.cpp \
    pzdata.cpp \
    pzcan.cpp \
    pzlight.cpp \
    pzprotocol.cpp \
    pzcanparse.cpp \
    pzdecode.cpp \
    pzmsgflow.cpp \
    pzddxz.cpp \
    pzddjs.cpp \
    pzresend.cpp \
    pztxframe.cpp \
    pzserial.cpp \
    pzmsgdb.cpp \
    forms/AddDlg.cpp \
    forms/AR3Map.cpp \
    forms/BZDot.cpp \
    forms/Ddjs.cpp \
    forms/DDmubiao.cpp \
    forms/EditMsg.cpp \
    forms/FireCmdDlg.cpp \
    forms/FireCtrl.cpp \
    forms/Gdazwc.cpp \
    forms/GunInfo.cpp \
    forms/InitSetting.cpp \
    forms/MenuDlg.cpp \
    forms/MsgCtrl.cpp \
    forms/MsgDecode.cpp \
    forms/PageAmmoCondition.cpp \
    forms/PageAPS.cpp \
    forms/PageBre3.cpp \
    forms/PageBre3InitData.cpp \
    forms/PageBre6.cpp \
    forms/PageCurrentPos.cpp \
    forms/PageFreeMsg.cpp \
    forms/PageInitData.cpp \
    forms/PageMissionAccomplishment.cpp \
    forms/PageUnitCondition.cpp \
    forms/Position.cpp \
    forms/PropertyPageBrc3.cpp \
    forms/PropertyPageBrc4.cpp \
    forms/PzAppDlgDlg.cpp \
    forms/QueryData.cpp \
    forms/ShootTCommand.cpp \
    forms/ShowJZD.cpp \
    forms/ShowPrePosition.cpp \
    forms/ShowSafeArea.cpp \
    forms/ShowTarget.cpp \
    forms/ShowZBD.cpp \
    forms/ShowZhygd.cpp \
    forms/StatusDlg.cpp \
    forms/TanXingBianXing.cpp

HEADERS += \
    mainwindow.h \
    pagehost.h \
    language.h \
    pzfont.h \
    pzpaths.h \
    pzutil.h \
    pzbasemap.h \
    pztypes.h \
    pzdata.h \
    pzcan.h \
    pzlight.h \
    pzprotocol.h \
    pzddxz.h \
    pzddjs.h \
    pzserial.h \
    pzmsgdb.h \
    forms/AddDlg.h \
    forms/AR3Map.h \
    forms/BZDot.h \
    forms/Ddjs.h \
    forms/DDmubiao.h \
    forms/EditMsg.h \
    forms/FireCmdDlg.h \
    forms/FireCtrl.h \
    forms/Gdazwc.h \
    forms/GunInfo.h \
    forms/InitSetting.h \
    forms/MenuDlg.h \
    forms/MsgCtrl.h \
    forms/MsgDecode.h \
    forms/PageAmmoCondition.h \
    forms/PageAPS.h \
    forms/PageBre3.h \
    forms/PageBre3InitData.h \
    forms/PageBre6.h \
    forms/PageCurrentPos.h \
    forms/PageFreeMsg.h \
    forms/PageInitData.h \
    forms/PageMissionAccomplishment.h \
    forms/PageUnitCondition.h \
    forms/Position.h \
    forms/PropertyPageBrc3.h \
    forms/PropertyPageBrc4.h \
    forms/PzAppDlgDlg.h \
    forms/QueryData.h \
    forms/ShootTCommand.h \
    forms/ShowJZD.h \
    forms/ShowPrePosition.h \
    forms/ShowSafeArea.h \
    forms/ShowTarget.h \
    forms/ShowZBD.h \
    forms/ShowZhygd.h \
    forms/StatusDlg.h \
    forms/TanXingBianXing.h

FORMS += \
    forms/AddDlg.ui \
    forms/AR3Map.ui \
    forms/BZDot.ui \
    forms/Ddjs.ui \
    forms/DDmubiao.ui \
    forms/EditMsg.ui \
    forms/FireCmdDlg.ui \
    forms/FireCtrl.ui \
    forms/Gdazwc.ui \
    forms/GunInfo.ui \
    forms/InitSetting.ui \
    forms/MenuDlg.ui \
    forms/MsgCtrl.ui \
    forms/PageAmmoCondition.ui \
    forms/PageAPS.ui \
    forms/PageBre3.ui \
    forms/PageBre3InitData.ui \
    forms/PageBre6.ui \
    forms/PageCurrentPos.ui \
    forms/PageFreeMsg.ui \
    forms/PageInitData.ui \
    forms/PageMissionAccomplishment.ui \
    forms/PageUnitCondition.ui \
    forms/Position.ui \
    forms/PropertyPageBrc3.ui \
    forms/PropertyPageBrc4.ui \
    forms/PzAppDlgDlg.ui \
    forms/QueryData.ui \
    forms/ShootTCommand.ui \
    forms/ShowJZD.ui \
    forms/ShowPrePosition.ui \
    forms/ShowSafeArea.ui \
    forms/ShowTarget.ui \
    forms/ShowZBD.ui \
    forms/ShowZhygd.ui \
    forms/StatusDlg.ui \
    forms/TanXingBianXing.ui
