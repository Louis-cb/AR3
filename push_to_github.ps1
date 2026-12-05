<#
.SYNOPSIS
  Push _ci_bundle to an existing GitHub repository.

.EXAMPLE
  .\push_to_github.ps1 -Repo https://github.com/Louis-cb/AR3.git
  # token will be prompted (hidden)
#>
[CmdletBinding()]
param(
    [string]$RepoUrl = "https://github.com/Louis-cb/AR3.git",
    [string]$Token,
    [string]$Branch = "main",
    [string]$Bundle = $PSScriptRoot
)
$ErrorActionPreference = 'Stop'

function Fail($m) { Write-Host "[FAIL] $m" -ForegroundColor Red; exit 1 }

if ([string]::IsNullOrWhiteSpace($Token)) {
    $sec = Read-Host -AsSecureString "GitHub token (input hidden; scope: Contents Read and write)"
    $Token = [Runtime.InteropServices.Marshal]::PtrToStringAuto(
        [Runtime.InteropServices.Marshal]::SecureStringToBSTR($sec))
}
if ([string]::IsNullOrWhiteSpace($Token)) { Fail "empty token" }

$git = $null
foreach ($c in @("$env:ProgramFiles\Git\cmd\git.exe", "$env:LOCALAPPDATA\Programs\Git\cmd\git.exe")) {
    if (Test-Path $c) { $git = $c; break }
}
if (-not $git) {
    $g = Get-Command git -ErrorAction SilentlyContinue
    if ($g) { $git = $g.Source }
}
if (-not $git) { Fail "git not found. Install: winget install --id Git.Git --scope user" }
Write-Host "[OK] $(& $git --version)"

Set-Location $Bundle
if (-not (Test-Path '.git')) {
    & $git init -b $Branch | Out-Null
    Write-Host "[OK] git init ($Branch)"
} else {
    & $git checkout -B $Branch | Out-Null
}

& $git config user.name  "Louis-cb" | Out-Null
& $git config user.email "Louis-cb@users.noreply.github.com" | Out-Null
& $git add -A
& $git commit -m "PzAppQt Qt5 port + Linux CI verification" 2>$null | Out-Null
Write-Host "[OK] staged & committed"

$auth = $RepoUrl -replace '^https://', "https://x-access-token:$Token@"
& $git remote remove origin 2>$null | Out-Null
& $git remote add origin $auth
& $git push -u origin $Branch --force 2>&1 | ForEach-Object { "    $_" }
if ($LASTEXITCODE -ne 0) { Fail "push failed (token scope / repo permission / network)" }

# scrub token from .git/config
& $git remote set-url origin $RepoUrl

Write-Host ""
Write-Host "[DONE] $RepoUrl" -ForegroundColor Green
Write-Host "       Actions: $($RepoUrl -replace '\.git$','')/actions"
Write-Host "       Revoke the token now." -ForegroundColor Yellow