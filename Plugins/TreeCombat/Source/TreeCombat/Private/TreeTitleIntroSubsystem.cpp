#include "TreeTitleIntroSubsystem.h"
#include "TreeTacticalComponent.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SWeakWidget.h"
#include "Widgets/Text/STextBlock.h"

bool UTreeTitleIntroSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	return World->GetMapName().Contains(TEXT("Small_City"));
}

void UTreeTitleIntroSubsystem::Deinitialize()
{
	RemoveTitleOverlay();
	Super::Deinitialize();
}

TStatId UTreeTitleIntroSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTreeTitleIntroSubsystem, STATGROUP_Tickables);
}

bool UTreeTitleIntroSubsystem::IsWorldInTitleMode(const UWorld* World)
{
	if (!World) return false;
	if (const UTreeTitleIntroSubsystem* Sub = World->GetSubsystem<UTreeTitleIntroSubsystem>())
	{
		return Sub->IsInTitleMode();
	}
	return false;
}

void UTreeTitleIntroSubsystem::TryActivateTitleMode()
{
	UWorld* World = GetWorld();
	if (!World) return;

	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	APawn* Pawn = PC->GetPawn();
	if (!Pawn)
	{
		return;
	}

	CachedPC = PC;
	OrbitCenter = Pawn->GetActorLocation() + FVector(0.0f, 0.0f, 200.0f);

	if (!TitleCamera.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector InitLoc = OrbitCenter + FVector(4800.0f, 0.0f, 5200.0f);
		const FRotator InitRot = (OrbitCenter - InitLoc).Rotation();
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), InitLoc, InitRot, Params);
		if (!Cam)
		{
			return;
		}
		if (UCameraComponent* CamComp = Cam->GetCameraComponent())
		{
			CamComp->SetFieldOfView(72.0f);
			CamComp->bConstrainAspectRatio = false;
		}
		TitleCamera = Cam;
	}

	bTitleInitialized = true;
	bTitleActive = true;
	CurrentPage = ETreeMenuPage::Main;

	PC->SetViewTarget(TitleCamera.Get());
	PC->SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);

	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::SetMenuPage(ETreeMenuPage NewPage)
{
	CurrentPage = NewPage;
	if (NewPage == ETreeMenuPage::Recordings && bHasCompletedMatch)
	{
		ScanPostMatchRecordings();
	}
	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::RebuildMenuOverlay()
{
	RemoveTitleOverlay();
	if (!bTitleActive || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	TSharedRef<SWidget> PageContent = BuildMainPage();
	switch (CurrentPage)
	{
	case ETreeMenuPage::Settings:     PageContent = BuildSettingsPage(); break;
	case ETreeMenuPage::DemoBriefing: PageContent = BuildDemoBriefingPage(); break;
	case ETreeMenuPage::Recordings:   PageContent = BuildRecordingsPage(); break;
	default: break;
	}

	TitleOverlayWidget =
		SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(FMargin(68.0f, 0.0f, 0.0f, 0.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.06f, 0.80f))
			.Padding(FMargin(34.0f, 30.0f))
			[
				PageContent
			]
		];

	TitleViewportContainer = SNew(SWeakWidget).PossiblyNullContent(TitleOverlayWidget.ToSharedRef());
	GEngine->GameViewport->AddViewportWidgetContent(TitleViewportContainer.ToSharedRef(), 100);
}

TSharedRef<SWidget> UTreeTitleIntroSubsystem::BuildMainPage()
{
	TWeakObjectPtr<UTreeTitleIntroSubsystem> WeakThis(this);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("TREEWORLD")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 38))
			.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 26)
		[
			SNew(STextBlock)
			.Text(FText::FromString(bHasCompletedMatch ? TEXT("MATCH COMPLETE  //  LIVE CITY FEED") : TEXT("LIVE DISTRICT FEED  //  SMALL CITY")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
			.ColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.22f, 0.95f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(SBox).WidthOverride(280.0f).HeightOverride(48.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.92f, 0.72f, 0.18f, 0.96f))
				.OnClicked_Lambda([WeakThis]() {
					if (UTreeTitleIntroSubsystem* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::DemoBriefing);
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("DEMO")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
					.ColorAndOpacity(FLinearColor(0.04f, 0.05f, 0.07f, 1.0f))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(SBox).WidthOverride(280.0f).HeightOverride(44.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.16f, 0.20f, 0.26f, 0.94f))
				.OnClicked_Lambda([WeakThis]() {
					if (UTreeTitleIntroSubsystem* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::Settings);
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("SETTINGS")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(FLinearColor(0.92f, 0.95f, 0.98f, 1.0f))
				]
			]
		];

	// Recordings button is ONLY shown after completing a match (never loaded on boot!)
	if (bHasCompletedMatch)
	{
		Box->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
		[
			SNew(SBox).WidthOverride(280.0f).HeightOverride(44.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.18f, 0.26f, 0.34f, 0.94f))
				.OnClicked_Lambda([WeakThis]() {
					if (UTreeTitleIntroSubsystem* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::Recordings);
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("POST-MATCH RECORDINGS")))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity(FLinearColor(0.85f, 0.94f, 1.0f, 1.0f))
				]
			]
		];
	}

	Box->AddSlot().AutoHeight().Padding(0, 4, 0, 0)
	[
		SNew(SBox).WidthOverride(280.0f).HeightOverride(36.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.ButtonColorAndOpacity(FLinearColor(0.12f, 0.14f, 0.18f, 0.85f))
			.OnClicked_Lambda([WeakThis]() {
				if (UTreeTitleIntroSubsystem* S = WeakThis.Get()) S->QuitGame();
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("QUIT")))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
				.ColorAndOpacity(FLinearColor(0.75f, 0.80f, 0.86f, 1.0f))
			]
		]
	];

	return Box;
}

