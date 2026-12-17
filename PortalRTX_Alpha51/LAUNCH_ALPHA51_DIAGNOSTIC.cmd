@echo off
setlocal EnableExtensions DisableDelayedExpansion
pushd "%~dp0" || exit /b 1
where python.exe >nul 2>nul
if errorlevel 1 goto usepy
python.exe -I -B "%~dp0alpha51.py" --timing baseline --identity-test %*
goto result
:usepy
py.exe -3 -I -B "%~dp0alpha51.py" --timing baseline --identity-test %*
:result
set "rc=%errorlevel%"
popd
pause
exit /b %rc%
