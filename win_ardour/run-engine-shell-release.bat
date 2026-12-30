@echo off
REM Launch Release airdour_win_shell with Release waf + vcpkg DLLs on PATH.
setlocal
cd /d "%~dp0\.."

set "ROOT=%CD%"
if not defined VCPKG_INSTALLED_DIR set "VCPKG_INSTALLED_DIR=%ROOT%\tools\win-native\vcpkg_installed"
set "VCPKG=%VCPKG_INSTALLED_DIR%\x64-windows"
if not defined AIRDOUR_WAF_BUILD_DIR set "AIRDOUR_WAF_BUILD_DIR=%ROOT%\build-rel"
set "WAF=%AIRDOUR_WAF_BUILD_DIR%\libs"
set "EXE=%ROOT%\build-ninja-engine\artifacts\airdour_win_shell.exe"

if not exist "%EXE%" (
  echo Missing %EXE%
  echo Build: cmake --preset engine ^&^& cmake --build --preset engine  ^(from cmake\win64^)
  exit /b 1
)

set "PATH=%VCPKG%\bin;%WAF%\pbd;%WAF%\temporal;%WAF%\midi++2;%WAF%\evoral;%WAF%\ardour;%WAF%\audiographer;%WAF%\ptformat;%WAF%\lua;%WAF%\libltc;%WAF%\ctrl-interface\control_protocol;%WAF%\backends\dummy;%WAF%\backends\wasapi;%WAF%\ardour\panners;%WAF%\fst;%PATH%"
set "ARDOUR_DLL_PATH=%WAF%\ardour"
set "ARDOUR_BACKEND_PATH=%WAF%\backends\dummy;%WAF%\backends\wasapi"
set "ARDOUR_DATA_PATH=%ROOT%\share"

echo PATH includes Release waf libs. Launching:
echo   %EXE% %*
"%EXE%" %*
echo EXIT=%ERRORLEVEL%
exit /b %ERRORLEVEL%