TSharedRef<SWidget> UTreeTitleIntroSubsystem::BuildSettingsPage()
{
	TWeakObjectPtr<UTreeTitleIntroSubsystem> WeakThis(this);

	auto MakeChoiceBtn = [](const FString& Label, bool bSelected, TFunction<void()> OnClick) -> TSharedRef<SWidget>
	{
		return SNew(SBox).WidthOverride(92.0f).HeightOverride(34.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.ButtonColorAndOpacity(bSelected ? FLinearColor(0.92f, 0.72f, 0.18f, 0.96f) : FLinearColor(0.16f, 0.20f, 0.26f, 0.90f))
			.OnClicked_Lambda([OnClick]() { OnClick(); return FReply::Handled(); })
			[
				SNew(STextBlock)
				.Text(FText::FromString(Label))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
				.ColorAndOpacity(bSelected ? FLinearColor(0.04f, 0.05f, 0.07f, 1.0f) : FLinearColor(0.9f, 0.93f, 0.96f, 1.0f))
			]
		];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("SETTINGS")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 24))
			.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("GRAPHICS QUALITY"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FLinearColor(0.75f, 0.82f, 0.90f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("LOW"), SelectedQuality == 0, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyGraphicsPreset(0); }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("MEDIUM"), SelectedQuality == 1, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyGraphicsPreset(1); }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ MakeChoiceBtn(TEXT("HIGH"), SelectedQuality == 2, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyGraphicsPreset(2); }) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("RESOLUTION SCALE"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FLinearColor(0.75f, 0.82f, 0.90f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("70%"), SelectedResScale == 70, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyResolutionScale(70); }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("85%"), SelectedResScale == 85, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyResolutionScale(85); }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ MakeChoiceBtn(TEXT("100%"), SelectedResScale == 100, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyResolutionScale(100); }) ]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("FPS LIMIT"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FLinearColor(0.75f, 0.82f, 0.90f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 22)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("30 FPS"), SelectedFpsCap == 30, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyFpsCap(30); }) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)[ MakeChoiceBtn(TEXT("60 FPS"), SelectedFpsCap == 60, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyFpsCap(60); }) ]
			+ SHorizontalBox::Slot().AutoWidth()[ MakeChoiceBtn(TEXT("UNCAP"), SelectedFpsCap == 0, [WeakThis]() { if (auto* S = WeakThis.Get()) S->ApplyFpsCap(0); }) ]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).WidthOverride(288.0f).HeightOverride(40.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.18f, 0.22f, 0.28f, 0.95f))
				.OnClicked_Lambda([WeakThis]() {
					if (auto* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::Main);
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("BACK"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12)).ColorAndOpacity(FLinearColor(0.92f, 0.95f, 0.98f, 1.0f))
				]
			]
		];
}

