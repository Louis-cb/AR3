@echo off
chcp 65001 >nul
setlocal
echo ==================================================
echo   Push _ci_bundle to GitHub (existing repo)
echo ==================================================
set /p REPO=Repo URL [https://github.com/Louis-cb/AR3.git]: 
if "%REPO%"=="" set REPO=https://github.com/Louis-cb/AR3.git
echo.
echo Token: GitHub - Settings - Developer settings - Fine-grained tokens
echo        Repository access: Louis-cb/AR3 ; Permissions: Contents = Read and write
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_to_github.ps1" -RepoUrl "%REPO%"
echo.
pause