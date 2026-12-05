@echo off
chcp 65001 >nul
setlocal
echo ============================================
echo   Push _ci_bundle to Gitee (auto create repo)
echo ============================================
set /p OWNER=Gitee username: 
set /p REPO=Repository name [pzappqt-verify]: 
if "%REPO%"=="" set REPO=pzappqt-verify
echo.
echo It will ask for your Gitee personal token (input hidden).
echo Create one at: Gitee - Settings - Personal Access Tokens (scope: projects)
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0push_to_gitee.ps1" -Owner "%OWNER%" -Repo "%REPO%"
echo.
pause