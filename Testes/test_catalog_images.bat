@echo off
setlocal
set "PROJECT=%~dp0.."
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not exist "%PROJECT%\SkinChangerRebuild\build\tests" mkdir "%PROJECT%\SkinChangerRebuild\build\tests"
pushd "%PROJECT%\SkinChangerRebuild\build\tests"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /DNOMINMAX /I"%PROJECT%\SkinChangerRebuild\src" ^
  "%PROJECT%\Testes\test_catalog_images.cpp" "%PROJECT%\SkinChangerRebuild\src\catalog.cpp" ^
  "%PROJECT%\SkinChangerRebuild\src\textures.cpp" /Fe:test_catalog_images.exe ^
  /link ole32.lib windowscodecs.lib d3d11.lib
if errorlevel 1 (
  popd
  exit /b 1
)
test_catalog_images.exe "%PROJECT%\SkinChangerRebuild"
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
