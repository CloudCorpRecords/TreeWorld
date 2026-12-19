#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class UTreeTacticalComponent;

/**
 * Lightweight, zero-conflict Slate tactical HUD overlay:
 * - Dynamic crosshair (tightens with stance, fades cleanly in ADS leaving micro dot)
 * - Hitmarker flash (white body hit, crimson headshot/kill)
 * - Magazine / Reserve ammo counter + Reload progress bar
 * - Stance (STAND / CROUCH / PRONE) & Lean indicator
 * - Compact tactical keybind hint
 */
class STreeTacticalHUDWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STreeTacticalHUDWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTreeTacticalComponent>, CombatComponent)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual int32 OnPaint(
		const FPaintArgs& Args,
		const FGeometry& AllottedGeometry,
		const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements,
		int32 LayerId,
		const FWidgetStyle& InWidgetStyle,
		bool bParentEnabled) const override;

private:
	TWeakObjectPtr<UTreeTacticalComponent> CombatComp;
};
