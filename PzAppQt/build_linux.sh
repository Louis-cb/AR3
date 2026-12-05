#!/usr/bin/env bash
# =============================================================================
# PzAppQt Linux 构建 + 冒烟测试脚本（Ubuntu 20.04/22.04/24.04，Qt 5.12~5.15）
#
#   用途：在没有 Windows 的环境里验证"界面能显示、地图能加载"。
#   用法：
#       chmod +x build_linux.sh
#       ./build_linux.sh            # 构建 + 无显示冒烟测试
#       ./build_linux.sh --gui      # 构建 + 在有桌面环境时直接启动界面
#
#   冒烟测试会输出：
#       [SMOKE] 底图路径: .../data/map/Rwanda_StdVec.wks 存在: true
#       [SMOKE] 底图图层数: 257 ...
#       [SMOKE] RESULT OK
#   并生成 build-linux/smoke_map.png（整窗截图，含地图）
# =============================================================================
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="$HERE/build-linux"
RUN_GUI=0
[ "${1:-}" = "--gui" ] && RUN_GUI=1

echo "==> 检查依赖"
MISSING=""
for pkg in qmake g++ make; do
    command -v "$pkg" >/dev/null 2>&1 || MISSING="$MISSING $pkg"
done
if [ -n "$MISSING" ]; then
    echo "缺少命令:$MISSING"
    echo "请先安装："
    echo "  sudo apt-get update"
    echo "  sudo apt-get install -y build-essential qtbase5-dev qt5-qmake qtbase5-dev-tools \\"
    echo "       libqt5serialport5-dev libqt5sql5-sqlite"
    exit 1
fi

echo "==> qmake 版本: $(qmake -v | tail -1)"

mkdir -p "$BUILD"
cd "$BUILD"

echo "==> qmake"
qmake "$HERE/PzAppQt.pro" CONFIG+=release

echo "==> make -j$(nproc)"
make -j"$(nproc)"

EXE="$BUILD/PzAppQt"
[ -x "$EXE" ] || { echo "构建产物不存在: $EXE"; exit 1; }
echo "==> 构建完成: $EXE"

# 数据目录：可执行文件在 build-linux/，pzDataDir() 会自动向上找到 PzAppQt/data
if [ ! -d "$HERE/data" ]; then
    echo "警告: 未找到数据目录 $HERE/data（地图/配置将不可用）"
fi

if [ "$RUN_GUI" = "1" ]; then
    echo "==> 启动界面（需要桌面环境）"
    exec "$EXE"
fi

echo "==> 无显示冒烟测试（QT_QPA_PLATFORM=offscreen）"
set +e
QT_QPA_PLATFORM=offscreen PZ_DATA_DIR="$HERE/data" PZ_SMOKE_PNG="$BUILD/smoke_map.png" "$EXE" 2>&1 | tee "$BUILD/smoke.log"
RC=${PIPESTATUS[0]}
set -e

echo
if [ "$RC" -eq 0 ] && [ -f "$BUILD/smoke_map.png" ]; then
    echo "==> 冒烟测试通过：界面创建成功、底图已加载"
    echo "    截图: $BUILD/smoke_map.png"
    echo "    日志: $BUILD/smoke.log"
else
    echo "==> 冒烟测试失败（退出码 $RC）"
    echo "    日志: $BUILD/smoke.log"
    echo "    常见原因：缺 libqt5sql5-sqlite / 数据目录不可读 / 地图 sqlite 未随 data 一起拷贝"
    exit 1
fi