<#
.SYNOPSIS
  把 _ci_bundle 一键推送到 Gitee（自动建仓库、自动提交、推完抹掉令牌）。

.DESCRIPTION
  网页"上传文件"只能选文件、不能选文件夹，231 个文件手点不现实；
  这个脚本用 Gitee 开放 API + git 完成整包上传。

  前置：创建 Gitee 私人令牌
    Gitee → 头像 → 设置 → 私人令牌 → 生成新令牌 → 勾选 projects（仓库读写）
    ⚠️ 用完请立即在该页面撤销令牌。

.EXAMPLE
  .\push_to_gitee.ps1 -Owner yourname -Repo pzappqt-verify
  # 会以安全方式提示输入令牌，不在命令行留痕
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$Owner,
    [Parameter(Mandatory=$true)][string]$Repo,
    [string]$Token,
    [switch]$Private,
    [string]$Bundle = (Join-Path $PSScriptRoot '.')
)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

function Fail($msg) { Write-Host "[失败] $msg" -ForegroundColor Red; exit 1 }

# ---- 1. 取令牌 ----
if ([string]::IsNullOrWhiteSpace($Token)) {
    $sec = Read-Host -AsSecureString "请输入 Gitee 私人令牌（输入不显示）"
    $Token = [Runtime.InteropServices.Marshal]::PtrToStringAuto(
        [Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec))
}
if ([string]::IsNullOrWhiteSpace($Token)) { Fail "令牌为空" }

# ---- 2. 校验令牌 & 取用户名 ----
try {
    $me = Invoke-RestMethod -Uri "https://gitee.com/api/v5/user?access_token=$Token" -TimeoutSec 30
    Write-Host "[OK] 令牌有效，账号: $($me.login)"
} catch {
    Fail "令牌校验失败（$($_.Exception.Message)）。请确认令牌未过期、勾选了 projects 权限"
}
$Owner = if ($me.login) { $me.login } else { $Owner }

# ---- 3. 建仓库（已存在则跳过） ----
$repoUrl = "https://gitee.com/$Owner/$Repo"
try {
    $exists = Invoke-RestMethod -Uri "https://gitee.com/api/v5/repos/$Owner/$Repo" -TimeoutSec 30
    Write-Host "[OK] 仓库已存在: $repoUrl"
} catch {
    Write-Host "[..] 仓库不存在，正在创建: $Repo"
    $body = @{
        access_token = $Token
        name         = $Repo
        private      = if ($Private) { 'true' } else { 'false' }
        auto_init    = 'false'
        description  = 'PzAppQt Linux verification (Qt5 port of the fire-control app)'
    }
    try {
        $created = Invoke-RestMethod -Method Post -Uri "https://gitee.com/api/v5/user/repos" -Body $body -TimeoutSec 60
        Write-Host "[OK] 已创建: $($created.html_url)"
    } catch {
        Fail "创建仓库失败（$($_.Exception.Message)）。请到 Gitee 手动新建空仓库后重试"
    }
}

# ---- 4. git 提交并推送 ----
$git = (Get-Command git -ErrorAction SilentlyContinue).Source
if (-not $git) {
    foreach ($c in @("$env:ProgramFiles\Git\cmd\git.exe", "$env:LOCALAPPDATA\Programs\Git\cmd\git.exe")) {
        if (Test-Path $c) { $git = $c; break }
    }
}
if (-not $git) { Fail "未找到 git。请先安装: winget install --id Git.Git --scope user" }
Write-Host "[OK] git: $(& $git --version)"

Set-Location $Bundle
if (-not (Test-Path '.git')) {
    & $git init -b master | Out-Null
    Write-Host "[OK] git init"
}
& $git config user.name  "$Owner" | Out-Null
& $git config user.email "$Owner@users.noreply.gitee.com" | Out-Null
& $git add -A
& $git commit -m "PzAppQt: Qt5 port + Linux CI verification bundle" 2>$null | Out-Null
Write-Host "[OK] 已暂存并提交（无变化时忽略）"

$remote = "https://oauth2:$Token@gitee.com/$Owner/$Repo.git"
& $git remote remove origin 2>$null | Out-Null
& $git remote add origin $remote
& $git push -u origin master --force 2>&1 | ForEach-Object { "    $_" }
if ($LASTEXITCODE -ne 0) { Fail "推送失败（检查令牌权限、仓库是否为空、网络）" }

# ---- 5. 抹掉令牌，避免留在 .git/config ----
& $git remote set-url origin "https://gitee.com/$Owner/$Repo.git"

Write-Host ""
Write-Host "[完成] 仓库地址: $repoUrl" -ForegroundColor Green
Write-Host "       Actions/Gitee Go 入口: $repoUrl/pipeline  （或 $repoUrl/attach_files）"
Write-Host "       请立刻到 Gitee → 设置 → 私人令牌 撤销刚才的令牌！" -ForegroundColor Yellow