@echo off
setlocal
set "PROJECT=%~dp0.."
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "SRC=%PROJECT%\SkinChangerRebuild\src"
set "IMGUI=%PROJECT%\SkinChangerRebuild\third_party\imgui"
if not exist "%PROJECT%\SkinChangerRebuild\build\tests-ui" mkdir "%PROJECT%\SkinChangerRebuild\build\tests-ui"
pushd "%PROJECT%\SkinChangerRebuild\build\tests-ui"
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /W4 /DNOMINMAX /DSKINCHANGER_CATALOG_VIEWER ^
 /I"%SRC%" /I"%IMGUI%" "%PROJECT%\Testes\test_ui_settings.cpp" ^
 "%SRC%\ui.cpp" "%SRC%\catalog.cpp" "%SRC%\textures.cpp" ^
 "%IMGUI%\imgui.cpp" "%IMGUI%\imgui_draw.cpp" "%IMGUI%\imgui_tables.cpp" "%IMGUI%\imgui_widgets.cpp" ^
 /Fe:test_ui_settings.exe /link user32.lib ole32.lib windowscodecs.lib d3d11.lib
if errorlevel 1 (
 popd
 exit /b 1
)
test_ui_settings.exe
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
