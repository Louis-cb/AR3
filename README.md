# PzAppQt 云端 Linux 验证包（可直接上传）

把**本文件夹整体**作为一个仓库上传（GitHub / GitLab / Gitee 均可），云端 CI 会自动：
装 Qt5 → 编译 → **无显示模式启动程序** → 打开"导航(F3)"页 → 加载底图 `data/map/Rwanda_ci.wks`
→ 截整窗图 → 上传 artifact（`smoke_map.png` + `smoke.log`）。

本地不需要 Linux、不需要编译、不需要桌面。

---

## 方式 A：GitHub 网页上传（完全不用 git）

1. 登录 GitHub → 右上角 **+** → **New repository** → 名字随意（如 `pzappqt-verify`）
   → 选 Public（公开仓库 CI 免费不限分钟）→ **Create repository**。
2. 新仓库页面点 **uploading an existing file**（或 Add file → Upload files）。
3. 打开本文件夹，把里面的内容**全部**拖进网页：
   * `PzAppQt/`（源码 + 精简数据）
   * `.github/`（**隐藏文件夹**，Windows 资源管理器需勾选"显示隐藏的项目"才看得到）
   * `Dockerfile`、`.gitlab-ci.yml`、`README.md`
4. 页面底部 **Commit changes**。
5. 点仓库顶部 **Actions** → 左侧 `linux-verify` → 等约 8~15 分钟变绿。
6. 点进这次运行 → 页面底部 **Artifacts** → 下载 `linux-smoke`，
   解压得到 `smoke_map.png`（界面+地图截图）和 `smoke.log`（图层/绘制统计）。

> 一次上传有 230 个文件、约 38 MB；GitHub 单文件上限 100 MB，没问题。
> 注意：**不要**把 `data/map/Rwanda.sqlite`（245 MB）传上来，本包已用精简版 `Rwanda_ci.sqlite`（19.5 MB）。

## 方式 B：GitHub Desktop（图形界面，推荐）

1. 安装 GitHub Desktop → **File → Add local repository** → 选本文件夹。
2. 右上 **Publish repository**（可勾 private；私有仓库每月 2000 分钟免费额度，一次约 10 分钟）。
3. 之后同方式 A 第 5~6 步。

## 方式 C：命令行 git

```bash
cd <本文件夹>
git init -b main
git add .
git commit -m "PzAppQt linux verification"
git remote add origin https://github.com/<你的账号>/pzappqt-verify.git
git push -u origin main
```

## 方式 D：GitLab

直接 push 即可（`.gitlab-ci.yml` 已写好 build + smoke 两阶段）。
Pipeline 页面 → 该次 pipeline → **Artifacts** 下载截图与日志。

## 方式 E：任意云主机 + Docker（不需要仓库）

```bash
docker build -t pzappqt .
docker run --rm -v "$PWD/out:/out" pzappqt
# 产物：out/smoke_map.png、out/smoke.log
```

---

## 产物长什么样

`smoke.log` 里会有类似（本机同路径实测值）：

```
[SMOKE] 数据目录: .../PzAppQt/data
[SMOKE] 底图路径: .../data/map/Rwanda_ci.wks 存在: true
[SMOKE] 底图图层数: 33  已绘制图层: 6  路径元素: 30997  标注: 11
[SMOKE] RESULT OK
```

`smoke_map.png` 就是主程序窗口的截图：菜单栏、工具栏、左侧地图（国界/省界/湖泊轮廓已渲染）、
右侧数据表。**这就是"界面能显示、地图能加载"的证据。**

## 能证明 / 不能证明

* ✅ Linux 下编译通过；界面能创建并渲染；地图 `.wks` + SpatiaLite 能加载并绘制；不依赖 Windows API 才能启动。
* ⚠️ 不能证明：鼠标交互手感、CAN 通信（Windows 专有 DLL）、外部弹道程序
  （`SG.exe` 等是 32 位 Windows 控制台程序，另有可选 job `wine-probe` 专门验证 Wine 能否代跑）。

## 可选：Wine 探针

推送后 Actions 里还有一个可选的 `wine-probe` job（失败不影响主流程），它会安装 32 位 Wine，
逐个启动 `SG.exe / SG130.exe / ZD130.exe / AR370.exe / AR295.exe`，日志会说明：
能否加载、是否超时（可能在等控制台输入）、是否生成了结果文件 `DDJG.dat`。
本地手动执行：`PZ_DATA_DIR="$PWD/PzAppQt/data" PzAppQt/ci/wine_probe.sh`

---

## 方式 F：码云 Gitee（国内更快）

Gitee 的 CI 叫 **Gitee Go**，和 GitHub Actions 不是一回事：配置文件要放在仓库根目录
`.workflow/` 下（本包已带 `.workflow/linux-verify.yml`），并且**需要账号完成实名认证**、
在仓库「流水线」页面导入启用。

### F1. 上传代码（网页操作，不用 git）
1. Gitee → 新建仓库（建议公开，CI 额度更宽松）；
2. 仓库页 → **上传文件**（或「+」→ 上传附件/文件），把本文件夹内容拖进去：
   `PzAppQt/`、`.github/`、`.workflow/`、`Dockerfile`、`.gitlab-ci.yml`、`README.md`；
   `.github` / `.workflow` 是隐藏文件夹，Windows 里要开「显示隐藏的项目」；
3. 提交。

### F2. 启用 Gitee Go 流水线
1. 仓库页 → **流水线 / Gitee Go** → 新建流水线；
2. 选择「导入已有配置文件」，指向 `.workflow/linux-verify.yml`（或在编辑器里直接粘贴该文件内容）；
3. 保存并运行；
4. 运行结束后在流水线的「制品/日志」里下载 `smoke_map.png` 与 `smoke.log`。

> 若 Gitee Go 环境里没有 sudo 或 apt 不可用，把脚本换成使用其内置镜像的包管理器命令，
> 或改用 F3（Gitee 只存代码，用 GitHub Actions / Docker 云主机做验证）。

### F3. 只用 Gitee 存代码
Gitee 仓库可以只承担「放代码」，验证放到别处：
* GitHub Actions（公开仓库免费不限分钟）——本包 `.github/workflows/linux-verify.yml` 直接可用；
* 任意云主机 Docker：`docker build -t pzappqt . && docker run --rm -v "$PWD/out:/out" pzappqt`。

---

## 方式 G：网页只能选文件？用脚本整包上传（Gitee）

Gitee 的「上传文件」对话框只能选**文件**、不能选文件夹（231 个文件没法手点）。
用同目录下的 `push_to_gitee.ps1` 一步完成：自动建仓库 → git 提交 → 推送 → 抹掉令牌。

```powershell
# 1) Gitee → 设置 → 私人令牌 → 生成（只勾 projects 仓库读写）
# 2) 在 _ci_bundle 目录里执行（会以隐藏方式提示输入令牌）
powershell -ExecutionPolicy Bypass -File .\push_to_gitee.ps1 -Owner 你的Gitee用户名 -Repo pzappqt-verify
```

失败排查：
* `令牌校验失败` → 令牌没勾 `projects` 或已过期；
* `git 未找到` → `winget install --id Git.Git --scope user`；
* `推送失败` → 仓库非空（脚本用 `--force`，如仍失败请新建空仓库）。

> 若不想把令牌交给任何人，就自己运行这个脚本；若希望我代跑，请把**临时令牌**发我并说明用完即撤销。
