@echo off
setlocal
if not defined UE_ROOT set "UE_ROOT=C:\UE\UE_5.9"
set "EXE=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%EXE%" exit /b 1
if not exist "%~dp0TreeWorld.uproject" exit /b 1
if /i "%~1"=="check" exit /b 0
set "UE_SKIP_UBT_SDK_SETUP=1"
set "MAP=/Game/Map/Small_City_LVL"
if /i "%~1"=="menu" set "MAP=/Game/World/Lvl_World_WP"
start "TreeWorld Smooth" "%EXE%" "%~dp0TreeWorld.uproject" %MAP% -game -d3d11 -windowed -ResX=1600 -ResY=900 -NoSplash -NoLiveCoding -NoZenAutoLaunch -NoTrace -ShaderWorkingDir=Saved/TreeShaderWork -ini:Engine:[DerivedDataCacheGraphs]:TreeCheck=(Local),[DevOptions.Shaders]:ShaderCompilerCoreCountThreshold=32,[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=10,[DevOptions.Shaders]:NumUnusedShaderCompilingThreadsDuringGame=16 -ddc=TreeCheck -LocalDataCachePath="%~dp0Saved\TreeProbeCache" -abslog="%~dp0Saved\Logs\TreeWorldSmooth.log" -ExecCmds="sg.ShadowQuality 1,sg.PostProcessQuality 2,sg.EffectsQuality 1,sg.GlobalIlluminationQuality 1,sg.ReflectionQuality 0,sg.FoliageQuality 1,sg.ViewDistanceQuality 2,r.Shadow.Virtual.Enable 0,r.VolumetricFog 0,r.AntiAliasingMethod 2,r.ScreenPercentage 85,r.Streaming.PoolSize 3000,t.MaxFPS 60"
