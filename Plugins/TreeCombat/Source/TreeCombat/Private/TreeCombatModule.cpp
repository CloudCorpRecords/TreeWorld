#include "Modules/ModuleManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreDelegates.h"
#include "MoviePlayer.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectBaseUtility.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif
#include "HAL/PlatformTime.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Styling/CoreStyle.h"

/**
 * Live Slate loading screen widget that runs on the MoviePlayer thread and polls
 * real UE asset compilation, shader compilation, and async package load progress.
 */
class STreeLoadingScreenWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STreeLoadingScreenWidget) {}
		SLATE_ARGUMENT(FString, MapTitle)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		MapTitle = InArgs._MapTitle;
		StartTime = FPlatformTime::Seconds();
		PeakAssets = 0;
		PeakShaders = 0;
		SmoothedProgress = 0.04f;

		ChildSlot
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 1.0f))
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 8.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("TREEWORLD")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 38))
					.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 18.0f)
				[
					SNew(STextBlock)
					.Text(this, &STreeLoadingScreenWidget::GetPhaseText)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(FLinearColor(0.76f, 0.85f, 0.94f, 1.0f))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 10.0f)
				[
					SNew(SBox)
					.WidthOverride(480.0f)
					.HeightOverride(10.0f)
					[
						SNew(SProgressBar)
						.Percent(this, &STreeLoadingScreenWidget::GetProgressPercent)
						.FillColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.22f, 1.0f))
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				.Padding(0.0f, 0.0f, 0.0f, 26.0f)
				[
					SNew(STextBlock)
					.Text(this, &STreeLoadingScreenWidget::GetDetailText)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
					.ColorAndOpacity(FLinearColor(0.60f, 0.68f, 0.76f, 1.0f))
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.HAlign(HAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("LMB Fire  |  RMB Aim Sights  |  R Reload  |  C/Ctrl Crouch  |  Z Prone  |  Q/E Lean  |  V Cam")))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(FLinearColor(0.48f, 0.54f, 0.62f, 1.0f))
				]
			]
		];
	}

private:
	FString MapTitle;
	double StartTime = 0.0;
	mutable int32 PeakAssets = 0;
	mutable int32 PeakShaders = 0;
	mutable float SmoothedProgress = 0.04f;

	void SampleLiveStats(int32& OutRemainingAssets, int32& OutRemainingShaders, float& OutAsyncPct, double& OutElapsed) const
	{
		OutRemainingAssets = 0;
		OutRemainingShaders = 0;
		OutAsyncPct = GetAsyncLoadPercentage(NAME_None);
		OutElapsed = FPlatformTime::Seconds() - StartTime;

#if WITH_EDITOR
		OutRemainingAssets = FAssetCompilingManager::Get().GetNumRemainingAssets();
		if (OutRemainingAssets > PeakAssets)
		{
			PeakAssets = OutRemainingAssets;
		}
		if (GShaderCompilingManager)
		{
			OutRemainingShaders = GShaderCompilingManager->GetNumRemainingJobs();
			if (OutRemainingShaders > PeakShaders)
			{
				PeakShaders = OutRemainingShaders;
			}
		}
#endif
	}

	TOptional<float> GetProgressPercent() const
	{
		int32 RemAssets = 0;
		int32 RemShaders = 0;
		float AsyncPct = -1.0f;
		double Elapsed = 0.0;
		SampleLiveStats(RemAssets, RemShaders, AsyncPct, Elapsed);

		float Target = SmoothedProgress;
		if (PeakAssets > 0 || PeakShaders > 0)
		{
			const float TotalPeak = float(FMath::Max(1, PeakAssets + PeakShaders));
			const float TotalRem = float(FMath::Max(0, RemAssets + RemShaders));
			const float CompileFrac = 1.0f - (TotalRem / TotalPeak);
			Target = FMath::Clamp(0.15f + CompileFrac * 0.82f, 0.05f, 0.98f);
		}
		else if (AsyncPct >= 0.0f)
		{
			Target = FMath::Clamp(AsyncPct / 100.0f, 0.05f, 0.95f);
		}
		else
		{
			// Smooth time-based creep during initial disk read before async/compile stats populate
			Target = FMath::Clamp(0.05f + float(Elapsed) * 0.012f, 0.05f, 0.45f);
		}

		// Monotonic smooth advance so the bar never jumps backward
		if (Target > SmoothedProgress)
		{
			SmoothedProgress = FMath::Lerp(SmoothedProgress, Target, 0.25f);
		}
		return SmoothedProgress;
	}

	FText GetPhaseText() const
	{
		int32 RemAssets = 0;
		int32 RemShaders = 0;
		float AsyncPct = -1.0f;
		double Elapsed = 0.0;
		SampleLiveStats(RemAssets, RemShaders, AsyncPct, Elapsed);

		const int32 PctInt = FMath::RoundToInt(SmoothedProgress * 100.0f);
		if (RemAssets > 0)
		{
			return FText::FromString(FString::Printf(TEXT("%s  —  PREPARING CITY ASSETS (%d%%)"), *MapTitle, PctInt));
		}
		if (RemShaders > 0)
		{
			return FText::FromString(FString::Printf(TEXT("%s  —  COMPILING SHADERS (%d%%)"), *MapTitle, PctInt));
		}
		return FText::FromString(FString::Printf(TEXT("%s  —  STREAMING WORLD (%d%%)"), *MapTitle, PctInt));
	}

	FText GetDetailText() const
	{
		int32 RemAssets = 0;
		int32 RemShaders = 0;
		float AsyncPct = -1.0f;
		double Elapsed = 0.0;
		SampleLiveStats(RemAssets, RemShaders, AsyncPct, Elapsed);

		const int32 Secs = FMath::Max(0, FMath::FloorToInt(Elapsed));
		const int32 Mins = Secs / 60;
		const int32 RemSecs = Secs % 60;

		FString Parts;
		if (RemAssets > 0)
		{
			Parts += FString::Printf(TEXT("Assets compiling: %d remaining   |   "), RemAssets);
		}
		if (RemShaders > 0)
		{
			Parts += FString::Printf(TEXT("Shaders: %d remaining   |   "), RemShaders);
		}
		if (Parts.IsEmpty())
		{
			Parts = TEXT("Loading packages & district geometry   |   ");
		}
		Parts += FString::Printf(TEXT("Elapsed %02d:%02d"), Mins, RemSecs);
		return FText::FromString(Parts);
	}
};

class FTreeCombatModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddRaw(this, &FTreeCombatModule::OnPreLoadMap);
		PostEngineInitHandle = FCoreDelegates::OnPostEngineInit.AddRaw(this, &FTreeCombatModule::ApplyRuntimeStabilityCVars);
	}

	virtual void ShutdownModule() override
	{
		if (PreLoadMapHandle.IsValid())
		{
			FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
			PreLoadMapHandle.Reset();
		}
		if (PostEngineInitHandle.IsValid())
		{
			FCoreDelegates::OnPostEngineInit.Remove(PostEngineInitHandle);
			PostEngineInitHandle.Reset();
		}
	}

private:
	FDelegateHandle PreLoadMapHandle;
	FDelegateHandle PostEngineInitHandle;

	void ApplyRuntimeStabilityCVars()
	{
		auto SetIntCVar = [](const TCHAR* Name, int32 Value) -> bool
		{
			if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
			{
				Var->Set(Value, ECVF_SetByCode);
				return true;
			}
			return false;
		};

		int32 Applied = 0;
		Applied += SetIntCVar(TEXT("fx.Niagara.SystemSimulation.AllowASync"), 0) ? 1 : 0;
		Applied += SetIntCVar(TEXT("fx.Niagara.SystemSimulation.ConcurrentGPUTickInit"), 0) ? 1 : 0;
		Applied += SetIntCVar(TEXT("fx.Niagara.SystemSimulation.TickTaskAllowFrameOverlap"), 0) ? 1 : 0;
		Applied += SetIntCVar(TEXT("fx.Niagara.SystemSimulation.TickTaskShouldWait"), 1) ? 1 : 0;
		Applied += SetIntCVar(TEXT("fx.Niagara.WaitOnPreGC"), 1) ? 1 : 0;
		Applied += SetIntCVar(TEXT("FX.NiagaraComponentPool.Enable"), 0) ? 1 : 0;

		UE_LOG(LogTemp, Log, TEXT("TreeCombat: Applied %d/6 runtime Niagara stability CVars (sync sim, no frame overlap, no pool)."), Applied);
	}

	void OnPreLoadMap(const FString& MapName)
	{
		ApplyRuntimeStabilityCVars();

		if (IsRunningDedicatedServer() || !IsMoviePlayerEnabled())
		{
			return;
		}

		FString MapTitle = TEXT("LOADING WORLD");
		if (MapName.Contains(TEXT("Small_City")))
		{
			MapTitle = TEXT("SMALL CITY");
		}
		else if (MapName.Contains(TEXT("Lvl_World")))
		{
			MapTitle = TEXT("TREEWORLD");
		}

		FLoadingScreenAttributes LoadingScreen;
		LoadingScreen.bAutoCompleteWhenLoadingCompletes = true;
		LoadingScreen.MinimumLoadingScreenDisplayTime = 0.5f;
		LoadingScreen.WidgetLoadingScreen = SNew(STreeLoadingScreenWidget).MapTitle(MapTitle);
		GetMoviePlayer()->SetupLoadingScreen(LoadingScreen);
	}
};

IMPLEMENT_MODULE(FTreeCombatModule, TreeCombat)