TSharedRef<SWidget> UTreeTitleIntroSubsystem::BuildDemoBriefingPage()
{
	TWeakObjectPtr<UTreeTitleIntroSubsystem> WeakThis(this);

	auto MakeLoadoutBtn = [&](const FString& Title, const FString& Stats, ETreeLoadoutPreset Preset) -> TSharedRef<SWidget>
	{
		const bool bSel = (SelectedLoadout == Preset);
		return SNew(SBox).WidthOverride(340.0f).HeightOverride(48.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Left).VAlign(VAlign_Center)
			.ButtonColorAndOpacity(bSel ? FLinearColor(0.92f, 0.72f, 0.18f, 0.95f) : FLinearColor(0.14f, 0.18f, 0.24f, 0.92f))
			.OnClicked_Lambda([WeakThis, Preset]() {
				if (auto* S = WeakThis.Get()) { S->SelectedLoadout = Preset; S->RebuildMenuOverlay(); }
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Title)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity(bSel ? FLinearColor(0.04f, 0.05f, 0.07f, 1.0f) : FLinearColor(0.95f, 0.97f, 1.0f, 1.0f))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Stats)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(bSel ? FLinearColor(0.12f, 0.12f, 0.12f, 1.0f) : FLinearColor(0.68f, 0.76f, 0.84f, 1.0f))
				]
			]
		];
	};

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("DEMO  //  LOADOUT & MAP"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 20)).ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.08f, 0.10f, 0.14f, 0.92f))
			.Padding(FMargin(12.0f, 10.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("MAP: SMALL CITY — DISTRICT CONTROL"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11)).ColorAndOpacity(FLinearColor(0.95f, 0.76f, 0.22f, 1.0f))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 3, 0, 0)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("6 Sectors (Exchange, Works, Freight, Viaduct, Market, Junction)\nBodycam Tactical  |  1-Hit Headshots  |  Press F10 anytime to End Match"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FLinearColor(0.78f, 0.84f, 0.90f, 1.0f))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("SELECT LOADOUT"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 10)).ColorAndOpacity(FLinearColor(0.75f, 0.82f, 0.90f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[ MakeLoadoutBtn(TEXT("ASSAULT CARBINE"), TEXT("30 / 150 Ammo  |  Balanced ROF  |  1-Hit Headshot"), ETreeLoadoutPreset::AssaultCarbine) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[ MakeLoadoutBtn(TEXT("TACTICAL DMR"), TEXT("15 / 90 Ammo  |  High Body Dmg (55)  |  Precision"), ETreeLoadoutPreset::TacticalDMR) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 18)[ MakeLoadoutBtn(TEXT("CQB SMG"), TEXT("40 / 200 Ammo  |  Fast ROF & 1.4s Reload"), ETreeLoadoutPreset::CqbSmg) ]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
		[
			SNew(SBox).WidthOverride(340.0f).HeightOverride(46.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.92f, 0.72f, 0.18f, 0.98f))
				.OnClicked_Lambda([WeakThis]() {
					if (auto* S = WeakThis.Get()) S->DeployIntoGame();
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("DEPLOY INTO MATCH  [ENTER]"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).ColorAndOpacity(FLinearColor(0.04f, 0.05f, 0.07f, 1.0f))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).WidthOverride(340.0f).HeightOverride(36.0f)
			[
				SNew(SButton)
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.ButtonColorAndOpacity(FLinearColor(0.16f, 0.20f, 0.26f, 0.90f))
				.OnClicked_Lambda([WeakThis]() {
					if (auto* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::Main);
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("BACK"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11)).ColorAndOpacity(FLinearColor(0.88f, 0.92f, 0.96f, 1.0f))
				]
			]
		];
}

TSharedRef<SWidget> UTreeTitleIntroSubsystem::BuildRecordingsPage()
{
	TWeakObjectPtr<UTreeTitleIntroSubsystem> WeakThis(this);

	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("POST-MATCH RECORDINGS"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 20)).ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 14)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Loaded only after match end to keep boot memory light.\nImport clips in Editor via Tools/Replay/ImportHighlight.py"))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 9)).ColorAndOpacity(FLinearColor(0.68f, 0.76f, 0.84f, 1.0f))
		];

	if (CachedRecordingEntries.Num() == 0)
	{
		Box->AddSlot().AutoHeight().Padding(0, 4, 0, 16)
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("No replay clips saved yet. Press Esc -> Save Replay during a match."))).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FLinearColor(0.85f, 0.72f, 0.45f, 1.0f))
		];
	}
	else
	{
		for (const FString& Entry : CachedRecordingEntries)
		{
			Box->AddSlot().AutoHeight().Padding(0, 2, 0, 4)
			[
				SNew(STextBlock).Text(FText::FromString(Entry)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 10)).ColorAndOpacity(FLinearColor(0.88f, 0.94f, 1.0f, 1.0f))
			];
		}
	}

	Box->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SBox).WidthOverride(300.0f).HeightOverride(38.0f)
		[
			SNew(SButton)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			.ButtonColorAndOpacity(FLinearColor(0.18f, 0.22f, 0.28f, 0.95f))
			.OnClicked_Lambda([WeakThis]() {
				if (auto* S = WeakThis.Get()) S->SetMenuPage(ETreeMenuPage::Main);
				return FReply::Handled();
			})
			[
				SNew(STextBlock).Text(FText::FromString(TEXT("BACK TO MENU"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 11)).ColorAndOpacity(FLinearColor(0.92f, 0.95f, 0.98f, 1.0f))
			]
		]
	];

	return Box;
}

