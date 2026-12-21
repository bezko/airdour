@echo off
rem Build the Airdour waf engine spine used by airdour_win_shell.
rem Usage: build-waf-release.cmd [waf-out-dir]   (default: <repo>\build-rel)
setlocal
set "ROOT=%~dp0..\.."
for %%I in ("%ROOT%") do set "ROOT=%%~fI"

call "%~dp0msvc-env.cmd" %1
if errorlevel 1 exit /b %ERRORLEVEL%
cd /d "%ROOT%"
set "PKG_CONFIG_PATH=%VCPKG%\lib\pkgconfig"
REM Build product spine needed by airdour_win_shell + WASAPI + ACE LV2s + panners
set "TARGETS=libpbd,libtemporal,libmidipp,libevoral,libardour_cp,libardour,sse_avx_functions"
rem libardour links the AVX/FMA/AVX-512 function libs through use, but
rem --targets does not pull dependencies in, and only the libs whose configure
rem check passed exist (waf stops on a task generator name that does not exist).
set "FPU_CONFIG=%WAF_OUT%\libs\ardour\libardour-config.h"
if exist "%FPU_CONFIG%" findstr /C:"#define FPU_AVX_FMA_SUPPORT 1" "%FPU_CONFIG%" >nul && set "TARGETS=%TARGETS%,sse_fma_functions"
if exist "%FPU_CONFIG%" findstr /C:"#define FPU_AVX512F_SUPPORT 1" "%FPU_CONFIG%" >nul && set "TARGETS=%TARGETS%,avx512f_functions"
set "TARGETS=%TARGETS%,dummy_audiobackend,wasapi_audiobackend,a-reverb,reasonablesynth,a-comp,a-eq,a-delay,a-limiter,a-gate,libardour_pan1in2out,libardour_pan2in2out,libardour_panvbap,libardour_panbalance,libaudiographer,libptformat,liblua,libltc"
echo waf targets: %TARGETS%
python waf build -o "%WAF_OUT%" -j %NUMBER_OF_PROCESSORS% --targets=%TARGETS%
set "WAF_RC=%ERRORLEVEL%"
if not "%WAF_RC%"=="0" exit /b %WAF_RC%

rem waf only posts the task generators named by --targets, so the anonymous
rem subst tgens that render the LV2 RDF files never run: the bundles would get
rem their DLL but no manifest.ttl and lilv would fail to load them. Render the
rem RDF files here with waf's own substitution (@LIB_EXT@ is the only token in
rem these templates) for every bundle whose plugin binary was linked above.
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
 "Get-ChildItem '%WAF_OUT%\libs\LV2' -Directory -Filter '*.lv2' | ForEach-Object { $b = $_.FullName; $s = Join-Path '%ROOT%\libs\plugins' $_.Name; if (Test-Path -PathType Container $s) { Get-ChildItem $s -Filter '*.ttl.in' | ForEach-Object { [IO.File]::WriteAllText((Join-Path $b $_.BaseName), [IO.File]::ReadAllText($_.FullName).Replace('@LIB_EXT@', '.dll')) } } }"
if errorlevel 1 exit /b 1

rem Panner modules are dlopen'd from <dll dir>\panners (panner_search_path) and
rem the bundled LV2s are scanned in <dll dir>\LV2, but waf writes them under
rem libs\panners\<variant> and libs\LV2. Without this stage, Session startup
rem finds no panner for 2/2 and PannerShell aborts with "No panner found".
if not exist "%WAF_OUT%\libs\ardour\panners" mkdir "%WAF_OUT%\libs\ardour\panners"
for /r "%WAF_OUT%\libs\panners" %%F in (*.dll) do copy /Y "%%F" "%WAF_OUT%\libs\ardour\panners\" >nul
if not exist "%WAF_OUT%\libs\ardour\LV2" mkdir "%WAF_OUT%\libs\ardour\LV2"
for /d %%D in ("%WAF_OUT%\libs\LV2\*.lv2") do xcopy /E /I /Y "%%~fD" "%WAF_OUT%\libs\ardour\LV2\%%~nxD\" >nul
exit /b 0
