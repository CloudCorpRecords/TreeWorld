#include "TreeTacticalHUDWidget.h"
#include "TreeTacticalComponent.h"
#include "TreeTitleIntroSubsystem.h"

#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"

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

	// 1. Bodycam-clean sight dot ONLY while aiming down sights (no duplicate hipfire crosshair!)
	if (ADSAlpha > 0.15f)
	{
		const FLinearColor DotCol(0.25f, 1.0f, 0.35f, 0.75f * ADSAlpha);
		const float DotSize = 2.5f;
		FSlateDrawElement::MakeBox(
			OutDrawElements,
			LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(DotSize, DotSize), FSlateLayoutTransform(FVector2f(Center.X - DotSize * 0.5f, Center.Y - DotSize * 0.5f))),
			WhiteBrush,
			ESlateDrawEffect::None,
			DotCol);
	}

	// 2. Hitmarker X flash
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

	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", 24);
	const FSlateFontInfo MedFont = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 10);

	// 2b. Clear Hit / Kill / Headshot confirmation badge directly under crosshair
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
			AllottedGeometry.ToPaintGeometry(FVector2f(160.0f, 20.0f), FSlateLayoutTransform(FVector2f(Center.X - OffsetX, Center.Y + 20.0f))),
			FText::FromString(FeedbackText),
			MedFont, ESlateDrawEffect::None, FbColor);
	}

	// 3. Reload progress bar under center crosshair
	if (Comp->IsReloading())
	{
		const float BarW = 140.0f;
		const float BarH = 6.0f;
		const FVector2D BarPos(Center.X - BarW * 0.5f, Center.Y + 42.0f);
		const float Prog = FMath::Clamp(Comp->GetReloadProgress(), 0.0f, 1.0f);

		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 1,
			AllottedGeometry.ToPaintGeometry(FVector2f(BarW, BarH), FSlateLayoutTransform(FVector2f(BarPos))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.05f, 0.06f, 0.08f, 0.78f));

		FSlateDrawElement::MakeBox(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(BarW * Prog, BarH), FSlateLayoutTransform(FVector2f(BarPos))),
			WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.95f, 0.78f, 0.2f, 0.95f));

		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(160.0f, 22.0f), FSlateLayoutTransform(FVector2f(Center.X - 44.0f, BarPos.Y + 10.0f))),
			FText::FromString(TEXT("RELOADING")),
			MedFont, ESlateDrawEffect::None, FLinearColor(1.0f, 0.92f, 0.55f, 0.95f));
	}
	else if (Comp->CurrentAmmo == 0)
	{
		const FString EmptyMsg = Comp->ReserveAmmo > 0 ? TEXT("EMPTY - PRESS [R] TO RELOAD") : TEXT("OUT OF AMMO");
		FSlateDrawElement::MakeText(
			OutDrawElements, LayerId + 2,
			AllottedGeometry.ToPaintGeometry(FVector2f(260.0f, 22.0f), FSlateLayoutTransform(FVector2f(Center.X - 105.0f, Center.Y + 42.0f))),
			FText::FromString(EmptyMsg),
			MedFont, ESlateDrawEffect::None, FLinearColor(1.0f, 0.3f, 0.25f, 0.95f));
	}

	// 4. Bottom-right Tactical Ammo & Stance Panel (positioned cleanly above K/D counter)
	const FVector2D PanelSize(210.0f, 82.0f);
	const FVector2D PanelPos(Size.X - PanelSize.X - 28.0f, Size.Y - PanelSize.Y - 82.0f);

	FSlateDrawElement::MakeBox(
		OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(PanelSize), FSlateLayoutTransform(FVector2f(PanelPos))),
		WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.04f, 0.05f, 0.07f, 0.70f));

	// Accent bar on left of panel
	const FLinearColor AmmoColor = (Comp->CurrentAmmo == 0)
		? FLinearColor(1.0f, 0.25f, 0.22f, 1.0f)
		: (Comp->CurrentAmmo <= Comp->MagazineSize / 4 ? FLinearColor(1.0f, 0.72f, 0.18f, 1.0f) : FLinearColor(0.95f, 0.98f, 1.0f, 1.0f));

	FSlateDrawElement::MakeBox(
		OutDrawElements, LayerId + 2,
		AllottedGeometry.ToPaintGeometry(FVector2f(4.0f, PanelSize.Y), FSlateLayoutTransform(FVector2f(PanelPos))),
		WhiteBrush, ESlateDrawEffect::None, AmmoColor);

	const FString AmmoStr = FString::Printf(TEXT("%02d  /  %d"), Comp->CurrentAmmo, Comp->ReserveAmmo);
	FSlateDrawElement::MakeText(
		OutDrawElements, LayerId + 2,
		AllottedGeometry.ToPaintGeometry(FVector2f(190.0f, 36.0f), FSlateLayoutTransform(FVector2f(PanelPos.X + 16.0f, PanelPos.Y + 10.0f))),
		FText::FromString(AmmoStr),
		BigFont, ESlateDrawEffect::None, AmmoColor);

	FString StanceStr = TEXT("STAND");
	switch (Comp->GetCurrentStance())
	{
	case ETreeStance::Crouching: StanceStr = TEXT("CROUCH"); break;
	case ETreeStance::Prone:     StanceStr = TEXT("PRONE");  break;
	default: break;
	}

	const float Lean = Comp->GetLeanAlpha();
	FString LeanStr;
	if (Lean < -0.15f)
	{
		LeanStr = TEXT("  |  < LEAN L");
	}
	else if (Lean > 0.15f)
	{
		LeanStr = TEXT("  |  LEAN R >");
	}
	const FString ADSTag = Comp->IsAimingDownSights() ? TEXT("  |  ADS") : TEXT("");
	const FString MetaStr = StanceStr + LeanStr + ADSTag;

	FSlateDrawElement::MakeText(
		OutDrawElements, LayerId + 2,
		AllottedGeometry.ToPaintGeometry(FVector2f(195.0f, 22.0f), FSlateLayoutTransform(FVector2f(PanelPos.X + 16.0f, PanelPos.Y + 52.0f))),
		FText::FromString(MetaStr),
		MedFont, ESlateDrawEffect::None, FLinearColor(0.76f, 0.84f, 0.92f, 0.95f));

	// 5. Bottom-center subtle controls strip (cleanly clear of HP bar and K/D counter)
	const FString ControlsHint = TEXT("LMB Fire | RMB Aim | R Reload | C Crouch | Z Prone | Q/E Lean | V Cam | F10 End Match");
	const float HintW = 585.0f;
	const float HintX = FMath::Max(24.0f, Center.X - HintW * 0.5f);
	FSlateDrawElement::MakeBox(
		OutDrawElements, LayerId + 1,
		AllottedGeometry.ToPaintGeometry(FVector2f(HintW, 24.0f), FSlateLayoutTransform(FVector2f(HintX, Size.Y - 34.0f))),
		WhiteBrush, ESlateDrawEffect::None, FLinearColor(0.04f, 0.05f, 0.07f, 0.58f));
	FSlateDrawElement::MakeText(
		OutDrawElements, LayerId + 2,
		AllottedGeometry.ToPaintGeometry(FVector2f(HintW - 10.0f, 20.0f), FSlateLayoutTransform(FVector2f(HintX + 10.0f, Size.Y - 30.0f))),
		FText::FromString(ControlsHint),
		SmallFont, ESlateDrawEffect::None, FLinearColor(0.82f, 0.86f, 0.90f, 0.88f));

	return LayerId + 3;
}