void UTreeTitleIntroSubsystem::RemoveTitleOverlay()
{
	if (TitleViewportContainer.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(TitleViewportContainer.ToSharedRef());
	}
	TitleViewportContainer.Reset();
	TitleOverlayWidget.Reset();
}

void UTreeTitleIntroSubsystem::ApplyLoadoutToPlayer()
{
	APlayerController* PC = CachedPC.Get();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	UTreeTacticalComponent* Tactical = Pawn ? Pawn->FindComponentByClass<UTreeTacticalComponent>() : nullptr;
	if (!Tactical) return;

	switch (SelectedLoadout)
	{
	case ETreeLoadoutPreset::TacticalDMR:
		Tactical->MagazineSize = 15;
		Tactical->ReserveAmmo = 90;
		Tactical->MaxReserveAmmo = 150;
		Tactical->FireInterval = 0.26f;
		Tactical->ReloadDuration = 2.0f;
		Tactical->BaseDamage = 55.0f;
		break;
	case ETreeLoadoutPreset::CqbSmg:
		Tactical->MagazineSize = 40;
		Tactical->ReserveAmmo = 200;
		Tactical->MaxReserveAmmo = 320;
		Tactical->FireInterval = 0.09f;
		Tactical->ReloadDuration = 1.4f;
		Tactical->BaseDamage = 28.0f;
		break;
	default: // AssaultCarbine
		Tactical->MagazineSize = 30;
		Tactical->ReserveAmmo = 150;
		Tactical->MaxReserveAmmo = 240;
		Tactical->FireInterval = 0.13f;
		Tactical->ReloadDuration = 1.85f;
		Tactical->BaseDamage = 35.0f;
		break;
	}
	Tactical->RefillAllAmmo();
}

void UTreeTitleIntroSubsystem::ApplyGraphicsPreset(int32 QualityLevel)
{
	SelectedQuality = FMath::Clamp(QualityLevel, 0, 2);
	if (APlayerController* PC = CachedPC.Get())
	{
		PC->ConsoleCommand(FString::Printf(TEXT("sg.ShadowQuality %d"), SelectedQuality));
		PC->ConsoleCommand(FString::Printf(TEXT("sg.EffectsQuality %d"), SelectedQuality));
		PC->ConsoleCommand(FString::Printf(TEXT("sg.GlobalIlluminationQuality %d"), SelectedQuality));
		PC->ConsoleCommand(FString::Printf(TEXT("sg.ViewDistanceQuality %d"), FMath::Min(3, SelectedQuality + 1)));
	}
	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::ApplyResolutionScale(int32 Pct)
{
	SelectedResScale = Pct;
	if (APlayerController* PC = CachedPC.Get())
	{
		PC->ConsoleCommand(FString::Printf(TEXT("r.ScreenPercentage %d"), Pct));
	}
	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::ApplyFpsCap(int32 MaxFps)
{
	SelectedFpsCap = MaxFps;
	if (APlayerController* PC = CachedPC.Get())
	{
		PC->ConsoleCommand(FString::Printf(TEXT("t.MaxFPS %d"), MaxFps));
	}
	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::ScanPostMatchRecordings()
{
	CachedRecordingEntries.Empty();
	const FString SaveDir = FPaths::ProjectSavedDir() / TEXT("SaveGames");
	TArray<FString> FoundFiles;
	IFileManager::Get().FindFiles(FoundFiles, *(SaveDir / TEXT("TW_City*.sav")), true, false);
	FoundFiles.Sort();
	for (const FString& File : FoundFiles)
	{
		const FString FullPath = SaveDir / File;
		const int64 SizeKB = FMath::Max<int64>(1, IFileManager::Get().FileSize(*FullPath) / 1024);
		const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*FullPath);
		CachedRecordingEntries.Add(FString::Printf(TEXT("• %s  (%lld KB  |  %s)"), *File, SizeKB, *Stamp.ToString(TEXT("%H:%M:%S"))));
	}
}

void UTreeTitleIntroSubsystem::DeployIntoGame()
{
	if (!bTitleActive)
	{
		return;
	}
	ApplyLoadoutToPlayer();
	bTitleActive = false;
	RemoveTitleOverlay();

	if (APlayerController* PC = CachedPC.Get())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			PC->SetViewTargetWithBlend(Pawn, 1.2f, VTBlend_Cubic);
		}
		PC->SetShowMouseCursor(false);
		FInputModeGameOnly GameMode;
		PC->SetInputMode(GameMode);
		PC->SetIgnoreMoveInput(false);
		PC->SetIgnoreLookInput(false);
	}

	BlendCleanupTimer = 1.5f;
}

