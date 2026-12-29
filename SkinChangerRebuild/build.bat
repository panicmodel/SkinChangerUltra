@echo off
REM language: batch, file: build.bat
REM Builds SkinChangerRebuild.exe with MSVC x64. No CMake dependency.
setlocal
pushd "%~dp0"
if errorlevel 1 exit /b 1

if not defined VSDIR set "VSDIR=C:\Program Files\Microsoft Visual Studio\2022\Community"
if not exist "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" (
  set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
  if exist "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" (
    for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%I"
  )
)
if not exist "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" (
  echo [x] Ferramentas C++ do Visual Studio nao encontradas em "%VSDIR%".
  popd
  exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 (
  echo [x] vcvars64.bat falhou
  popd
  exit /b 1
)

if not exist build mkdir build
if not exist build (
  popd
  exit /b 1
)
python "%~dp0src\prepare_bundle.py"
if errorlevel 1 (
  popd
  exit /b 1
)
pushd build
if errorlevel 1 (
  popd
  exit /b 1
)

set IMGUI=..\third_party\imgui
set SRC=..\src

rc /nologo /fo menu_icon.res "%SRC%\menu_icon.rc"
if errorlevel 1 (
  popd
  popd
  exit /b 1
)

cl /nologo /std:c++17 /EHsc /O2 /MD /W3 /permissive- /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
   /I"%IMGUI%" /I"%IMGUI%\backends" /I"%SRC%" /I"..\third_party\keyauth\lib" /I"..\third_party\keyauth\lib\libsodium" ^
   "%SRC%\main.cpp" "%SRC%\catalog.cpp" "%SRC%\textures.cpp" "%SRC%\ui.cpp" "%SRC%\bridge.cpp" "%SRC%\license_client.cpp" "%SRC%\config_store.cpp" ^
   "%IMGUI%\imgui.cpp" "%IMGUI%\imgui_draw.cpp" "%IMGUI%\imgui_tables.cpp" ^
   "%IMGUI%\imgui_widgets.cpp" "%IMGUI%\imgui_demo.cpp" ^
   "%IMGUI%\backends\imgui_impl_win32.cpp" "%IMGUI%\backends\imgui_impl_dx11.cpp" ^
   menu_icon.res /Fe:SkinChangerCompleto.exe ^
   /link /MAP:SkinChangerCompleto.map user32.lib gdi32.lib shell32.lib ole32.lib windowscodecs.lib ^
         d3d11.lib dxgi.lib dcomp.lib dwmapi.lib d3dcompiler.lib /NODEFAULTLIB:LIBCMT ^
         "..\third_party\keyauth\library_x64.lib" "..\third_party\keyauth\lib\curl\libcurl.lib" "..\third_party\keyauth\lib\curl\zlib.lib" "..\third_party\keyauth\lib\libsodium\libsodium.lib" winhttp.lib

set ERR=%errorlevel%
popd
popd
if %ERR% neq 0 (
  echo [x] build falhou
  exit /b %ERR%
)
echo [ok] build\SkinChangerCompleto.exe

REM Distribuicao isolada: nao apaga nem altera os arquivos anteriores.
set "CLIENTE=%~dp0cliente-keyauth"
if not exist "%CLIENTE%" mkdir "%CLIENTE%"
copy /Y "%~dp0build\SkinChangerCompleto.exe" "%CLIENTE%\SkinChangerCompleto.exe" >nul
if errorlevel 1 exit /b 1
echo [ok] cliente-keyauth\SkinChangerCompleto.exe
