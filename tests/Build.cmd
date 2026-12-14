@echo off
setlocal
cd /d "%~dp0.."
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set "vs=%%i"
call "%vs%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
msbuild KanonFix.sln /p:Configuration=Release /p:Platform=x64 /v:minimal || exit /b 1
set "rsp=obj\Release\check.rsp"
> "%rsp%" (for %%f in (obj\Release\*.obj) do if /i not "%%~nf"=="main" if /i not "%%~nf"=="check" echo %%f)
cl /nologo /MT /EHsc /std:c++20 /utf-8 /DNOMINMAX /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /Isrc /Foobj\Release\check.obj /Febin\Release\check.exe tests\Check.cpp @"%rsp%" /link /MANIFEST:EMBED /LTCG /DEPENDENTLOADFLAG:0x800 bcrypt.lib iphlpapi.lib wlanapi.lib wevtapi.lib wbemuuid.lib setupapi.lib cfgmgr32.lib srclient.lib winhttp.lib ntdll.lib ole32.lib oleaut32.lib shell32.lib advapi32.lib user32.lib gdi32.lib
