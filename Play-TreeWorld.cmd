@echo off
setlocal
rem Uncooked Windows preview. The packaged executable does not use this launcher.
if not defined UE_ROOT set "UE_ROOT=C:\UE\UE_5.9"
set "EXE=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%EXE%" (
    echo Unreal Engine 5.9 not found. Set UE_ROOT to your Unreal installation.
    exit /b 1
)
if not exist "%~dp0TreeWorld.uproject" exit /b 1
if /i "%~1"=="check" (
    echo TreeWorld project and Unreal Engine located.
    exit /b 0
)
set "MAP=/Game/Map/Small_City_LVL"
if /i "%~1"=="menu" set "MAP=/Game/World/Lvl_World_WP"
start "TreeWorld" "%EXE%" "%~dp0TreeWorld.uproject" %MAP% -game -windowed -ResX=1600 -ResY=900 -NoSplash -ExecCmds="sg.ShadowQuality 2,sg.EffectsQuality 2,sg.ReflectionQuality 1,sg.GlobalIlluminationQuality 2,r.ScreenPercentage 80,t.MaxFPS 60"
