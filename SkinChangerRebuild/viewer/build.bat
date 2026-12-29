@echo off
setlocal
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" exit /b 1
for /f "usebackq delims=" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%I"
if not defined VSDIR exit /b 1
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1

set "ROOT=%~dp0.."
set "OUT=%ROOT%\build\catalog-viewer"
set "OBJ=%ROOT%\build\catalog-viewer-obj"
set "EXE=SkinCatalogViewer.exe"
set "CRT=/MT"
set "AUTH="
set "AUTH_SRC="
set "AUTH_INCLUDE="
set "AUTH_LIB="
if /I "%~1"=="olivia" (
    set "OUT=%ROOT%\build\catalog-viewer-olivia"
    set "OBJ=%ROOT%\build\catalog-viewer-olivia-obj"
    set "EXE=SkinCatalogViewer-Olivia.exe"
    set "CRT=/MD"
    set "AUTH=/DSKINCHANGER_VIEWER_OLIVIA"
    set AUTH_SRC="%ROOT%\src\license_client.cpp"
    set AUTH_INCLUDE=/I"%ROOT%\third_party\oliviauth\include"
    set AUTH_LIB="%ROOT%\third_party\oliviauth\lib\x64\OliviaAuth.lib"
)
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%OBJ%" mkdir "%OBJ%"

pushd "%~dp0"
rc /nologo /fo "%OBJ%\viewer.res" viewer.rc
set "RESULT=%errorlevel%"
popd
if not "%RESULT%"=="0" exit /b %RESULT%

pushd "%OBJ%"
set "IMGUI=%ROOT%\third_party\imgui"
set "SRC=%ROOT%\src"
cl /nologo /std:c++17 /EHsc /O2 %CRT% /W3 /permissive- /DNOMINMAX /DSKINCHANGER_CATALOG_VIEWER %AUTH% ^
    /I"%IMGUI%" /I"%IMGUI%\backends" /I"%SRC%" %AUTH_INCLUDE% ^
    "%~dp0main.cpp" "%SRC%\catalog.cpp" "%SRC%\textures.cpp" "%SRC%\ui.cpp" ^
    "%IMGUI%\imgui.cpp" "%IMGUI%\imgui_draw.cpp" "%IMGUI%\imgui_tables.cpp" "%IMGUI%\imgui_widgets.cpp" ^
    "%IMGUI%\backends\imgui_impl_win32.cpp" "%IMGUI%\backends\imgui_impl_dx11.cpp" ^
    %AUTH_SRC% viewer.res /Fe:"%OUT%\%EXE%" ^
    /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib ole32.lib windowscodecs.lib d3d11.lib dxgi.lib dwmapi.lib %AUTH_LIB%
set "RESULT=%errorlevel%"
popd
if not "%RESULT%"=="0" exit /b %RESULT%
if defined AUTH (
    copy /Y "%ROOT%\third_party\oliviauth\bin\x64\OliviaAuth.dll" "%OUT%\OliviaAuth.dll" >nul
    if errorlevel 1 exit /b 1
)
exit /b %RESULT%
