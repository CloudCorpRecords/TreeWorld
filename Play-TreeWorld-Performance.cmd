@echo off
setlocal
if not defined UE_ROOT set "UE_ROOT=C:\UE\UE_5.9"
set "EXE=%UE_ROOT%\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%EXE%" exit /b 1
if not exist "%~dp0TreeWorld.uproject" exit /b 1
if /i "%~1"=="check" exit /b 0
set "UE_SKIP_UBT_SDK_SETUP=1"
start "TreeWorld Performance" "%EXE%" "%~dp0TreeWorld.uproject" /Game/Map/Small_City_LVL -game -windowed -ResX=1280 -ResY=720 -NoSplash -NoLiveCoding -NoZenAutoLaunch -NoTrace -ShaderWorkingDir=Saved/TreeShaderWork -ini:Engine:[DerivedDataCacheGraphs]:TreeCheck=(Local),[DevOptions.Shaders]:ShaderCompilerCoreCountThreshold=32,[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=10,[DevOptions.Shaders]:NumUnusedShaderCompilingThreadsDuringGame=17,[/Script/WindowsTargetPlatform.WindowsTargetSettings]:AudioNumBuffersToEnqueue=3 -ddc=TreeCheck -LocalDataCachePath="%~dp0Saved\TreeProbeCache" -abslog="%~dp0Saved\Logs\TreeWorldPerformance.log" -ExecCmds="sg.ShadowQuality 0,sg.PostProcessQuality 0,sg.EffectsQuality 0,sg.GlobalIlluminationQuality 0,sg.ReflectionQuality 0,sg.FoliageQuality 1,sg.ViewDistanceQuality 1,r.AntiAliasingMethod 2,r.ScreenPercentage 70,r.MotionBlurQuality 0,r.BloomQuality 0,r.FilmGrain 0,r.Streaming.PoolSize 2500,r.VolumetricFog 0,r.SSR.Quality 0,t.MaxFPS 60,stat FPS,stat unit"
