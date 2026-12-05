#!/usr/bin/env bash
# =============================================================================
# Wine 探针：判断 Linux 上能否运行 data/ 里的 5 个外部弹道程序
#   SG.exe / SG130.exe / ZD130.exe / AR370.exe / AR295.exe
#
# 它们都是 32 位 Windows 控制台程序（PE32 / CONSOLE / 仅导入 KERNEL32.dll）。
# 本脚本只回答两个问题：
#   1) wine 能不能加载并启动它（不是 "bad exe format" / 缺 32 位支持）；
#   2) 它在当前工作目录里会输出什么（是否有 "File name missing..." 交互提示 / 是否直接算完写结果文件）。
#
# 用法：
#   sudo dpkg --add-architecture i386
#   sudo apt-get update && sudo apt-get install -y wine32 wine
#   ./wine_probe.sh            # 默认 60 秒超时
#   TIMEOUT=180 ./wine_probe.sh
# =============================================================================
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DATA="${PZ_DATA_DIR:-$HERE/../data}"
TIMEOUT="${TIMEOUT:-60}"
OUT="${OUT_DIR:-$HERE/../build-ci}"
mkdir -p "$OUT"

command -v wine >/dev/null 2>&1 || { echo "未找到 wine"; exit 2; }
echo "wine: $(wine --version 2>/dev/null || echo unknown)"
echo "data: $DATA"
echo "timeout: ${TIMEOUT}s"
echo

# 每个程序可能产生的“结果文件”，用来判断是否真的算完
declare -A RESULT=(
  [SG.exe]=DDJG.dat
  [SG130.exe]=DDJG.dat
  [ZD130.exe]=DDJG.dat
  [AR370.exe]=DDJG.dat
  [AR295.exe]=DDJG.dat
)

RC_SUMMARY=0
for exe in SG.exe SG130.exe ZD130.exe AR370.exe AR295.exe; do
    [ -f "$DATA/$exe" ] || { echo "跳过（不存在）: $exe"; continue; }
    log="$OUT/wine_${exe%.exe}.log"
    res="${RESULT[$exe]}"
    rm -f "$DATA/$res" 2>/dev/null || true
    echo "=== $exe ==="
    ( cd "$DATA" && timeout "$TIMEOUT" wine "./$exe" </dev/null >"$log" 2>&1 )
    rc=$?
    echo "  退出码: $rc"
    # 结论判定
    if grep -qiE "bad exe format|is not a valid Win32 application|wine: cannot|could not load" "$log"; then
        echo "  结论: ❌ wine 无法加载（可能缺 32 位支持，安装 wine32）"
        RC_SUMMARY=1
    elif [ "$rc" -eq 124 ]; then
        echo "  结论: ⚠️ 超时（可能等待控制台输入，或计算过久）"
        RC_SUMMARY=1
    else
        if [ -f "$DATA/$res" ]; then
            echo "  结论: ✅ 运行结束并生成结果文件 $res ($(stat -c%s "$DATA/$res") 字节)"
        else
            echo "  结论: ✅ 能执行并正常退出，但未生成 $res（缺有效输入属正常，需由主程序先写输入）"
        fi
    fi
    echo "  日志尾部:"
    tail -n 5 "$log" | sed 's/^/    /'
    echo
done

echo "---- 汇总：$([ "$RC_SUMMARY" -eq 0 ] && echo '全部可执行' || echo '存在需要处理的问题') ----"
exit "$RC_SUMMARY"