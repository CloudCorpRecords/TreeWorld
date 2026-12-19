#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TreeTitleIntroSubsystem.generated.h"

class ACameraActor;
class APlayerController;
class SWidget;

UENUM()
enum class ETreeMenuPage : uint8
{
	Main,
	Settings,
	DemoBriefing,
	Recordings
};

UENUM(BlueprintType)
enum class ETreeLoadoutPreset : uint8
{
	AssaultCarbine UMETA(DisplayName = "Assault Carbine"),
	TacticalDMR    UMETA(DisplayName = "Tactical DMR"),
	CqbSmg         UMETA(DisplayName = "CQB SMG")
};

/**
 * Live-world Zelda OoT-style Main Menu & Match Flow for Small_City_LVL:
 * - Main Menu: DEMO | SETTINGS | (RECORDINGS only after a match) | QUIT
 * - DEMO: Loadout selector + 1-Map briefing card -> DEPLOY into gameplay
 * - In-Game: Press F10 or End to end match cleanly -> returns to Menu & unlocks RECORDINGS
 * - Recordings are ONLY queried after a match ends (zero boot memory overhead).
 */
UCLASS()
class TREECOMBAT_API UTreeTitleIntroSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	UFUNCTION(BlueprintCallable, Category = "TreeCombat|Title")
	void DeployIntoGame();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat|Title")
	void EndMatchToMenu();

	UFUNCTION(BlueprintCallable, Category = "TreeCombat|Title")
	void QuitGame();

	UFUNCTION(BlueprintPure, Category = "TreeCombat|Title")
	bool IsInTitleMode() const { return bTitleActive; }

	static bool IsWorldInTitleMode(const UWorld* World);

private:
	void TryActivateTitleMode();
	void RebuildMenuOverlay();
	void RemoveTitleOverlay();
	void SetMenuPage(ETreeMenuPage NewPage);
	void ApplyLoadoutToPlayer();
	void ApplyGraphicsPreset(int32 QualityLevel);
	void ApplyResolutionScale(int32 Pct);
	void ApplyFpsCap(int32 MaxFps);
	void ScanPostMatchRecordings();

	TSharedRef<SWidget> BuildMainPage();
	TSharedRef<SWidget> BuildSettingsPage();
	TSharedRef<SWidget> BuildDemoBriefingPage();
	TSharedRef<SWidget> BuildRecordingsPage();

	bool bTitleInitialized = false;
	bool bTitleActive = false;
	bool bHasCompletedMatch = false;
	ETreeMenuPage CurrentPage = ETreeMenuPage::Main;
	ETreeLoadoutPreset SelectedLoadout = ETreeLoadoutPreset::AssaultCarbine;

	int32 SelectedQuality = 1;  // 0=Low, 1=Med, 2=High
	int32 SelectedResScale = 85;
	int32 SelectedFpsCap = 60;

	TArray<FString> CachedRecordingEntries;

	float OrbitAngle = 0.4f;
	float BlendCleanupTimer = -1.0f;
	FVector OrbitCenter = FVector::ZeroVector;

	TWeakObjectPtr<ACameraActor> TitleCamera;
	TWeakObjectPtr<APlayerController> CachedPC;
	TSharedPtr<SWidget> TitleOverlayWidget;
	TSharedPtr<SWidget> TitleViewportContainer;
};