void UTreeTitleIntroSubsystem::EndMatchToMenu()
{
	if (bTitleActive)
	{
		return;
	}

	bHasCompletedMatch = true;
	bTitleActive = true;
	CurrentPage = ETreeMenuPage::Main;
	BlendCleanupTimer = -1.0f;

	UWorld* World = GetWorld();
	APlayerController* PC = CachedPC.Get();
	if (!World || !PC)
	{
		return;
	}

	if (!TitleCamera.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector InitLoc = OrbitCenter + FVector(4800.0f, 0.0f, 5200.0f);
		ACameraActor* Cam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), InitLoc, (OrbitCenter - InitLoc).Rotation(), Params);
		if (Cam)
		{
			if (UCameraComponent* CamComp = Cam->GetCameraComponent())
			{
				CamComp->SetFieldOfView(72.0f);
				CamComp->bConstrainAspectRatio = false;
			}
			TitleCamera = Cam;
		}
	}

	if (TitleCamera.IsValid())
	{
		PC->SetViewTargetWithBlend(TitleCamera.Get(), 0.9f, VTBlend_Cubic);
	}
	PC->SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(Mode);
	PC->SetIgnoreMoveInput(true);
	PC->SetIgnoreLookInput(true);

	RebuildMenuOverlay();
}

void UTreeTitleIntroSubsystem::QuitGame()
{
	UWorld* World = GetWorld();
	APlayerController* PC = CachedPC.Get();
	if (World)
	{
		UKismetSystemLibrary::QuitGame(World, PC, EQuitPreference::Quit, false);
	}
}

void UTreeTitleIntroSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bTitleInitialized)
	{
		TryActivateTitleMode();
		return;
	}

	APlayerController* PC = CachedPC.Get();

	if (bTitleActive)
	{
		// Enter deploys immediately from Demo Briefing page
		if (PC && CurrentPage == ETreeMenuPage::DemoBriefing && PC->WasInputKeyJustPressed(EKeys::Enter))
		{
			DeployIntoGame();
			return;
		}
		if (PC && TitleCamera.IsValid() && PC->GetViewTarget() != TitleCamera.Get())
		{
			PC->SetViewTarget(TitleCamera.Get());
		}

		// Smooth sweeping high-altitude orbit above all skyscrapers looking down over the live city fighting
		if (ACameraActor* Cam = TitleCamera.Get())
		{
			OrbitAngle = FMath::Fmod(OrbitAngle + DeltaTime * 0.065f, UE_TWO_PI);
			const float Radius = 4800.0f;
			const float Alt = 5200.0f + FMath::Sin(OrbitAngle * 2.0f) * 320.0f;
			const FVector CamLoc(
				OrbitCenter.X + FMath::Cos(OrbitAngle) * Radius,
				OrbitCenter.Y + FMath::Sin(OrbitAngle) * Radius,
				OrbitCenter.Z + Alt);
			const FVector LookTarget = OrbitCenter + FVector(FMath::Cos(OrbitAngle + 0.5f) * 800.0f, FMath::Sin(OrbitAngle + 0.5f) * 800.0f, -200.0f);
			Cam->SetActorLocationAndRotation(CamLoc, (LookTarget - CamLoc).Rotation());
		}
	}
	else
	{
		// In-game shortcut to End Match cleanly (F10 or End key)
		if (PC && (PC->WasInputKeyJustPressed(EKeys::F10) || PC->WasInputKeyJustPressed(EKeys::End)))
		{
			EndMatchToMenu();
			return;
		}

		if (BlendCleanupTimer > 0.0f)
		{
			BlendCleanupTimer -= DeltaTime;
			if (BlendCleanupTimer <= 0.0f && TitleCamera.IsValid())
			{
				TitleCamera->Destroy();
				TitleCamera.Reset();
			}
		}
	}
}
