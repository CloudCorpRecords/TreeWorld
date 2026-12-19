#include "TreeTacticalHUDWidget.h"
#include "TreeTacticalComponent.h"
#include "TreeTitleIntroSubsystem.h"

#include "Misc/DateTime.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

void STreeTacticalHUDWidget::Construct(const FArguments& InArgs)
{
	CombatComp = InArgs._CombatComponent;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 STreeTacticalHUDWidget::OnPaint(
	const FPaintArgs& Args,
	const FGeometry& AllottedGeometry,
	const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements,
	int32 LayerId,
	const FWidgetStyle& InWidgetStyle,
	bool bParentEnabled) const
{
	UTreeTacticalComponent* Comp = CombatComp.Get();
	if (!Comp || UTreeTitleIntroSubsystem::IsWorldInTitleMode(Comp->GetWorld()))
	{
		return LayerId;
	}

	const FVector2D Size = AllottedGeometry.GetLocalSize();
	if (Size.X < 100.0f || Size.Y < 100.0f)
	{
		return LayerId;
	}

	const FVector2D Center = Size * 0.5f;
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("WhiteBrush");
	const float ADSAlpha = Comp->GetADSAlpha();
	const float HitAlpha = Comp->GetHitmarkerAlpha();
	const float DmgAlpha = Comp->GetDamageFlashAlpha();

	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", 24);
	const FSlateFontInfo MedFont = FCoreStyle::GetDefaultFontStyle("Bold", 11);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 9);

	// 0. Visceral Damage Vignette edge flash when taking fire
	if (DmgAlpha > 0.02f)
	{
		const FLinearColor EdgeCol(0.75f, 0.04f, 0.04f, DmgAlpha * 0.38f);
		const float Edge = 26.0f;
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, Edge), FSlateLayoutTransform(FVector2f(0, 0))), WhiteBrush, ESlateDrawEffect::None, EdgeCol);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, Edge), FSlateLayoutTransform(FVector2f(0, Size.Y - Edge))), WhiteBrush, ESlateDrawEffect::None, EdgeCol);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Edge, Size.Y), FSlateLayoutTransform(FVector2f(0, 0))), WhiteBrush, ESlateDrawEffect::None, EdgeCol);
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(FVector2f(Edge, Size.Y), FSlateLayoutTransform(FVector2f(Size.X - Edge, 0))), WhiteBrush, ESlateDrawEffect::None, EdgeCol);
	}

	// 1. Authentic Bodycam REC Timestamp (top-right, clean & non-intrusive)
	{
		const FDateTime Now = FDateTime::Now();
		const bool bBlinkOn = (Now.GetSecond() % 2) == 0;
		const FString RecStr = FString::Printf(TEXT("REC  %s  |  AXON-TW04"), *Now.ToString(TEXT("%Y-%m-%d %H:%M:%S")));
		const FVector2D RecPos(Size.X - 246.0f, 18.0f);

		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(226.0f, 24.0f), FSlateLayoutTransform(FVector2f(RecPos))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.02f, 0.03f, 0.04f, 0.55f));

		if (bBlinkOn)
		{
			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2f(7.0f, 7.0f), FSlateLayoutTransform(FVector2f(RecPos.X + 8.0f, RecPos.Y + 8.5f))),
				WhiteBrush, ESlateDrawEffect::None, FLinearColor(1.0f, 0.14f, 0.14f, 0.96f));
		}

		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(205.0f, 18.0f), FSlateLayoutTransform(FVector2f(RecPos.X + 20.0f, RecPos.Y + 5.0f))),
			FText::FromString(RecStr),
			SmallFont, ESlateDrawEffect::None, FLinearColor(0.88f, 0.92f, 0.96f, 0.90f));
	}

	// 2. Live Tactical Killfeed (below Bodycam REC stamp, top-right)
	{
		const TArray<FTreeKillfeedEntry>& Feed = Comp->GetKillfeed();
		float FeedY = 50.0f;
		for (const FTreeKillfeedEntry& Item : Feed)
		{
			const float Alpha = FMath::Clamp(Item.TimeRemaining, 0.0f, 1.0f);
			const FLinearColor BgCol(0.03f, 0.04f, 0.06f, 0.62f * Alpha);
			const FLinearColor TxtCol = Item.bHighlight
				? FLinearColor(1.0f, 0.78f, 0.22f, Alpha)
				: FLinearColor(0.90f, 0.94f, 0.98f, Alpha);

			FSlateDrawElement::MakeBox(
				OutDrawElements, LayerId + 1,
				AllottedGeometry.ToPaintGeometry(FVector2f(240.0f, 22.0f), FSlateLayoutTransform(FVector2f(Size.X - 260.0f, FeedY))),
				WhiteBrush, ESlateDrawEffect::None, BgCol);

			FSlateDrawElement::MakeText(
				OutDrawElements, LayerId + 2,
				AllottedGeometry.ToPaintGeometry(FVector2f(230.0f, 18.0f), FSlateLayoutTransform(FVector2f(Size.X - 252.0f, FeedY + 4.0f))),
				FText::FromString(Item.Text),
				SmallFont, ESlateDrawEffect::None, TxtCol);

			FeedY += 25.0f;
		}
	}

	// 3. Bodycam-clean sight dot ONLY while aiming down sights (no duplicate hipfire crosshair!)
	if (!Comp->IsDrivingVehicle() && ADSAlpha > 0.15f)
	{
		const FLinearColor DotCol(0.25f, 1.0f, 0.35f, 0.75f * ADSAlpha);
		const float DotSize = 2.5f;
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(DotSize, DotSize), FSlateLayoutTransform(FVector2f(Center.X - DotSize * 0.5f, Center.Y - DotSize * 0.5f))),
			WhiteBrush, ESlateDrawEffect::None, DotCol);
	}

	// 4. Hitmarker X flash & HIT / HEADSHOT / ELIMINATED confirmation
	if (HitAlpha > 0.02f)
	{
		const FLinearColor HitCol = Comp->IsLastHitHeadshotOrKill()
			? FLinearColor(1.0f, 0.18f, 0.18f, HitAlpha)
			: FLinearColor(1.0f, 1.0f, 1.0f, HitAlpha);
		const float Inner = 5.0f;
		const float Outer = 13.0f;
		const TArray<FVector2D> Diag1 = { Center + FVector2D(-Outer, -Outer), Center + FVector2D(-Inner, -Inner) };
		const TArray<FVector2D> Diag2 = { Center + FVector2D(Inner, Inner), Center + FVector2D(Outer, Outer) };
		const TArray<FVector2D> Diag3 = { Center + FVector2D(-Outer, Outer), Center + FVector2D(-Inner, Inner) };
		const TArray<FVector2D> Diag4 = { Center + FVector2D(Inner, -Inner), Center + FVector2D(Outer, -Outer) };
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Diag1, ESlateDrawEffect::None, HitCol, true, 2.2f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Diag2, ESlateDrawEffect::None, HitCol, true, 2.2f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Diag3, ESlateDrawEffect::None, HitCol, true, 2.2f);
		FSlateDrawElement::MakeLines(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(), Diag4, ESlateDrawEffect::None, HitCol, true, 2.2f);
	}

	const float FeedbackAlpha = Comp->GetHitFeedbackAlpha();
	const FString FeedbackText = Comp->GetHitFeedbackText();
	if (FeedbackAlpha > 0.02f && !FeedbackText.IsEmpty())
	{
		const bool bCrit = Comp->IsLastHitHeadshotOrKill();
		const FLinearColor FbColor = bCrit
			? FLinearColor(1.0f, 0.22f, 0.20f, FeedbackAlpha)
			: FLinearColor(0.95f, 0.98f, 1.0f, FeedbackAlpha * 0.9f);
		const float OffsetX = FeedbackText.Len() * 4.2f;
		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(180.0f, 20.0f), FSlateLayoutTransform(FVector2f(Center.X - OffsetX, Center.Y + 20.0f))),
			FText::FromString(FeedbackText),
			MedFont, ESlateDrawEffect::None, FbColor);
	}

	// 5. Vehicle Enter Prompt OR Live Driving Speedometer & Hull HUD
	if (Comp->HasNearbyVehiclePrompt())
	{
		const FVector2D PromptPos(Center.X - 105.0f, Size.Y - 120.0f);
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(210.0f, 30.0f), FSlateLayoutTransform(FVector2f(PromptPos))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.04f, 0.05f, 0.07f, 0.80f));
		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(200.0f, 20.0f), FSlateLayoutTransform(FVector2f(PromptPos.X + 24.0f, PromptPos.Y + 6.0f))),
			FText::FromString(TEXT("[F]  ENTER VEHICLE")),
			MedFont, ESlateDrawEffect::None, FLinearColor(0.95f, 0.78f, 0.22f, 1.0f));
	}
	else if (Comp->IsDrivingVehicle())
	{
		const FVector2D VehPos(Center.X - 165.0f, Size.Y - 122.0f);
		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(330.0f, 64.0f), FSlateLayoutTransform(FVector2f(VehPos))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.03f, 0.04f, 0.06f, 0.78f));

		const FString SpeedStr = FString::Printf(TEXT("%02d KM/H    |    HULL %d%%"),
			FMath::RoundToInt(Comp->GetVehicleSpeedKmh()),
			FMath::RoundToInt(Comp->GetVehicleHullPercent() * 100.0f));
		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(310.0f, 28.0f), FSlateLayoutTransform(FVector2f(VehPos.X + 20.0f, VehPos.Y + 10.0f))),
			FText::FromString(SpeedStr),
			MedFont, ESlateDrawEffect::None, FLinearColor(0.95f, 0.80f, 0.25f, 1.0f));

		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(310.0f, 18.0f), FSlateLayoutTransform(FVector2f(VehPos.X + 20.0f, VehPos.Y + 38.0f))),
			FText::FromString(TEXT("WASD Drive  |  SPACE Brake  |  V Cam  |  F Exit")),
			SmallFont, ESlateDrawEffect::None, FLinearColor(0.80f, 0.86f, 0.92f, 0.92f));
		return LayerId + 3;
	}

	// 6. Reload progress bar / Empty prompt
	if (Comp->IsReloading())
	{
		const float BarW = 140.0f;
		const float BarH = 6.0f;
		const FVector2D BarPos(Center.X - BarW * 0.5f, Center.Y + 46.0f);
		const float Prog = FMath::Clamp(Comp->GetReloadProgress(), 0.0f, 1.0f);

		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(FVector2f(BarPos))), WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.05f, 0.06f, 0.08f, 0.78f));
		FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(BarW * Prog, BarH), FSlateLayoutTransform(FVector2f(BarPos))), WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.95f, 0.78f, 0.2f, 0.95f));
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(160.0f, 20.0f), FSlateLayoutTransform(FVector2f(Center.X - 42.0f, BarPos.Y + 10.0f))), FText::FromString(TEXT("RELOADING")), MedFont, ESlateDrawEffect::None, FLinearColor(1.0f, 0.92f, 0.55f, 0.95f));
	}
	else if (Comp->CurrentAmmo == 0)
	{
		const FString EmptyMsg = Comp->ReserveAmmo > 0 ? TEXT("EMPTY - PRESS [R] TO RELOAD") : TEXT("OUT OF AMMO");
		FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(260.0f, 20.0f), FSlateLayoutTransform(FVector2f(Center.X - 102.0f, Center.Y + 46.0f))), FText::FromString(EmptyMsg), MedFont, ESlateDrawEffect::None, FLinearColor(1.0f, 0.3f, 0.25f, 0.95f));
	}

	// 7. Bottom-right Tactical Weapon / Ammo / Grenade / Stance Panel (above K/D counter)
	const FVector2D PanelSize(232.0f, 102.0f);
	const FVector2D PanelPos(Size.X - PanelSize.X - 28.0f, Size.Y - PanelSize.Y - 82.0f);

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(PanelSize), FSlateLayoutTransform(FVector2f(PanelPos))), WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.04f, 0.05f, 0.07f, 0.74f));

	const FLinearColor AmmoColor = (Comp->CurrentAmmo == 0)
		? FLinearColor(1.0f, 0.25f, 0.22f, 1.0f)
		: (Comp->CurrentAmmo <= Comp->MagazineSize / 4 ? FLinearColor(1.0f, 0.72f, 0.18f, 1.0f) : FLinearColor(0.95f, 0.98f, 1.0f, 1.0f));

	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(4.0f, PanelSize.Y), FSlateLayoutTransform(FVector2f(PanelPos))), WhiteBrush, ESlateDrawEffect::None, AmmoColor);

	const FString WeaponHeader = FString::Printf(TEXT("%s  [%s]"), *Comp->GetActiveWeaponName(), Comp->IsFullAutoMode() ? TEXT("AUTO") : TEXT("SEMI"));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(212.0f, 16.0f), FSlateLayoutTransform(FVector2f(PanelPos.X + 14.0f, PanelPos.Y + 7.0f))), FText::FromString(WeaponHeader), SmallFont, ESlateDrawEffect::None, FLinearColor(0.95f, 0.78f, 0.24f, 0.95f));

	const FString AmmoStr = FString::Printf(TEXT("%02d  /  %d"), Comp->CurrentAmmo, Comp->ReserveAmmo);
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(200.0f, 34.0f), FSlateLayoutTransform(FVector2f(PanelPos.X + 14.0f, PanelPos.Y + 24.0f))), FText::FromString(AmmoStr), BigFont, ESlateDrawEffect::None, AmmoColor);

	FString StanceStr = TEXT("STAND");
	if (Comp->GetCurrentStance() == ETreeStance::Crouching) StanceStr = TEXT("CROUCH");
	else if (Comp->GetCurrentStance() == ETreeStance::Prone) StanceStr = TEXT("PRONE");

	const float Lean = Comp->GetLeanAlpha();
	FString LeanStr;
	if (Lean < -0.15f) LeanStr = TEXT(" <L");
	else if (Lean > 0.15f) LeanStr = TEXT(" R>");

	const FString EquipStr = FString::Printf(TEXT("%s%s  |  FRAG x%d [G]  %s"),
		*StanceStr, *LeanStr, Comp->FragGrenades, Comp->IsFlashlightOn() ? TEXT("| LT:ON") : TEXT(""));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(215.0f, 18.0f), FSlateLayoutTransform(FVector2f(PanelPos.X + 14.0f, PanelPos.Y + 72.0f))), FText::FromString(EquipStr), SmallFont, ESlateDrawEffect::None, FLinearColor(0.76f, 0.84f, 0.92f, 0.95f));

	// 8. Bottom-center compact controls strip
	const FString ControlsHint = TEXT("1/2/3 Weap | G Frag | F Vehicle | L Light | R Reload | C/Z Stance | Q/E Lean | F10 Menu");
	const float HintW = 585.0f;
	const float HintX = FMath::Max(24.0f, Center.X - HintW * 0.5f);
	FSlateDrawElement::MakeBox(OutDrawElements, LayerId + 1, AllottedGeometry.ToPaintGeometry(FVector2f(HintW, 22.0f), FSlateLayoutTransform(FVector2f(HintX, Size.Y - 32.0f))), WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.04f, 0.05f, 0.07f, 0.58f));
	FSlateDrawElement::MakeText(OutDrawElements, LayerId + 2, AllottedGeometry.ToPaintGeometry(FVector2f(HintW - 10.0f, 18.0f), FSlateLayoutTransform(FVector2f(HintX + 10.0f, Size.Y - 29.0f))), FText::FromString(ControlsHint), SmallFont, ESlateDrawEffect::None, FLinearColor(0.82f, 0.86f, 0.90f, 0.88f));

	return LayerId + 3;
}
