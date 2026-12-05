# 云端 Linux 验证（界面 + 地图）

本目录/工程已内置一个**无显示环境冒烟自检**，不需要桌面、不需要 Windows 专有库：

```
PZ_SMOKE_WKS=<底图 .wks>  PZ_SMOKE_PNG=<输出 png>  QT_QPA_PLATFORM=offscreen  ./PzAppQt
```

自检内容：显示主窗 → 打开"导航(F3)"页 → 加载 `.wks` 底图（SpatiaLite）→ 等待渲染 →
整窗截图 → 打印统计（图层数/已绘制图层/路径元素/标注数）→ 退出码 0=通过、3=失败。

## 方式一：GitHub Actions（推送即跑）

仓库根目录需包含 `.github/workflows/linux-verify.yml`（已生成）。
推送后到 Actions 页看 `linux-verify`，结束后下载 artifact `linux-smoke`，内含：
`smoke_map.png`（界面+地图截图）、`smoke.log`。

要点：
* 测试用**精简数据** `data/map/Rwanda_ci.wks` + `data/map/Rwanda_ci.sqlite`（约 20 MB，
  12 张表 / 33 个图层），完整数据 `Rwanda.sqlite` 有 245 MB，不建议进 git。
* 若仓库里没有 `data/`，CI 会在"无显示冒烟自检"步骤报 `test -s` 失败——把 `data/` 一并提交，
  或用 Release/对象存储下载后再跑。

## 方式二：Docker（任意云端主机）

```bash
docker build -t pzappqt .
docker run --rm -v "$PWD/out:/out" pzappqt
# 产物：out/smoke_map.png、out/smoke.log
```

## 方式三：任意 Ubuntu 机器/VM

```bash
sudo apt-get install -y build-essential qtbase5-dev qt5-qmake qtbase5-dev-tools \
     libqt5serialport5-dev libqt5sql5-sqlite fonts-wqy-zenhei
cd PzAppQt && chmod +x build_linux.sh && ./build_linux.sh      # 构建 + 冒烟
./build_linux.sh --gui                                          # 有桌面时直接看界面
```

## 已验证的预期输出（本机 Windows offscreen 同路径实测）

```
[SMOKE] 底图路径: .../data/map/Rwanda_ci.wks 存在: true
[SMOKE] 底图图层数: 33 已绘制图层: 6 路径元素: 31731 标注: 12
[SMOKE] RESULT OK
```

## 已知限制（不影响"界面显示 + 地图加载"）

* `SG.exe` / `SG130.exe` / `ZD130.exe` / `AR370.exe` / `AR295.exe`：**32 位 Windows 控制台程序（PE32/CONSOLE）**。
  Linux 上通过 **Wine** 代跑（代码里 `PzDdjs::startExe()` 已按平台分支处理）：
  ```bash
  sudo dpkg --add-architecture i386
  sudo apt-get update && sudo apt-get install -y wine32 wine
  ```
  装好后"弹道解算(C)"即可用；未装 Wine 时只提示一次"未安装 wine"，其余功能不受影响。
* `YchjCanApp.dll`：Windows 专有 CAN 库，Linux 上会提示"库不存在"。
* 界面字体原为"宋体"，Linux 自动回退；Dockerfile/CI 里装了 `fonts-wqy-zenhei` 以保证中文可显示。

## 外部弹道程序（Wine）验证

5 个弹道解算程序 `SG.exe / SG130.exe / ZD130.exe / AR370.exe / AR295.exe` 都是
**32 位 Windows 控制台程序**（PE32 / CONSOLE / 仅导入 `KERNEL32.dll`），Linux 上靠 Wine 代跑：

```bash
sudo dpkg --add-architecture i386
sudo apt-get update && sudo apt-get install -y wine32 wine
chmod +x PzAppQt/ci/wine_probe.sh
PZ_DATA_DIR="$PWD/PzAppQt/data" PzAppQt/ci/wine_probe.sh
```

脚本会逐个启动并给出结论：能否加载、是否超时（可能在等控制台输入）、是否生成了结果文件 `DDJG.dat`。
GitHub Actions 里对应一个可选的 `wine-probe` job（失败不阻塞 `linux-verify`）。
